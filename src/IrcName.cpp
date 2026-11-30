#include "IrcName.hpp"

std::string MakeIrcNameKey(const std::string &name) {
  const std::string kUppercase = "ABCDEFGHIJKLMNOPQRSTUVWXYZ[]\\~";
  const std::string kLowercase = "abcdefghijklmnopqrstuvwxyz{}|^";
  std::string key = name;

  for (std::string::size_type i = 0; i < key.size(); ++i) {
    const std::string::size_type index = kUppercase.find(key[i]);
    if (index != std::string::npos)
      key[i] = kLowercase[index];
  }
  return key;
}
