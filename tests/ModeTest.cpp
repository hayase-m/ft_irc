#include "IrcProtocol.hpp"
#include "IrcServer.hpp"

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <sstream>
#include <string>
#include <vector>

namespace {

int allocations_before_failure = -1;
typedef std::vector<OutgoingMessage> Replies;

Replies Send(IrcServer &server, ClientId client_id, const std::string &line) {
  Replies replies;
  assert(server.HandleLine(client_id, line, replies) == kKeepOpen);
  return replies;
}

void Register(IrcServer &server, ClientId client_id,
              const std::string &nickname) {
  assert(server.HandleConnected(client_id) == kKeepOpen);
  Send(server, client_id, "PASS secret");
  Send(server, client_id, "NICK " + nickname);
  Send(server, client_id, "USER guest 0 * :Guest");
}

void ExpectOnlyReply(const Replies &replies, ClientId recipient,
                     const std::string &line) {
  assert(replies.size() == 1);
  assert(replies[0].client_id == recipient && replies[0].line == line);
}

void ExpectReply(const Replies &replies, ClientId recipient,
                 const std::string &line) {
  for (Replies::const_iterator it = replies.begin(); it != replies.end();
       ++it) {
    if (it->client_id == recipient && it->line == line)
      return;
  }
  assert(false);
}

void ExpectNumeric(const Replies &replies, ClientId recipient,
                   const std::string &numeric) {
  assert(replies.size() == 1);
  assert(replies[0].client_id == recipient &&
         replies[0].line.find(":ircserv " + numeric + " ") == 0);
}

void TestInviteGrantsOneJoin() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  Send(server, 1, "JOIN #room,#other");
  Send(server, 2, "JOIN #room");

  const Replies restricted = Send(server, 1, "MODE #ROOM +i");
  assert(restricted.size() == 2);
  ExpectReply(restricted, 2, ":Taro!guest@ircserv MODE #room +i");
  ExpectOnlyReply(Send(server, 3, "MODE #room"), 3,
                  ":ircserv 324 Jiro #room +i");
  ExpectOnlyReply(Send(server, 3, "MODE #other"), 3,
                  ":ircserv 324 Jiro #other +");
  ExpectNumeric(Send(server, 3, "JOIN #room"), 3, "473");
  ExpectNumeric(Send(server, 2, "MODE #room -i"), 2, "482");
  ExpectNumeric(Send(server, 2, "INVITE Jiro #room"), 2, "482");

  Send(server, 1, "MODE #room +o Hanako");
  const Replies invitation = Send(server, 2, "INVITE jIRO #ROOM");
  assert(invitation.size() == 2);
  ExpectReply(invitation, 2, ":ircserv 341 Hanako Jiro #room");
  ExpectReply(invitation, 3, ":Hanako!guest@ircserv INVITE Jiro #room");
  Send(server, 3, "NICK Ren");
  ExpectReply(Send(server, 3, "JOIN #room"), 3,
              ":Ren!guest@ircserv JOIN #room");
  Send(server, 3, "PART #room");
  ExpectNumeric(Send(server, 3, "JOIN #room"), 3, "473");

  Send(server, 1, "MODE #room -o Hanako");
  ExpectNumeric(Send(server, 2, "INVITE Ren #room"), 2, "482");
  ExpectReply(Send(server, 1, "MODE #room -i"), 2,
              ":Taro!guest@ircserv MODE #room -i");
  assert(Send(server, 1, "MODE #room +i-i+i-i").empty());
  ExpectReply(Send(server, 3, "JOIN #room"), 3,
              ":Ren!guest@ircserv JOIN #room");
  Send(server, 3, "PART #room");
  ExpectReply(Send(server, 2, "INVITE Ren #room"), 3,
              ":Hanako!guest@ircserv INVITE Ren #room");
  ExpectReply(Send(server, 3, "JOIN #room"), 3,
              ":Ren!guest@ircserv JOIN #room");
  Send(server, 3, "PART #room");
  Send(server, 1, "MODE #room +i");
  ExpectNumeric(Send(server, 3, "JOIN #room"), 3, "473");
}

