/*Archimedes' Box - player settings and controller layouts

  user/settings.cfg      what the library remembers (machine, fullscreen,
                         screen shape, monitor...) - shared by all games
  user/controls/default.cfg      the controller layout for every game
  user/controls/<game id>.cfg    a game's own layout, if it has one

  All are plain "name = value" text files so they can be edited by hand.
  Licensed under GPL v2.0, see COPYING.*/

#include <ctype.h>
#include <dirent.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "abox.h"

abox_settings_t abox_settings;
abox_controls_t abox_controls;
char abox_current_game_id[ABOX_GAME_ID_MAX];
char abox_machine_running[32];
int abox_machine_running_kb, abox_machine_running_ro3;
int abox_machine_retry_allowed;
char abox_machine_retry[32];
char abox_missing_module[40];
unsigned abox_keys_read_count[128]; /*INKEY scans per key since the game started (counted in arm.c)*/
char abox_help_text[ABOX_HELP_LINES][ABOX_HELP_WIDTH + 1];
int abox_help_count;
char abox_help_file[64];
static int split_line(char *line, char **name, char **value);
abox_layout_choice_t abox_layout_choice;
int abox_game_fast_mode = ABOX_FAST_ALWAYS;

const char *abox_fast_mode_name(int mode)
{
	return mode == ABOX_FAST_OFF ? "off" : mode == ABOX_FAST_STARTUP ? "startup" : "always";
}

int abox_fast_mode_from_name(const char *name)
{
	if (!name)
		return ABOX_FAST_DEFAULT;
	if (!strcmp(name, "off"))
		return ABOX_FAST_OFF;
	if (!strcmp(name, "startup"))
		return ABOX_FAST_STARTUP;
	if (!strcmp(name, "always"))
		return ABOX_FAST_ALWAYS;
	return ABOX_FAST_DEFAULT;
}

static void game_cfg_path(char *path, size_t size, const char *key)
{
	char rel[ABOX_GAME_ID_MAX + 32];
	snprintf(rel, sizeof(rel), "games/%s.cfg", key);
	abox_user_path(path, size, rel);
}

/*user/games/<key>.cfg holds everything chosen for one game ("name = value"
  lines): fast_load, machine. Lines this version doesn't know are kept.*/
int abox_game_setting_get(const char *key, const char *setting, char *out, size_t size)
{
	char path[ABOX_PATH_MAX], line[256], *name, *value;
	int found = -1;
	FILE *f;
	if (out && size)
		out[0] = 0;
	if (!key || !*key || !setting)
		return -1;
	game_cfg_path(path, sizeof(path), key);
	f = fopen(path, "rt");
	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f))
		if (split_line(line, &name, &value) && !strcmp(name, setting))
		{
			if (out && size)
				snprintf(out, size, "%s", value);
			found = 0;
		}
	fclose(f);
	return found;
}

int abox_game_setting_set(const char *key, const char *setting, const char *new_value)
{
	char path[ABOX_PATH_MAX], keep[24][256], line[256], copy[256], *name, *value;
	int kept = 0, c;
	FILE *f;
	if (!key || !*key || !setting)
		return -1;
	abox_user_path(path, sizeof(path), "games");
	abox_mkdir_p(path);
	game_cfg_path(path, sizeof(path), key);
	f = fopen(path, "rt");
	if (f)
	{
		while (fgets(line, sizeof(line), f) && kept < 24)
		{
			snprintf(copy, sizeof(copy), "%s", line);
			if (split_line(copy, &name, &value) && strcmp(name, setting))
				snprintf(keep[kept++], sizeof(keep[0]), "%s = %s", name, value);
		}
		fclose(f);
	}
	f = fopen(path, "wt");
	if (!f)
		return -1;
	fprintf(f, "# %s settings for this game\n", ABOX_NAME);
	fprintf(f, "# fast_load: always, startup (start-up only) or off\n");
	fprintf(f, "# machine: auto, or a machine id (a3000, a3010, a5000, a3000-ro2, a310-arthur)\n");
	for (c = 0; c < kept; c++)
		fprintf(f, "%s\n", keep[c]);
	if (new_value && *new_value)
		fprintf(f, "%s = %s\n", setting, new_value);
	return fclose(f) ? -1 : 0;
}

