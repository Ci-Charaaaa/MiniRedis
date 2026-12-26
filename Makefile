CC	= gcc
CFLAGS 	= -Wall -Wextra -g -Iinclude -MMD -MP
TARGET	= miniredis
SRCS	= $(wildcard src/*.c)
OBJS	= $(SRCS:.c=.o)
DEPS	= $(OBJS:.o=.d)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(TARGET) $(OBJS) $(DEPS)

-include $(DEPS)

.PHONY: clean
