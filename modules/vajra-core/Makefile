# Host test build:   make CC=musl-gcc
# Target build:      make CC=mips-linux-musl-gcc   (Phase 2 toolchain)
CC      ?= cc
CFLAGS  ?= -Os
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror
LDFLAGS ?= -static -s

all: vajra-init vajra-config

vajra-init: src/init.c src/service.c src/log.c src/log.h src/service.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ src/init.c src/service.c src/log.c

vajra-config: src/vajra-config.c src/config.c src/config.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ src/vajra-config.c src/config.c

clean:
	rm -f vajra-init vajra-config

.PHONY: all clean