void TestInviteErrorsAndConnectionCleanup() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  assert(server.HandleConnected(4) == kKeepOpen);
  Send(server, 4, "NICK Pending");
  Send(server, 1, "JOIN #room,#other");
  Send(server, 2, "JOIN #room");
  Send(server, 1, "MODE #room +i");
  Send(server, 1, "MODE #other +i");

  ExpectNumeric(Send(server, 4, "INVITE Jiro #room"), 4, "451");
  ExpectNumeric(Send(server, 1, "INVITE"), 1, "461");
  ExpectNumeric(Send(server, 1, "INVITE Jiro :"), 1, "461");
  ExpectNumeric(Send(server, 1, "INVITE Jiro #missing"), 1, "403");
  ExpectNumeric(Send(server, 1, "INVITE Unknown #room"), 1, "401");
  ExpectNumeric(Send(server, 1, "INVITE Pending #room"), 1, "401");
  ExpectOnlyReply(Send(server, 1, "INVITE Hanako #room"), 1,
                  ":ircserv 443 Taro Hanako #room :is already on channel");
  ExpectNumeric(Send(server, 3, "INVITE Hanako #room"), 3, "442");

  Send(server, 1, "INVITE Jiro #room");
  Send(server, 1, "INVITE Jiro #other");
  Replies disconnected;
  server.HandleDisconnected(3, disconnected);
  assert(disconnected.empty());
  Register(server, 3, "Jiro");
  const Replies rejected = Send(server, 3, "JOIN #room,#other");
  assert(rejected.size() == 2);
  ExpectReply(rejected, 3, ":ircserv 473 Jiro #room :Cannot join channel (+i)");
  ExpectReply(rejected, 3,
              ":ircserv 473 Jiro #other :Cannot join channel (+i)");

  Send(server, 1, "INVITE Jiro #room");
  Replies quit;
  assert(server.HandleLine(3, "QUIT", quit) == kCloseAfterFlush);
  ExpectOnlyReply(quit, 3, "ERROR :Closing connection");
  Register(server, 3, "Jiro");
  ExpectNumeric(Send(server, 3, "JOIN #room"), 3, "473");

  Send(server, 1, "INVITE Jiro #other");
  Send(server, 1, "PART #other");
  Send(server, 1, "JOIN #other");
  Send(server, 1, "MODE #other +i");
  ExpectNumeric(Send(server, 3, "JOIN #other"), 3, "473");
}

void TestInviteStillRequiresKeyAndVacancy() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room");
  ExpectOnlyReply(Send(server, 1, "MODE #room +ikl key 1"), 1,
                  ":Taro!guest@ircserv MODE #room +kli key 1");
  ExpectOnlyReply(Send(server, 1, "MODE #room"), 1,
                  ":ircserv 324 Taro #room +ikl key 1");
  Send(server, 1, "INVITE Hanako #room");
  ExpectNumeric(Send(server, 2, "JOIN #room wrong"), 2, "475");
  ExpectNumeric(Send(server, 2, "JOIN #room key"), 2, "471");
  Send(server, 1, "MODE #room +l 2");
  ExpectReply(Send(server, 2, "JOIN #room key"), 2,
              ":Hanako!guest@ircserv JOIN #room");
}

void TestAllocationFailureDoesNotGrantInvite() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room");
  Send(server, 1, "MODE #room +i");

  const std::string line = "INVITE Hanako #room";
  for (int allocation = 0; allocation < 256; ++allocation) {
    Replies replies;
    allocations_before_failure = allocation;
    const ConnectionAction action = server.HandleLine(1, line, replies);
    allocations_before_failure = -1;
    if (action == kKeepOpen) {
      assert(replies.size() == 2);
      ExpectReply(Send(server, 2, "JOIN #room"), 2,
                  ":Hanako!guest@ircserv JOIN #room");
      return;
    }
    assert(action == kCloseNow && replies.empty());
    ExpectNumeric(Send(server, 2, "JOIN #room"), 2, "473");
  }
  assert(false);
}

