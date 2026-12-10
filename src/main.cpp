#include "ConnectionAction.hpp"
#include "IrcServer.hpp"
#include "OutgoingMessage.hpp"
#include "Transport.hpp"

#include <csignal>
#include <iostream>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
volatile std::sig_atomic_t g_stop_requested = 0;

void RequestStop(int) { g_stop_requested = 1; }

unsigned short ParsePort(const std::string &text) {
  if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
    throw std::invalid_argument("port must contain only digits");
  std::istringstream stream(text);
  unsigned long port;
  if (!(stream >> port) || port == 0 || port > 65535)
    throw std::invalid_argument("port must be between 1 and 65535");
  return static_cast<unsigned short>(port);
}

void QueueOutgoingMessages(
    Transport &transport,
    const std::vector<OutgoingMessage> &outgoing_messages) {
  for (std::vector<OutgoingMessage>::const_iterator it =
           outgoing_messages.begin();
       it != outgoing_messages.end(); ++it)
    transport.QueueClientLineToSend(it->client_id, it->line);
}

void HandleDisconnectedClients(Transport &transport, IrcServer &server) {
  ClientId client_id;
  while (transport.PopDisconnectedClientId(client_id)) {
    try {
      std::vector<OutgoingMessage> outgoing_messages;
      server.HandleDisconnected(client_id, outgoing_messages);
      QueueOutgoingMessages(transport, outgoing_messages);
    } catch (const std::bad_alloc &) {
    }
  }
}

void HandleEvent(Transport &transport, IrcServer &server,
                 const TransportEvent &event) {
  try {
    std::vector<OutgoingMessage> outgoing_messages;
    ConnectionAction action = kKeepOpen;
    switch (event.type) {
    case TransportEvent::kConnected:
      action = server.HandleConnected(event.client_id);
      break;
    case TransportEvent::kLineReceived:
      if (transport.CanProcessLine(event.client_id))
        action =
            server.HandleLine(event.client_id, event.line, outgoing_messages);
      break;
    }
    if (action == kCloseNow) {
      transport.Disconnect(event.client_id);
      return;
    }
    QueueOutgoingMessages(transport, outgoing_messages);
    if (action == kCloseAfterFlush)
      transport.DisconnectAfterFlush(event.client_id);
  } catch (const std::bad_alloc &) {
    transport.Disconnect(event.client_id);
  }
}
} // namespace

int main(int argc, char **argv) {
  if (argc != 3) {
    std::cerr << "Usage: " << argv[0] << " <port> <password>" << std::endl;
    return 1;
  }
  std::signal(SIGPIPE, SIG_IGN);
  std::signal(SIGINT, RequestStop);
  std::signal(SIGTERM, RequestStop);
  std::signal(SIGQUIT, RequestStop);
  try {
    Transport transport(ParsePort(argv[1]));
    IrcServer server(argv[2]);
    while (!g_stop_requested) {
      const std::vector<TransportEvent> events = transport.WaitForEvents();
      HandleDisconnectedClients(transport, server);
      for (std::vector<TransportEvent>::size_type i = 0; i < events.size();
           ++i) {
        HandleEvent(transport, server, events[i]);
        HandleDisconnectedClients(transport, server);
      }
    }
  } catch (const std::exception &e) {
    std::cerr << "ircserv: " << e.what() << std::endl;
    return 1;
  }
  return 0;
}
