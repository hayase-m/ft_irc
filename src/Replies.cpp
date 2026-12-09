#include "Replies.hpp"
#include "ClientState.hpp"
#include "IrcProtocol.hpp"

std::string MakeReplyTarget(const ClientState &client) {
  return client.nickname.empty() ? "*" : client.nickname;
}

std::string MakeWelcome(const std::string &target) {
  return ":ircserv 001 " + target + " :Welcome to the IRC network";
}

std::string MakeNamReplyHeader(const std::string &target,
                               const std::string &channel_name) {
  return ":ircserv 353 " + target + " = " + channel_name + " :";
}

std::string MakeEndOfNames(const std::string &target,
                           const std::string &channel_name) {
  return ":ircserv 366 " + target + " " + channel_name + " :End of NAMES list";
}

std::string MakeNoSuchChannel(const std::string &target,
                              const std::string &channel_name) {
  return ":ircserv 403 " + target + " " + channel_name + " :No such channel";
}

std::string MakeUnknownCommand(const std::string &target,
                               const std::string &command) {
  const std::string prefix = ":ircserv 421 " + target + " ";
  const std::string suffix = " :Unknown command";
  const std::string::size_type max_command_length =
      kMaxLineLength - kCrlfLength - prefix.size() - suffix.size();
  return prefix + command.substr(0, max_command_length) + suffix;
}

std::string MakeNoNicknameGiven(const std::string &target) {
  return ":ircserv 431 " + target + " :No nickname given";
}

std::string MakeErroneusNickname(const std::string &target,
                                 const std::string &nickname) {
  return ":ircserv 432 " + target + " " + nickname + " :Erroneous nickname";
}

std::string MakeNicknameInUse(const std::string &target,
                              const std::string &nickname) {
  return ":ircserv 433 " + target + " " + nickname +
         " :Nickname is already in use";
}

std::string MakeNotOnChannel(const std::string &target,
                             const std::string &channel_name) {
  return ":ircserv 442 " + target + " " + channel_name +
         " :You're not on that channel";
}

std::string MakeNotRegistered(const std::string &target) {
  return ":ircserv 451 " + target + " :You have not registered";
}

std::string MakeNoRecipient(const std::string &target) {
  return ":ircserv 411 " + target + " :No recipient given (PRIVMSG)";
}

std::string MakeNoTextToSend(const std::string &target) {
  return ":ircserv 412 " + target + " :No text to send";
}

std::string MakeNoSuchNick(const std::string &target,
                           const std::string &nickname) {
  return ":ircserv 401 " + target + " " + nickname +
         " :No such nick/channel";
}

std::string MakeNeedMoreParams(const std::string &target,
                               const std::string &command) {
  return ":ircserv 461 " + target + " " + command + " :Not enough parameters";
}

std::string MakeAlreadyRegistred(const std::string &target) {
  return ":ircserv 462 " + target + " :You may not reregister";
}

std::string MakePasswdMismatch(const std::string &target) {
  return ":ircserv 464 " + target + " :Password incorrect";
}

std::string MakeBadChanMask(const std::string &target,
                            const std::string &channel_name) {
  return ":ircserv 476 " + target + " " + channel_name + " :Bad Channel Mask";
}