void TestFailedMultiJoinDoesNotConsumeInvites() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room,#other");
  Send(server, 1, "MODE #room +i");
  Send(server, 1, "MODE #other +i");
  Send(server, 1, "INVITE Hanako #room");
  Send(server, 1, "INVITE Hanako #other");

  const std::string line = "JOIN #room,#other";
  for (int allocation = 0; allocation < 256; ++allocation) {
    Replies replies;
    allocations_before_failure = allocation;
    const ConnectionAction action = server.HandleLine(2, line, replies);
    allocations_before_failure = -1;
    if (action == kKeepOpen) {
      ExpectReply(replies, 2, ":Hanako!guest@ircserv JOIN #room");
      ExpectReply(replies, 2, ":Hanako!guest@ircserv JOIN #other");
      return;
    }
    assert(action == kCloseNow && replies.empty());
    ExpectNumeric(Send(server, 2, "PART #room"), 2, "442");
    ExpectNumeric(Send(server, 2, "PART #other"), 2, "442");
  }
  assert(false);
}

void TestJoinKeysAndModeQuery() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  Send(server, 1, "JOIN #first,#second");
  Send(server, 2, "JOIN #first");

  const Replies changed = Send(server, 1, "MODE #FIRST +k FirstKey");
  assert(changed.size() == 2);
  ExpectReply(changed, 1, ":Taro!guest@ircserv MODE #first +k FirstKey");
  ExpectReply(changed, 2, ":Taro!guest@ircserv MODE #first +k FirstKey");
  ExpectOnlyReply(Send(server, 2, "MODE #first"), 2,
                  ":ircserv 324 Hanako #first +k FirstKey");
  ExpectOnlyReply(Send(server, 3, "MODE #first"), 3,
                  ":ircserv 324 Jiro #first +k");
  ExpectNumeric(Send(server, 3, "JOIN #first"), 3, "475");
  ExpectNumeric(Send(server, 3, "JOIN #first firstkey"), 3, "475");
  assert(Send(server, 2, "JOIN #first").empty());

  Send(server, 1, "MODE #second +k SecondKey");
  const Replies joined = Send(server, 3, "JOIN #first,#second ,SecondKey");
  ExpectReply(joined, 3, ":ircserv 475 Jiro #first :Cannot join channel (+k)");
  ExpectReply(joined, 3, ":Jiro!guest@ircserv JOIN #second");
  ExpectReply(Send(server, 3, "JOIN #first FirstKey"), 3,
              ":ircserv 353 Jiro = #first :@Taro Hanako Jiro");

  Send(server, 1, "MODE #first +k NewKey");
  ExpectOnlyReply(Send(server, 2, "MODE #first"), 2,
                  ":ircserv 324 Hanako #first +k NewKey");
  Send(server, 3, "PART #first");
  ExpectNumeric(Send(server, 3, "JOIN #first FirstKey"), 3, "475");
  ExpectReply(Send(server, 1, "MODE #first -k NewKey"), 2,
              ":Taro!guest@ircserv MODE #first -k *");
  ExpectReply(Send(server, 3, "JOIN #first"), 3,
              ":Jiro!guest@ircserv JOIN #first");
}

