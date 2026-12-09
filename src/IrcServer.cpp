#include "IrcServer.hpp"
#include "ClientState.hpp"
#include "IrcMessage.hpp"
#include "Replies.hpp"

#include <cstddef>
#include <new>
#include <set>
#include <utility>

IrcServer::IrcServer(const std::string &password)
    : clients_(), channels_(clients_),
      registration_(password, clients_, channels_), commands_() {
  AddCommand("PASS", &IrcServer::HandleRegistration, false);
  AddCommand("NICK", &IrcServer::HandleRegistration, false);
  AddCommand("USER", &IrcServer::HandleRegistration, false);
  AddCommand("JOIN", &IrcServer::HandleJoin, true);
  AddCommand("PART", &IrcServer::HandlePart, true);
  AddCommand("PRIVMSG", &IrcServer::HandlePrivmsg, true);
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

  const std::string target = MakeReplyTarget(*client);
  if (!client->registered) {
    AddReply(outgoing_messages, client_id, MakeNotRegistered(target));
    return kKeepOpen;
  }
  if (command == NULL) {
    AddReply(outgoing_messages, client_id,
             MakeUnknownCommand(target, message.command));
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

ConnectionAction IrcServer::HandlePrivmsg(
    ClientId client_id, const IrcMessage &message,
    std::vector<OutgoingMessage> &outgoing_messages) {
  const ClientState *sender = clients_.FindClient(client_id);
  if (sender == NULL)
    return kKeepOpen;

  const std::string reply_target = MakeReplyTarget(*sender);
  if (message.params.empty() || message.params[0].empty()) {
    AddReply(outgoing_messages, client_id, MakeNoRecipient(reply_target));
    return kKeepOpen;
  }
  if (message.params.size() < 2 || message.params[1].empty()) {
    AddReply(outgoing_messages, client_id, MakeNoTextToSend(reply_target));
    return kKeepOpen;
  }

  const std::string &target = message.params[0];
  const std::string &text = message.params[1];

  std::set<ClientId> recipients;
  if (target[0] == '#' || target[0] == '&') {
    if (!channels_.CollectChannelMembers(target, client_id, recipients)) {
      AddReply(outgoing_messages, client_id,
               MakeNoSuchChannel(reply_target, target));
      return kKeepOpen;
    }
  } else {
    ClientId recipient_id;
    if (!clients_.FindClientIdByNickname(target, recipient_id)) {
      AddReply(outgoing_messages, client_id,
               MakeNoSuchNick(reply_target, target));
      return kKeepOpen;
    }

    const ClientState *recipient = clients_.FindClient(recipient_id);
    if (recipient == NULL || !recipient->registered) {
      AddReply(outgoing_messages, client_id,
               MakeNoSuchNick(reply_target, target));
      return kKeepOpen;
    }
    recipients.insert(recipient_id);
  }

  const std::string line =
      MakeClientMessage(*sender, "PRIVMSG", target + " :" + text);
  for (std::set<ClientId>::const_iterator it = recipients.begin();
       it != recipients.end(); ++it)
    AddReply(outgoing_messages, *it, line);

  return kKeepOpen;
}