int abox_game_fast_load_get(const char *key)
{
	char value[32];
	if (abox_game_setting_get(key, "fast_load", value, sizeof(value)))
		return ABOX_FAST_DEFAULT;
	return abox_fast_mode_from_name(value);
}

int abox_game_fast_load_set(const char *key, int mode)
{
	return abox_game_setting_set(key, "fast_load", abox_fast_mode_name(mode));
}
abox_disc_set_t abox_discs;
void (*abox_insert_disc_hook)(const char *path);

/* ------------------------------------------------------------------ helpers */

static char *trim(char *s)
{
	char *end;
	while (*s && isspace((unsigned char)*s))
		s++;
	end = s + strlen(s);
	while (end > s && isspace((unsigned char)end[-1]))
		*--end = 0;
	return s;
}

/*Splits "name = value"; returns 0 for comments/blank/invalid lines.*/
static int split_line(char *line, char **name, char **value)
{
	char *eq;
	line = trim(line);
	if (!*line || *line == '#' || !(eq = strchr(line, '=')))
		return 0;
	*eq = 0;
	*name = trim(line);
	*value = trim(eq + 1);
	return **name != 0;
}

static int ieq(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

/* ----------------------------------------------------------------- settings */

static const char *const screen_names[ABOX_SCREEN_COUNT] = { "stretch", "4:3", "square", "integer" };
static const char *const screen_labels[ABOX_SCREEN_COUNT] = {
	"Stretch to fill", "4:3 (as on a monitor of the time)", "Square pixels", "Sharp whole-number scaling"
};

const char *abox_screen_mode_name(int mode)
{
	return (mode >= 0 && mode < ABOX_SCREEN_COUNT) ? screen_names[mode] : "4:3";
}

const char *abox_screen_mode_label(int mode)
{
	return (mode >= 0 && mode < ABOX_SCREEN_COUNT) ? screen_labels[mode] : screen_labels[ABOX_SCREEN_43];
}

int abox_screen_mode_from_name(const char *name)
{
	int c;
	for (c = 0; c < ABOX_SCREEN_COUNT; c++)
		if (ieq(name, screen_names[c]))
			return c;
	return -1;
}

void abox_settings_defaults(abox_settings_t *s)
{
	memset(s, 0, sizeof(*s));
	strcpy(s->profile, "a3000");
	s->fullscreen = 1;
	s->autoboot = 1;
	s->fast_load = 1;
	s->screen = ABOX_SCREEN_43;
	s->monitor = -1;
	s->smoothing = 0;
	s->bezel_on = 0;
	s->rewind = 1;
	snprintf(s->bezel, sizeof(s->bezel), "Acorn A3010.png");
	s->vsync = 0;
	s->ui_scale = 0;
	s->update_gamedb = 1;
	s->check_updates = 1;
	s->share_auto = 0;
	s->ask_reports = 0;
	s->pad_layouts = 1;
	strcpy(s->share_url, ABOX_SHARE_URL);
}

int abox_settings_load(abox_settings_t *s)
{
	char path[ABOX_PATH_MAX], line[512], *name, *value;
	FILE *f;

	abox_settings_defaults(s);
	abox_user_path(path, sizeof(path), "settings.cfg");
	f = fopen(path, "rt");
	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f))
	{
		if (!split_line(line, &name, &value))
			continue;
		if (!strcmp(name, "profile") && strlen(value) < sizeof(s->profile))
			strcpy(s->profile, value);
		else if (!strcmp(name, "fullscreen"))
			s->fullscreen = atoi(value) != 0;
		else if (!strcmp(name, "borderless"))
			s->borderless = atoi(value) != 0;
		else if (!strcmp(name, "autoboot"))
			s->autoboot = atoi(value) != 0;
		else if (!strcmp(name, "fast_load"))
			s->fast_load = atoi(value) != 0;
		else if (!strcmp(name, "screen") && abox_screen_mode_from_name(value) >= 0)
			s->screen = abox_screen_mode_from_name(value);
		else if (!strcmp(name, "monitor"))
			s->monitor = atoi(value) - 1; /*1-based in the file; 0 = automatic*/
		else if (!strcmp(name, "rewind"))
			s->rewind = atoi(value) != 0;
		else if (!strcmp(name, "bezel_on"))
			s->bezel_on = atoi(value) != 0;
		else if (!strcmp(name, "bezel") && strlen(value) < sizeof(s->bezel) && !strpbrk(value, "/\\:"))
			snprintf(s->bezel, sizeof(s->bezel), "%s", value);
		else if (!strcmp(name, "smoothing"))
			s->smoothing = atoi(value) != 0;
		else if (!strcmp(name, "vsync"))
			s->vsync = atoi(value) != 0;
		else if (!strcmp(name, "ui_scale"))
		{
			s->ui_scale = atoi(value);
			if (s->ui_scale < 0 || s->ui_scale > 4)
				s->ui_scale = 0;
		}
		else if (!strcmp(name, "shader") && strlen(value) < sizeof(s->shader) && !strpbrk(value, "/\\:"))
			/*"PS2 CRT" was renamed "CRT Beam"*/
			snprintf(s->shader, sizeof(s->shader), "%s", !strcmp(value, "PS2 CRT.slangp") ? "CRT Beam.slangp" : value);
		else if (!strcmp(name, "check_updates"))
			s->check_updates = atoi(value) != 0;
		else if (!strcmp(name, "update_gamedb"))
			s->update_gamedb = atoi(value) != 0;
		else if (!strcmp(name, "pad_layouts"))
			s->pad_layouts = atoi(value) != 0;
		else if (!strcmp(name, "share_auto"))
			s->share_auto = atoi(value) != 0;
		else if (!strcmp(name, "ask_reports"))
			s->ask_reports = atoi(value) != 0;
		else if (!strcmp(name, "share_url") && strlen(value) < sizeof(s->share_url) &&
			 (!value[0] || !strncmp(value, "https://", 8)))
			strcpy(s->share_url, value);
	}
	fclose(f);
	if (s->monitor < -1)
		s->monitor = -1;
	return 0;
}

