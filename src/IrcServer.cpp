#include "IrcServer.hpp"
#include "ClientState.hpp"
#include "IrcMessage.hpp"
#include "IrcName.hpp"
#include "IrcProtocol.hpp"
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
  AddCommand("INVITE", &IrcServer::HandleInvite, true);
  AddCommand("MODE", &IrcServer::HandleMode, true);
  AddCommand("TOPIC", &IrcServer::HandleTopic, true);
  AddCommand("JOIN", &IrcServer::HandleJoin, true);
  AddCommand("PART", &IrcServer::HandlePart, true);
  AddCommand("PRIVMSG", &IrcServer::HandlePrivmsg, true);
  AddCommand("KICK", &IrcServer::HandleKick, true);
  AddCommand("QUIT", &IrcServer::HandleQuit, false);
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
IrcServer::HandleInvite(ClientId client_id, const IrcMessage &message,
                        std::vector<OutgoingMessage> &outgoing_messages) {
  return channels_.HandleInvite(client_id, message, outgoing_messages);
}

ConnectionAction
IrcServer::HandleMode(ClientId client_id, const IrcMessage &message,
                      std::vector<OutgoingMessage> &outgoing_messages) {
  if (!message.params.empty() && !message.params[0].empty() &&
      message.params[0][0] != '#' && message.params[0][0] != '&')
    return HandleUserMode(client_id, message, outgoing_messages);
  return channels_.HandleMode(client_id, message, outgoing_messages);
}

ConnectionAction
IrcServer::HandleUserMode(ClientId client_id, const IrcMessage &message,
                          std::vector<OutgoingMessage> &outgoing_messages) {
  ClientState &client = *clients_.FindClient(client_id);
  const std::string &nickname = client.nickname;
  if (MakeIrcNameKey(message.params[0]) != MakeIrcNameKey(nickname)) {
    AddReply(outgoing_messages, client_id, MakeUsersDontMatch(nickname));
    return kKeepOpen;
  }
  if (message.params.size() == 1) {
    AddReply(outgoing_messages, client_id,
             MakeUserModeIs(nickname, client.invisible ? "+i" : "+"));
    return kKeepOpen;
  }

  bool invisible = client.invisible;
  bool unknown_mode = false;
  for (std::size_t i = 1; i < message.params.size(); ++i) {
    const std::string &modes = message.params[i];
    bool adding = true;
    for (std::string::const_iterator it = modes.begin(); it != modes.end();
         ++it) {
      if (*it == '+' || *it == '-')
        adding = *it == '+';
      else if (*it == 'i')
        invisible = adding;
      else
        unknown_mode = true;
    }
  }
  if (unknown_mode)
    AddReply(outgoing_messages, client_id, MakeUnknownUserMode(nickname));
  if (invisible != client.invisible) {
    AddReply(outgoing_messages, client_id,
             MakeClientMessage(client, "MODE",
                               nickname + (invisible ? " +i" : " -i")));
    client.invisible = invisible;
  }
  return kKeepOpen;
}

ConnectionAction
IrcServer::HandleTopic(ClientId client_id, const IrcMessage &message,
                       std::vector<OutgoingMessage> &outgoing_messages) {
  return channels_.HandleTopic(client_id, message, outgoing_messages);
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

ConnectionAction
IrcServer::HandleKick(ClientId client_id, const IrcMessage &message,
                      std::vector<OutgoingMessage> &outgoing_messages) {
  return channels_.HandleKick(client_id, message, outgoing_messages);
}

ConnectionAction
IrcServer::HandleQuit(ClientId client_id, const IrcMessage &message,
                      std::vector<OutgoingMessage> &outgoing_messages) {
  const std::string *reason =
      message.params.empty() ? NULL : &message.params[0];
  const char *reason_prefix = reason == NULL ? "Quit" : kQuitReasonPrefix;

  AddReply(outgoing_messages, client_id, "ERROR :Closing connection");
  RemoveClient(client_id, reason_prefix, reason, outgoing_messages);
  return kCloseAfterFlush;
}

void IrcServer::HandleDisconnected(
    ClientId client_id, std::vector<OutgoingMessage> &outgoing_messages) {
  RemoveClient(client_id, "Connection closed", NULL, outgoing_messages);
}

void IrcServer::RemoveClient(ClientId client_id, const char *reason_prefix,
                             const std::string *reason,
                             std::vector<OutgoingMessage> &outgoing_messages) {
  if (clients_.FindClient(client_id) == NULL)
    return;

  try {
    channels_.BuildQuitReplies(client_id, reason_prefix, reason,
                               outgoing_messages);
  } catch (const std::bad_alloc &) {
    // Keep completed notifications and still clear the departing client.
  }

  channels_.RemoveClient(client_id);
  clients_.RemoveClient(client_id);
}

ConnectionAction
IrcServer::HandlePrivmsg(ClientId client_id, const IrcMessage &message,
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

  const std::string &targets = message.params[0];
  const std::string &text = message.params[1];
  std::string::size_type target_start = 0;
  while (target_start <= targets.size()) {
    const std::string::size_type comma = targets.find(',', target_start);
    const std::string target = targets.substr(
        target_start,
        comma == std::string::npos ? std::string::npos : comma - target_start);

    std::set<ClientId> recipients;
    if (target.empty()) {
      AddReply(outgoing_messages, client_id,
               MakeNoSuchNick(reply_target, target, kMaxNicknameLength));
    } else if (target[0] == '#' || target[0] == '&') {
      if (!channels_.CollectChannelMembers(target, client_id, recipients)) {
        AddReply(outgoing_messages, client_id,
                 MakeNoSuchNick(reply_target, target, kMaxChannelLength));
      }
    } else {
      ClientId recipient_id;
      if (!clients_.FindClientIdByNickname(target, recipient_id)) {
        AddReply(outgoing_messages, client_id,
                 MakeNoSuchNick(reply_target, target, kMaxNicknameLength));
      } else {
        const ClientState *recipient = clients_.FindClient(recipient_id);
        if (recipient == NULL || !recipient->registered) {
          AddReply(outgoing_messages, client_id,
                   MakeNoSuchNick(reply_target, target, kMaxNicknameLength));
        } else {
          recipients.insert(recipient_id);
        }
      }
    }

    if (!recipients.empty()) {
      std::string line = MakeClientMessage(*sender, "PRIVMSG", target + " :");
      if (line.size() < kMaxLineLength - kCrlfLength) {
        const std::string::size_type max_length =
            kMaxLineLength - kCrlfLength - line.size();
        line += text.substr(0, max_length);
      }
      for (std::set<ClientId>::const_iterator it = recipients.begin();
           it != recipients.end(); ++it)
        AddReply(outgoing_messages, *it, line);
    }

    if (comma == std::string::npos)
      break;
    target_start = comma + 1;
  }

  return kKeepOpen;
}
