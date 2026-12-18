/*Archimedes' Box - save states. See abox_state.h.

  The file: "ABOXSTATE" and a format number, the program's version, the
  machine (its profile and memory), then each variable as its name, its
  size and its bytes, in the order the parts list them. Loading checks
  every name and size, so a file from another build or machine is refused
  instead of being half-loaded.

  Licensed under GPL v2.0, see COPYING.*/
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "abox.h"
#include "abox_state.h"

#define STATE_MAGIC "ABOXSTATE"
#define STATE_FORMAT 1

void abox_state_fail(abox_state_t *s, const char *why)
{
	if (s->error)
		return;
	s->error = 1;
	snprintf(s->why, sizeof(s->why), "%s", why);
}

/*bytes out and in: to the file, or to memory*/
static int s_write(abox_state_t *s, const void *p, size_t n)
{
	if (s->f)
		return fwrite(p, 1, n, s->f) == n;
	if (s->mem_len + n > s->mem_cap)
	{
		/*grown to fit with a little to spare, not doubled: rewind keeps
		  30 of these, so 8 MB slots for a 4.2 MB state would waste 100 MB*/
		size_t cap = s->mem_len + n + (256 << 10);
		uint8_t *m;
		m = realloc(s->mem, cap);
		if (!m)
			return 0;
		s->mem = m;
		s->mem_cap = cap;
	}
	memcpy(s->mem + s->mem_len, p, n);
	s->mem_len += n;
	return 1;
}

static int s_read(abox_state_t *s, void *p, size_t n)
{
	if (s->f)
		return fread(p, 1, n, s->f) == n;
	if (s->mem_pos + n > s->mem_len)
		return 0;
	memcpy(p, s->mem + s->mem_pos, n);
	s->mem_pos += n;
	return 1;
}

static void put_u32(abox_state_t *s, uint32_t v)
{
	uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
	if (!s->error && !s_write(s, b, 4))
		abox_state_fail(s, "couldn't write the file (is the disk full?)");
}

static uint32_t get_u32(abox_state_t *s)
{
	uint8_t b[4];
	if (s->error)
		return 0;
	if (!s_read(s, b, 4))
	{
		abox_state_fail(s, "the file ends too soon");
		return 0;
	}
	return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24);
}

/*a name: its length, then its letters*/
static void put_name(abox_state_t *s, const char *name)
{
	size_t n = strlen(name);
	put_u32(s, (uint32_t)n);
	if (!s->error && !s_write(s, name, n))
		abox_state_fail(s, "couldn't write the file (is the disk full?)");
}

static int name_matches(abox_state_t *s, const char *name)
{
	char got[128];
	uint32_t n = get_u32(s);
	if (s->error)
		return 0;
	if (n >= sizeof(got) || !s_read(s, got, n))
	{
		abox_state_fail(s, "the file is damaged");
		return 0;
	}
	got[n] = 0;
	if (strcmp(got, name))
	{
		char why[160];
		snprintf(why, sizeof(why), "it was made by a different version (expected %.40s, found %.40s)", name, got);
		abox_state_fail(s, why);
		return 0;
	}
	return 1;
}

void abox_state_var(abox_state_t *s, const char *name, void *p, size_t size)
{
	if (s->error)
		return;
	if (!s->loading)
	{
		put_name(s, name);
		put_u32(s, (uint32_t)size);
		if (!s->error && size && !s_write(s, p, size))
			abox_state_fail(s, "couldn't write the file (is the disk full?)");
		return;
	}
	if (!name_matches(s, name))
		return;
	if (get_u32(s) != (uint32_t)size)
	{
		char why[160];
		snprintf(why, sizeof(why), "it was made by a different version (%.60s has changed size)", name);
		abox_state_fail(s, why);
		return;
	}
	if (size && !s_read(s, p, size))
		abox_state_fail(s, "the file ends too soon");
}

