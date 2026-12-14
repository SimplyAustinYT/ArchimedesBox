# Standalone unit tests for ArcPlay's launcher layer (no wxWidgets/SDL needed).
CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O1 -g

test_arcplay: test_arcplay.c ../src/arcplay.c ../src/arcplay.h
	$(CC) $(CFLAGS) -o $@ test_arcplay.c ../src/arcplay.c

check: test_arcplay
	./test_arcplay

clean:
	rm -f test_arcplay test_arcplay.exe test_launch.cfg

.PHONY: check clean
