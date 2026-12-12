#include "IrcServer.hpp"

#include <cassert>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace {

void SendLine(IrcServer &server, ClientId client_id, const std::string &line,
              std::vector<OutgoingMessage> &replies) {
  assert(server.HandleLine(client_id, line, replies) == kKeepOpen);
}

void Register(IrcServer &server, ClientId client_id,
              const std::string &nickname) {
  assert(server.HandleConnected(client_id) == kKeepOpen);
  const std::string commands[] = {"PASS secret", "NICK " + nickname,
                                  "USER user 0 * :Real Name"};
  for (std::size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
    std::vector<OutgoingMessage> replies;
    SendLine(server, client_id, commands[i], replies);
  }
}

std::vector<OutgoingMessage> SendPrivmsg(IrcServer &server, ClientId client_id,
                                         const std::string &line) {
  std::vector<OutgoingMessage> replies;
  SendLine(server, client_id, line, replies);
  return replies;
}

std::vector<OutgoingMessage> Join(IrcServer &server, ClientId client_id,
                                  const std::string &channel) {
  std::vector<OutgoingMessage> replies;
  SendLine(server, client_id, "JOIN " + channel, replies);
  return replies;
}

void ExpectReply(const OutgoingMessage &reply, ClientId client_id,
                 const std::string &line) {
  assert(reply.client_id == client_id);
  assert(reply.line == line);
}

void TestPrivateMessageIsSentOnlyToTarget() {
  IrcServer server("secret");
  Register(server, 1, "Alice");
  Register(server, 2, "Bob");
  Register(server, 3, "Carol");

  const std::vector<OutgoingMessage> replies =
      SendPrivmsg(server, 1, "PRIVMSG Bob :hello  there friend");

  assert(replies.size() == 1);
  ExpectReply(replies[0], 2,
              ":Alice!user@ircserv PRIVMSG Bob :hello  there friend");
}

void TestChannelMessageGoesToOtherMembersOnly() {
  IrcServer server("secret");
  Register(server, 1, "Alice");
  Register(server, 2, "Bob");
  Register(server, 3, "Carol");
  Register(server, 4, "Dave");
  Join(server, 1, "#room");
  Join(server, 2, "#room");
  Join(server, 3, "#room");
  Join(server, 4, "#elsewhere");

  const std::vector<OutgoingMessage> replies =
      SendPrivmsg(server, 2, "PRIVMSG #room :hello everyone");

  assert(replies.size() == 2);
  ExpectReply(replies[0], 1,
              ":Bob!user@ircserv PRIVMSG #room :hello everyone");
  ExpectReply(replies[1], 3,
              ":Bob!user@ircserv PRIVMSG #room :hello everyone");
}

void TestAmpersandChannelMessage() {
  IrcServer server("secret");
  Register(server, 1, "Alice");
  Register(server, 2, "Bob");
  Join(server, 1, "&local");
  Join(server, 2, "&local");

  const std::vector<OutgoingMessage> replies =
      SendPrivmsg(server, 1, "PRIVMSG &local :local message");

  assert(replies.size() == 1);
  ExpectReply(replies[0], 2,
              ":Alice!user@ircserv PRIVMSG &local :local message");
}

void TestMissingColonUsesOnlyTheFirstBodyParameter() {
  IrcServer server("secret");
  Register(server, 1, "Alice");
  Register(server, 2, "Bob");

  const std::vector<OutgoingMessage> replies =
      SendPrivmsg(server, 1, "PRIVMSG Bob hello world");

  assert(replies.size() == 1);
  ExpectReply(replies[0], 2, ":Alice!user@ircserv PRIVMSG Bob :hello");
}

void TestErrorsAndConnectionRemainsUsable() {
  IrcServer server("secret");
  Register(server, 1, "Alice");
  Register(server, 2, "Bob");
  assert(server.HandleConnected(3) == kKeepOpen);

  std::vector<OutgoingMessage> replies = SendPrivmsg(server, 1, "PRIVMSG");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1,
              ":ircserv 411 Alice :No recipient given (PRIVMSG)");

  replies = SendPrivmsg(server, 1, "PRIVMSG Bob");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1, ":ircserv 412 Alice :No text to send");

  replies = SendPrivmsg(server, 1, "PRIVMSG Bob :");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1, ":ircserv 412 Alice :No text to send");

  replies = SendPrivmsg(server, 1, "PRIVMSG Missing :hello");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1,
              ":ircserv 401 Alice Missing :No such nick/channel");

  replies = SendPrivmsg(server, 1, "PRIVMSG #missing :hello");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 1,
              ":ircserv 401 Alice #missing :No such nick/channel");

  replies = SendPrivmsg(server, 3, "PRIVMSG Bob :hello");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 3,
              ":ircserv 451 * :You have not registered");

  replies = SendPrivmsg(server, 1, "PRIVMSG Bob :still works");
  assert(replies.size() == 1);
  ExpectReply(replies[0], 2,
              ":Alice!user@ircserv PRIVMSG Bob :still works");
}

} // namespace

int main() {
  TestPrivateMessageIsSentOnlyToTarget();
  TestChannelMessageGoesToOtherMembersOnly();
  TestAmpersandChannelMessage();
  TestMissingColonUsesOnlyTheFirstBodyParameter();
  TestErrorsAndConnectionRemainsUsable();
  std::cout << "PRIVMSG tests passed" << std::endl;
}
