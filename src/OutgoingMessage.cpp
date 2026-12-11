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
  const std::string::size_type header_length = prefix.size() + suffix.size();
  const std::string::size_type max_length = kMaxLineLength - kCrlfLength;
  const bool valid_username =
      header_length <= max_length &&
      client.username.size() <= max_length - header_length &&
      client.username.find_first_of(" @\r\n") == std::string::npos &&
      client.username.find('\0') == std::string::npos;
  const std::string &username =
      valid_username ? client.username : client.nickname;
  return prefix + client.username + suffix;
}