void TestLimitAndVacancies() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  Register(server, 4, "Mika");
  Send(server, 1, "JOIN #room");
  ExpectOnlyReply(Send(server, 1, "MODE #room +l 002"), 1,
                  ":Taro!guest@ircserv MODE #room +l 2");
  ExpectReply(Send(server, 2, "JOIN #room"), 2,
              ":Hanako!guest@ircserv JOIN #room");
  ExpectNumeric(Send(server, 3, "JOIN #room"), 3, "471");
  ExpectOnlyReply(Send(server, 3, "MODE #room"), 3,
                  ":ircserv 324 Jiro #room +l");
  Send(server, 2, "PART #room");
  ExpectReply(Send(server, 3, "JOIN #room"), 3,
              ":Jiro!guest@ircserv JOIN #room");

  ExpectReply(Send(server, 1, "MODE #room +l 1"), 3,
              ":Taro!guest@ircserv MODE #room +l 1");
  ExpectOnlyReply(Send(server, 3, "MODE #room"), 3,
                  ":ircserv 324 Jiro #room +l 1");
  Send(server, 3, "PART #room");
  ExpectNumeric(Send(server, 2, "JOIN #room"), 2, "471");
  Send(server, 1, "MODE #room +l 2");
  ExpectReply(Send(server, 2, "JOIN #room"), 2,
              ":Hanako!guest@ircserv JOIN #room");
  Send(server, 2, "PART #room");
  ExpectReply(Send(server, 4, "JOIN #room"), 4,
              ":Mika!guest@ircserv JOIN #room");
  Send(server, 1, "MODE #room -l");
  ExpectOnlyReply(Send(server, 4, "MODE #room"), 4,
                  ":ircserv 324 Mika #room +");
  Register(server, 5, "Sora");
  ExpectReply(Send(server, 5, "JOIN #room"), 5,
              ":Sora!guest@ircserv JOIN #room");
}

void TestOperatorChangesAreChannelLocal() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  Send(server, 1, "JOIN #room,#other");
  Send(server, 2, "JOIN #room,#other");

  ExpectNumeric(Send(server, 2, "MODE #room +o Hanako"), 2, "482");
  ExpectNumeric(Send(server, 3, "MODE #room +l 4"), 3, "482");
  ExpectOnlyReply(Send(server, 1, "MODE #room +o Jiro"), 1,
                  ":ircserv 441 Taro Jiro #room :They aren't on that channel");
  ExpectOnlyReply(Send(server, 1, "MODE #room +o Unknown"), 1,
                  ":ircserv 401 Taro Unknown :No such nick/channel");
  const Replies granted = Send(server, 1, "MODE #room o hANAKO");
  assert(granted.size() == 2);
  ExpectReply(granted, 2, ":Taro!guest@ircserv MODE #room +o Hanako");
  ExpectReply(Send(server, 2, "MODE #room +l 4"), 1,
              ":Hanako!guest@ircserv MODE #room +l 4");
  ExpectNumeric(Send(server, 2, "MODE #other +l 4"), 2, "482");

  ExpectReply(Send(server, 3, "JOIN #room"), 3,
              ":ircserv 353 Jiro = #room :@Taro @Hanako Jiro");
  ExpectReply(Send(server, 1, "MODE #room -o Hanako"), 2,
              ":Taro!guest@ircserv MODE #room -o Hanako");
  ExpectNumeric(Send(server, 2, "MODE #room -l"), 2, "482");
  Send(server, 3, "PART #room");
  ExpectReply(Send(server, 3, "JOIN #room"), 3,
              ":ircserv 353 Jiro = #room :@Taro Hanako Jiro");
}

