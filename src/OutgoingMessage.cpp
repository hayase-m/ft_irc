#include "OutgoingMessage.hpp"
#include "ClientState.hpp"
#include "IrcProtocol.hpp"

void AddReply(std::vector<OutgoingMessage> &replies, ClientId client_id,
              const std::string &line) {
  replies.push_back(OutgoingMessage(client_id, line));
}

std::string MakeClientMessage(const ClientState &client,
                              const std::string &command,
                              const std::string &params) {
  const std::string prefix = ":" + client.nickname + "!";
  const std::string suffix = "@ircserv " + command + " " + params;
  return prefix + client.username + suffix;
}
