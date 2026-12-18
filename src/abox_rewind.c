/*Archimedes' Box - rewind. See abox_rewind.h.

  Every second of play (100 slices of 10 ms) the whole machine is saved
  into memory with the save-state code, in a ring of the last 30. While
  Select + LB is held, every 15th slice puts the newest one back and drops
  it: the game runs on for 150 ms from there (so there is a picture to
  see) and then jumps a second further back, about six seconds of play
  undone per second held, as RetroArch's rewind feels. Let go and play
  carries on from where it stopped.

  A snapshot isn't taken while the disc drive's light is on or the game
  has files open (as for save states): that second is skipped. Disc
  images aren't part of a snapshot, so what the game wrote to its disc
  stays written.

  Licensed under GPL v2.0, see COPYING.*/
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "abox.h"
#include "arc.h"
#include "abox_pad.h"
#include "abox_state.h"
#include "abox_rewind.h"

#define REWIND_SNAPS 30         /*seconds kept*/
#define REWIND_EVERY 100        /*slices between snapshots (1 s)*/
#define REWIND_STEP 15          /*slices between steps back while held*/
#define REWIND_SETTLE 1000      /*slices of quiet play before the first snapshot*/

volatile int abox_rewind_held = 0;

static struct
{
	uint8_t *buf;
	size_t cap, len;
} ring[REWIND_SNAPS];
static int head, count;  /*next slot to fill; how many are kept*/
static int slices, step_slices, was_held, failed, settled;

void abox_rewind_clear(void)
{
	head = count = 0;
	slices = step_slices = settled = 0;
	failed = 0;
}

int abox_rewind_seconds(void)
{
	return count;
}

static void take(void)
{
	char why[200];
	if (abox_state_save_mem(&ring[head].buf, &ring[head].cap, &ring[head].len, why, sizeof(why)))
		return; /*disc busy or files open: try again next second*/
	head = (head + 1) % REWIND_SNAPS;
	if (count < REWIND_SNAPS)
		count++;
}

static void step_back(void)
{
	char why[200], msg[96];
	int r, slot;
	if (!count)
	{
		abox_toast_ms("Can't rewind any further", 1500);
		return;
	}
	slot = (head + REWIND_SNAPS - 1) % REWIND_SNAPS;
	r = abox_state_load_mem(ring[slot].buf, ring[slot].len, why, sizeof(why));
	head = slot;
	count--;
	if (r == -2)
	{
		/*part-loaded (shouldn't happen: it was made by this program a
		  moment ago): start the machine afresh rather than run on*/
		extern void arc_reset(void);
		rpclog("Archimedes' Box: rewind failed (%s): resetting\n", why);
		abox_rewind_clear();
		arc_reset();
		abox_toast_ms("Rewind didn't work, so the machine was reset", 4000);
		failed = 1;
		return;
	}
	if (r)
	{
		abox_toast_ms("Can't rewind any further", 1500);
		abox_rewind_clear();
		return;
	}
	snprintf(msg, sizeof(msg), "Rewinding (%d s left)", count);
	abox_toast_ms(msg, 600);
}

/*test scripts: ABOX_TEST_REWIND="40,3" holds rewind from 40 s of play for
  3 s (counted in emulated time)*/
static int test_held(void)
{
	static int from = -2, len, n;
	if (from == -2)
	{
		const char *t = getenv("ABOX_TEST_REWIND");
		from = -1;
		if (t && sscanf(t, "%d,%d", &from, &len) != 2)
			from = -1;
	}
	if (from < 0)
		return 0;
	n++;
	return n >= from * 100 && n < (from + len) * 100;
}

void abox_rewind_tick(void)
{
	if (test_held())
		abox_rewind_held = 1;
	if (!abox_settings.rewind)
	{
		if (count)
			abox_rewind_clear();
		return;
	}
	if (abox_rewind_held)
	{
		if (!was_held)
			step_slices = 0;
		was_held = 1;
		if (step_slices++ % REWIND_STEP == 0 && !failed)
			step_back();
		slices = 0;
		return;
	}
	was_held = 0;
	failed = 0;
	/*Not during start-up: a snapshot from before the game was running
	  would rewind into RISC OS starting, and the program's own start-up
	  steps (fast-forward, typing, putting the game's discs in) aren't in
	  it. The first is taken after 10 s with the start-up fast-forward and
	  fast loading over and the drive quiet; after that only the drive
	  being busy skips a second.*/
	if (abox_turbo_state() != ABOX_TURBO_OFF || abox_drive_busy())
	{
		if (settled < REWIND_SETTLE)
			settled = 0;
		return;
	}
	if (settled < REWIND_SETTLE)
	{
		settled++;
		return;
	}
	if (++slices >= REWIND_EVERY)
	{
		slices = 0;
		take();
	}
}
