# Host test build:   make CC=musl-gcc
# Target build:      make CC=mips-linux-musl-gcc   (Phase 2 toolchain)
CC      ?= cc
CFLAGS  ?= -Os
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror
LDFLAGS ?= -static -s

SRC = src/init.c src/service.c src/log.c

vajra-init: $(SRC) src/log.h src/service.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)

clean:
	rm -f vajra-init

.PHONY: clean