void TestModeValidationAndCombinedChanges() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  assert(server.HandleConnected(2) == kKeepOpen);
  Send(server, 1, "JOIN #room");
  ExpectNumeric(Send(server, 2, "MODE #room +l 4"), 2, "451");
  ExpectNumeric(Send(server, 1, "MODE"), 1, "461");
  ExpectNumeric(Send(server, 1, "MODE #missing"), 1, "403");
  ExpectOnlyReply(Send(server, 1, "MODE #room +l 0"), 1,
                  ":ircserv 696 Taro #room l 0 :Invalid channel limit");
  ExpectNumeric(Send(server, 1, "MODE #room +l -1"), 1, "696");
  ExpectNumeric(Send(server, 1, "MODE #room +l 2x"), 1, "696");
  ExpectNumeric(Send(server, 1, "MODE #room +k first,second"), 1, "696");
  ExpectOnlyReply(Send(server, 1, "MODE #room +k :with space"), 1,
                  ":ircserv 696 Taro #room k * :Invalid channel key");
  const std::string longest_key(23, 'x');
  ExpectNumeric(Send(server, 1, "MODE #room +k " + longest_key + "x"), 1,
                "696");
  std::ostringstream maximum;
  maximum << std::numeric_limits<std::size_t>::max();
  ExpectNumeric(Send(server, 1, "MODE #room +l " + maximum.str() + "0"), 1,
                "696");
  ExpectOnlyReply(Send(server, 1, "MODE #room"), 1,
                  ":ircserv 324 Taro #room +");

  ExpectOnlyReply(
      Send(server, 1, "MODE #room +k " + longest_key + " +l " + maximum.str()),
      1,
      ":Taro!guest@ircserv MODE #room +kl " + longest_key + " " +
          maximum.str());
  ExpectOnlyReply(Send(server, 1, "MODE #room"), 1,
                  ":ircserv 324 Taro #room +kl " + longest_key + " " +
                      maximum.str());
  ExpectOnlyReply(Send(server, 1, "MODE #room -k+l 3"), 1,
                  ":Taro!guest@ircserv MODE #room -k+l * 3");
  ExpectOnlyReply(Send(server, 1, "MODE #room"), 1,
                  ":ircserv 324 Taro #room +l 3");

  Send(server, 1, "MODE #room +k oldkey");
  ExpectOnlyReply(Send(server, 1, "MODE #room -k+l oldkey 4"), 1,
                  ":Taro!guest@ircserv MODE #room -k+l * 4");
  Send(server, 1, "MODE #room +k +l");
  ExpectOnlyReply(Send(server, 1, "MODE #room -k +l 5"), 1,
                  ":Taro!guest@ircserv MODE #room -k+l * 5");
  Send(server, 1, "MODE #room +k -signedkey");
  ExpectOnlyReply(Send(server, 1, "MODE #room -k -signedkey"), 1,
                  ":Taro!guest@ircserv MODE #room -k *");

  const Replies partially_supported = Send(server, 1, "MODE #room +kz secret");
  assert(partially_supported.size() == 2);
  ExpectReply(partially_supported, 1,
              ":ircserv 472 Taro z :is unknown mode char to me for #room");
  ExpectReply(partially_supported, 1,
              ":Taro!guest@ircserv MODE #room +k secret");
  const Replies extra_argument =
      Send(server, 1, "MODE #room +k newkey excess");
  assert(extra_argument.size() == 2);
  ExpectReply(extra_argument, 1,
              ":ircserv 696 Taro #room * excess :Unexpected MODE argument");
  ExpectReply(extra_argument, 1, ":Taro!guest@ircserv MODE #room +k newkey");
  ExpectOnlyReply(Send(server, 1, "MODE #room"), 1,
                  ":ircserv 324 Taro #room +kl newkey 5");
}

void TestValidModesAreAppliedWhenOtherModesFail() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room");
  Send(server, 2, "JOIN #room");

  const Replies missing = Send(server, 1, "MODE #room +kl secret");
  assert(missing.size() == 3);
  ExpectReply(missing, 1, ":ircserv 461 Taro MODE :Not enough parameters");
  ExpectReply(missing, 2, ":Taro!guest@ircserv MODE #room +k secret");
  ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                  ":ircserv 324 Hanako #room +k secret");

  const Replies invalid_limit = Send(server, 1, "MODE #room +l 0 +o Hanako");
  assert(invalid_limit.size() == 3);
  ExpectReply(invalid_limit, 1,
              ":ircserv 696 Taro #room l 0 :Invalid channel limit");
  ExpectReply(invalid_limit, 2, ":Taro!guest@ircserv MODE #room +o Hanako");
  const Replies invalid_member =
      Send(server, 2, "MODE #room +ol Unknown 3");
  assert(invalid_member.size() == 3);
  ExpectReply(invalid_member, 2,
              ":ircserv 401 Hanako Unknown :No such nick/channel");
  ExpectReply(invalid_member, 1, ":Hanako!guest@ircserv MODE #room +l 3");
  ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                  ":ircserv 324 Hanako #room +kl secret 3");
}

