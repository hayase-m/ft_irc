#include "Channels.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "IrcMessage.hpp"
#include "IrcName.hpp"
#include "IrcProtocol.hpp"
#include "Replies.hpp"

#include <algorithm>
#include <limits>

namespace {

struct ModeChange {
  ModeChange(char mode, bool adding)
      : mode(mode), adding(adding), member(0), limit(0) {}

  char mode;
  bool adding;
  ClientId member;
  std::size_t limit;
  std::string argument;
};

bool IsModeSign(char character) { return character == '+' || character == '-'; }

bool StartsWithModeSign(const std::string &parameter) {
  return !parameter.empty() && IsModeSign(parameter[0]);
}

bool RequiresModeArgument(char mode, bool adding) {
  return mode == 'o' || (adding && (mode == 'k' || mode == 'l'));
}

std::size_t CountRequiredModeArguments(const std::string &modes) {
  std::size_t count = 0;
  bool adding = true;
  for (std::string::const_iterator it = modes.begin(); it != modes.end();
       ++it) {
    if (IsModeSign(*it))
      adding = *it == '+';
    else if (RequiresModeArgument(*it, adding))
      ++count;
  }
  return count;
}

bool IsValidChannelKey(const std::string &key) {
  if (key.empty() || key.size() > kMaxChannelKeyLength || key[0] == ':')
    return false;

  for (std::string::const_iterator it = key.begin(); it != key.end(); ++it) {
    if (static_cast<unsigned char>(*it) <= ' ' || *it == ',' || *it == '\x7f')
      return false;
  }
  return true;
}

bool ParseUserLimit(const std::string &text, std::size_t &limit) {
  const std::size_t maximum = std::numeric_limits<std::size_t>::max();
  limit = 0;
  for (std::string::const_iterator it = text.begin(); it != text.end(); ++it) {
    if (*it < '0' || *it > '9')
      return false;
    const std::size_t digit = *it - '0';
    if (limit > (maximum - digit) / 10)
      return false;
    limit = limit * 10 + digit;
  }
  return limit != 0;
}

std::string FormatUserLimit(std::size_t limit) {
  std::string text;
  do {
    text += static_cast<char>('0' + limit % 10);
    limit /= 10;
  } while (limit > 0);
  std::reverse(text.begin(), text.end());
  return text;
}

std::string DescribeModes(const Channel &channel, bool show_arguments) {
  std::string modes = "+";
  std::string arguments;
  if (channel.IsInviteOnly())
    modes += 'i';
  if (!channel.GetKey().empty()) {
    modes += 'k';
    if (show_arguments)
      arguments += " " + channel.GetKey();
  }
  if (channel.GetUserLimit() != 0) {
    modes += 'l';
    if (show_arguments)
      arguments += " " + FormatUserLimit(channel.GetUserLimit());
  }
  if (channel.IsTopicRestricted())
    modes += 't';
  return modes + arguments;
}

const ModeChange *FindPreviousChange(const std::vector<ModeChange> &changes,
                                     const ModeChange &change) {
  for (std::vector<ModeChange>::const_reverse_iterator it = changes.rbegin();
       it != changes.rend(); ++it) {
    if (it->mode == change.mode && it->member == change.member)
      return &*it;
  }
  return NULL;
}

bool ChangesChannelMode(const Channel &channel, const ModeChange &change,
                        const ModeChange *previous) {
  if (change.mode == 'k')
    return change.argument !=
           (previous == NULL ? channel.GetKey() : previous->argument);
  if (change.mode == 'l')
    return change.limit !=
           (previous == NULL ? channel.GetUserLimit() : previous->limit);
  return change.adding != (previous == NULL ? channel.IsOperator(change.member)
                                            : previous->adding);
}

std::string ValidateModeChange(const Clients &clients, const Channel &channel,
                               const std::string &target,
                               std::string &argument, ModeChange &change) {
  const std::string &name = channel.GetName();
  if (change.mode == 'k' && change.adding) {
    if (!IsValidChannelKey(argument))
      return MakeInvalidModeParam(target, name, change.mode, argument,
                                  "Invalid channel key");
    change.argument.swap(argument);
  } else if (change.mode == 'l' && change.adding) {
    if (!ParseUserLimit(argument, change.limit))
      return MakeInvalidModeParam(target, name, change.mode, argument,
                                  "Invalid channel limit");
    change.argument = FormatUserLimit(change.limit);
  } else if (change.mode == 'o') {
    if (!clients.FindClientIdByNickname(argument, change.member))
      return MakeNoSuchNick(target, argument, kMaxNicknameLength);
    const ClientState &member = *clients.FindClient(change.member);
    if (!member.registered)
      return MakeNoSuchNick(target, argument, kMaxNicknameLength);
    if (!channel.HasMember(change.member))
      return MakeUserNotInChannel(target, member.nickname, name);
    change.argument = member.nickname;
  }
  return std::string();
}

std::string PrepareModeChanges(const Clients &clients, const Channel &channel,
                               const std::string &target,
                               const IrcMessage &message,
                               std::vector<ModeChange> &changes,
                               char &unknown_mode) {
  const std::string &name = channel.GetName();
  const std::vector<std::string> &params = message.params;
  std::size_t index = 1;
  std::size_t parameterized_changes = 0;
  bool invite_only = channel.IsInviteOnly();
  bool topic_restricted = channel.IsTopicRestricted();
  // Keep the first validation error even when later modes are accepted.
  std::string error;
  while (index < params.size()) {
    const bool first_group = index == 1;
    const std::string &modes = params[index++];
    if (!first_group && !StartsWithModeSign(modes)) {
      if (error.empty())
        error = MakeInvalidModeParam(target, name, '*', modes,
                                     "Unexpected MODE argument");
      continue;
    }
    std::size_t remaining = CountRequiredModeArguments(modes);
    bool adding = true;
    for (std::string::const_iterator it = modes.begin(); it != modes.end();
         ++it) {
      const char mode = *it;
      if (IsModeSign(mode)) {
        adding = mode == '+';
        continue;
      }
      if (mode == 'i') {
        invite_only = adding;
        continue;
      }
      if (mode == 't') {
        topic_restricted = adding;
        continue;
      }
      if (mode != 'k' && mode != 'l' && mode != 'o') {
        if (unknown_mode == '\0')
          unknown_mode = mode;
        continue;
      }

      ModeChange change(mode, adding);
      const bool needs_argument = RequiresModeArgument(mode, adding);
      std::string argument;
      if (needs_argument) {
        --remaining;
        if (index < params.size())
          argument = params[index++];
        if (argument.empty()) {
          if (error.empty())
            error = MakeNeedMoreParams(target, "MODE");
          continue;
        }
      } else if (mode == 'k' && params.size() - index > remaining) {
        // An optional old key must leave the remaining required arguments and
        // the start of the next signed mode group intact.
        const ModeChange *previous = FindPreviousChange(changes, change);
        const std::string &key =
            previous == NULL ? channel.GetKey() : previous->argument;
        if (!StartsWithModeSign(params[index + remaining]) ||
            (index + 1 == params.size() && params[index] == key))
          argument = params[index++];
      }
      std::string validation_error =
          ValidateModeChange(clients, channel, target, argument, change);
      if (!validation_error.empty()) {
        if (error.empty())
          error.swap(validation_error);
        continue;
      }
      if (!ChangesChannelMode(channel, change,
                              FindPreviousChange(changes, change)))
        continue;

      if (needs_argument || mode == 'k') {
        if (parameterized_changes == kMaxModeParameterChanges) {
          if (error.empty())
            error = MakeInvalidModeParam(
                target, name, mode,
                mode == 'k' && adding ? change.argument : argument,
                "Too many parameterized mode changes");
          continue;
        }
        ++parameterized_changes;
      }
      changes.push_back(change);
    }
  }
  // Announce the final value of each flag once per command.
  if (invite_only != channel.IsInviteOnly())
    changes.push_back(ModeChange('i', invite_only));
  if (topic_restricted != channel.IsTopicRestricted())
    changes.push_back(ModeChange('t', topic_restricted));
  return error;
}

std::string MakeModeNotice(const ClientState &client, const Channel &channel,
                           const std::vector<ModeChange> &changes) {
  std::string modes;
  std::string arguments;
  char previous_sign = '\0';
  for (std::vector<ModeChange>::const_iterator it = changes.begin();
       it != changes.end(); ++it) {
    const char sign = it->adding ? '+' : '-';
    if (sign != previous_sign) {
      modes += sign;
      previous_sign = sign;
    }
    modes += it->mode;
    if (!it->argument.empty())
      arguments += " " + it->argument;
    else if (it->mode == 'k')
      arguments += " *";
  }
  return MakeClientMessage(client, "MODE",
                           channel.GetName() + " " + modes + arguments);
}

} // namespace

