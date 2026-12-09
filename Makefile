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
RM = rm -rf

all: $(NAME)

# Include generated dependency files. '-' ignores missing files on first build.
-include $(OBJS:.o=.d) $(JOIN_TEST).d $(PRIVMSG_TEST).d

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

# $< is the first prerequisite, $@ is the target file.
# -c compiles without linking; -o $@ writes the object file.
$(OBJDIR)/%.o: $(SRCDIR)/%.cpp
	@mkdir -p $(OBJDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

test-join: $(JOIN_TEST)
	$(JOIN_TEST)

test-privmsg: $(PRIVMSG_TEST)
	$(PRIVMSG_TEST)

$(JOIN_TEST): tests/JoinTest.cpp $(addprefix $(OBJDIR)/,IrcServer.o Channel.o Channels.o Registration.o Clients.o IrcMessage.o IrcName.o OutgoingMessage.o Replies.o)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

$(PRIVMSG_TEST): tests/PrivmsgTest.cpp $(addprefix $(OBJDIR)/,IrcServer.o Channel.o Channels.o Registration.o Clients.o IrcMessage.o IrcName.o OutgoingMessage.o Replies.o)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(filter %.o,$^) -o $@

clean:
	$(RM) $(OBJDIR)

fclean: clean
	$(RM) $(NAME)

# Run all in a recipe so "make -j re" waits for fclean first.
re: fclean
	@$(MAKE) all

.PHONY: all clean fclean re test-join test-privmsg
