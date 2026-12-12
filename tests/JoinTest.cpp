#include "IrcServer.hpp"

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <new>
#include <sstream>
#include <string>
#include <vector>

namespace {

int allocations_before_failure = -1;

void SendLine(IrcServer &server, ClientId client_id, const std::string &line,
              std::vector<OutgoingMessage> &replies) {
  assert(server.HandleLine(client_id, line, replies) == kKeepOpen);
}

void Register(IrcServer &server, ClientId client_id,
              const std::string &nickname,
              const std::string &username = "guest") {
  assert(server.HandleConnected(client_id) == kKeepOpen);

  const std::string commands[] = {"PASS secret", "NICK " + nickname,
                                   "USER " + username + " 0 * :Guest"};
  for (std::size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
    std::vector<OutgoingMessage> replies;
    SendLine(server, client_id, commands[i], replies);
  }
}

std::vector<OutgoingMessage> SendJoin(IrcServer &server, ClientId client_id,
                                      const std::string &line) {
  std::vector<OutgoingMessage> replies;
  SendLine(server, client_id, line, replies);
  return replies;
}

void ExpectReply(const OutgoingMessage &reply, ClientId client_id,
                 const std::string &message) {
  assert(reply.client_id == client_id);
  assert(reply.line == message);
}

void TestFirstJoinMakesCreatorOperator() {
  const ClientId client_id = 1;
  IrcServer server("secret");
  Register(server, client_id, "Taro");

  const std::vector<OutgoingMessage> replies =
      SendJoin(server, client_id, "JOIN #room");

  assert(replies.size() == 3);
  ExpectReply(replies[0], client_id, ":Taro!guest@ircserv JOIN #room");
  ExpectReply(replies[1], client_id, ":ircserv 353 Taro = #room :@Taro");
  ExpectReply(replies[2], client_id,
              ":ircserv 366 Taro #room :End of NAMES list");
}

void TestMembersAndOperatorsAreScopedToEachChannel() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");

  SendJoin(server, 1, "JOIN #room");
  SendJoin(server, 3, "JOIN #other");

  const std::vector<OutgoingMessage> replies =
      SendJoin(server, 2, "JOIN #ROOM,#second");
  assert(replies.size() == 7);
  ExpectReply(replies[0], 2, ":Hanako!guest@ircserv JOIN #room");
  ExpectReply(replies[1], 1, ":Hanako!guest@ircserv JOIN #room");
  ExpectReply(replies[2], 2, ":ircserv 353 Hanako = #room :@Taro Hanako");
  ExpectReply(replies[3], 2, ":ircserv 366 Hanako #room :End of NAMES list");
  ExpectReply(replies[4], 2, ":Hanako!guest@ircserv JOIN #second");
  ExpectReply(replies[5], 2, ":ircserv 353 Hanako = #second :@Hanako");
  ExpectReply(replies[6], 2, ":ircserv 366 Hanako #second :End of NAMES list");
  assert(SendJoin(server, 2, "JOIN #room").empty());

  const std::vector<OutgoingMessage> next = SendJoin(server, 3, "JOIN #room");
  assert(next.size() == 5);
  ExpectReply(next[3], 3, ":ircserv 353 Jiro = #room :@Taro Hanako Jiro");
}

void TestRejectedRequestsAndChannelLength() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  assert(server.HandleConnected(2) == kKeepOpen);

  std::vector<OutgoingMessage> replies = SendJoin(server, 2, "JOIN #room");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 2, ":ircserv 451 * :You have not registered");

  replies = SendJoin(server, 1, "JOIN");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1, ":ircserv 461 Taro JOIN :Not enough parameters");

  replies = SendJoin(server, 1, "JOIN :#two words");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1, ":ircserv 476 Taro * :Bad Channel Mask");

  const std::string max_name = "#" + std::string(49, 'x');
  replies = SendJoin(server, 1, "JOIN " + max_name + "x");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1, ":ircserv 476 Taro * :Bad Channel Mask");

  replies = SendJoin(server, 1, "JOIN " + max_name);
  assert(replies.size() == 3);
  ExpectReply(replies[1], 1, ":ircserv 353 Taro = " + max_name + " :@Taro");

  replies = SendJoin(server, 1, "JOIN #room");
  assert(replies.size() == 3);
  ExpectReply(replies[1], 1, ":ircserv 353 Taro = #room :@Taro");
}