ConnectionAction Channels::HandleMode(ClientId client_id,
                                      const IrcMessage &message,
                                      std::vector<OutgoingMessage> &replies) {
  const ClientState *client = clients_.FindClient(client_id);
  if (client == NULL)
    return kKeepOpen;
  const std::string target = MakeReplyTarget(*client);
  if (message.params.empty() || message.params[0].empty()) {
    AddReply(replies, client_id, MakeNeedMoreParams(target, "MODE"));
    return kKeepOpen;
  }

  const std::string &name = message.params[0];
  const ChannelMap::iterator found = channels_.find(MakeIrcNameKey(name));
  if (found == channels_.end()) {
    AddReply(replies, client_id,
             MakeNoSuchChannel(target, MakeReplyChannelName(name)));
    return kKeepOpen;
  }

  Channel &channel = found->second;
  if (message.params.size() == 1) {
    AddReply(replies, client_id,
             MakeChannelModeIs(
                 target, channel.GetName(),
                 DescribeModes(channel, channel.HasMember(client_id))));
    return kKeepOpen;
  }
  if (message.params.size() == 2) {
    const std::string &modes = message.params[1];
    if (modes == "b" || modes == "+b") {
      AddReply(replies, client_id, MakeEndOfBanList(target, channel.GetName()));
      return kKeepOpen;
    }
    if (modes.find_first_not_of("+-") == std::string::npos)
      return kKeepOpen;
  }
  if (!channel.IsOperator(client_id)) {
    AddReply(replies, client_id,
             MakeChanOpPrivsNeeded(target, channel.GetName()));
    return kKeepOpen;
  }

  std::vector<ModeChange> changes;
  char unknown_mode = '\0';
  const std::string error = PrepareModeChanges(clients_, channel, target,
                                               message, changes, unknown_mode);
  if (!error.empty())
    AddReply(replies, client_id, error);
  if (unknown_mode != '\0')
    AddReply(replies, client_id,
             MakeUnknownMode(target, channel.GetName(), unknown_mode));
  if (changes.empty())
    return kKeepOpen;

  // Prepare all notifications before mutating state. The commit only swaps or
  // assigns existing values, so a failed allocation cannot leave half a MODE.
  BroadcastToChannel(channel, MakeModeNotice(*client, channel, changes),
                     replies);

  for (std::vector<ModeChange>::iterator it = changes.begin();
       it != changes.end(); ++it) {
    if (it->mode == 'k')
      channel.SwapKey(it->argument);
    else if (it->mode == 'l')
      channel.SetUserLimit(it->limit);
    else if (it->mode == 'i')
      channel.SetInviteOnly(it->adding);
    else if (it->mode == 't')
      channel.SetTopicRestricted(it->adding);
    else
      channel.SetMemberRole(it->member,
                            it->adding ? Channel::kOperator : Channel::kMember);
  }
  return kKeepOpen;
}
