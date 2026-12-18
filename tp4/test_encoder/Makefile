CC := $(CROSS_COMPILE)gcc
CFLAGS := -Wall -Wextra -O2

all: test_encoder

test_encoder: test_encoder.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f test_encoder
