# vajra-fw is a host tool (runs on the build machine, not on the router).
CC      ?= cc
CFLAGS  ?= -O2
CFLAGS  += -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror

all: vajra-fw md5_test

vajra-fw: src/main.c src/tpfw.c src/md5.c src/tpfw.h src/md5.h
	$(CC) $(CFLAGS) -o $@ src/main.c src/tpfw.c src/md5.c

md5_test: src/md5_test.c src/md5.c src/md5.h
	$(CC) $(CFLAGS) -o $@ src/md5_test.c src/md5.c

clean:
	rm -f vajra-fw md5_test

.PHONY: all clean
