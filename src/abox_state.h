/*Archimedes' Box - save states: the whole emulated machine written to a file
  and put back exactly.

  Each part of the machine (CPU, memory, MEMC, IOC, VIDC, sound, keyboard,
  CMOS, disc controller...) lists its own state in a <part>_state() function
  in its own file, because much of it is static there. The same function
  saves and loads: abox_state_var() writes the bytes when saving and reads
  them back when loading. Timers are saved as when they next fire, and are
  put back in the right order once everything is loaded.

  A state belongs to the build and machine it was made with: the file
  starts with both, and loading refuses a file made by another build or for
  another machine rather than guess.

  Licensed under GPL v2.0, see COPYING.*/
#ifndef ABOX_STATE_H
#define ABOX_STATE_H

#include <stdint.h>
#include <stdio.h>
#include "timer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ABOX_STATE_MAX_TIMERS 64

typedef struct abox_state_t
{
	FILE *f;         /*NULL: the state is in memory (mem below)*/
	uint8_t *mem;    /*in memory: the bytes, grown as needed when saving*/
	size_t mem_len, mem_cap, mem_pos;
	int loading;     /*1 loading, 0 saving*/
	int error;       /*set on the first problem; later calls do nothing*/
	char why[160];   /*what went wrong, in words*/
	/*timers seen while loading, enabled again once everything is in*/
	emu_timer_t *timer[ABOX_STATE_MAX_TIMERS];
	int timer_on[ABOX_STATE_MAX_TIMERS];
	int timers;
} abox_state_t;

/*A variable of the machine: saved, or loaded in place (its name and size
  must match what was saved)*/
void abox_state_var(abox_state_t *s, const char *name, void *p, size_t size);
#define ABOX_STATE(s, v) abox_state_var((s), #v, &(v), sizeof(v))
/*A timer: when it next fires and whether it's running*/
void abox_state_timer(abox_state_t *s, const char *name, emu_timer_t *t);
/*A block whose pointer fields (callbacks, timers, buffers) must stay as
  they are: loads the saved bytes, then puts the live values of the
  [keep_from, keep_from + keep_size) ranges back*/
void abox_state_struct(abox_state_t *s, const char *name, void *p, size_t size,
		       const size_t *keep_from, const size_t *keep_size, int keeps);
/*Stops with a reason (the state can't be made or used)*/
void abox_state_fail(abox_state_t *s, const char *why);

/*The same in memory, for rewinding: *buf (grown with realloc, *cap its
  size) gets the state and *len its length. Taking one fails when a file
  can't be saved either (disc busy, files open).*/
int abox_state_save_mem(uint8_t **buf, size_t *cap, size_t *len, char *why, size_t why_size);
int abox_state_load_mem(const uint8_t *buf, size_t len, char *why, size_t why_size);

/*Each part of the machine*/
void arm_state(abox_state_t *s);
void mem_state(abox_state_t *s);
void memc_state(abox_state_t *s);
void ioc_state(abox_state_t *s);
void ioeb_state(abox_state_t *s);
void vidc_state(abox_state_t *s);
void sound_state(abox_state_t *s);
void keyboard_state(abox_state_t *s);
void cmos_state(abox_state_t *s);
void disc_state(abox_state_t *s);
void wd1770_state(abox_state_t *s);
void c82c711_fdc_state(abox_state_t *s);
void c82c711_state(abox_state_t *s);
void cp15_state(abox_state_t *s);
void fpa_state(abox_state_t *s);
void joystick_savestate(abox_state_t *s);
void timer_state(abox_state_t *s);
void ds2401_state(abox_state_t *s);
int hostfs_files_open(void);
/*Takes every timer off the list (before loading)*/
void timer_disable_all(void);
/*After a load: caches that depend on the machine (decoded instructions,
  the screen, sound buffers) are made again*/
void abox_state_after_load(void);

/*Saves or loads the running machine. Called on the emulation thread
  between slices. Return 0, or -1 with the reason in why.*/
int abox_state_save(const char *path, char *why, size_t why_size);
int abox_state_load(const char *path, char *why, size_t why_size);

#ifdef __cplusplus
}
#endif

#endif
