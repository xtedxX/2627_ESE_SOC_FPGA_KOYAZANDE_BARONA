CC := $(CROSS_COMPILE)gcc
CFLAGS := -Wall -Wextra -O2 -std=c11

all: breakout

breakout: breakout.c
	$(CC) $(CFLAGS) -o $@ $< -lm

clean:
	rm -f breakout
