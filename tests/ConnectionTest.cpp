#include "Connection.hpp"
#include "IrcProtocol.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#include <sys/socket.h>
#include <unistd.h>

namespace {

typedef std::vector<std::string> Lines;

struct SocketPair {
  SocketPair() {
    int fds[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
    peer = fds[0];
    connection = new Connection(fds[1]);
  }
  ~SocketPair() {
    delete connection;
    close(peer);
  }

  Connection::ReceiveResult Receive(const std::string &data, Lines &lines) {
    assert(send(peer, data.data(), data.size(), 0) ==
           static_cast<ssize_t>(data.size()));
    return connection->ReceiveLines(lines);
  }

  int peer;
  Connection *connection;

private:
  SocketPair(const SocketPair &other);
  SocketPair &operator=(const SocketPair &other);
};

std::string MakeLine(std::string::size_type length_with_crlf) {
  return std::string(length_with_crlf - kCrlfLength, 'a') + "\r\n";
}

void TestLineOfMaxLengthIsReceived() {
  SocketPair pair;
  Lines lines;
  assert(pair.Receive(MakeLine(kMaxLineLength), lines) ==
         Connection::kReceived);
  assert(lines.size() == 1 && lines[0].size() == kMaxLineLength - kCrlfLength);
}

void TestLineOfMaxLengthIsReceivedInParts() {
  SocketPair pair;
  const std::string line = MakeLine(kMaxLineLength);
  Lines lines;
  assert(pair.Receive(line.substr(0, kMaxLineLength - 1), lines) ==
         Connection::kReceived);
  assert(lines.empty());
  assert(pair.Receive("\n", lines) == Connection::kReceived);
  assert(lines.size() == 1 && lines[0].size() == kMaxLineLength - kCrlfLength);
}

void TestTerminatedLongLineIsDetected() {
  SocketPair pair;
  Lines lines;
  assert(pair.Receive("PING a\r\n" + MakeLine(kMaxLineLength + 1) +
                          "QUIT\r\n",
                      lines) == Connection::kLineTooLong);
}

void TestUnterminatedLongLineIsDetectedAcrossParts() {
  SocketPair pair;
  Lines lines;
  assert(pair.Receive(std::string(300, 'a'), lines) == Connection::kReceived);
  assert(pair.Receive(std::string(210, 'a'), lines) == Connection::kReceived);
  assert(pair.Receive("a", lines) == Connection::kLineTooLong);
  assert(lines.empty());
}

void TestCrOnlyAtLimitIsDetected() {
  SocketPair pair;
  Lines lines;
  assert(pair.Receive(std::string(kMaxLineLength - 1, 'a') + "\r", lines) ==
         Connection::kLineTooLong);
  assert(lines.empty());
}

void TestPeerCloseIsReceiveFailure() {
  SocketPair pair;
  close(pair.peer);
  pair.peer = -1;
  Lines lines;
  assert(pair.connection->ReceiveLines(lines) == Connection::kReceiveFailed);
}

} // namespace

int main() {
  TestLineOfMaxLengthIsReceived();
  TestLineOfMaxLengthIsReceivedInParts();
  TestTerminatedLongLineIsDetected();
  TestUnterminatedLongLineIsDetectedAcrossParts();
  TestCrOnlyAtLimitIsDetected();
  TestPeerCloseIsReceiveFailure();
  std::cout << "Connection tests passed" << std::endl;
}
