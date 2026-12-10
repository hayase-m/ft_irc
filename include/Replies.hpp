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

std::string MakeNoSuchChannel(const std::string &target,
                              const std::string &channel_name);

std::string MakeUnknownCommand(const std::string &target,
                               const std::string &command);

std::string MakeNoNicknameGiven(const std::string &target);

std::string MakeErroneusNickname(const std::string &target,
                                 const std::string &nickname);

std::string MakeNicknameInUse(const std::string &target,
                              const std::string &nickname);

std::string MakeNotOnChannel(const std::string &target,
                             const std::string &channel_name);

std::string MakeNotRegistered(const std::string &target);

std::string MakeNoRecipient(const std::string &target);

std::string MakeNoTextToSend(const std::string &target);

std::string MakeNoSuchNick(const std::string &target,
                           const std::string &nickname);

std::string MakeNeedMoreParams(const std::string &target,
                               const std::string &command);

std::string MakeAlreadyRegistred(const std::string &target);

std::string MakePasswdMismatch(const std::string &target);

std::string MakeBadChanMask(const std::string &target,
                            const std::string &channel_name);

std::string MakeChannelModeIs(const std::string &target,
                              const std::string &channel_name,
                              const std::string &modes);

std::string MakeUserModeIs(const std::string &target, const std::string &modes);

std::string MakeNoTopic(const std::string &target,
                        const std::string &channel_name);

std::string MakeTopic(const std::string &target,
                      const std::string &channel_name,
                      const std::string &topic);

std::string MakeNoSuchNick(const std::string &target,
                           const std::string &nickname);

std::string MakeInviting(const std::string &target, const std::string &nickname,
                         const std::string &channel_name);

std::string MakeUserOnChannel(const std::string &target,
                              const std::string &nickname,
                              const std::string &channel_name);

std::string MakeUserNotInChannel(const std::string &target,
                                 const std::string &nickname,
                                 const std::string &channel_name);

std::string MakeChannelIsFull(const std::string &target,
                              const std::string &channel_name);

std::string MakeEndOfBanList(const std::string &target,
                             const std::string &channel_name);

std::string MakeUnknownMode(const std::string &target,
                            const std::string &channel_name, char mode);

std::string MakeBadChannelKey(const std::string &target,
                              const std::string &channel_name);

std::string MakeInviteOnlyChannel(const std::string &target,
                                  const std::string &channel_name);

std::string MakeChanOpPrivsNeeded(const std::string &target,
                                  const std::string &channel_name);

std::string MakeUnknownUserMode(const std::string &target);

std::string MakeUsersDontMatch(const std::string &target);

std::string MakeInvalidModeParam(const std::string &target,
                                 const std::string &channel_name, char mode,
                                 const std::string &value,
                                 const std::string &reason);

#endif
