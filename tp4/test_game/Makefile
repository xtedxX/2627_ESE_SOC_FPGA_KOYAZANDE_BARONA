CC := $(CROSS_COMPILE)gcc
CFLAGS := -Wall -Wextra -O2

all: test_game

test_game: test_game.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f test_game
