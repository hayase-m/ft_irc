#ifndef CHANNEL_HPP
#define CHANNEL_HPP

#include "ClientId.hpp"

#include <cstddef>
#include <map>
#include <set>
#include <string>

class Channel {
public:
  enum Role { kMember, kOperator };
  typedef std::map<ClientId, Role> Members;

  explicit Channel(const std::string &name);

  const std::string &GetName() const;
  const Members &GetMembers() const;
  bool HasMember(ClientId client_id) const;
  bool IsOperator(ClientId client_id) const;
  bool AddMember(ClientId client_id, Role role);
  void SetMemberRole(ClientId client_id, Role role);
  void RemoveMember(ClientId client_id);
  bool IsEmpty() const;

  bool IsInviteOnly() const;
  void SetInviteOnly(bool invite_only);
  bool HasInvitation(ClientId client_id) const;
  void AddInvitation(ClientId client_id);
  void RemoveInvitation(ClientId client_id);

  const std::string &GetKey() const;
  void SwapKey(std::string &key);
  std::size_t GetUserLimit() const;
  void SetUserLimit(std::size_t limit);
  const std::string &GetTopic() const;
  void SwapTopic(std::string &topic);
  bool IsTopicRestricted() const;
  void SetTopicRestricted(bool restricted);

private:
  std::string name_;
  Members members_;
  std::set<ClientId> invitations_;
  bool invite_only_;
  std::string key_;
  std::size_t user_limit_;
  std::string topic_;
  bool topic_restricted_;
};

#endif
