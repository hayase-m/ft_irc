#include "Clients.hpp"

#include <cstddef>
#include <new>
#include <utility>

Clients::Clients() {}

bool Clients::AddClient(ClientId client_id) {
  try {
    return clients_.insert(std::make_pair(client_id, ClientState())).second;
  } catch (const std::bad_alloc &) {
    return false;
  }
}

void Clients::RemoveClient(ClientId client_id) { clients_.erase(client_id); }

const ClientState *Clients::FindClient(ClientId client_id) const {
  std::map<ClientId, ClientState>::const_iterator client =
      clients_.find(client_id);

  if (client == clients_.end())
    return NULL;

  return &client->second;
}

ClientState *Clients::FindClient(ClientId client_id) {
  std::map<ClientId, ClientState>::iterator client = clients_.find(client_id);

  if (client == clients_.end())
    return NULL;

  return &client->second;
}

bool Clients::FindClientIdByNickname(const std::string &nickname,
                                     ClientId &client_id) const {
  const std::string nickname_key = MakeIrcNameKey(nickname);

  for (std::map<ClientId, ClientState>::const_iterator client =
           clients_.begin();
       client != clients_.end(); ++client) {
    if (MakeIrcNameKey(client->second.nickname) == nickname_key) {
      client_id = client->first;
      return true;
    }
  }
  return false;
}

std::string MakeIrcNameKey(const std::string &name){
  const std::string kUppercase = "ABCDEFGHIJKLMNOPQRSTUVWXYZ[]\\^";
  const std::string kLowercase = "abcdefghijklmnopqrstuvwxyz{}|~";
  std::string key = name;

  for (std::string::size_type i = 0; i < key.size(); ++i) {
    const std::string::size_type index = kUppercase.find(key[i]);
    if(index != std::string::npos)
      key[i] = kLowercase[index];
  }
  return key;
}