void TestLongNamesListIsSplit() {
  IrcServer server("secret");
  const ClientId last_client = 64;
  for (ClientId id = 1; id <= last_client; ++id) {
    std::ostringstream nickname;
    nickname << "Member" << id;
    Register(server, id, nickname.str());
    if (id < last_client)
      SendJoin(server, id, "JOIN #room123");
  }

  const std::vector<OutgoingMessage> replies =
      SendJoin(server, last_client, "JOIN #room123");
  assert(replies.size() == last_client + 3);
  const std::string header = ":ircserv 353 Member64 = #room123 :";
  const std::string notice = ":Member64!guest@ircserv JOIN #room123";
  ExpectReply(replies.front(), last_client, notice);
  ClientId next_member = 1;
  std::string names;
  for (std::size_t i = 1; i + 1 < replies.size(); ++i) {
    if (replies[i].client_id != last_client) {
      ExpectReply(replies[i], next_member, notice);
      ++next_member;
      continue;
    }
    const std::string &line = replies[i].line;
    assert(line.size() + 2 <= 512);
    assert(line.find(header) == 0);
    assert(line.find_first_of("\r\n") == std::string::npos);
    names += line.substr(header.size()) + " ";
  }
  assert(next_member == last_client);
  std::ostringstream expected;
  expected << "@Member1 ";
  for (ClientId id = 2; id <= last_client; ++id)
    expected << "Member" << id << " ";
  assert(names == expected.str());
  ExpectReply(replies.back(), last_client,
              ":ircserv 366 Member64 #room123 :End of NAMES list");
}

void TestAllocationFailureRollsBackMembershipAndReplies() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  SendJoin(server, 1, "JOIN #room");

  const std::string join_line = "JOIN #room,#second";

  for (int allocation = 0; allocation < 256; ++allocation) {
    std::vector<OutgoingMessage> replies;
    allocations_before_failure = allocation;
    const ConnectionAction action = server.HandleLine(2, join_line, replies);
    allocations_before_failure = -1;
    if (action == kKeepOpen) {
      assert(replies.size() == 7);
      ExpectReply(replies[2], 2, ":ircserv 353 Hanako = #room :@Taro Hanako");
      ExpectReply(replies[5], 2, ":ircserv 353 Hanako = #second :@Hanako");
      return;
    }
    assert(action == kCloseNow);
    assert(replies.empty());
  }
  assert(false);
}

void TestQuitNotifiesSharedPeersOnce() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");

  SendJoin(server, 2, "JOIN #room,#second");
  SendJoin(server, 1, "JOIN #room,#second,#solo");
  SendJoin(server, 3, "JOIN #other");

  std::vector<OutgoingMessage> replies;
  assert(server.HandleLine(1, "QUIT :See you", replies) == kCloseAfterFlush);
  assert(replies.size() == 2);
  ExpectReply(replies[0], 1, "ERROR :Closing connection");
  ExpectReply(replies[1], 2, ":Taro!guest@ircserv QUIT :Quit: See you");

  replies.clear();
  server.HandleDisconnected(1, replies);
  assert(replies.empty());

  Register(server, 4, "Taro");
  replies = SendJoin(server, 4, "JOIN #solo");
  assert(replies.size() == 3);
  ExpectReply(replies[1], 4, ":ircserv 353 Taro = #solo :@Taro");

  replies = SendJoin(server, 4, "JOIN #room");
  assert(replies.size() == 4);
  ExpectReply(replies[2], 4, ":ircserv 353 Taro = #room :@Hanako Taro");
}

void TestQuitBeforeRegistrationReleasesNickname() {
  IrcServer server("secret");
  assert(server.HandleConnected(1) == kKeepOpen);
  std::vector<OutgoingMessage> replies;
  SendLine(server, 1, "NICK Taro", replies);
  assert(replies.empty());

  assert(server.HandleLine(1, "quit", replies) == kCloseAfterFlush);
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1, "ERROR :Closing connection");

  Register(server, 2, "Taro");
  replies = SendJoin(server, 2, "JOIN #room");
  assert(replies.size() == 3);
  ExpectReply(replies[1], 2, ":ircserv 353 Taro = #room :@Taro");
}