void abox_state_timer(abox_state_t *s, const char *name, emu_timer_t *t)
{
	uint32_t v[3];
	if (s->error)
		return;
	v[0] = t->ts_integer;
	v[1] = t->ts_frac;
	v[2] = t->enabled ? 1 : 0;
	abox_state_var(s, name, v, sizeof(v));
	if (!s->loading || s->error)
		return;
	if (s->timers >= ABOX_STATE_MAX_TIMERS)
	{
		abox_state_fail(s, "too many timers");
		return;
	}
	/*every timer was taken off the list before loading: set when it
	  fires now, and enable it at the end (in order of firing)*/
	t->ts_integer = v[0];
	t->ts_frac = v[1];
	s->timer[s->timers] = t;
	s->timer_on[s->timers++] = v[2] != 0;
}

void abox_state_struct(abox_state_t *s, const char *name, void *p, size_t size,
		       const size_t *keep_from, const size_t *keep_size, int keeps)
{
	uint8_t *live;
	int k;
	if (!s->loading || s->error)
	{
		abox_state_var(s, name, p, size);
		return;
	}
	live = malloc(size);
	if (!live)
	{
		abox_state_fail(s, "out of memory");
		return;
	}
	memcpy(live, p, size);
	abox_state_var(s, name, p, size);
	for (k = 0; k < keeps; k++)
		memcpy((uint8_t *)p + keep_from[k], live + keep_from[k], keep_size[k]);
	if (s->error)
		memcpy(p, live, size); /*a refused file changes nothing*/
	free(live);
}

/*What the state is for: the program and the machine*/
static void header(abox_state_t *s)
{
	char magic[16] = STATE_MAGIC, version[32], machine[48];
	uint32_t format = STATE_FORMAT;
	memset(version, 0, sizeof(version));
	memset(machine, 0, sizeof(machine));
	snprintf(version, sizeof(version), "%s", ABOX_VERSION);
	snprintf(machine, sizeof(machine), "%s %dK", abox_machine_running, abox_machine_running_kb);
	if (!s->loading)
	{
		abox_state_var(s, "magic", magic, sizeof(magic));
		abox_state_var(s, "format", &format, sizeof(format));
		abox_state_var(s, "version", version, sizeof(version));
		abox_state_var(s, "machine", machine, sizeof(machine));
		return;
	}
	{
		char got_magic[16], got_version[32], got_machine[48];
		uint32_t got_format = 0;
		abox_state_var(s, "magic", got_magic, sizeof(got_magic));
		if (!s->error && memcmp(got_magic, magic, sizeof(magic)))
			abox_state_fail(s, "it isn't an Archimedes' Box save state");
		abox_state_var(s, "format", &got_format, sizeof(got_format));
		if (!s->error && got_format != format)
			abox_state_fail(s, "it was made by a different version of Archimedes' Box");
		abox_state_var(s, "version", got_version, sizeof(got_version));
		if (!s->error && memcmp(got_version, version, sizeof(version)))
		{
			char why[160];
			snprintf(why, sizeof(why), "it was made by Archimedes' Box %.30s (this is %.30s)", got_version, version);
			abox_state_fail(s, why);
		}
		abox_state_var(s, "machine", got_machine, sizeof(got_machine));
		if (!s->error && memcmp(got_machine, machine, sizeof(machine)))
		{
			char why[160];
			snprintf(why, sizeof(why), "it was made on another machine (%.40s; this game is running on %.40s)", got_machine, machine);
			abox_state_fail(s, why);
		}
	}
}

/*The parts, in one fixed order*/
static void parts(abox_state_t *s)
{
	timer_state(s);
	arm_state(s);
	cp15_state(s);
	fpa_state(s);
	mem_state(s);
	memc_state(s);
	ioc_state(s);
	ioeb_state(s);
	vidc_state(s);
	sound_state(s);
	keyboard_state(s);
	cmos_state(s);
	disc_state(s);
	wd1770_state(s);
	c82c711_fdc_state(s);
	c82c711_state(s);
	joystick_savestate(s);
	ds2401_state(s);
	{
		uint32_t end = 0x454e4421; /*"!DNE"*/
		abox_state_var(s, "end", &end, sizeof(end));
		if (s->loading && !s->error && end != 0x454e4421)
			abox_state_fail(s, "the file is damaged");
	}
}

