CC = gcc
CFLAGS = -lm -Wall -Wextra -std=c11 -g
CFLAGS += -Isrc

TARGET = oberonc

SRCS = $(wildcard src/*.c)
OBJS = $(patsubst src/%.c,build/%.o,$(SRCS))

all: $(TARGET)

$(TARGET): $(OBJS) main.c
	$(CC) $(CFLAGS) -o $@ $^

test: $(OBJS) test.c
	$(CC) $(CFLAGS) -o $(TARGET)_test $^

test-run: test
	valgrind --leak-check=full ./$(TARGET)_test

build:
	mkdir -p $@

build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(TARGET) $(TARGET)_test $(OBJS)

# clangd information (https://clangd.llvm.org/installation#project-setup)
clangd:
	make clean; bear -- make


.PHONY: all clean
