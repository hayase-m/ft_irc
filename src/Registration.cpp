#include "Registration.hpp"
#include "Channels.hpp"
#include "ClientId.hpp"
#include "ClientState.hpp"
#include "Clients.hpp"
#include "IrcMessage.hpp"
#include "IrcProtocol.hpp"
#include "OutgoingMessage.hpp"
#include "Replies.hpp"

#include <cstddef>
#include <new>
#include <vector>

namespace {

bool IsValidNickname(const std::string &nickname) {
  if (nickname.empty() || nickname.size() > kMaxNicknameLength)
    return false;

  const std::string first_characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                       "abcdefghijklmnopqrstuvwxyz"
                                       "[]\\`_^{|}";

  const std::string all_characters = first_characters + "0123456789-";

  return first_characters.find(nickname[0]) != std::string::npos &&
         nickname.find_first_not_of(all_characters) == std::string::npos;
}
} // namespace

Registration::Registration(const std::string &server_password, Clients &clients,
                           const Channels &channels)
    : server_password_(server_password), clients_(clients),
      channels_(channels) {}

ConnectionAction
Registration::HandleMessage(ClientId client_id, const IrcMessage &message,
                            std::vector<OutgoingMessage> &replies) {
  ClientState *client = clients_.FindClient(client_id);
  ConnectionAction action = kKeepOpen;

  if (client == NULL ||
      (message.command != "PASS" && message.command != "NICK" &&
       message.command != "USER")) {
    replies.clear();
    return kKeepOpen;
  }

  try {
    if (message.command == "PASS")
      HandlePass(client_id, *client, message, replies);
    else if (message.command == "NICK" && client->registered)
      HandleRegisteredNick(client_id, *client, message, replies);
    else if (message.command == "NICK")
      HandleNick(client_id, *client, message, replies);
    else
      HandleUser(client_id, *client, message, replies);

    if (replies.empty())
      action = TryCompleteRegistration(client_id, *client, replies);
  } catch (const std::bad_alloc &) {
    return kCloseNow;
  }
  return action;
}

void Registration::HandlePass(ClientId client_id, ClientState &client,
                              const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies) {
  const std::string target = MakeReplyTarget(client);

  if (client.registered) {
    AddReply(replies, client_id, MakeAlreadyRegistred(target));
    return;
  }
  if (message.params.empty()) {
    AddReply(replies, client_id, MakeNeedMoreParams(target, "PASS"));
    return;
  }
  client.has_connection_password = true;
  client.connection_password = message.params[0];
}

void Registration::HandleNick(ClientId client_id, ClientState &client,
                              const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies) {
  if (!ValidateNickname(client_id, client, message, replies))
    return;
  client.nickname = message.params[0];
}

void Registration::HandleRegisteredNick(ClientId client_id, ClientState &client,
                                        const IrcMessage &message,
                                        std::vector<OutgoingMessage> &replies) {
  if (!ValidateNickname(client_id, client, message, replies))
    return;

  const std::string &new_nickname = message.params[0];
  if (client.nickname == new_nickname)
    return;

  std::string reply = MakeClientMessage(client, "NICK", ":" + new_nickname);

  std::set<ClientId> peers;
  peers.insert(client_id);
  channels_.CollectChannelPeers(client_id, peers);

  for (std::set<ClientId>::const_iterator it = peers.begin(); it != peers.end();
       ++it)
    AddReply(replies, *it, reply);

  client.nickname = new_nickname;
}

bool Registration::ValidateNickname(
    ClientId client_id, const ClientState &client, const IrcMessage &message,
    std::vector<OutgoingMessage> &replies) const {
  const std::string target = MakeReplyTarget(client);

  if (message.params.empty() || message.params[0].empty()) {
    AddReply(replies, client_id, MakeNoNicknameGiven(target));
    return false;
  }

  const std::string &nickname = message.params[0];

  if (!IsValidNickname(nickname)) {
    const bool fits_parameter =
        nickname[0] != ':' &&
        nickname.find_first_of(" ") == std::string::npos &&
        nickname.find('\0') == std::string::npos;
    const std::string rejected_nickname = fits_parameter ? nickname : "*";
    AddReply(replies, client_id,
             MakeErroneusNickname(target, rejected_nickname));
    return false;
  }

  ClientId owner_id;
  if (clients_.FindClientIdByNickname(nickname, owner_id) &&
      owner_id != client_id) {
    AddReply(replies, client_id, MakeNicknameInUse(target, nickname));
    return false;
  }
  return true;
}

void Registration::HandleUser(ClientId client_id, ClientState &client,
                              const IrcMessage &message,
                              std::vector<OutgoingMessage> &replies) {
  const std::string target = MakeReplyTarget(client);

  if (client.registered) {
    AddReply(replies, client_id, MakeAlreadyRegistred(target));
    return;
  }

  if (message.params.size() < 4 || message.params[0].empty()) {
    AddReply(replies, client_id, MakeNeedMoreParams(target, "USER"));
    return;
  }

	std::string username = message.params[0].substr(0, kMaxUsernameLength);
	for (std::string::iterator it = username.begin(); it != username.end(); ++it){
		const unsigned char ch = static_cast<unsigned char>(*it);
		if (ch <= ' ' || ch >= 0x7f || ch == '@')
			*it = '_';
	}
  
	client.username = username;
	client.realname = message.params[3];
}

ConnectionAction
Registration::TryCompleteRegistration(ClientId client_id, ClientState &client,
                                      std::vector<OutgoingMessage> &replies) {
  if (client.registered || client.nickname.empty() || client.username.empty())
    return kKeepOpen;

  if (!client.has_connection_password ||
      client.connection_password != server_password_) {
    AddReply(replies, client_id, MakePasswdMismatch(MakeReplyTarget(client)));
    AddReply(replies, client_id, "ERROR :Closing connection");
    return kCloseAfterFlush;
  }
  client.authenticated = true;

  AddReply(replies, client_id, MakeWelcome(MakeReplyTarget(client)));
  client.registered = true;
  return kKeepOpen;
}