abox_settings_t abox_settings_keep;
int abox_settings_keep_mask;

int abox_settings_save(const abox_settings_t *s_in)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	abox_settings_t kept = *s_in;
	const abox_settings_t *s = &kept;

	/*a front end's options for this run aren't the player's settings*/
	if (abox_settings_keep_mask & ABOX_KEEP_FULLSCREEN) kept.fullscreen = abox_settings_keep.fullscreen;
	if (abox_settings_keep_mask & ABOX_KEEP_SCREEN) kept.screen = abox_settings_keep.screen;
	if (abox_settings_keep_mask & ABOX_KEEP_MONITOR) kept.monitor = abox_settings_keep.monitor;
	if (abox_settings_keep_mask & ABOX_KEEP_SHADER) memcpy(kept.shader, abox_settings_keep.shader, sizeof(kept.shader));
	if (abox_settings_keep_mask & ABOX_KEEP_PAD_LAYOUTS) kept.pad_layouts = abox_settings_keep.pad_layouts;
	if (abox_settings_keep_mask & ABOX_KEEP_FAST_LOAD) kept.fast_load = abox_settings_keep.fast_load;
	if (abox_settings_keep_mask & ABOX_KEEP_AUTOBOOT) kept.autoboot = abox_settings_keep.autoboot;
	if (abox_settings_keep_mask & ABOX_KEEP_BEZEL)
	{
		kept.bezel_on = abox_settings_keep.bezel_on;
		memcpy(kept.bezel, abox_settings_keep.bezel, sizeof(kept.bezel));
	}

	abox_user_path(path, sizeof(path), "settings.cfg");
	f = fopen(path, "wt");
	if (!f)
		return -1;
	fprintf(f, "# %s settings (also changed from the library and the in-game menu)\n", ABOX_NAME);
	fprintf(f, "profile = %s\n", s->profile);
	fprintf(f, "fullscreen = %d\n", s->fullscreen);
	fprintf(f, "# borderless: the game window without its frame and title bar (1) or with them (0)\n");
	fprintf(f, "borderless = %d\n", s->borderless);
	fprintf(f, "autoboot = %d\n", s->autoboot);
	fprintf(f, "fast_load = %d\n", s->fast_load);
	fprintf(f, "# screen: stretch, 4:3, square or integer\n");
	fprintf(f, "screen = %s\n", abox_screen_mode_name(s->screen));
	fprintf(f, "# monitor for fullscreen: 0 = automatic, 1 = first monitor, 2 = second...\n");
	fprintf(f, "monitor = %d\n", s->monitor + 1);
	fprintf(f, "smoothing = %d\n", s->smoothing);
	fprintf(f, "# bezel: a picture round the game (a PNG in the bezels folder), on or off\n");
	fprintf(f, "bezel_on = %d\n", s->bezel_on);
	fprintf(f, "bezel = %s\n", s->bezel);
	fprintf(f, "# rewind: keep the last 30 seconds so Select + LB can undo a mistake (up to about 130 MB of memory)\n");
	fprintf(f, "rewind = %d\n", s->rewind);
	fprintf(f, "vsync = %d\n", s->vsync);
	fprintf(f, "ui_scale = %d\n", s->ui_scale);
	fprintf(f, "# shader: a .slangp preset file in the shaders folder, or nothing for none\n");
	fprintf(f, "shader = %s\n", s->shader);
	fprintf(f, "# download reviewed, signed game database updates (only a plain file download)\n");
	fprintf(f, "update_gamedb = %d\n", s->update_gamedb);
	fprintf(f, "# check_updates: say once (in the library) when a newer Archimedes' Box is ready to download\n");
	fprintf(f, "check_updates = %d\n", s->check_updates);
	fprintf(f, "# share a game's controller layout when you save it (only the game name and buttons)\n");
	fprintf(f, "share_auto = %d\n", s->share_auto);
	fprintf(f, "# ask_reports: after a game, ask how it ran and send that to the game database (1) or never (0)\n");
	fprintf(f, "ask_reports = %d\n", s->ask_reports);
	fprintf(f, "# controller layouts: 1 = the controller presses each game's keys and moves its mouse,\n");
	fprintf(f, "# 0 = it only works as the game's joystick (for keyboard and mouse players)\n");
	fprintf(f, "pad_layouts = %d\n", s->pad_layouts);
	fprintf(f, "# layout sharing service (https only); empty = open the GitHub form instead\n");
	fprintf(f, "share_url = %s\n", s->share_url);
	return fclose(f) ? -1 : 0;
}

