#include "IrcProtocol.hpp"
#include "IrcServer.hpp"

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <new>
#include <set>
#include <string>
#include <vector>

namespace {

int allocations_before_failure = -1;

typedef std::vector<OutgoingMessage> Replies;

Replies SendLine(IrcServer &server, ClientId client_id,
                 const std::string &line) {
  Replies replies;
  assert(server.HandleLine(client_id, line, replies) == kKeepOpen);
  return replies;
}

void Register(IrcServer &server, ClientId client_id,
              const std::string &nickname) {
  assert(server.HandleConnected(client_id) == kKeepOpen);
  SendLine(server, client_id, "PASS secret");
  SendLine(server, client_id, "NICK " + nickname);
  assert(SendLine(server, client_id, "USER guest 0 * :Guest").size() == 1);
}

void ExpectNumeric(const Replies &replies, ClientId client_id,
                   const std::string &parameters) {
  assert(replies.size() == 1);
  assert(replies[0].client_id == client_id);
  assert(replies[0].line.find(":ircserv " + parameters + " :") == 0);
}

template <std::size_t RecipientCount>
void ExpectBroadcast(const Replies &replies,
                     const ClientId (&recipients)[RecipientCount],
                     const std::string &line) {
  assert(replies.size() == RecipientCount);
  std::set<ClientId> remaining(recipients, recipients + RecipientCount);
  for (Replies::const_iterator it = replies.begin(); it != replies.end();
       ++it) {
    assert(it->line == line);
    assert(remaining.erase(it->client_id) == 1);
  }
}

void TestKickNotifiesMembersAndRemovesOnlyTargetMembership() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  Register(server, 4, "Aki");
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room,#other");
  SendLine(server, 3, "JOIN #room");
  SendLine(server, 4, "JOIN #other");

  const ClientId recipients[] = {1, 2, 3};
  ExpectBroadcast(SendLine(server, 1, "KICK #ROOM hAnAkO :take  a break"),
                  recipients,
                  ":Taro!guest@ircserv KICK #room Hanako :take  a break");
  ExpectNumeric(SendLine(server, 2, "PART #room"), 2, "442 Hanako #room");

  const Replies join = SendLine(server, 4, "JOIN #room");
  assert(join.size() == 5);
  for (Replies::const_iterator it = join.begin(); it != join.end(); ++it)
    assert(it->client_id != 2 && it->line.find("Hanako") == std::string::npos);

  const ClientId other_recipients[] = {2, 4};
  ExpectBroadcast(SendLine(server, 2, "KICK #other Aki"), other_recipients,
                  ":Hanako!guest@ircserv KICK #other Aki :Hanako");
}

void TestKickRejectsInvalidRequestsWithoutChangingMembership() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  assert(server.HandleConnected(4) == kKeepOpen);
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room");

  ExpectNumeric(SendLine(server, 4, "KICK #room Hanako"), 4, "451 *");
  ExpectNumeric(SendLine(server, 1, "KICK"), 1, "461 Taro KICK");
  ExpectNumeric(SendLine(server, 1, "KICK #room"), 1, "461 Taro KICK");
  ExpectNumeric(SendLine(server, 1, "KICK #room :"), 1, "461 Taro KICK");
  ExpectNumeric(SendLine(server, 1, "KICK #missing Hanako"), 1,
                "403 Taro #missing");
  ExpectNumeric(SendLine(server, 3, "KICK #room Hanako"), 3, "442 Jiro #room");
  ExpectNumeric(SendLine(server, 2, "KICK #room Taro"), 2, "482 Hanako #room");
  ExpectNumeric(SendLine(server, 1, "KICK #room Nobody"), 1, "401 Taro Nobody");
  ExpectNumeric(SendLine(server, 1, "KICK #room Jiro"), 1,
                "441 Taro Jiro #room");

  assert(SendLine(server, 1, "JOIN #room").empty());
  assert(SendLine(server, 2, "JOIN #room").empty());
  const ClientId recipients[] = {1, 2};
  ExpectBroadcast(SendLine(server, 1, "KICK #room Hanako"), recipients,
                  ":Taro!guest@ircserv KICK #room Hanako :Taro");
}

void TestKickUsesUpdatedOperatorRole() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room");
  SendLine(server, 3, "JOIN #room");

  const ClientId recipients[] = {1, 2, 3};
  SendLine(server, 1, "MODE #room +o Hanako");
  ExpectBroadcast(SendLine(server, 2, "KICK #room Jiro"), recipients,
                  ":Hanako!guest@ircserv KICK #room Jiro :Hanako");
  SendLine(server, 3, "JOIN #room");

  SendLine(server, 1, "MODE #room -o Hanako");
  ExpectNumeric(SendLine(server, 2, "KICK #room Jiro"), 2, "482 Hanako #room");
  ExpectBroadcast(SendLine(server, 1, "KICK #room Jiro"), recipients,
                  ":Taro!guest@ircserv KICK #room Jiro :Taro");
}

void TestSelfKickRemovesEmptyChannel() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  SendLine(server, 1, "JOIN #room");

  const ClientId recipients[] = {1};
  ExpectBroadcast(SendLine(server, 1, "KICK #room Taro :"), recipients,
                  ":Taro!guest@ircserv KICK #room Taro :Taro");
  ExpectNumeric(SendLine(server, 1, "PART #room"), 1, "403 Taro #room");

  const Replies join = SendLine(server, 2, "JOIN #room");
  assert(join.size() == 3);
  assert(join[1].line == ":ircserv 353 Hanako = #room :@Hanako");
}

