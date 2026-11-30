#include "OutgoingMessage.hpp"

void AddReply(std::vector<OutgoingMessage> &replies, ClientId client_id,
              const std::string &line) {
  replies.push_back(OutgoingMessage(client_id, line));
}
