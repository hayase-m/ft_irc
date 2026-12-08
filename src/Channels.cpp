#include "Channels.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "IrcMessage.hpp"
#include "IrcName.hpp"
#include "IrcProtocol.hpp"
#include "OutgoingMessage.hpp"
#include "Replies.hpp"

#include <algorithm>
#include <new>
#include <utility>

namespace {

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

std::string MakeReplyChannelName(const std::string &name) {
  const bool can_use = !name.empty() && name.size() <= kMaxChannelLength &&
                       name[0] != ':' &&
                       name.find_first_of(" \a\r\n") == std::string::npos &&
                       name.find('\0') == std::string::npos;
  return can_use ? name : "*";
}

} // namespace

Channels::Channels(const Clients &clients) : clients_(clients) {}

void Channels::CollectChannelPeers(ClientId client_id,
                                   std::set<ClientId> &peers) const {
  for (ChannelMap::const_iterator it = channels_.begin(); it != channels_.end();
       ++it) {
    const Channel &channel = it->second;
    if (channel.HasMember(client_id)) {
      const Channel::Members &members = channel.GetMembers();
      for (Channel::Members::const_iterator member = members.begin();
           member != members.end(); ++member) {
        if (member->first == client_id)
          continue;
        peers.insert(member->first);
      }
    }
  }
}

ConnectionAction Channels::HandleJoin(ClientId client_id,
                                      const IrcMessage &message,
                                      std::vector<OutgoingMessage> &replies) {
  std::vector<ChannelMap::iterator> joined;

  try {
    const ClientState *client = clients_.FindClient(client_id);
    if (message.command == "JOIN" && client != NULL) {
      const std::string target = MakeReplyTarget(*client);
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
             MakeBadChanMask(MakeReplyTarget(*clients_.FindClient(client_id)),
                             rejected_name));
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
      MakeNamReplyHeader(MakeReplyTarget(client), channel.GetName());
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
           MakeEndOfNames(MakeReplyTarget(client), channel.GetName()));
}

ConnectionAction Channels::HandlePart(ClientId client_id,
                                      const IrcMessage &message,
                                      std::vector<OutgoingMessage> &replies) {
  try {
    const ClientState *client = clients_.FindClient(client_id);
    if (message.command == "PART" && client != NULL) {
      const std::string target = MakeReplyTarget(*client);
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
    AddReply(replies, client_id,
             MakeNoSuchChannel(MakeReplyTarget(client),
                               MakeReplyChannelName(channel_name)));
    return;
  }

  if (!channel->second.HasMember(client_id)) {
    AddReply(replies, client_id,
             MakeNotOnChannel(MakeReplyTarget(client), channel_name));
    return;
  }

  if (std::find(parted.begin(), parted.end(), channel) != parted.end()) {
    if (channel->second.GetMembers().size() == 1)
      AddReply(replies, client_id,
               MakeNoSuchChannel(MakeReplyTarget(client), channel_name));
    else
      AddReply(replies, client_id,
               MakeNotOnChannel(MakeReplyTarget(client), channel_name));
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
  BroadcastToChannel(channel, part_message, replies, NULL);
}

ConnectionAction Channels::HandleKick(ClientId client_id,
                                      const IrcMessage &message,
                                      std::vector<OutgoingMessage> &replies) {
  const ClientState *client = clients_.FindClient(client_id);
  if (client == NULL)
    return kKeepOpen;

  const std::vector<OutgoingMessage>::size_type initial_replies = replies.size();
  try {
    const std::string target = MakeReplyTarget(*client);
    if (message.params.size() < 2 || message.params[0].empty() ||
        message.params[1].empty()) {
      AddReply(replies, client_id, MakeNeedMoreParams(target, "KICK"));
      return kKeepOpen;
    }

    const std::string &name = message.params[0];
    const ChannelMap::iterator channel = channels_.find(MakeIrcNameKey(name));
    if (channel == channels_.end())
      AddReply(replies, client_id,
               MakeNoSuchChannel(target, MakeReplyChannelName(name)));
    else if (!channel->second.HasMember(client_id))
      AddReply(replies, client_id,
               MakeNotOnChannel(target, channel->second.GetName()));
    else if (!channel->second.IsOperator(client_id))
      AddReply(replies, client_id,
               MakeChanOpPrivsNeeded(target, channel->second.GetName()));
    else
      KickChannelMembers(channel, client_id, message, replies);
  } catch (const std::bad_alloc &) {
    replies.erase(replies.begin() + initial_replies, replies.end());
  }
  return kKeepOpen;
}

void Channels::KickChannelMembers(ChannelMap::iterator channel,
                                  ClientId client_id, const IrcMessage &message,
                                  std::vector<OutgoingMessage> &replies) {
  const ClientState &client = *clients_.FindClient(client_id);
  const std::string &name = channel->second.GetName();
  const std::string &nicknames = message.params[1];
  const bool has_reason = message.params.size() >= 3 && !message.params[2].empty();
  std::set<ClientId> kicked;

  std::string::size_type start = 0;
  while (true) {
    if (kicked.count(client_id) != 0) {
      AddReply(replies, client_id, MakeNotOnChannel(client.nickname, name));
      break;
    }

    const std::string::size_type end = nicknames.find(',', start);
    const std::string nickname = nicknames.substr(start, end - start);
    ClientId member_id;
    const ClientState *member =
        clients_.FindClientIdByNickname(nickname, member_id)
            ? clients_.FindClient(member_id)
            : NULL;
    if (member == NULL || !member->registered) {
      AddReply(replies, client_id, MakeNoSuchNick(client.nickname, nickname));
    } else if (!channel->second.HasMember(member_id) ||
               kicked.count(member_id) != 0) {
      AddReply(replies, client_id,
               MakeUserNotInChannel(client.nickname, member->nickname, name));
    } else {
      const std::string params = name + " " + member->nickname + " :";
      std::string line = MakeClientMessage(
          client, "KICK", has_reason ? params : params + client.nickname);
      if (has_reason)
        line.append(message.params[2], 0,
                    kMaxLineLength - kCrlfLength - line.size());
      BroadcastToChannel(channel->second, line, replies, &kicked);
      kicked.insert(member_id);
    }

    if (end == std::string::npos)
      break;
    start = end + 1;
  }

  // Commit only after the entire command's notifications have been prepared.
  for (std::set<ClientId>::const_iterator it = kicked.begin(); it != kicked.end();
       ++it)
    RemoveFromChannel(*it, channel);
}

void Channels::BroadcastToChannel(const Channel &channel, const std::string &line,
                                  std::vector<OutgoingMessage> &replies,
                                  const std::set<ClientId> *excluded) const {
  const Channel::Members &members = channel.GetMembers();
  for (Channel::Members::const_iterator it = members.begin();
       it != members.end(); ++it) {
    if (excluded != NULL && excluded->count(it->first) != 0)
      continue;
    const ClientState *member = clients_.FindClient(it->first);
    if (member == NULL || !member->registered)
      continue;
    AddReply(replies, it->first, line);
  }
}

void Channels::RemoveFromChannel(ClientId client_id,
                                 ChannelMap::iterator channel) {
  channel->second.RemoveMember(client_id);
  if (channel->second.IsEmpty())
    channels_.erase(channel);
}
