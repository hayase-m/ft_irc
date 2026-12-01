#ifndef CHANNELS_HPP
#define CHANNELS_HPP

#include "Channel.hpp"
#include "ClientId.hpp"
#include "ConnectionAction.hpp"
#include "OutgoingMessage.hpp"

#include <map>
#include <string>
#include <vector>

struct IrcMessage;
class Clients;

class Channels {
public:
  explicit Channels(const Clients &clients);

  ConnectionAction HandleJoin(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies);
  void BuildQuitReplies(ClientId client_id, const char *reason,
                        std::vector<OutgoingMessage> &replies) const;
  void RemoveClient(ClientId client_id);

private:
  typedef std::map<std::string, Channel> ChannelMap;

  const Clients &clients_;
  ChannelMap channels_;

  void JoinChannel(ClientId client_id, const std::string &name,
                   std::vector<OutgoingMessage> &replies,
                   std::vector<ChannelMap::iterator> &joined);

  void BuildJoinReplies(ClientId client_id, const Channel &channel,
                        Channel::Role role,
                        std::vector<OutgoingMessage> &replies) const;

  Channels(const Channels &other);
  Channels &operator=(const Channels &other);
};

#endif
