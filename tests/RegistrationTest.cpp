#include "Registration.hpp"
#include "Clients.hpp"
#include "OutgoingMessage.hpp"

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <new>

namespace {

int allocations_before_failure = -1;

ConnectionAction Send(Registration &registration, ClientId id,
                      const std::string &line,
                      std::vector<OutgoingMessage> &replies)
{
    IrcMessage message;
    assert(parseMessage(line, message));
    replies.clear();
    return registration.HandleMessage(id, message, replies);
}

void ExpectCode(const std::vector<OutgoingMessage> &replies,
                const std::string &code)
{
    assert(replies.size() == 1);
    assert(replies[0].line.compare(0, 13, ":ircserv " + code + " ") == 0);
}

void TestAllOrders()
{
    const char *commands[] = {
        "PASS secret", "NICK Taro", "USER taro 0 * :Taro Yamada"
    };
    int order[] = {0, 1, 2};

    do
    {
        Clients clients;
        Channels channels(clients);
        Registration registration("secret", clients, channels);
        std::vector<OutgoingMessage> replies;
        assert(clients.AddClient(1));

        for (int i = 0; i < 3; ++i)
        {
            Send(registration, 1, commands[order[i]], replies);
            assert(clients.FindClient(1)->registered == (i == 2));
            if (i < 2)
                assert(replies.empty());
        }

        ExpectCode(replies, "001");
        assert(clients.FindClient(1)->realname == "Taro Yamada");
        Send(registration, 1, "PASS secret", replies);
        ExpectCode(replies, "462");
        Send(registration, 1, "USER other 0 * :Other Name", replies);
        ExpectCode(replies, "462");
        assert(clients.FindClient(1)->username == "taro");
    } while (std::next_permutation(order + 1, order + 3));
}

void TestErrorsAndRemoval()
{
    Clients clients;
    Channels channels(clients);
    Registration registration("secret", clients, channels);
    std::vector<OutgoingMessage> replies;

    assert(clients.AddClient(1));
    assert(clients.AddClient(2));

    Send(registration, 1, "PASS", replies);
    ExpectCode(replies, "461");
    Send(registration, 1, "PASS wrong", replies);
    assert(replies.empty());

    Send(registration, 1, "USER taro", replies);
    ExpectCode(replies, "461");
    Send(registration, 1, "NICK", replies);
    ExpectCode(replies, "431");
    Send(registration, 1, "NICK 123", replies);
    ExpectCode(replies, "432");
    Send(registration, 1, "NICK abcdefghij", replies);
    ExpectCode(replies, "432");
    Send(registration, 1, "NICK Abcdefghi", replies);
    assert(replies.empty());
    assert(!clients.AddClient(1));
    assert(clients.FindClient(1)->nickname == "Abcdefghi");

    Send(registration, 2, "NICK abcdefghi", replies);
    ExpectCode(replies, "433");
    assert(clients.FindClient(2)->nickname.empty());

    clients.RemoveClient(1);
    assert(!clients.FindClient(1));
    Send(registration, 1, "PASS secret", replies);
    assert(!clients.FindClient(1));
    assert(replies.empty());

    Send(registration, 2, "NICK abcdefghi", replies);
    assert(clients.FindClient(2)->nickname == "abcdefghi");
    assert(replies.empty());
}

void TestPasswordMismatchClosesAfterReply()
{
    const std::string passwords[] = {"PASS wrong", ""};

    for (int i = 0; i < 2; ++i)
    {
        Clients clients;
        Channels channels(clients);
        Registration registration("secret", clients, channels);
        std::vector<OutgoingMessage> replies;
        assert(clients.AddClient(1));

        if (!passwords[i].empty())
            assert(Send(registration, 1, passwords[i], replies) == kKeepOpen);
        assert(Send(registration, 1, "NICK Taro", replies) == kKeepOpen);
        assert(Send(registration, 1, "USER taro 0 * :Taro Yamada", replies) ==
               kCloseAfterFlush);

        assert(replies.size() == 2);
        assert(replies[0].line == ":ircserv 464 Taro :Password incorrect");
        assert(replies[1].line == "ERROR :Closing connection");
        assert(!clients.FindClient(1)->authenticated);
        assert(!clients.FindClient(1)->registered);
    }
}

void TestAllocationFailures()
{
    Clients clients;
    Channels channels(clients);
    Registration registration("secret", clients, channels);
    allocations_before_failure = 0;
    const bool added = clients.AddClient(1);
    allocations_before_failure = -1;
    assert(!added);
    assert(!clients.FindClient(1));
    assert(clients.AddClient(1));

    std::vector<OutgoingMessage> replies;
    Send(registration, 1, "PASS secret", replies);
    Send(registration, 1, "NICK Taro", replies);

    IrcMessage user;
    assert(parseMessage(
        "USER taro 0 * :A real name long enough to require an allocation",
        user));

    for (int allocation = 0; allocation < 64; ++allocation)
    {
        allocations_before_failure = allocation;
        replies.clear();
        const ConnectionAction action =
            registration.HandleMessage(1, user, replies);
        allocations_before_failure = -1;

        const ClientState *state = clients.FindClient(1);
        if (action == kKeepOpen)
        {
            assert(state->registered);
            assert(state->username == "taro");
            assert(state->realname == user.params[3]);
            ExpectCode(replies, "001");
            return;
        }

        assert(action == kCloseNow);
        assert(!state->registered);
    }

    assert(false);
}

} // namespace

void *operator new(std::size_t size) throw(std::bad_alloc)
{
    if (allocations_before_failure == 0)
        throw std::bad_alloc();
    if (allocations_before_failure > 0)
        --allocations_before_failure;

    void *memory = std::malloc(size == 0 ? 1 : size);
    if (memory == NULL)
        throw std::bad_alloc();
    return memory;
}

void operator delete(void *memory) throw()
{
    std::free(memory);
}

int main()
{
    TestAllOrders();
    TestErrorsAndRemoval();
    TestPasswordMismatchClosesAfterReply();
    TestAllocationFailures();
    std::cout << "Registration tests passed" << std::endl;
}