/* ----------------------------------------------------------------- controls */

static const char *const button_names[ABOX_PAD_COUNT] = {
	"a", "b", "x", "y", "select", "guide", "start", "l3", "r3", "lb", "rb",
	"up", "down", "left", "right", "lt", "rt",
	"rs_up", "rs_down", "rs_left", "rs_right"
};
static const char *const button_labels[ABOX_PAD_COUNT] = {
	"A / Cross", "B / Circle", "X / Square", "Y / Triangle", "Select / Back / Share",
	"Guide / PS / Home", "Start / Options", "Left stick click (L3)", "Right stick click (R3)",
	"Left bumper (LB / L1)", "Right bumper (RB / R1)",
	"Up (d-pad and left stick)", "Down (d-pad and left stick)", "Left (d-pad and left stick)",
	"Right (d-pad and left stick)", "Left trigger (LT / L2)", "Right trigger (RT / R2)",
	"Right stick up", "Right stick down", "Right stick left", "Right stick right"
};
static const char *const mode_names[ABOX_CTRL_MODE_COUNT] = { "keys", "rtfm", "serial_port", "a3010", "gamespad" };
static const char *const mode_labels[ABOX_CTRL_MODE_COUNT] = {
	"Keyboard keys (works with every game)",
	"Joystick: RTFM interface",
	"Joystick: The Serial Port / Vertical Twist",
	"Joystick: A3010 ports (A3010 machine only)",
	"Joystick: GamesPad (SNES pads)"
};

const char *abox_pad_button_name(int b)  { return (b >= 0 && b < ABOX_PAD_COUNT) ? button_names[b] : ""; }
const char *abox_pad_button_label(int b) { return (b >= 0 && b < ABOX_PAD_COUNT) ? button_labels[b] : ""; }
const char *abox_controls_mode_name(int m)  { return (m >= 0 && m < ABOX_CTRL_MODE_COUNT) ? mode_names[m] : "keys"; }
const char *abox_controls_mode_label(int m) { return (m >= 0 && m < ABOX_CTRL_MODE_COUNT) ? mode_labels[m] : mode_labels[0]; }

int abox_pad_button_reserved(int b)
{
	return b == ABOX_PAD_SELECT || b == ABOX_PAD_GUIDE; /*keyboard, menu and quit*/
}

