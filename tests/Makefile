# Standalone unit tests for Archimedes' Box's core layer (no wxWidgets/SDL needed).
CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O1 -g

test_abox: test_abox.c ../src/abox.c ../src/abox_rom.c ../src/abox_zip.c ../src/abox.h
	$(CC) $(CFLAGS) -o $@ test_abox.c ../src/abox.c ../src/abox_rom.c ../src/abox_zip.c -larchive -lz

check: test_abox
	rm -rf test_tmp
	./test_abox

clean:
	rm -rf test_abox test_abox.exe test_tmp

.PHONY: check clean
