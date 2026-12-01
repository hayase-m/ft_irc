#ifndef FT_IRC_REGISTRATION_HPP
#define FT_IRC_REGISTRATION_HPP

#include "Channels.hpp"
#include "ClientId.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "ConnectionAction.hpp"
#include "IrcMessage.hpp"
#include "OutgoingMessage.hpp"

#include <string>
#include <vector>

class Registration {
public:
  Registration(const std::string &server_password, Clients &clients,
               const Channels &channels);

  ConnectionAction HandleMessage(ClientId client_id, const IrcMessage &message,
                                 std::vector<OutgoingMessage> &replies);

private:
  std::string server_password_;
  Clients &clients_;
  const Channels &channels_;

  void HandlePass(ClientId client_id, ClientState &client,
                  const IrcMessage &message,
                  std::vector<OutgoingMessage> &replies);

  void HandleNick(ClientId client_id, ClientState &client,
                  const IrcMessage &message,
                  std::vector<OutgoingMessage> &replies);

  void HandleRegisteredNick(ClientId client_id, ClientState &client,
                            const IrcMessage &message,
                            std::vector<OutgoingMessage> &replies);

  bool ValidateNickname(ClientId client_id, const ClientState &client,
                        const IrcMessage &message,
                        std::vector<OutgoingMessage> &replies) const;

  void HandleUser(ClientId client_id, ClientState &client,
                  const IrcMessage &message,
                  std::vector<OutgoingMessage> &replies);

  ConnectionAction
  TryCompleteRegistration(ClientId client_id, ClientState &client,
                          std::vector<OutgoingMessage> &replies);

  Registration(const Registration &other);
  Registration &operator=(const Registration &other);
};

#endif