static void set_action(abox_controls_t *c, int b, const char *action)
{
	snprintf(c->action[b], sizeof(c->action[b]), "%s", action);
}

void abox_controls_defaults(abox_controls_t *c, int mode)
{
	memset(c, 0, sizeof(*c));
	c->mode = (mode >= 0 && mode < ABOX_CTRL_MODE_COUNT) ? mode : ABOX_CTRL_KEYS;
	c->mouse_speed = 5;
	if (c->mode == ABOX_CTRL_KEYS)
	{
		/*Z, X, ' and / are the most common Archimedes direction keys
		  (most games in the database use them), so they are the standard*/
		set_action(c, ABOX_PAD_UP, "'");
		set_action(c, ABOX_PAD_DOWN, "/");
		set_action(c, ABOX_PAD_LEFT, "Z");
		set_action(c, ABOX_PAD_RIGHT, "X");
		set_action(c, ABOX_PAD_A, "Space");
		set_action(c, ABOX_PAD_B, "Return");
		set_action(c, ABOX_PAD_X, "Left Ctrl");
		set_action(c, ABOX_PAD_Y, "Left Shift");
	}
	else if (c->mode == ABOX_CTRL_GAMESPAD)
	{
		/*GamesPad: SNES pads, buttons A B X Y L R Start Select = fire 1-8*/
		set_action(c, ABOX_PAD_UP, "Joy Up");
		set_action(c, ABOX_PAD_DOWN, "Joy Down");
		set_action(c, ABOX_PAD_LEFT, "Joy Left");
		set_action(c, ABOX_PAD_RIGHT, "Joy Right");
		set_action(c, ABOX_PAD_A, "Joy Fire 1");
		set_action(c, ABOX_PAD_B, "Joy Fire 2");
		set_action(c, ABOX_PAD_X, "Joy Fire 3");
		set_action(c, ABOX_PAD_Y, "Joy Fire 4");
		set_action(c, ABOX_PAD_LB, "Joy Fire 5");
		set_action(c, ABOX_PAD_RB, "Joy Fire 6");
		set_action(c, ABOX_PAD_START, "Joy Fire 7");
		set_action(c, ABOX_PAD_RT, "Mouse Select");
		set_action(c, ABOX_PAD_LT, "Mouse Adjust");
		set_action(c, ABOX_PAD_R3, "Mouse Menu");
		return;
	}
	else
	{
		set_action(c, ABOX_PAD_UP, "Joy Up");
		set_action(c, ABOX_PAD_DOWN, "Joy Down");
		set_action(c, ABOX_PAD_LEFT, "Joy Left");
		set_action(c, ABOX_PAD_RIGHT, "Joy Right");
		set_action(c, ABOX_PAD_A, "Joy Fire 1");
		set_action(c, ABOX_PAD_B, "Joy Fire 2");
		set_action(c, ABOX_PAD_X, "Space");
		set_action(c, ABOX_PAD_Y, "Return");
	}
	if (c->mode == ABOX_CTRL_KEYS)
	{
		/*Z and X are on the d-pad now; P (pause, the commonest key after
		  the directions and fire keys) and M (map/music) take the bumpers*/
		set_action(c, ABOX_PAD_LB, "P");
		set_action(c, ABOX_PAD_RB, "M");
	}
	else
	{
		set_action(c, ABOX_PAD_LB, "Z");
		set_action(c, ABOX_PAD_RB, "X");
	}
	set_action(c, ABOX_PAD_START, "Return");
	set_action(c, ABOX_PAD_RT, "Mouse Select");
	set_action(c, ABOX_PAD_LT, "Mouse Adjust");
	set_action(c, ABOX_PAD_R3, "Mouse Menu");
}

