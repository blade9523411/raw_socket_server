CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -pedantic -O2 -g -D_POSIX_C_SOURCE=200809L
SRCS    = src/main.c src/server.c
TARGET  = tcp_server
PORT   ?= 8080

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(SRCS) src/server.h
	$(CC) $(CFLAGS) -o $@ $(SRCS)

run: $(TARGET)
	./$(TARGET) $(PORT)

clean:
	rm -f $(TARGET)
