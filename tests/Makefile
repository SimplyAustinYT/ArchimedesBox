# Standalone unit tests for Archimedes' Box's core layer (no wxWidgets/SDL needed).
CC ?= gcc
CFLAGS ?= -Wall -Wextra -Werror -O1 -g

ifeq ($(OS),Windows_NT)
NET_LIBS = -lwinhttp
endif

ABOX_SRC = ../src/abox.c ../src/abox_adfs.c ../src/abox_archive.c ../src/abox_gamedb.c ../src/abox_update.c ../src/abox_net.c ../src/thirdparty/monocypher/monocypher.c ../src/thirdparty/monocypher/monocypher-ed25519.c ../src/abox_png.c ../src/abox_rom.c ../src/abox_settings.c ../src/abox_zip.c ../src/thirdparty/cjson/cJSON.c

test_abox: test_abox.c $(ABOX_SRC) ../src/abox.h ../src/abox_gamedb.h ../src/abox_update.h
	$(CC) $(CFLAGS) -I../src -o $@ test_abox.c $(ABOX_SRC) -larchive -lz $(NET_LIBS)

# Controller test (needs SDL2 >= 2.24): make pad
test_pad: test_pad.c ../src/abox_pad.c ../src/abox.c ../src/abox_adfs.c ../src/abox_archive.c ../src/abox_settings.c ../src/abox_zip.c ../src/abox_pad.h
	$(CC) $(CFLAGS) -Wno-unused-parameter -Wno-ignored-qualifiers -I../src $$(sdl2-config --cflags) -o $@ test_pad.c ../src/abox_pad.c ../src/abox.c ../src/abox_adfs.c ../src/abox_archive.c ../src/abox_settings.c ../src/abox_zip.c $$(sdl2-config --libs) -lz -lm

pad: test_pad
	rm -rf test_tmp
	SDL_VIDEODRIVER=dummy ./test_pad

# CD-ROM image drive (podules/common/cdrom/cdrom-image.c)
test_cdimage: test_cdimage.c ../podules/common/cdrom/cdrom-image.c ../podules/common/cdrom/cdrom.h
	$(CC) $(CFLAGS) -I../podules/common/cdrom -o $@ test_cdimage.c ../podules/common/cdrom/cdrom-image.c

check: test_abox test_cdimage
	rm -rf test_tmp
	./test_abox
	./test_cdimage

clean:
	rm -rf test_abox test_abox.exe test_pad test_pad.exe test_cdimage test_cdimage.exe test_cd.iso test_tmp

.PHONY: check pad clean
