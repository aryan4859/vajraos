CC      ?= cc
CFLAGS  ?= -Os
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror
LDFLAGS ?= -static -s
CORE    = ../vajra-core/src
SRC     = src/security.c $(CORE)/config.c $(CORE)/validate.c

vajra-security: $(SRC) $(CORE)/config.h $(CORE)/validate.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)

clean:
	rm -f vajra-security

.PHONY: clean
