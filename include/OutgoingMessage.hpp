#ifndef OUTGOINGMESSAGE_HPP
#define OUTGOINGMESSAGE_HPP

#include "ClientId.hpp"
#include "ClientState.hpp"

#include <string>
#include <vector>

struct OutgoingMessage {
  OutgoingMessage(ClientId client_id, const std::string &line)
      : client_id(client_id), line(line) {}
  ClientId client_id;
  std::string line;
};

void AddReply(std::vector<OutgoingMessage> &replies, ClientId client_id,
              const std::string &line);

std::string MakeClientMessage(const ClientState &client,
                              const std::string &command,
                              const std::string &params);

#endif
