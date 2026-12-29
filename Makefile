CC	= gcc
CFLAGS 	= -Wall -Wextra -g -Iinclude -MMD -MP

SERVER_TARGET	= miniredis_server
CLIENT_TARGET	= miniredis_client

CLIENT_SRC  = client/client.c
SRCS	= $(wildcard src/*.c)
OBJS	= $(SRCS:.c=.o)
DEPS	= $(OBJS:.o=.d)

all: $(SERVER_TARGET) $(CLIENT_TARGET)

$(SERVER_TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

$(CLIENT_TARGET): $(CLIENT_SRC)
	$(CC) $(CFLAGS) -o $@ $<
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(SERVER_TARGET) $(OBJS) $(DEPS) $(CLIENT_TARGET)

-include $(DEPS)

.PHONY: clean