void TestQuitReasonFormatting() {
  IrcServer server("secret");
  Register(server, 2, "Hanako");
  SendJoin(server, 2, "JOIN #room");

  const struct QuitCase {
    const char *line;
    const char *reason;
  } cases[] = {{"QUIT", "Quit"},
               {"QUIT :", "Quit: "},
               {"QUIT :Connection closed", "Quit: Connection closed"}};
  const std::string prefix = ":Taro!guest@ircserv QUIT :";
  for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    Register(server, 1, "Taro");
    SendJoin(server, 1, "JOIN #room");
    std::vector<OutgoingMessage> replies;
    assert(server.HandleLine(1, cases[i].line, replies) == kCloseAfterFlush);
    assert(replies.size() == 2);
    ExpectReply(replies[1], 2, prefix + cases[i].reason);
  }

  Register(server, 1, "Taro");
  SendJoin(server, 1, "JOIN #room");
  std::vector<OutgoingMessage> replies;
  server.HandleDisconnected(1, replies);
  assert(replies.size() == 1);
  ExpectReply(replies[0], 2, prefix + "Connection closed");
}

void TestQuitReasonFitsWireLine() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  SendJoin(server, 1, "JOIN #room");
  SendJoin(server, 2, "JOIN #room");

  const std::string reason(504, 'x');
  std::vector<OutgoingMessage> replies;
  assert(server.HandleLine(1, "QUIT :" + reason, replies) == kCloseAfterFlush);
  assert(replies.size() == 2);
  const std::string prefix = ":Taro!guest@ircserv QUIT :Quit: ";
  ExpectReply(replies[1], 2, prefix + reason.substr(0, 510 - prefix.size()));
  assert(replies[1].line.size() + 2 == 512);
}

void TestQuitReasonPrefixFitsWithLongUsername() {
  IrcServer server("secret");
  const std::string prefix_without_username = ":Taro!@ircserv QUIT :";
  const std::string username(510 - prefix_without_username.size(), 'u');
  Register(server, 1, "Taro", username);
  Register(server, 2, "Hanako");
  SendJoin(server, 1, "JOIN #room");
  SendJoin(server, 2, "JOIN #room");

  std::vector<OutgoingMessage> replies;
  assert(server.HandleLine(1, "QUIT :a", replies) == kCloseAfterFlush);
  assert(replies.size() == 2);
  ExpectReply(replies[1], 2, ":Taro!" + std::string(18, 'u') + "@ircserv QUIT :Quit: a");
}

void TestDisconnectCleansUpWhenNotificationAllocationFails() {
  bool kept_partial_notification = false;
  for (int allocation = 0; allocation < 256; ++allocation) {
    IrcServer server("secret");
    Register(server, 1, "Taro");
    Register(server, 2, "Hanako");
    Register(server, 3, "Jiro");
    SendJoin(server, 2, "JOIN #room,#second");
    SendJoin(server, 3, "JOIN #room");
    SendJoin(server, 1, "JOIN #room,#second,#solo");

    std::vector<OutgoingMessage> replies;
    replies.push_back(OutgoingMessage(2, "Queued reply"));

    allocations_before_failure = allocation;
    server.HandleDisconnected(1, replies);
    allocations_before_failure = -1;

    assert(replies.size() >= 1 && replies.size() <= 3);
    const bool notified = replies.size() == 3;
    if (replies.size() >= 2)
      ExpectReply(replies[1], 2, ":Taro!guest@ircserv QUIT :Connection closed");
    if (notified)
      ExpectReply(replies[2], 3, ":Taro!guest@ircserv QUIT :Connection closed");
    kept_partial_notification = kept_partial_notification || replies.size() == 2;
    ExpectReply(replies[0], 2, "Queued reply");

    Register(server, 4, "Taro");
    replies = SendJoin(server, 4, "JOIN #solo");
    assert(replies.size() == 3);
    ExpectReply(replies[1], 4, ":ircserv 353 Taro = #solo :@Taro");

    replies = SendJoin(server, 4, "JOIN #room");
    assert(replies.size() == 5);
    ExpectReply(replies[3], 4, ":ircserv 353 Taro = #room :@Hanako Jiro Taro");
    if (notified) {
      assert(kept_partial_notification);
      return;
    }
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
  TestFirstJoinMakesCreatorOperator();
  TestMembersAndOperatorsAreScopedToEachChannel();
  TestRejectedRequestsAndChannelLength();
  TestLongNamesListIsSplit();
  TestAllocationFailureRollsBackMembershipAndReplies();
  TestQuitNotifiesSharedPeersOnce();
  TestQuitBeforeRegistrationReleasesNickname();
  TestQuitReasonFormatting();
  TestQuitReasonFitsWireLine();
  TestQuitReasonPrefixFitsWithLongUsername();
  TestDisconnectCleansUpWhenNotificationAllocationFails();
  std::cout << "JOIN and QUIT tests passed" << std::endl;
}