void abox_controls_preset(abox_controls_t *c, int layout)
{
	int b;
	abox_controls_defaults(c, ABOX_CTRL_KEYS);
	if (layout != ABOX_LAYOUT_POINTCLICK && layout != ABOX_LAYOUT_STEERING)
		return;
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		c->action[b][0] = 0;
	c->mouse_stick = ABOX_MOUSE_STICK_LEFT;
	set_action(c, ABOX_PAD_UP, "Up");
	set_action(c, ABOX_PAD_DOWN, "Down");
	set_action(c, ABOX_PAD_LEFT, "Left");
	set_action(c, ABOX_PAD_RIGHT, "Right");
	if (layout == ABOX_LAYOUT_POINTCLICK)
	{
		/*left stick points, A and B are the left and right buttons*/
		c->mouse_style = ABOX_MOUSE_STYLE_POINTER;
		set_action(c, ABOX_PAD_A, "Mouse Select");
		set_action(c, ABOX_PAD_B, "Mouse Adjust");
		set_action(c, ABOX_PAD_X, "Mouse Menu");
		set_action(c, ABOX_PAD_Y, "Mouse Select+Adjust");
		set_action(c, ABOX_PAD_RT, "Mouse Select");
		set_action(c, ABOX_PAD_LT, "Mouse Adjust");
		set_action(c, ABOX_PAD_RB, "Mouse Select+Adjust");
		set_action(c, ABOX_PAD_LB, "Space");
		/*Return, not Escape: Escape quits many games, so it's never on a button*/
		set_action(c, ABOX_PAD_START, "Return");
	}
	else
	{
		/*left stick steers (springs back); triggers and A/B are the buttons*/
		c->mouse_style = ABOX_MOUSE_STYLE_STEER;
		set_action(c, ABOX_PAD_RT, "Mouse Select");
		set_action(c, ABOX_PAD_LT, "Mouse Adjust");
		set_action(c, ABOX_PAD_A, "Mouse Select");
		set_action(c, ABOX_PAD_B, "Mouse Adjust");
		set_action(c, ABOX_PAD_X, "Mouse Menu");
		set_action(c, ABOX_PAD_RB, "Mouse Menu");
		set_action(c, ABOX_PAD_START, "Return");
	}
}

static void controls_path(char *path, size_t size, const char *game_id)
{
	char rel[ABOX_GAME_ID_MAX + 32];
	snprintf(rel, sizeof(rel), "controls/%s.cfg", game_id ? game_id : "default");
	abox_user_path(path, size, rel);
}

static int controls_read(abox_controls_t *c, const char *path)
{
	char line[256], *name, *value;
	FILE *f = fopen(path, "rt");
	int b;

	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f))
	{
		if (!split_line(line, &name, &value))
			continue;
		if (!strcmp(name, "mode"))
		{
			int m;
			for (m = 0; m < ABOX_CTRL_MODE_COUNT; m++)
				if (ieq(value, mode_names[m]))
				{
					/*a new mode starts from that mode's layout; lines after it override*/
					int speed = c->mouse_speed, stick = c->mouse_stick, style = c->mouse_style;
					abox_controls_defaults(c, m);
					c->mouse_speed = speed;
					c->mouse_stick = stick;
					c->mouse_style = style;
				}
			continue;
		}
		if (!strcmp(name, "mouse_style"))
		{
			c->mouse_style = ieq(value, "steer") ? ABOX_MOUSE_STYLE_STEER : ABOX_MOUSE_STYLE_POINTER;
			continue;
		}
		if (!strcmp(name, "mouse_stick"))
		{
			c->mouse_stick = ieq(value, "left") ? ABOX_MOUSE_STICK_LEFT : ieq(value, "none") ? ABOX_MOUSE_STICK_NONE
				       : ABOX_MOUSE_STICK_RIGHT;
			continue;
		}
		if (!strcmp(name, "mouse_speed"))
		{
			int v = atoi(value);
			c->mouse_speed = v < 1 ? 1 : v > 10 ? 10 : v;
			continue;
		}
		for (b = 0; b < ABOX_PAD_COUNT; b++)
			if (!strcmp(name, button_names[b]) && !abox_pad_button_reserved(b))
				set_action(c, b, ieq(value, "none") ? "" : value);
	}
	fclose(f);
	return 0;
}

int abox_controls_load(abox_controls_t *c, const char *game_id)
{
	char path[ABOX_PATH_MAX];

	abox_controls_defaults(c, ABOX_CTRL_KEYS);
	controls_path(path, sizeof(path), NULL);
	controls_read(c, path);
	if (game_id && *game_id)
	{
		controls_path(path, sizeof(path), game_id);
		if (abox_file_exists(path))
		{
			abox_controls_t def = *c;
			if (controls_read(c, path) == 0)
				return 1;
			*c = def;
		}
	}
	return 0;
}