void TestKickReasonFitsTheIrcLineLimit() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room");

  const std::string command = "KICK #room Hanako :";
  const std::string prefix = ":Taro!guest@ircserv " + command;
  const std::string::size_type max_payload = kMaxLineLength - kCrlfLength;
  const std::string reason(max_payload - command.size(), 'x');
  const ClientId recipients[] = {1, 2};
  ExpectBroadcast(SendLine(server, 1, command + reason), recipients,
                  prefix + reason.substr(0, max_payload - prefix.size()));
}

void TestKickListNotifiesRemainingMembersForEachTarget() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room");
  SendLine(server, 3, "JOIN #room");

  const Replies replies = SendLine(server, 1, "KICK #room Hanako,Jiro");
  assert(replies.size() == 5);
  const ClientId first_recipients[] = {1, 2, 3};
  ExpectBroadcast(Replies(replies.begin(), replies.begin() + 3),
                  first_recipients,
                  ":Taro!guest@ircserv KICK #room Hanako :Taro");
  const ClientId second_recipients[] = {1, 3};
  ExpectBroadcast(Replies(replies.begin() + 3, replies.end()),
                  second_recipients,
                  ":Taro!guest@ircserv KICK #room Jiro :Taro");
  ExpectNumeric(SendLine(server, 2, "PART #room"), 2, "442 Hanako #room");
  ExpectNumeric(SendLine(server, 3, "PART #room"), 3, "442 Jiro #room");
}

void TestKickListChecksTargetsInOrder() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room");
  SendLine(server, 3, "JOIN #room");

  const Replies replies =
      SendLine(server, 1, "KICK #room Nobody,Hanako,hAnAkO,Taro,Jiro");
  assert(replies.size() == 8);
  ExpectNumeric(Replies(replies.begin(), replies.begin() + 1), 1,
                "401 Taro Nobody");
  const ClientId first_recipients[] = {1, 2, 3};
  ExpectBroadcast(Replies(replies.begin() + 1, replies.begin() + 4),
                  first_recipients,
                  ":Taro!guest@ircserv KICK #room Hanako :Taro");
  ExpectNumeric(Replies(replies.begin() + 4, replies.begin() + 5), 1,
                "441 Taro Hanako #room");
  const ClientId self_recipients[] = {1, 3};
  ExpectBroadcast(Replies(replies.begin() + 5, replies.begin() + 7),
                  self_recipients, ":Taro!guest@ircserv KICK #room Taro :Taro");
  ExpectNumeric(Replies(replies.begin() + 7, replies.end()), 1,
                "442 Taro #room");

  ExpectNumeric(SendLine(server, 1, "PART #room"), 1, "442 Taro #room");
  ExpectNumeric(SendLine(server, 2, "PART #room"), 2, "442 Hanako #room");
  assert(SendLine(server, 3, "JOIN #room").empty());
}

void TestKickAllocationFailurePreservesMembershipAndClearsReplies() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  SendLine(server, 1, "JOIN #room");
  SendLine(server, 2, "JOIN #room");
  SendLine(server, 3, "JOIN #room");

  const std::string line = "KICK #room Hanako,Jiro :please take a break";
  const std::string previous_reply = ":ircserv 001 Taro :Welcome";
  bool saw_kick_rollback = false;
  for (int allocation = 0; allocation < 256; ++allocation) {
    Replies replies;
    replies.push_back(OutgoingMessage(1, previous_reply));
    allocations_before_failure = allocation;
    const ConnectionAction action = server.HandleLine(1, line, replies);
    allocations_before_failure = -1;
    if (action == kKeepOpen && replies.size() > 1) {
      assert(saw_kick_rollback && replies.size() == 6);
      assert(replies[0].line == previous_reply);
      const ClientId first_recipients[] = {1, 2, 3};
      ExpectBroadcast(
          Replies(replies.begin() + 1, replies.begin() + 4), first_recipients,
          ":Taro!guest@ircserv KICK #room Hanako :please take a break");
      const ClientId second_recipients[] = {1, 3};
      ExpectBroadcast(
          Replies(replies.begin() + 4, replies.end()), second_recipients,
          ":Taro!guest@ircserv KICK #room Jiro :please take a break");
      ExpectNumeric(SendLine(server, 2, "PART #room"), 2, "442 Hanako #room");
      ExpectNumeric(SendLine(server, 3, "PART #room"), 3, "442 Jiro #room");
      return;
    }
    if (action == kKeepOpen) {
      assert(replies.size() == 1 && replies[0].line == previous_reply);
      saw_kick_rollback = true;
    } else {
      assert(action == kCloseNow && replies.empty());
    }
    assert(SendLine(server, 1, "JOIN #room").empty());
    assert(SendLine(server, 2, "JOIN #room").empty());
    assert(SendLine(server, 3, "JOIN #room").empty());
  }
  assert(false);
}

} // namespace

void *operator new(std::size_t size) throw(std::bad_alloc) {
  if (allocations_before_failure == 0)
    throw std::bad_alloc();
  if (allocations_before_failure > 0)
    --allocations_before_failure;
  void *memory = std::malloc(size == 0 ? 1 : size);
  if (memory == NULL)
    throw std::bad_alloc();
  return memory;
}

void operator delete(void *memory) throw() { std::free(memory); }

int main() {
  TestKickNotifiesMembersAndRemovesOnlyTargetMembership();
  TestKickRejectsInvalidRequestsWithoutChangingMembership();
  TestKickUsesUpdatedOperatorRole();
  TestSelfKickRemovesEmptyChannel();
  TestKickReasonFitsTheIrcLineLimit();
  TestKickListNotifiesRemainingMembersForEachTarget();
  TestKickListChecksTargetsInOrder();
  TestKickAllocationFailurePreservesMembershipAndClearsReplies();
  std::cout << "KICK tests passed" << std::endl;
}
