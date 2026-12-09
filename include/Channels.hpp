#ifndef CHANNELS_HPP
#define CHANNELS_HPP

#include "Channel.hpp"
#include "ClientId.hpp"
#include "ConnectionAction.hpp"
#include "OutgoingMessage.hpp"

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

struct IrcMessage;
class Clients;

class Channels {
public:
  explicit Channels(const Clients &clients);

  void CollectChannelPeers(ClientId client_id, std::set<ClientId> &peers) const;
  bool CollectChannelMembers(const std::string &channel_name,
                             ClientId sender_id,
                             std::set<ClientId> &recipients) const;

  ConnectionAction HandleInvite(ClientId client_id, const IrcMessage &message,
                                std::vector<OutgoingMessage> &replies);

  ConnectionAction HandleMode(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies);
  ConnectionAction HandleTopic(ClientId client_id, const IrcMessage &message,
                               std::vector<OutgoingMessage> &replies);

  ConnectionAction HandleJoin(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies);
  ConnectionAction HandlePart(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies);
  ConnectionAction HandleKick(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies);

  void BuildQuitReplies(ClientId client_id, const char *reason_prefix,
                        const std::string *reason,
                        std::vector<OutgoingMessage> &replies) const;
  void RemoveClient(ClientId client_id);

private:
  typedef std::map<std::string, Channel> ChannelMap;

  const Clients &clients_;
  ChannelMap channels_;

  void JoinChannel(ClientId client_id, const std::string &name,
                   const std::string &join_key,
                   std::vector<OutgoingMessage> &replies,
                   std::vector<ChannelMap::iterator> &joined);

  void BuildJoinReplies(ClientId client_id, const Channel &channel,
                        Channel::Role role,
                        std::vector<OutgoingMessage> &replies) const;

  void PreparePart(ClientId client_id, const std::string &channel_name,
                   const std::string &reason,
                   std::vector<OutgoingMessage> &replies,
                   std::vector<ChannelMap::iterator> &parted);

  void BuildPartReplies(ClientId client_id, const Channel &channel,
                        const std::string &reason,
                        std::vector<OutgoingMessage> &replies) const;

  void KickChannelMembers(ChannelMap::iterator channel, ClientId client_id,
                          const IrcMessage &message,
                          std::vector<OutgoingMessage> &replies);

  void BroadcastToChannel(const Channel &channel, const std::string &line,
                          std::vector<OutgoingMessage> &replies,
                          const std::set<ClientId> *excluded = NULL) const;

  static std::string MakeReplyChannelName(const std::string &name);

  void RemoveFromChannel(ClientId client_id, ChannelMap::iterator channel);

  Channels(const Channels &other);
  Channels &operator=(const Channels &other);
};

#endif
