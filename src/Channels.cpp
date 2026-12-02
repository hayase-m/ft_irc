#include "Channels.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "IrcMessage.hpp"
#include "IrcName.hpp"
#include "OutgoingMessage.hpp"

#include <algorithm>
#include <new>
#include <set>
#include <utility>

namespace {

const std::string::size_type kMaxChannelLength = 50;
const std::string::size_type kMaxLineLength = 512;
const std::string::size_type kCrlfLength = 2;

bool IsValidChannelName(const std::string &name) {
  return name.size() >= 2 && name.size() <= kMaxChannelLength &&
         (name[0] == '#' || name[0] == '&') &&
         name.find_first_of(" ,:\a\r\n") == std::string::npos &&
         name.find('\0') == std::string::npos;
}

void AddName(std::vector<OutgoingMessage> &replies, ClientId client_id,
             const std::string &header, std::string &line,
             const std::string &name) {
  const std::string::size_type separator = line.size() == header.size() ? 0 : 1;
  if (line.size() + separator + name.size() + kCrlfLength > kMaxLineLength) {
    AddReply(replies, client_id, line);
    line = header;
  }
  if (line.size() != header.size())
    line += ' ';
  line += name;
}

std::string MakeNeedMoreParams(const std::string &target,
                               const std::string &command) {
  return ":ircserv 461 " + target + " " + command + " :Not enough parameters";
}

std::string MakeNoSuchChannel(const std::string &target,
                              const std::string &channel_name) {
  return ":ircserv 403 " + target + " " + channel_name + " :No such channel";
}

std::string MakeNotOnChannel(const std::string &target,
                             const std::string &channel_name) {
  return ":ircserv 442 " + target + " " + channel_name +
         " :You're not on that channel";
}

std::string MakeReplyChannelName(const std::string &name) {
  const bool can_use = !name.empty() && name.size() <= kMaxChannelLength &&
                       name[0] != ':' &&
                       name.find_first_of(" \a\r\n") == std::string::npos &&
                       name.find('\0') == std::string::npos;
  return can_use ? name : "*";
}

std::string MakeClientMessage(const ClientState &client,
                              const std::string &command,
                              const std::string &params) {
  const std::string prefix = ":" + client.nickname + "!";
  const std::string suffix = "@ircserv " + command + " " + params;
  const bool valid_username =
      client.username.size() <=
          kMaxLineLength - kCrlfLength - prefix.size() - suffix.size() &&
      client.username.find_first_of(" @\r\n") == std::string::npos &&
      client.username.find('\0') == std::string::npos;
  const std::string &username =
      valid_username ? client.username : client.nickname;
  return prefix + username + suffix;
}

} // namespace

Channels::Channels(const Clients &clients) : clients_(clients) {}

ConnectionAction Channels::HandleJoin(ClientId client_id,
                                      const IrcMessage &message,
                                      std::vector<OutgoingMessage> &replies) {
  std::vector<ChannelMap::iterator> joined;

  try {
    const ClientState *client = clients_.FindClient(client_id);
    if (message.command == "JOIN" && client != NULL) {
      const std::string target =
          client->nickname.empty() ? "*" : client->nickname;
      if (message.params.empty() || message.params[0].empty()) {
        AddReply(replies, client_id, MakeNeedMoreParams(target, "JOIN"));
      } else {
        const std::string &names = message.params[0];
        joined.reserve(std::count(names.begin(), names.end(), ',') + 1);
        std::string::size_type start = 0;
        while (true) {
          const std::string::size_type end = names.find(',', start);
          JoinChannel(client_id, names.substr(start, end - start), replies,
                      joined);
          if (end == std::string::npos)
            break;
          start = end + 1;
        }
      }
    }
  } catch (const std::bad_alloc &) {
    for (std::vector<ChannelMap::iterator>::reverse_iterator it =
             joined.rbegin();
         it != joined.rend(); ++it) {
      RemoveFromChannel(client_id, *it);
    }
    return kCloseNow;
  }
  return kKeepOpen;
}

void Channels::JoinChannel(ClientId client_id, const std::string &name,
                           std::vector<OutgoingMessage> &replies,
                           std::vector<ChannelMap::iterator> &joined) {
  if (!IsValidChannelName(name)) {
    const std::string rejected_name = MakeReplyChannelName(name);
    AddReply(replies, client_id,
             ":ircserv 476 " + clients_.FindClient(client_id)->nickname + " " +
                 rejected_name + " :Bad Channel Mask");
    return;
  }

  const std::string key = MakeIrcNameKey(name);
  ChannelMap::iterator channel = channels_.find(key);
  if (channel == channels_.end()) {
    Channel created(name);
    BuildJoinReplies(client_id, created, Channel::kOperator, replies);
    created.AddMember(client_id, Channel::kOperator);
    channel = channels_.insert(std::make_pair(key, created)).first;
  } else {
    if (channel->second.HasMember(client_id))
      return;
    BuildJoinReplies(client_id, channel->second, Channel::kMember, replies);
    channel->second.AddMember(client_id, Channel::kMember);
  }
  joined.push_back(channel);
}

