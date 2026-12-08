#ifndef REPLIES_HPP
#define REPLIES_HPP

#include <string>

struct ClientState;

std::string MakeReplyTarget(const ClientState &client);

std::string MakeWelcome(const std::string &target);

std::string MakeNamReplyHeader(const std::string &target,
                               const std::string &channel_name);

std::string MakeEndOfNames(const std::string &target,
                           const std::string &channel_name);

std::string MakeNoSuchNick(const std::string &target,
                           const std::string &nickname);

std::string MakeNoSuchChannel(const std::string &target,
                              const std::string &channel_name);

std::string MakeUnknownCommand(const std::string &target,
                               const std::string &command);

std::string MakeNoNicknameGiven(const std::string &target);

std::string MakeErroneusNickname(const std::string &target,
                                 const std::string &nickname);

std::string MakeNicknameInUse(const std::string &target,
                              const std::string &nickname);

std::string MakeUserNotInChannel(const std::string &target,
                                 const std::string &nickname,
                                 const std::string &channel_name);

std::string MakeNotOnChannel(const std::string &target,
                             const std::string &channel_name);

std::string MakeNotRegistered(const std::string &target);

std::string MakeNeedMoreParams(const std::string &target,
                               const std::string &command);

std::string MakeAlreadyRegistred(const std::string &target);

std::string MakePasswdMismatch(const std::string &target);

std::string MakeBadChanMask(const std::string &target,
                            const std::string &channel_name);

std::string MakeChanOpPrivsNeeded(const std::string &target,
                                 const std::string &channel_name);

#endif
