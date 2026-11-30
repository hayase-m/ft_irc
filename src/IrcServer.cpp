#include "IrcServer.hpp"
#include "ClientState.hpp"
#include "IrcMessage.hpp"

#include <cstddef>
#include <new>
#include <utility>

namespace {
const std::string::size_type kMaxLineLength = 512;
const std::string::size_type kCrlfLength = 2;
} // namespace

IrcServer::IrcServer(const std::string &password)
    : clients_(), registration_(password, clients_), channels_(clients_),
      commands_() {
  AddCommand("PASS", &IrcServer::HandleRegistration, false);
  AddCommand("NICK", &IrcServer::HandleRegistration, false);
  AddCommand("USER", &IrcServer::HandleRegistration, false);
  AddCommand("JOIN", &IrcServer::HandleJoin, true);
  AddCommand("PART", &IrcServer::HandlePart, true);
}

void IrcServer::AddCommand(const std::string &name, CommandHandler handler,
                           bool requires_registration) {
  const Command command = {handler, requires_registration};
  commands_.insert(std::make_pair(name, command));
}

ConnectionAction IrcServer::HandleConnected(ClientId client_id) {
  return clients_.AddClient(client_id) ? kKeepOpen : kCloseNow;
}

ConnectionAction
IrcServer::HandleLine(ClientId client_id, const std::string &line,
                      std::vector<OutgoingMessage> &outgoing_messages) {
  ConnectionAction action = kCloseNow;
  try {
    action = ProcessLine(client_id, line, outgoing_messages);
  } catch (const std::bad_alloc &) {
  }
  if (action == kCloseNow)
    outgoing_messages.clear();
  return action;
}

ConnectionAction
IrcServer::ProcessLine(ClientId client_id, const std::string &line,
                       std::vector<OutgoingMessage> &outgoing_messages) {
  const ClientState *client = clients_.FindClient(client_id);
  IrcMessage message;
  if (client == NULL || !parseMessage(line, message))
    return kKeepOpen;

  const Command *command = FindCommand(message.command);

  if (command != NULL && !command->requires_registration)
    return (this->*command->handler)(client_id, message, outgoing_messages);

  const std::string target = client->nickname.empty() ? "*" : client->nickname;
  if (!client->registered) {
    AddReply(outgoing_messages, client_id,
             ":ircserv 451 " + target + " :You have not registered");
    return kKeepOpen;
  }
  if (command == NULL) {
    const std::string prefix = ":ircserv 421 " + target + " ";
    const std::string suffix = " :Unknown command";
    const std::string::size_type max_command_length =
        kMaxLineLength - kCrlfLength - prefix.size() - suffix.size();
    AddReply(outgoing_messages, client_id,
             prefix + message.command.substr(0, max_command_length) + suffix);
    return kKeepOpen;
  }
  return (this->*command->handler)(client_id, message, outgoing_messages);
}

const IrcServer::Command *
IrcServer::FindCommand(const std::string &name) const {
  const CommandMap::const_iterator command = commands_.find(name);

  if (command == commands_.end())
    return NULL;

  return &command->second;
}

ConnectionAction
IrcServer::HandleRegistration(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages) {
  return registration_.HandleMessage(client_id, message, outgoing_messages);
}

ConnectionAction
IrcServer::HandleJoin(ClientId client_id, const IrcMessage &message,
                      std::vector<OutgoingMessage> &outgoing_messages) {
  return channels_.HandleJoin(client_id, message, outgoing_messages);
}

ConnectionAction
IrcServer::HandlePart(ClientId client_id, const IrcMessage &message,
                      std::vector<OutgoingMessage> &outgoing_messages) {
  return channels_.HandlePart(client_id, message, outgoing_messages);
}

void IrcServer::HandleDisconnected(ClientId client_id) {
  clients_.RemoveClient(client_id);
}
