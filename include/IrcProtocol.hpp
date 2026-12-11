#ifndef IRCPROTOCOL_HPP
#define IRCPROTOCOL_HPP

#include <string>

const char kQuitReasonPrefix[] = "Quit: ";

const std::string::size_type kMaxLineLength = 512;
const std::string::size_type kCrlfLength = 2;
const std::string::size_type kMaxNicknameLength = 9;
const std::string::size_type kMaxChannelLength = 50;
const std::string::size_type kMaxChannelKeyLength = 23;
const std::string::size_type kMaxModeParameterChanges = 3;
const std::string::size_type kMaxUsernameLength = 18;

#endif
