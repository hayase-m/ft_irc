#include "Channel.hpp"

#include <utility>

Channel::Channel(const std::string &name)
    : name_(name), invite_only_(false), user_limit_(0),
      topic_restricted_(false) {}

const std::string &Channel::GetName() const { return name_; }

const Channel::Members &Channel::GetMembers() const { return members_; }

bool Channel::HasMember(ClientId client_id) const {
  return members_.find(client_id) != members_.end();
}

bool Channel::IsOperator(ClientId client_id) const {
  const Members::const_iterator member = members_.find(client_id);
  return member != members_.end() && member->second == kOperator;
}

bool Channel::AddMember(ClientId client_id, Role role) {
  return members_.insert(std::make_pair(client_id, role)).second;
}

void Channel::SetMemberRole(ClientId client_id, Role role) {
  const Members::iterator member = members_.find(client_id);
  if (member != members_.end())
    member->second = role;
}

void Channel::RemoveMember(ClientId client_id) { members_.erase(client_id); }

bool Channel::IsEmpty() const { return members_.empty(); }

bool Channel::IsInviteOnly() const { return invite_only_; }

void Channel::SetInviteOnly(bool invite_only) { invite_only_ = invite_only; }

bool Channel::HasInvitation(ClientId client_id) const {
  return invitations_.find(client_id) != invitations_.end();
}

void Channel::AddInvitation(ClientId client_id) {
  invitations_.insert(client_id);
}

void Channel::RemoveInvitation(ClientId client_id) {
  invitations_.erase(client_id);
}

const std::string &Channel::GetKey() const { return key_; }

void Channel::SwapKey(std::string &key) { key_.swap(key); }

std::size_t Channel::GetUserLimit() const { return user_limit_; }

void Channel::SetUserLimit(std::size_t limit) { user_limit_ = limit; }

const std::string &Channel::GetTopic() const { return topic_; }

void Channel::SwapTopic(std::string &topic) { topic_.swap(topic); }

bool Channel::IsTopicRestricted() const { return topic_restricted_; }

void Channel::SetTopicRestricted(bool restricted) {
  topic_restricted_ = restricted;
}
