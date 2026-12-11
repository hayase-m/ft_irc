NAME = ircserv

CXX = c++
# -pedantic: warn about non-standard C++ extensions.
# -MMD: write header dependencies to .d files.
# -MP: add dummy header targets so removed headers do not break make.
CXXFLAGS = -Wall -Wextra -Werror -std=c++98 -pedantic -MMD -MP
INCLUDES = -Iinclude

SRCS = main.cpp \
       Transport.cpp \
       IrcMessage.cpp \
       IrcName.cpp \
       Registration.cpp \
       Clients.cpp \
       Connection.cpp \
       Channel.cpp \
       ChannelMode.cpp \
       Channels.cpp \
       IrcServer.cpp \
       OutgoingMessage.cpp \
       Replies.cpp

SRCDIR = src
OBJDIR = objs
# main.cpp -> objs/main.o
OBJS = $(SRCS:%.cpp=$(OBJDIR)/%.o)
JOIN_TEST = $(OBJDIR)/join_test
PRIVMSG_TEST = $(OBJDIR)/privmsg_test
MODE_TEST = $(OBJDIR)/mode_test
KICK_TEST = $(OBJDIR)/kick_test
CONNECTION_TEST = $(OBJDIR)/connection_test
SERVER_TEST_OBJS = $(addprefix $(OBJDIR)/,IrcServer.o Channel.o ChannelMode.o \
                   Channels.o Registration.o Clients.o IrcMessage.o IrcName.o \
                   OutgoingMessage.o Replies.o)
RM = rm -rf

all: $(NAME)

# Include generated dependency files. '-' ignores missing files on first build.
-include $(OBJS:.o=.d) $(JOIN_TEST).d $(MODE_TEST).d $(KICK_TEST).d \
         $(PRIVMSG_TEST).d $(CONNECTION_TEST).d

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

# $< is the first prerequisite, $@ is the target file.
# -c compiles without linking; -o $@ writes the object file.
$(OBJDIR)/%.o: $(SRCDIR)/%.cpp
	@mkdir -p $(OBJDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

test-join: $(JOIN_TEST)
	$(JOIN_TEST)

$(JOIN_TEST): tests/JoinTest.cpp $(SERVER_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

test-mode: $(MODE_TEST)
	$(MODE_TEST)

$(MODE_TEST): tests/ModeTest.cpp $(SERVER_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

test-kick: $(KICK_TEST)
	$(KICK_TEST)

$(KICK_TEST): tests/KickTest.cpp $(SERVER_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

test-privmsg: $(PRIVMSG_TEST)
	$(PRIVMSG_TEST)

$(PRIVMSG_TEST): tests/PrivmsgTest.cpp $(SERVER_TEST_OBJS)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

test-connection: $(CONNECTION_TEST)
	$(CONNECTION_TEST)

$(CONNECTION_TEST): tests/ConnectionTest.cpp $(OBJDIR)/Connection.o
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

clean:
	$(RM) $(OBJDIR)

fclean: clean
	$(RM) $(NAME)

# Run all in a recipe so "make -j re" waits for fclean first.
re: fclean
	@$(MAKE) all

.PHONY: all clean fclean re test-join test-mode test-kick test-privmsg test-connection