void TestUserModesAndEmptyBanList() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  ExpectOnlyReply(Send(server, 1, "MODE taro"), 1, ":ircserv 221 Taro +");
  ExpectOnlyReply(Send(server, 1, "MODE taro +i"), 1,
                  ":Taro!guest@ircserv MODE Taro +i");
  ExpectOnlyReply(Send(server, 1, "MODE Taro"), 1, ":ircserv 221 Taro +i");
  ExpectNumeric(Send(server, 2, "MODE Taro -i"), 2, "502");
  ExpectNumeric(Send(server, 1, "MODE Taro +z"), 1, "501");
  ExpectOnlyReply(Send(server, 1, "MODE Taro -i"), 1,
                  ":Taro!guest@ircserv MODE Taro -i");
  ExpectOnlyReply(Send(server, 1, "MODE Taro"), 1, ":ircserv 221 Taro +");

  Send(server, 1, "JOIN #room");
  Send(server, 2, "JOIN #room");
  ExpectOnlyReply(Send(server, 2, "MODE #room b"), 2,
                  ":ircserv 368 Hanako #room :End of channel ban list");
  ExpectOnlyReply(Send(server, 1, "MODE #room +b"), 1,
                  ":ircserv 368 Taro #room :End of channel ban list");
}

void TestModeNotificationsAreBounded() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room");
  Send(server, 2, "JOIN #room");

  assert(Send(server, 1, "MODE #room +").empty());
  assert(Send(server, 2, "MODE #room +-").empty());
  assert(Send(server, 1, "MODE #room -k").empty());
  assert(Send(server, 1, "MODE #room +o Taro").empty());
  std::string remove_limit = "MODE #room ";
  for (std::size_t i = 0; i < 240; ++i)
    remove_limit += "-l";
  assert(Send(server, 1, remove_limit).empty());
  Send(server, 1, "MODE #room +l 5");
  const Replies removed = Send(server, 1, remove_limit);
  assert(removed.size() == 2);
  ExpectReply(removed, 1, ":Taro!guest@ircserv MODE #room -l");
  ExpectReply(removed, 2, ":Taro!guest@ircserv MODE #room -l");

  const Replies capped = Send(server, 1, "MODE #room +klol key 5 Hanako 6");
  assert(capped.size() == 3);
  ExpectReply(capped, 1,
              ":ircserv 696 Taro #room l 6 :Too many parameterized mode changes");
  ExpectReply(capped, 2, ":Taro!guest@ircserv MODE #room +klo key 5 Hanako");
  ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                  ":ircserv 324 Hanako #room +kl key 5");
  ExpectReply(Send(server, 2, "MODE #room +l 4"), 1,
              ":Hanako!guest@ircserv MODE #room +l 4");
}

void TestAllocationFailureRollsBackEveryMode() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room");
  Send(server, 2, "JOIN #room");

  const std::string line = "MODE #room +klloit secret 0 2 Hanako";
  for (int allocation = 0; allocation < 256; ++allocation) {
    Replies replies;
    allocations_before_failure = allocation;
    const ConnectionAction action = server.HandleLine(1, line, replies);
    allocations_before_failure = -1;
    if (action == kKeepOpen) {
      assert(replies.size() == 3);
      ExpectReply(replies, 1,
                  ":ircserv 696 Taro #room l 0 :Invalid channel limit");
      ExpectReply(replies, 2,
                  ":Taro!guest@ircserv MODE #room +kloit secret 2 Hanako");
      ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                      ":ircserv 324 Hanako #room +iklt secret 2");
      ExpectReply(Send(server, 2, "MODE #room -l"), 1,
                  ":Hanako!guest@ircserv MODE #room -l");
      return;
    }
    assert(action == kCloseNow && replies.empty());
    ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                    ":ircserv 324 Hanako #room +");
    ExpectNumeric(Send(server, 2, "MODE #room +l 4"), 2, "482");
  }
  assert(false);
}

