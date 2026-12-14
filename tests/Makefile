# Standalone unit tests for Archimedes' Box's core layer (no wxWidgets/SDL needed).
CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O1 -g

test_abox: test_abox.c ../src/abox.c ../src/abox_rom.c ../src/abox_settings.c ../src/abox_zip.c ../src/abox.h
	$(CC) $(CFLAGS) -o $@ test_abox.c ../src/abox.c ../src/abox_rom.c ../src/abox_settings.c ../src/abox_zip.c -larchive -lz

# Controller test (needs SDL2 >= 2.24): make pad
test_pad: test_pad.c ../src/abox_pad.c ../src/abox.c ../src/abox_settings.c ../src/abox_zip.c ../src/abox_pad.h
	$(CC) $(CFLAGS) -Wno-unused-parameter -Wno-ignored-qualifiers -I../src $$(sdl2-config --cflags) -o $@ test_pad.c ../src/abox_pad.c ../src/abox.c ../src/abox_settings.c ../src/abox_zip.c $$(sdl2-config --libs) -lz -lm

pad: test_pad
	rm -rf test_tmp
	SDL_VIDEODRIVER=dummy ./test_pad

check: test_abox
	rm -rf test_tmp
	./test_abox

clean:
	rm -rf test_abox test_abox.exe test_pad test_pad.exe test_tmp

.PHONY: check pad clean