/*What stops a state being made now*/
static int can_save(char *why, size_t size)
{
	extern int motoron;
	extern char abox_card[];
	if (motoron)
		return snprintf(why, size, "the disc drive is busy: try again when its light is off"), -1;
	if (hostfs_files_open())
		return snprintf(why, size, "the game has files open: try again in a moment"), -1;
	if (abox_card[0])
		return snprintf(why, size, "save states don't work with an expansion card (%s) yet", abox_card), -1;
	return 0;
}

int abox_state_save(const char *path, char *why, size_t why_size)
{
	abox_state_t s;
	char tmp[ABOX_PATH_MAX];
	if (can_save(why, why_size))
		return -1;
	memset(&s, 0, sizeof(s));
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	s.f = fopen(tmp, "wb");
	if (!s.f)
		return snprintf(why, why_size, "couldn't write %s", tmp), -1;
	header(&s);
	parts(&s);
	if (fclose(s.f) && !s.error)
		abox_state_fail(&s, "couldn't write the file (is the disk full?)");
	if (s.error)
	{
		remove(tmp);
		snprintf(why, why_size, "%s", s.why);
		return -1;
	}
	remove(path);
	if (rename(tmp, path))
	{
		remove(tmp);
		return snprintf(why, why_size, "couldn't write %s", path), -1;
	}
	return 0;
}

int abox_state_load(const char *path, char *why, size_t why_size)
{
	abox_state_t s;
	int k;
	memset(&s, 0, sizeof(s));
	s.loading = 1;
	s.f = fopen(path, "rb");
	if (!s.f)
		return snprintf(why, why_size, "there's no saved state in that slot"), -1;
	/*check the header before touching the machine*/
	header(&s);
	if (s.error)
	{
		fclose(s.f);
		snprintf(why, why_size, "%s", s.why);
		return -1;
	}
	timer_disable_all();
	parts(&s);
	fclose(s.f);
	/*timers back in firing order (also after a failed load, so the
	  machine keeps running; it is reset below)*/
	for (k = 0; k < s.timers; k++)
		if (s.timer_on[k])
			timer_enable(s.timer[k]);
	if (s.error)
	{
		snprintf(why, why_size, "%s", s.why);
		return -2; /*part-loaded: the caller resets the machine*/
	}
	abox_state_after_load();
	return 0;
}

int abox_state_save_mem(uint8_t **buf, size_t *cap, size_t *len, char *why, size_t why_size)
{
	abox_state_t s;
	if (can_save(why, why_size))
		return -1;
	memset(&s, 0, sizeof(s));
	s.mem = *buf;
	s.mem_cap = *cap;
	header(&s);
	parts(&s);
	*buf = s.mem;
	*cap = s.mem_cap;
	*len = s.mem_len;
	if (s.error)
		return snprintf(why, why_size, "%s", s.why), -1;
	return 0;
}

int abox_state_load_mem(const uint8_t *buf, size_t len, char *why, size_t why_size)
{
	abox_state_t s;
	int k;
	memset(&s, 0, sizeof(s));
	s.loading = 1;
	s.mem = (uint8_t *)buf;
	s.mem_len = len;
	header(&s);
	if (s.error)
		return snprintf(why, why_size, "%s", s.why), -1;
	timer_disable_all();
	parts(&s);
	for (k = 0; k < s.timers; k++)
		if (s.timer_on[k])
			timer_enable(s.timer[k]);
	if (s.error)
		return snprintf(why, why_size, "%s", s.why), -2;
	abox_state_after_load();
	return 0;
}

void abox_state_after_load(void)
{
	/*the picture is drawn again from the loaded screen memory, and the
	  pointer and the controller start afresh*/
	extern int palchange, redrawpalette;
	palchange = 1;
	redrawpalette = 1;
}