void TestTopicLifecycle() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Register(server, 3, "Jiro");
  Send(server, 1, "JOIN #room");
  Send(server, 2, "JOIN #room");
  ExpectOnlyReply(Send(server, 2, "TOPIC #room"), 2,
                  ":ircserv 331 Hanako #room :No topic is set");

  const std::string topic = "  build  ready  ";
  const Replies set = Send(server, 2, "TOPIC #ROOM :" + topic);
  assert(set.size() == 2);
  const std::string notice = ":Hanako!guest@ircserv TOPIC #room :" + topic;
  ExpectReply(set, 1, notice);
  ExpectReply(set, 2, notice);
  ExpectOnlyReply(Send(server, 1, "TOPIC #ROOM"), 1,
                  ":ircserv 332 Taro #room :" + topic);

  const Replies joined = Send(server, 3, "JOIN #room");
  assert(joined.size() == 6);
  assert(joined[0].client_id == 3 &&
         joined[0].line == ":Jiro!guest@ircserv JOIN #room");
  assert(joined[1].client_id == 3 &&
         joined[1].line == ":ircserv 332 Jiro #room :" + topic);
  ExpectReply(joined, 3, ":ircserv 353 Jiro = #room :@Taro Hanako Jiro");

  Send(server, 1, "TOPIC #room :   ");
  ExpectOnlyReply(Send(server, 2, "TOPIC #room"), 2,
                  ":ircserv 332 Hanako #room :   ");
  const Replies cleared = Send(server, 1, "TOPIC #room :");
  assert(cleared.size() == 3);
  ExpectReply(cleared, 3, ":Taro!guest@ircserv TOPIC #room :");
  ExpectOnlyReply(Send(server, 3, "TOPIC #room"), 3,
                  ":ircserv 331 Jiro #room :No topic is set");
}

void TestTopicRestrictionUsesChannelRoles() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room,#other");
  Send(server, 2, "JOIN #room,#other");

  const Replies restricted = Send(server, 1, "MODE #room +tl 4");
  assert(restricted.size() == 2);
  ExpectReply(restricted, 2, ":Taro!guest@ircserv MODE #room +lt 4");
  ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                  ":ircserv 324 Hanako #room +lt 4");
  Send(server, 1, "TOPIC #room :operators only");
  ExpectNumeric(Send(server, 2, "MODE #room -t"), 2, "482");
  ExpectNumeric(Send(server, 2, "TOPIC #room :denied"), 2, "482");
  ExpectNumeric(Send(server, 2, "TOPIC #room :"), 2, "482");
  ExpectOnlyReply(Send(server, 2, "TOPIC #room"), 2,
                  ":ircserv 332 Hanako #room :operators only");
  ExpectReply(Send(server, 2, "TOPIC #other :open"), 1,
              ":Hanako!guest@ircserv TOPIC #other :open");

  Send(server, 1, "MODE #room +o Hanako");
  ExpectReply(Send(server, 2, "TOPIC #room :promoted"), 1,
              ":Hanako!guest@ircserv TOPIC #room :promoted");
  Send(server, 1, "MODE #room -o Hanako");
  ExpectNumeric(Send(server, 2, "TOPIC #room :denied again"), 2, "482");

  ExpectReply(Send(server, 1, "MODE #room -t"), 2,
              ":Taro!guest@ircserv MODE #room -t");
  ExpectOnlyReply(Send(server, 2, "MODE #room"), 2,
                  ":ircserv 324 Hanako #room +l 4");
  assert(Send(server, 1, "MODE #room +t-t+t-t").empty());
  ExpectReply(Send(server, 2, "TOPIC #room :open again"), 1,
              ":Hanako!guest@ircserv TOPIC #room :open again");
}

