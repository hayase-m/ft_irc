#ifndef IRCSERVER_HPP
#define IRCSERVER_HPP

#include "Channels.hpp"
#include "ClientId.hpp"
#include "Clients.hpp"
#include "ConnectionAction.hpp"
#include "OutgoingMessage.hpp"
#include "Registration.hpp"

#include <map>
#include <string>
#include <vector>

struct IrcMessage;

class IrcServer {
public:
  explicit IrcServer(const std::string &password);

  ConnectionAction HandleConnected(ClientId client_id);
  ConnectionAction HandleLine(ClientId client_id, const std::string &line,
                              std::vector<OutgoingMessage> &outgoing_messages);
  void HandleDisconnected(ClientId client_id,
                          std::vector<OutgoingMessage> &outgoing_messages);

private:
  typedef ConnectionAction (IrcServer::*CommandHandler)(
      ClientId client_id, const IrcMessage &message,
      std::vector<OutgoingMessage> &outgoing_messages);

  struct Command {
    CommandHandler handler;
    bool requires_registration;
  };

  typedef std::map<std::string, Command> CommandMap;

  Clients clients_;
  Channels channels_;
  Registration registration_;
  CommandMap commands_;

  void AddCommand(const std::string &name, CommandHandler handler,
                  bool requires_registration);

  ConnectionAction ProcessLine(ClientId client_id, const std::string &line,
                               std::vector<OutgoingMessage> &outgoing_messages);
  const Command *FindCommand(const std::string &name) const;

  ConnectionAction
  HandleRegistration(ClientId client_id, const IrcMessage &message,
                     std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction
  HandleInvite(ClientId client_id, const IrcMessage &message,
               std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandleMode(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction
  HandleUserMode(ClientId client_id, const IrcMessage &message,
                 std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandleTopic(ClientId client_id, const IrcMessage &message,
                               std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandleJoin(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandlePart(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandlePrivmsg(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandleKick(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages);
  ConnectionAction HandleQuit(ClientId client_id, const IrcMessage &message,
                              std::vector<OutgoingMessage> &outgoing_messages);
  void RemoveClient(ClientId client_id, const char *reason_prefix,
                    const std::string *reason,
                    std::vector<OutgoingMessage> &outgoing_messages);

  IrcServer(const IrcServer &other);
  IrcServer &operator=(const IrcServer &other);
};

#endif
