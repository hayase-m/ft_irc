#include "Channels.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "IrcMessage.hpp"
#include "IrcName.hpp"
#include "OutgoingMessage.hpp"

#include <algorithm>
#include <new>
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
    replies.push_back(OutgoingMessage(client_id, line));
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

std::string MakeReplyName(const std::string &name) {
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
        replies.push_back(
            OutgoingMessage(client_id, MakeNeedMoreParams(target, "JOIN")));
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
    const std::string rejected_name = MakeReplyName(name);
    replies.push_back(OutgoingMessage(
        client_id, ":ircserv 476 " + clients_.FindClient(client_id)->nickname +
                       " " + rejected_name + " :Bad Channel Mask"));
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
  replies.push_back(OutgoingMessage(client_id, join));

  const std::string header =
      ":ircserv 353 " + client.nickname + " = " + channel.GetName() + " :";
  std::string line = header;
  const Channel::Members &members = channel.GetMembers();
  for (Channel::Members::const_iterator it = members.begin();
       it != members.end(); ++it) {
    const ClientState *member = clients_.FindClient(it->first);
    if (member == NULL || !member->registered)
      continue;
    replies.push_back(OutgoingMessage(it->first, join));
    AddName(replies, client_id, header, line,
            it->second == Channel::kOperator ? "@" + member->nickname
                                             : member->nickname);
  }
  AddName(replies, client_id, header, line,
          role == Channel::kOperator ? "@" + client.nickname : client.nickname);
  replies.push_back(OutgoingMessage(client_id, line));
  replies.push_back(OutgoingMessage(
      client_id, ":ircserv 366 " + client.nickname + " " + channel.GetName() +
                     " :End of NAMES list"));
}

void Channels::RemoveFromChannel(ClientId client_id,
                                 ChannelMap::iterator channel) {
  channel->second.RemoveMember(client_id);
  if (channel->second.IsEmpty())
    channels_.erase(channel);
}