void Channels::BuildJoinReplies(ClientId client_id, const Channel &channel,
                                Channel::Role role,
                                std::vector<OutgoingMessage> &replies) const {
  const ClientState &client = *clients_.FindClient(client_id);
  const std::string join = MakeClientMessage(client, "JOIN", channel.GetName());
  AddReply(replies, client_id, join);

  const std::string header =
      ":ircserv 353 " + client.nickname + " = " + channel.GetName() + " :";
  std::string line = header;
  const Channel::Members &members = channel.GetMembers();
  for (Channel::Members::const_iterator it = members.begin();
       it != members.end(); ++it) {
    const ClientState *member = clients_.FindClient(it->first);
    if (member == NULL || !member->registered)
      continue;
    AddReply(replies, it->first, join);
    AddName(replies, client_id, header, line,
            it->second == Channel::kOperator ? "@" + member->nickname
                                             : member->nickname);
  }
  AddName(replies, client_id, header, line,
          role == Channel::kOperator ? "@" + client.nickname : client.nickname);
  AddReply(replies, client_id, line);
  AddReply(replies, client_id,
           ":ircserv 366 " + client.nickname + " " + channel.GetName() +
               " :End of NAMES list");
}

ConnectionAction Channels::HandlePart(ClientId client_id,
                                      const IrcMessage &message,
                                      std::vector<OutgoingMessage> &replies) {
  try {
    const ClientState *client = clients_.FindClient(client_id);
    if (message.command == "PART" && client != NULL) {
      const std::string target =
          client->nickname.empty() ? "*" : client->nickname;
      if (message.params.empty() || message.params[0].empty()) {
        AddReply(replies, client_id, MakeNeedMoreParams(target, "PART"));
      } else {
        const std::string reason =
            message.params.size() < 2 ? "" : message.params[1];
        const std::string &channels = message.params[0];
        std::string::size_type start = 0;
        std::vector<ChannelMap::iterator> parted;

        while (true) {
          const std::string::size_type end = channels.find(',', start);
          PreparePart(client_id, channels.substr(start, end - start), reason,
                      replies, parted);
          if (end == std::string::npos)
            break;
          start = end + 1;
        }
        for (std::vector<ChannelMap::iterator>::const_iterator it =
                 parted.begin();
             it != parted.end(); ++it)
          RemoveFromChannel(client_id, *it);
      }
    }
  } catch (const std::bad_alloc &) {
    return kCloseNow;
  }
  return kKeepOpen;
}

void Channels::PreparePart(ClientId client_id, const std::string &channel_name,
                           const std::string &reason,
                           std::vector<OutgoingMessage> &replies,
                           std::vector<ChannelMap::iterator> &parted) {
  const ClientState &client = *clients_.FindClient(client_id);
  const ChannelMap::iterator channel =
      channels_.find(MakeIrcNameKey(channel_name));
  if (channel == channels_.end()) {
    AddReply(
        replies, client_id,
        MakeNoSuchChannel(client.nickname, MakeReplyChannelName(channel_name)));
    return;
  }

  if (!channel->second.HasMember(client_id)) {
    AddReply(replies, client_id,
             MakeNotOnChannel(client.nickname, channel_name));
    return;
  }

  if (std::find(parted.begin(), parted.end(), channel) != parted.end()) {
    if (channel->second.GetMembers().size() == 1)
      AddReply(replies, client_id,
               MakeNoSuchChannel(client.nickname, channel_name));
    else
      AddReply(replies, client_id,
               MakeNotOnChannel(client.nickname, channel_name));
    return;
  }
  BuildPartReplies(client_id, channel->second, reason, replies);
  parted.push_back(channel);
}

void Channels::BuildPartReplies(ClientId client_id, const Channel &channel,
                                const std::string &reason,
                                std::vector<OutgoingMessage> &replies) const {
  const ClientState &client = *clients_.FindClient(client_id);
  std::string part_message =
      MakeClientMessage(client, "PART", channel.GetName() + " :");
  if (!reason.empty() && part_message.size() < kMaxLineLength - kCrlfLength) {
    const std::string::size_type max_length =
        kMaxLineLength - kCrlfLength - part_message.size();
    part_message += reason.substr(0, max_length);
  }
  const Channel::Members &members = channel.GetMembers();
  for (Channel::Members::const_iterator it = members.begin();
       it != members.end(); ++it) {
    const ClientState *member = clients_.FindClient(it->first);
    if (member == NULL || !member->registered)
      continue;
    AddReply(replies, it->first, part_message);
  }
}

void Channels::RemoveFromChannel(ClientId client_id,
                                 ChannelMap::iterator channel) {
  channel->second.RemoveMember(client_id);
  if (channel->second.IsEmpty())
    channels_.erase(channel);
}

void Channels::BuildQuitReplies(ClientId client_id, const char *reason_prefix,
                                const std::string *reason,
                                std::vector<OutgoingMessage> &replies) const {
  const ClientState *client = clients_.FindClient(client_id);
  if (client == NULL || !client->registered)
    return;

  std::set<ClientId> recipients;
  for (ChannelMap::const_iterator it = channels_.begin(); it != channels_.end();
       ++it) {
    if (!it->second.HasMember(client_id))
      continue;

    const Channel::Members &members = it->second.GetMembers();
    for (Channel::Members::const_iterator member = members.begin();
         member != members.end(); ++member) {
      if (member->first != client_id)
        recipients.insert(member->first);
    }
  }
  if (recipients.empty())
    return;

  std::string line =
      MakeClientMessage(*client, "QUIT", std::string(":") + reason_prefix);
  if (reason != NULL) {
    const std::string::size_type available =
        kMaxLineLength - kCrlfLength - line.size();
    line.append(*reason, 0, available);
  }

  for (std::set<ClientId>::const_iterator it = recipients.begin();
       it != recipients.end(); ++it)
    AddReply(replies, *it, line);
}

void Channels::RemoveClient(ClientId client_id) {
  for (ChannelMap::iterator it = channels_.begin(); it != channels_.end();) {
    ChannelMap::iterator channel = it++;
    RemoveFromChannel(client_id, channel);
  }
}
