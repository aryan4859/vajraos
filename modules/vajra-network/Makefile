CC      ?= cc
CFLAGS  ?= -Os
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror
LDFLAGS ?= -static -s
CORE    = ../vajra-core/src
SRC     = src/network.c src/nl.c $(CORE)/config.c $(CORE)/validate.c

# vajra-dhcp-hook is a symlink to vajra-network (udhcpc -s /usr/sbin/vajra-dhcp-hook).
vajra-network: $(SRC) src/nl.h $(CORE)/config.h $(CORE)/validate.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC)

clean:
	rm -f vajra-network

.PHONY: clean
