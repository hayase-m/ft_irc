*This project has been created as part of the 42 curriculum by hmaruyam, hnogi, aomatsud.*

# ft_irc

## Description

ft_irc is an IRC server written in C++98. It implements the part of the IRC client protocol that a regular client needs to register, join channels and talk, and it is tested against Irssi, our reference client. Server-to-server links and the bonus features (file transfer, bot) are not implemented.

### Supported commands

| Command | Notes |
| --- | --- |
| `PASS`, `NICK`, `USER` | Registration. The password given on the command line is checked when registration completes. `NICK` also works after registration. |
| `JOIN`, `PART` | Joining a channel that does not exist creates it, and the creator becomes its operator. |
| `PRIVMSG` | To a nickname or to a channel. Channel messages go to every other member. |
| `QUIT` | Leaves every channel. A dropped connection is handled the same way. |
| `KICK`, `INVITE`, `TOPIC` | Channel operator commands. |
| `MODE` | Channel modes, listed below. |

| Mode | Effect |
| --- | --- |
| `i` | Only invited users can join. |
| `t` | Only channel operators can change the topic. |
| `k` | Joining needs the channel key (password). |
| `o` | Gives or takes channel operator privilege. |
| `l` | Limits the number of users in the channel. |

### How the server handles sockets

```mermaid
flowchart TD
    socket["socket()"] --> nonblock["fcntl(O_NONBLOCK)"]
    nonblock --> reuse["setsockopt(SO_REUSEADDR)"]
    reuse --> bind["bind()"]
    bind --> listen["listen()"]
    listen --> poll["poll()"]
    poll -->|new connection| accept["accept()"]
    accept --> clientnonblock["fcntl(O_NONBLOCK)"]
    clientnonblock --> poll
    poll -->|data from a client| recv["recv()"]
    recv -->|complete lines| handle["handle commands, queue replies"]
    handle --> poll
    poll -->|client can take data| send["send()"]
    send --> poll
    recv -->|closed or error| close["close()"]
    send -->|error| close
```

`socket()` creates the listening socket. `SO_REUSEADDR` lets the server bind the same port again right after a restart. `bind()` attaches the socket to the port given on the command line, and `listen()` makes it accept connections.

After that the server waits in a single `poll()` call that covers the listening socket and every client socket. Every socket is non-blocking, and the server reads from or writes to a socket only after `poll()` reports it ready. A new connection on the listening socket is taken with `accept()` and added to the `poll()` set.

`recv()` appends incoming bytes to the client's buffer. Each complete line ending in CRLF is handled as a command, and an incomplete line waits in the buffer for the rest. Replies go into the client's send queue. While the queue has data, the socket is also watched for writing, and `send()` sends as much as the socket accepts. A client that closes the connection or causes a socket error is removed and its socket closed.

### Source layout

Source files are in `src/` and headers in `include/`.

| File | Role |
| --- | --- |
| `main.cpp` | Parses the arguments and runs the event loop |
| `Transport.cpp` | Listening socket, `poll()` and accepting clients |
| `Connection.cpp` | One client socket, with its receive buffer and send queue |
| `IrcMessage.cpp` | Parses a line into prefix, command and parameters |
| `IrcServer.cpp` | Dispatches each command to its handler |
| `Registration.cpp` | `PASS`, `NICK` and `USER` |
| `Clients.cpp` | State of every connected client |
| `Channels.cpp` | Channel commands other than `MODE` |
| `ChannelMode.cpp` | `MODE`: checks and applies channel mode changes |
| `Channel.cpp` | One channel, with its members, operators and modes |
| `IrcName.cpp` | Case-insensitive comparison of nicknames and channel names |
| `Replies.cpp` | Numeric replies |
| `OutgoingMessage.cpp` | A line queued for a client |

## Instructions

### Build and run

The server builds with `c++` on macOS and Linux. No external library is needed.

```sh
make
./ircserv <port> <password>
```

For example, `./ircserv 6667 pass` listens on port 6667 and expects clients to send `pass` with `PASS`.

Other Makefile rules are `clean`, `fclean` and `re`.

### Testing with nc

The subject gives this test for partial input. `nc -C` ends each line with CRLF.

