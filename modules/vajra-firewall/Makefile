CC      ?= cc
CFLAGS  ?= -Os
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror
LDFLAGS ?= -static -s
CORE    = ../vajra-core/src

vajra-firewall: src/firewall.c $(CORE)/config.c $(CORE)/config.h $(CORE)/validate.c $(CORE)/validate.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ src/firewall.c $(CORE)/config.c $(CORE)/validate.c

clean:
	rm -f vajra-firewall

.PHONY: clean
