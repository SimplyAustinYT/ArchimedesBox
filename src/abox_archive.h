/*Archimedes' Box - application archives

  Many Archimedes games were passed around as an archive of the game's
  application folder (!Game) rather than as a disc image: Spark and ArcFS
  archives (often named .zip) and RISC OS zips. Archimedes' Box can't put
  those in the floppy drive, so it unpacks them into the game's hard disc
  folder on HostFS (user/hostfs/Games/<name>) and runs the application from
  there, the same way a game installed from its discs is run.

  Formats read:
    Spark    starts 0x1A; methods stored, packed (RLE), crunched (LZW+RLE),
             squashed (LZW 13-bit) and compressed (LZW, bits in 1st byte)
    ArcFS    starts "Archive\0"; the same methods
    Zip      stored, deflated and imploded (PKZIP 1.x), with RISC OS file
             types from the "AC" extra field (SparkFS) or a ",xxx" suffix
  Files are written with HostFS names: ",xxx" for a file type, ",load-exec"
  for untyped files.*/
#ifndef ABOX_ARCHIVE_H
#define ABOX_ARCHIVE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { ABOX_ARCHIVE_NONE, ABOX_ARCHIVE_SPARK, ABOX_ARCHIVE_ARCFS, ABOX_ARCHIVE_ZIP };

/*Which kind of archive the file is (from its first bytes), or NONE*/
int abox_archive_kind(const char *path);

/*1 if the file is an archive of RISC OS application folders and holds no
  disc image (so it's played from HostFS rather than the floppy drive)*/
int abox_archive_is_app_game(const char *path);

/*The top-level !Applications in the archive (up to max names of 10
  characters); returns how many, or -1 if it can't be read*/
int abox_archive_apps(const char *path, char names[][11], int max);

/*1 if the archive holds a !System folder (RISC OS's System resources, such
  as RISC OS Open's "Universal !System" zip): installed, not played*/
int abox_archive_is_system_pack(const char *path);

/*Unpacks the archive into dest_dir (made if needed). Returns the number of
  files written, or -1 with a reason in err.*/
int abox_archive_extract(const char *path, const char *dest_dir, char *err, size_t err_size);

/*The same, from an archive already in memory (for tests)*/
int abox_archive_extract_data(const unsigned char *data, size_t size, const char *dest_dir, char *err, size_t err_size);

#ifdef __cplusplus
}
#endif

#endif