void TestRejectedTopicRequests() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  assert(server.HandleConnected(3) == kKeepOpen);
  Send(server, 1, "JOIN #room");
  ExpectNumeric(Send(server, 3, "TOPIC #room"), 3, "451");
  ExpectNumeric(Send(server, 1, "TOPIC"), 1, "461");
  ExpectNumeric(Send(server, 1, "TOPIC :"), 1, "461");
  ExpectNumeric(Send(server, 1, "TOPIC #missing"), 1, "403");
  ExpectNumeric(Send(server, 2, "TOPIC #room"), 2, "442");
  ExpectNumeric(Send(server, 2, "TOPIC #room :denied"), 2, "442");
  ExpectNumeric(Send(server, 1, "TOPIC #room"), 1, "331");
}

void TestLongTopicFitsNoticeAndReply(const std::string &nickname) {
  IrcServer server("secret");
  Register(server, 1, nickname);
  Register(server, 2, "Newcomer9");

  const std::string channel = "#" + std::string(kMaxChannelLength - 1, 'x');
  const std::string prefix = "TOPIC " + channel + " :";
  const std::string::size_type max_line = kMaxLineLength - kCrlfLength;
  const std::string topic(max_line - prefix.size(), 'x');
  Send(server, 1, "JOIN " + channel);

  const Replies set = Send(server, 1, prefix + topic);
  assert(set.size() == 1 && set[0].client_id == 1);
  const std::string &notice = set[0].line;
  const std::string::size_type topic_start = notice.find(" :");
  assert(topic_start != std::string::npos);
  const std::string stored = notice.substr(topic_start + 2);
  assert(!stored.empty() && topic.compare(0, stored.size(), stored) == 0);
  assert(stored.size() < topic.size());

  const std::string numeric =
      ":ircserv 332 Newcomer9 " + channel + " :" + stored;
  assert(notice.size() <= max_line && numeric.size() <= max_line);
  assert(notice.size() == max_line || numeric.size() == max_line);
  ExpectReply(Send(server, 2, "JOIN " + channel), 2, numeric);
  ExpectOnlyReply(Send(server, 2, "TOPIC " + channel), 2, numeric);
}

void TestAllocationFailureLeavesPreviousTopic() {
  IrcServer server("secret");
  Register(server, 1, "Taro");
  Register(server, 2, "Hanako");
  Send(server, 1, "JOIN #room");
  Send(server, 2, "JOIN #room");
  Send(server, 1, "TOPIC #room :original topic");

  const std::string line = "TOPIC #room :replacement topic for the channel";
  for (int allocation = 0; allocation < 256; ++allocation) {
    Replies replies;
    allocations_before_failure = allocation;
    const ConnectionAction action = server.HandleLine(1, line, replies);
    allocations_before_failure = -1;
    if (action == kKeepOpen) {
      assert(replies.size() == 2);
      ExpectOnlyReply(
          Send(server, 2, "TOPIC #room"), 2,
          ":ircserv 332 Hanako #room :replacement topic for the channel");
      return;
    }
    assert(action == kCloseNow && replies.empty());
    ExpectOnlyReply(Send(server, 2, "TOPIC #room"), 2,
                    ":ircserv 332 Hanako #room :original topic");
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
  TestInviteGrantsOneJoin();
  TestInviteErrorsAndConnectionCleanup();
  TestInviteStillRequiresKeyAndVacancy();
  TestAllocationFailureDoesNotGrantInvite();
  TestFailedMultiJoinDoesNotConsumeInvites();
  TestJoinKeysAndModeQuery();
  TestLimitAndVacancies();
  TestOperatorChangesAreChannelLocal();
  TestModeValidationAndCombinedChanges();
  TestValidModesAreAppliedWhenOtherModesFail();
  TestUserModesAndEmptyBanList();
  TestModeNotificationsAreBounded();
  TestAllocationFailureRollsBackEveryMode();
  TestTopicLifecycle();
  TestTopicRestrictionUsesChannelRoles();
  TestRejectedTopicRequests();
  TestLongTopicFitsNoticeAndReply("A");
  TestLongTopicFitsNoticeAndReply("LongName9");
  TestAllocationFailureLeavesPreviousTopic();
  std::cout << "MODE and TOPIC tests passed" << std::endl;
}