```sh
nc -C 127.0.0.1 6667
```

Type `com`, press Ctrl+D, type `man`, press Ctrl+D, then type `d` and press Enter. Ctrl+D sends what has been typed so far without a line ending, so the server receives `com`, then `man`, then `d` with the CRLF. It keeps the pieces until the line is complete and handles them as the single command `command`.

### Using Irssi

Connect from the command line:

```sh
irssi -c 127.0.0.1 -p 6667 -w pass -n alice
```

or from inside Irssi:

```
/connect 127.0.0.1 6667 pass alice
```

Each channel and private conversation opens in its own window. Switch with Alt+1, Alt+2 and so on (Esc then the number also works in terminals where Alt is taken), or with `/window <number>`. Ctrl+X switches the active server when more than one is connected.

Commands for trying each feature:

```
/join #test
/join #secret key
/msg bob hello
/nick alice2
/topic #test new topic
/invite bob #test
/kick #test bob reason
/mode #test +i
/mode #test +t
/mode #test +k key
/mode #test +o bob
/mode #test +l 10
/part #test
/quit
```

`/quote` sends a line to the server exactly as typed, without Irssi rewriting it:

```
/quote PRIVMSG #test :hello
```

### Seeing what Irssi actually sends

Irssi translates its own commands into IRC messages and adds some on its own, such as `CAP LS 302` before registration and a `MODE` query after joining a channel. The raw log shows every line on the wire.

```
/rawlog open ~/ircserv-raw.log
/rawlog close
```

`/rawlog open` writes from that point on, so it misses the registration if the connection is already up. To record from the first line, open the log as part of the connection:

```
/connect -rawlog ~/ircserv-raw.log 127.0.0.1 6667 pass alice
```

`/rawlog save <file>` writes out the lines Irssi already holds in memory. `/set rawlog_lines` sets how many it holds.

In the file, `<<` marks a line Irssi sent and `>>` a line it received. Joining a channel looks like this:

```
<< JOIN #test
>> :alice!alice@ircserv JOIN #test
>> :ircserv 353 alice = #test :@alice
>> :ircserv 366 alice #test :End of NAMES list
```

`tail -f ~/ircserv-raw.log` in another terminal shows the traffic live.

## Resources

IRC protocol:

- [RFC 1459: Internet Relay Chat Protocol](https://datatracker.ietf.org/doc/html/rfc1459)
- [RFC 2811: Internet Relay Chat: Channel Management](https://datatracker.ietf.org/doc/html/rfc2811)
- [RFC 2812: Internet Relay Chat: Client Protocol](https://datatracker.ietf.org/doc/html/rfc2812)
- [Modern IRC Client Protocol](https://modern.ircdocs.horse/)
- [RFC1459 Internet Relay Chat Protocolを読んでみた。（１）](https://qiita.com/gu-chi/items/d14c99f716da6133bce8)
- [Internet Rely Chatを作ろう](https://zenn.dev/rt3mis10/articles/84a45df8e898d9)
- [UnrealIRCd FAQ](https://www.unrealircd.org/docs/FAQ)

Sockets and TCP:

- マスタリングTCP/IP 入門編
- [システムプログラム（第6回）: ソケットAPI](https://www.coins.tsukuba.ac.jp/~syspro/2025/2025-07-02/socket-api.html)
- [知ったかぶりをしていたソケット通信の基礎を改めて学んでみる](https://qiita.com/megadreams14/items/32a3eed4661e55419e1c)
- [LinuxでSocket通信をやってみる・続 ～エラー処理～](https://qiita.com/Y-Yoshimura1997/items/1295b4ccdf6f2f5e974c)
- [TCPを使う(サーバ、SO_REUSEADDR)](https://www.geekpage.jp/programming/winsock/so_reuseaddr.php)

Clients and servers we tested with:

- [Irssi documentation](https://irssi.org/documentation/)
- [ngIRCd](https://ngircd.barton.de/) and [Ergo](https://ergo.chat/)

### Use of AI

We used AI for the following:

- Talking through design options, such as how to split responsibilities between the network layer and the IRC logic, before making the decision ourselves.
- Help with writing the server code.
- Writing the test files in `tests/`.
- Proofreading this README.
