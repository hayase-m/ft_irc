#include "Channels.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "IrcMessage.hpp"
#include "IrcName.hpp"
#include "Replies.hpp"

#include <algorithm>
#include <limits>

namespace {

const std::string::size_type kMaxChannelKeyLength =
    23; // RFC 2812 section 2.3.1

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
  return modes + arguments;
}

std::string PrepareModeChanges(const Clients &clients, const Channel &channel,
                               const std::string &target,
                               const IrcMessage &message,
                               std::vector<ModeChange> &changes) {
  const std::string &name = channel.GetName();
  const std::string &modes = message.params[1];
  if (modes.empty() || !IsModeSign(modes[0]))
    return MakeNeedMoreParams(target, "MODE");

  std::size_t remaining = CountRequiredModeArguments(modes);
  std::size_t argument_index = 2;
  bool adding = true;
  for (std::string::const_iterator it = modes.begin(); it != modes.end();
       ++it) {
    const char mode = *it;
    if (IsModeSign(mode)) {
      adding = mode == '+';
      continue;
    }
    if (mode != 'k' && mode != 'l' && mode != 'o')
      return MakeUnknownMode(target, name, mode);

    ModeChange change(mode, adding);
    std::string argument;
    if (RequiresModeArgument(mode, adding)) {
      if (argument_index == message.params.size() ||
          message.params[argument_index].empty())
        return MakeNeedMoreParams(target, "MODE");
      argument = message.params[argument_index++];
      --remaining;
    } else if (mode == 'k' &&
               message.params.size() - argument_index > remaining) {
      // -k accepts an optional key. Leave required arguments for later modes.
      ++argument_index;
    }

    if (mode == 'k' && adding) {
      if (!IsValidChannelKey(argument))
        return MakeInvalidModeParam(target, name, mode);
      change.argument.swap(argument);
    } else if (mode == 'l' && adding) {
      if (!ParseUserLimit(argument, change.limit))
        return MakeInvalidModeParam(target, name, mode);
      change.argument = FormatUserLimit(change.limit);
    } else if (mode == 'o') {
      if (!clients.FindClientIdByNickname(argument, change.member) ||
          !channel.HasMember(change.member))
        return MakeUserNotInChannel(target, argument, name);
      change.argument = clients.FindClient(change.member)->nickname;
    }
    changes.push_back(change);
  }
  if (changes.empty())
    return MakeNeedMoreParams(target, "MODE");
  return std::string();
}

std::string MakeModeNotice(const ClientState &client, const Channel &channel,
                           const ModeChange &change) {
  std::string params = channel.GetName() + (change.adding ? " +" : " -");
  params += change.mode;
  if (!change.argument.empty())
    params += " " + change.argument;
  else if (change.mode == 'k')
    params += " *";
  return MakeClientMessage(client, "MODE", params);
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
  if (!channel.IsOperator(client_id)) {
    AddReply(replies, client_id,
             MakeChanOpPrivsNeeded(target, channel.GetName()));
    return kKeepOpen;
  }

  std::vector<ModeChange> changes;
  const std::string error =
      PrepareModeChanges(clients_, channel, target, message, changes);
  if (!error.empty()) {
    AddReply(replies, client_id, error);
    return kKeepOpen;
  }

  // Prepare all notifications before mutating state. The commit only swaps or
  // assigns existing values, so a failed allocation cannot leave half a MODE.
  for (std::vector<ModeChange>::const_iterator it = changes.begin();
       it != changes.end(); ++it)
    BroadcastToChannel(channel, MakeModeNotice(*client, channel, *it), replies);

  for (std::vector<ModeChange>::iterator it = changes.begin();
       it != changes.end(); ++it) {
    if (it->mode == 'k')
      channel.SwapKey(it->argument);
    else if (it->mode == 'l')
      channel.SetUserLimit(it->limit);
    else
      channel.SetMemberRole(it->member,
                            it->adding ? Channel::kOperator : Channel::kMember);
  }
  return kKeepOpen;
}