int abox_controls_save(const abox_controls_t *c, const char *game_id)
{
	char path[ABOX_PATH_MAX];
	FILE *f;
	int b;

	abox_user_path(path, sizeof(path), "controls");
	abox_mkdir_p(path);
	controls_path(path, sizeof(path), game_id);
	f = fopen(path, "wt");
	if (!f)
		return -1;
	fprintf(f, "# %s controller layout%s\n", ABOX_NAME, game_id ? " for this game" : " for all games");
	fprintf(f, "# Values: a key name (Space, Return, Left Ctrl, Z, F1...), Joy Up/Down/Left/Right,\n");
	fprintf(f, "# Joy Fire 1, Joy Fire 2, Mouse Select, Mouse Menu, Mouse Adjust, or none.\n");
	fprintf(f, "# Select and Guide are kept for the on-screen keyboard, menu and quit.\n");
	fprintf(f, "mode = %s\n", abox_controls_mode_name(c->mode));
	fprintf(f, "mouse_speed = %d\n", c->mouse_speed);
	fprintf(f, "# mouse_style: pointer (moves the pointer) or steer (stick position = mouse position)\n");
	fprintf(f, "mouse_style = %s\n", c->mouse_style == ABOX_MOUSE_STYLE_STEER ? "steer" : "pointer");
	fprintf(f, "# mouse_stick: which stick moves the mouse (right, left or none)\n");
	fprintf(f, "mouse_stick = %s\n", c->mouse_stick == ABOX_MOUSE_STICK_LEFT ? "left"
		: c->mouse_stick == ABOX_MOUSE_STICK_NONE ? "none" : "right");
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		if (!abox_pad_button_reserved(b))
			fprintf(f, "%s = %s\n", button_names[b], c->action[b][0] ? c->action[b] : "none");
	return fclose(f) ? -1 : 0;
}

int abox_controls_load_game(abox_controls_t *c, const char *layout_key, const char *file_id)
{
	abox_controls_t old;
	if (layout_key && *layout_key && abox_controls_load(c, layout_key) == 1)
		return 1;
	/*Layouts saved by earlier versions, per file: move them to the game*/
	if (file_id && *file_id && abox_controls_load(&old, file_id) == 1)
	{
		*c = old;
		if (layout_key && *layout_key && abox_controls_save(&old, layout_key) == 0)
			abox_controls_delete(file_id);
		return 1;
	}
	return abox_controls_load(c, NULL), 0;
}

int abox_controls_delete(const char *game_id)
{
	char path[ABOX_PATH_MAX];
	controls_path(path, sizeof(path), game_id);
	return remove(path);
}

/* ------------------------------------------------------------------ bezels */

/*The bezel this game is framed with instead of the chosen one, for games
  played as another machine (a BBC Micro game run through !65Host: the BBC
  Micro bezel); "" for the chosen one*/
char abox_bezel_for_game[96];

void abox_bezel_folder(char *out, size_t size)
{
	const char *dir = abox_program_dir();
	size_t l = strlen(dir);
	snprintf(out, size, "%s%sbezels", dir, l && (dir[l - 1] == '/' || dir[l - 1] == '\\') ? "" : (ABOX_SEP == '/' ? "/" : "\\"));
}

static int bezel_cmp(const void *a, const void *b)
{
	return strcasecmp((const char *)a, (const char *)b);
}

int abox_bezel_list(char names[][96], int max)
{
	char folder[ABOX_PATH_MAX];
	DIR *d;
	struct dirent *e;
	int n = 0;
	abox_bezel_folder(folder, sizeof(folder));
	d = opendir(folder);
	if (!d)
		return 0;
	while ((e = readdir(d)) != NULL && n < max)
	{
		size_t l = strlen(e->d_name);
		/*(not a bezel's picture of its lit disc light, "<name>.disk.png")*/
		if (l > 4 && l < 96 && !strcasecmp(e->d_name + l - 4, ".png") &&
		    !(l > 9 && (!strcasecmp(e->d_name + l - 9, ".disk.png") || !strcasecmp(e->d_name + l - 9, ".caps.png"))))
			memcpy(names[n++], e->d_name, l + 1);
	}
	closedir(d);
	qsort(names, (size_t)n, 96, bezel_cmp);
	return n;
}
