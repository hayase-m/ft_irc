#include "Replies.hpp"
#include "ClientState.hpp"
#include "IrcProtocol.hpp"

namespace {

std::string MakeReplyParameter(const std::string &value,
                               std::string::size_type max_length) {
  if (value.empty() || value.size() > max_length || value[0] == ':')
    return "*";
  for (std::string::const_iterator it = value.begin(); it != value.end();
       ++it) {
    if (static_cast<unsigned char>(*it) <= ' ' || *it == '\x7f')
      return "*";
  }
  return value;
}

} // namespace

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
  return ":ircserv 401 " + target + " " + nickname + " :No such nick/channel";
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

std::string MakeChannelModeIs(const std::string &target,
                              const std::string &channel_name,
                              const std::string &modes) {
  return ":ircserv 324 " + target + " " + channel_name + " " + modes;
}

std::string MakeUserModeIs(const std::string &target,
                           const std::string &modes) {
  return ":ircserv 221 " + target + " " + modes;
}

std::string MakeNoTopic(const std::string &target,
                        const std::string &channel_name) {
  return ":ircserv 331 " + target + " " + channel_name + " :No topic is set";
}

std::string MakeTopic(const std::string &target,
                      const std::string &channel_name,
                      const std::string &topic) {
  return ":ircserv 332 " + target + " " + channel_name + " :" + topic;
}

std::string MakeNoSuchNick(const std::string &target,
                           const std::string &nickname) {
  return ":ircserv 401 " + target + " " +
         MakeReplyParameter(nickname, kMaxNicknameLength) +
         " :No such nick/channel";
}

std::string MakeInviting(const std::string &target, const std::string &nickname,
                         const std::string &channel_name) {
  return ":ircserv 341 " + target + " " + nickname + " " + channel_name;
}

std::string MakeUserOnChannel(const std::string &target,
                              const std::string &nickname,
                              const std::string &channel_name) {
  return ":ircserv 443 " + target + " " + nickname + " " + channel_name +
         " :is already on channel";
}

std::string MakeUserNotInChannel(const std::string &target,
                                 const std::string &nickname,
                                 const std::string &channel_name) {
  return ":ircserv 441 " + target + " " +
         MakeReplyParameter(nickname, kMaxNicknameLength) + " " + channel_name +
         " :They aren't on that channel";
}

std::string MakeChannelIsFull(const std::string &target,
                              const std::string &channel_name) {
  return ":ircserv 471 " + target + " " + channel_name +
         " :Cannot join channel (+l)";
}

std::string MakeEndOfBanList(const std::string &target,
                             const std::string &channel_name) {
  return ":ircserv 368 " + target + " " + channel_name +
         " :End of channel ban list";
}

std::string MakeUnknownMode(const std::string &target,
                            const std::string &channel_name, char mode) {
  const char parameter = mode > ' ' && mode <= '~' && mode != ':' ? mode : '*';
  return ":ircserv 472 " + target + " " + parameter +
         " :is unknown mode char to me for " + channel_name;
}

std::string MakeBadChannelKey(const std::string &target,
                              const std::string &channel_name) {
  return ":ircserv 475 " + target + " " + channel_name +
         " :Cannot join channel (+k)";
}

std::string MakeInviteOnlyChannel(const std::string &target,
                                  const std::string &channel_name) {
  return ":ircserv 473 " + target + " " + channel_name +
         " :Cannot join channel (+i)";
}

std::string MakeChanOpPrivsNeeded(const std::string &target,
                                  const std::string &channel_name) {
  return ":ircserv 482 " + target + " " + channel_name +
         " :You're not channel operator";
}

std::string MakeUnknownUserMode(const std::string &target) {
  return ":ircserv 501 " + target + " :Unknown MODE flag";
}

std::string MakeUsersDontMatch(const std::string &target) {
  return ":ircserv 502 " + target + " :Cannot change mode for other users";
}

std::string MakeInvalidModeParam(const std::string &target,
                                 const std::string &channel_name, char mode,
                                 const std::string &value,
                                 const std::string &reason) {
  const std::string prefix =
      ":ircserv 696 " + target + " " + channel_name + " " + mode + " ";
  const std::string suffix = " :" + reason;
  const std::string::size_type max_length =
      kMaxLineLength - kCrlfLength - prefix.size() - suffix.size();
  return prefix + MakeReplyParameter(value, max_length) + suffix;
}
