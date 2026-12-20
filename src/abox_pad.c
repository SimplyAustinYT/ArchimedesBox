/*Archimedes' Box - game controllers, hotkeys, in-game menu and on-screen
  keyboard (input side; drawing is in video_sdl2.c)

  Controllers are read through SDL's game controller API, so Xbox,
  PlayStation, Switch and most other pads share one layout. Pads are looked
  for every half second, so a wireless pad switched on mid-game just works.

  Every 10 ms emulation slice (arc_run) calls abox_pad_poll(), which turns
  the pads into Archimedes key presses, mouse movement and/or an emulated
  joystick interface, according to abox_controls (the game's layout).

  Hotkeys (inspired by RetroArch, RetroDECK and the libretro PUAE core):
    Guide/PS/Home (tap)  in-game menu (pauses the game)
    Select + Y           in-game menu (for pads without a Guide button)
    Select (tap)         on-screen keyboard
    Select + X           fullscreen on/off
    Select + LB (hold)   rewind (the last 30 seconds)
    Select + Start (hold 1 s)  quit the game

  Licensed under GPL v2.0, see COPYING.*/

#include <math.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <strings.h>
#include <SDL.h>
#include "abox.h"
#include "abox_pad.h"
#include "abox_rewind.h"
#include "abox_shader.h"
#include "video_sdl2.h"
#include "arc.h"
#include "config.h"
#include "joystick.h"
#include "plat_joystick.h"
#include "plat_input.h"
#include "video.h"

extern int key[512];

#define MAX_PADS 4
#define AXIS_PRESS 16000     /*stick/trigger travel that counts as a press*/
#define MOUSE_DEADZONE 6500 /*about 20%: worn sticks rest off-centre*/

abox_overlay_t abox_overlay;
volatile int abox_fullscreen_request = 0;
volatile int abox_frame_request = 1; /*apply the saved setting once the window exists*/
volatile int abox_quit_request = 0;
volatile int abox_state_request = ABOX_STATE_NONE;
volatile int abox_rewind_held = 0; /*Select + LB or Ctrl+Home held (abox_rewind.c)*/
int abox_state_slot = 1;
volatile int abox_reset_request = 0;
volatile int abox_mouse_request = ABOX_MOUSE_NONE;

static SDL_GameController *pads[MAX_PADS];
static int pad_count_shown = -1;
static int poll_count = 0;
static int machine_retry_quit_at; /*bigger machine: when to quit for the restart*/
static char shader_pick[96];       /*the shader chosen in the menu, applied once you stop on it*/
static int shader_pick_pending;
static Uint32 shader_pick_at;
static Uint32 game_started_ms;    /*set when a game starts (abox_pad_apply_controls)*/
/*Reads of the emulated joystick ports by the running program (joystick.c,
  ioeb.c), for the test scripts (ABOX_LOG_JOY)*/
int abox_joystick_reads;
static int game_polls = 0; /*since the game's controls were set up (100 a second)*/
static int ready = 0;

/*Resolved layout*/
typedef enum { ACT_NONE, ACT_KEY, ACT_MOUSE, ACT_JOY_DIR, ACT_JOY_FIRE } act_type_t;
typedef struct { act_type_t type; int value; } act_t;
static act_t acts[ABOX_PAD_COUNT];
static act_t acts2[ABOX_PAD_COUNT]; /*player 2's keys (abox_player2)*/
abox_player2_t abox_player2;

static int prev[ABOX_PAD_COUNT];     /*merged state last poll*/
static int select_combo, guide_combo;
static int quit_ms;
static float mouse_fx, mouse_fy;
static int mouse_dx, mouse_dy, mouse_buttons_pad;
static int kb_key_down = -1;          /*scancode held by the on-screen keyboard*/
static int nav_repeat_ms, nav_dir_prev;

/* ------------------------------------------------------------ on-screen kb */

const abox_osk_key_t abox_osk_layout[] = {
	/*row, width (in key units * 2), label, scancode*/
	{0, 2, "Esc", SDL_SCANCODE_ESCAPE}, {0, 2, "F1", SDL_SCANCODE_F1}, {0, 2, "F2", SDL_SCANCODE_F2},
	{0, 2, "F3", SDL_SCANCODE_F3}, {0, 2, "F4", SDL_SCANCODE_F4}, {0, 2, "F5", SDL_SCANCODE_F5},
	{0, 2, "F6", SDL_SCANCODE_F6}, {0, 2, "F7", SDL_SCANCODE_F7}, {0, 2, "F8", SDL_SCANCODE_F8},
	{0, 2, "F9", SDL_SCANCODE_F9}, {0, 2, "F10", SDL_SCANCODE_F10}, {0, 2, "F11", SDL_SCANCODE_F11},
	{0, 2, "F12", SDL_SCANCODE_F12}, {0, 3, "Break", SDL_SCANCODE_PAUSE},

	{1, 2, "`", SDL_SCANCODE_GRAVE}, {1, 2, "1", SDL_SCANCODE_1}, {1, 2, "2", SDL_SCANCODE_2},
	{1, 2, "3", SDL_SCANCODE_3}, {1, 2, "4", SDL_SCANCODE_4}, {1, 2, "5", SDL_SCANCODE_5},
	{1, 2, "6", SDL_SCANCODE_6}, {1, 2, "7", SDL_SCANCODE_7}, {1, 2, "8", SDL_SCANCODE_8},
	{1, 2, "9", SDL_SCANCODE_9}, {1, 2, "0", SDL_SCANCODE_0}, {1, 2, "-", SDL_SCANCODE_MINUS},
	{1, 2, "=", SDL_SCANCODE_EQUALS}, {1, 3, "Bksp", SDL_SCANCODE_BACKSPACE},

	{2, 3, "Tab", SDL_SCANCODE_TAB}, {2, 2, "Q", SDL_SCANCODE_Q}, {2, 2, "W", SDL_SCANCODE_W},
	{2, 2, "E", SDL_SCANCODE_E}, {2, 2, "R", SDL_SCANCODE_R}, {2, 2, "T", SDL_SCANCODE_T},
	{2, 2, "Y", SDL_SCANCODE_Y}, {2, 2, "U", SDL_SCANCODE_U}, {2, 2, "I", SDL_SCANCODE_I},
	{2, 2, "O", SDL_SCANCODE_O}, {2, 2, "P", SDL_SCANCODE_P}, {2, 2, "[", SDL_SCANCODE_LEFTBRACKET},
	{2, 2, "]", SDL_SCANCODE_RIGHTBRACKET}, {2, 2, "\\", SDL_SCANCODE_BACKSLASH},

	{3, 3, "Ctrl", SDL_SCANCODE_LCTRL}, {3, 2, "A", SDL_SCANCODE_A}, {3, 2, "S", SDL_SCANCODE_S},
	{3, 2, "D", SDL_SCANCODE_D}, {3, 2, "F", SDL_SCANCODE_F}, {3, 2, "G", SDL_SCANCODE_G},
	{3, 2, "H", SDL_SCANCODE_H}, {3, 2, "J", SDL_SCANCODE_J}, {3, 2, "K", SDL_SCANCODE_K},
	{3, 2, "L", SDL_SCANCODE_L}, {3, 2, ";", SDL_SCANCODE_SEMICOLON}, {3, 2, "'", SDL_SCANCODE_APOSTROPHE},
	{3, 4, "Return", SDL_SCANCODE_RETURN},

	{4, 4, "Shift", SDL_SCANCODE_LSHIFT}, {4, 2, "Z", SDL_SCANCODE_Z}, {4, 2, "X", SDL_SCANCODE_X},
	{4, 2, "C", SDL_SCANCODE_C}, {4, 2, "V", SDL_SCANCODE_V}, {4, 2, "B", SDL_SCANCODE_B},
	{4, 2, "N", SDL_SCANCODE_N}, {4, 2, "M", SDL_SCANCODE_M}, {4, 2, ",", SDL_SCANCODE_COMMA},
	{4, 2, ".", SDL_SCANCODE_PERIOD}, {4, 2, "/", SDL_SCANCODE_SLASH}, {4, 4, "Shift", SDL_SCANCODE_RSHIFT},

	{5, 3, "Alt", SDL_SCANCODE_LALT}, {5, 10, "Space", SDL_SCANCODE_SPACE}, {5, 2, "Ins", SDL_SCANCODE_INSERT},
	{5, 2, "Del", SDL_SCANCODE_DELETE}, {5, 3, "Copy", SDL_SCANCODE_END}, {5, 2, "Lt", SDL_SCANCODE_LEFT},
	{5, 2, "Up", SDL_SCANCODE_UP}, {5, 2, "Dn", SDL_SCANCODE_DOWN}, {5, 2, "Rt", SDL_SCANCODE_RIGHT},
};
const int abox_osk_count = sizeof(abox_osk_layout) / sizeof(abox_osk_layout[0]);

/*Key under the cursor's x position (in half-units from the row start).*/
static int osk_row_start(int row)
{
	int c;
	for (c = 0; c < abox_osk_count; c++)
		if (abox_osk_layout[c].row == row)
			return c;
	return -1;
}

static int osk_x_of(int index)
{
	int c, x = 0, row = abox_osk_layout[index].row;
	for (c = osk_row_start(row); c < index; c++)
		x += abox_osk_layout[c].width;
	return x + abox_osk_layout[index].width / 2;
}

static int osk_key_at(int row, int x)
{
	int c, pos = 0, best = osk_row_start(row);
	for (c = best; c >= 0 && c < abox_osk_count && abox_osk_layout[c].row == row; c++)
	{
		if (x >= pos && x < pos + abox_osk_layout[c].width)
			return c;
		pos += abox_osk_layout[c].width;
		best = c;
	}
	return best;
}

static void osk_move(int dir)
{
	int i = abox_overlay.kb_index, row = abox_osk_layout[i].row;
	int last_row = abox_osk_layout[abox_osk_count - 1].row;

	if (dir == ABOX_PAD_LEFT && i > 0 && abox_osk_layout[i - 1].row == row)
		i--;
	else if (dir == ABOX_PAD_RIGHT && i + 1 < abox_osk_count && abox_osk_layout[i + 1].row == row)
		i++;
	else if (dir == ABOX_PAD_UP)
		i = osk_key_at(row > 0 ? row - 1 : last_row, osk_x_of(i));
	else if (dir == ABOX_PAD_DOWN)
		i = osk_key_at(row < last_row ? row + 1 : 0, osk_x_of(i));
	abox_overlay.kb_index = i;
}

/* ------------------------------------------------------------------- toasts */

char abox_launch_note[192];

void abox_toast_ms(const char *text, int ms)
{
	snprintf(abox_overlay.toast, sizeof(abox_overlay.toast), "%s", text);
	abox_overlay.toast_until = SDL_GetTicks() + (Uint32)ms;
}

void abox_toast(const char *text)
{
	snprintf(abox_overlay.toast, sizeof(abox_overlay.toast), "%s", text);
	abox_overlay.toast_until = SDL_GetTicks() + 3000;
}

/* ------------------------------------------------------------------- layout */

static act_t resolve_action(int b, const char *a);

static void resolve_layout(void)
{
	int b;

	for (b = 0; b < ABOX_PAD_COUNT; b++)
	{
		acts[b] = resolve_action(b, abox_controls.action[b]);
		acts2[b] = resolve_action(b, abox_player2.action[b]);
		if (acts2[b].type != ACT_KEY)
			acts2[b].type = ACT_NONE;
	}
}

static act_t resolve_action(int b, const char *a)
{
	{
		act_t r = { ACT_NONE, 0 };

		if (!a[0] || abox_pad_button_reserved(b))
			;
		else if (!strcmp(a, "Mouse Select"))  r.type = ACT_MOUSE, r.value = 1;
		else if (!strcmp(a, "Mouse Adjust"))  r.type = ACT_MOUSE, r.value = 2;
		else if (!strcmp(a, "Mouse Menu"))    r.type = ACT_MOUSE, r.value = 4;
		else if (!strcmp(a, "Mouse Select+Adjust")) r.type = ACT_MOUSE, r.value = 1 | 2; /*both buttons*/
		else if (!strcmp(a, "Joy Up"))        r.type = ACT_JOY_DIR, r.value = 0;
		else if (!strcmp(a, "Joy Down"))      r.type = ACT_JOY_DIR, r.value = 1;
		else if (!strcmp(a, "Joy Left"))      r.type = ACT_JOY_DIR, r.value = 2;
		else if (!strcmp(a, "Joy Right"))     r.type = ACT_JOY_DIR, r.value = 3;
		else if (!strncmp(a, "Joy Fire ", 9)) r.type = ACT_JOY_FIRE, r.value = atoi(a + 9) - 1;
		else
		{
			/*Acorn key names used by the game database*/
			static const char *const acorn[][2] = {
				{ "Shift", "Left Shift" }, { "Ctrl", "Left Ctrl" }, { "Alt", "Left Alt" },
				{ "Copy", "End" }, { "Break", "Pause" }, { "Print", "PrintScreen" }
			};
			SDL_Scancode sc;
			size_t k;
			for (k = 0; k < sizeof(acorn) / sizeof(acorn[0]); k++)
				if (!strcmp(a, acorn[k][0]))
					a = acorn[k][1];
			sc = SDL_GetScancodeFromName(a);
			if (sc != SDL_SCANCODE_UNKNOWN)
				r.type = ACT_KEY, r.value = sc;
		}
		if (r.type == ACT_JOY_FIRE && (r.value < 0 || r.value > 7))
			r.type = ACT_NONE;
		return r;
	}
}

void abox_pad_apply_controls(void)
{
	game_started_ms = SDL_GetTicks();
	abox_missing_module[0] = 0;
	abox_keys_read_reset();
	machine_retry_quit_at = 0;
	/*The emulated joystick interface follows the layout's mode. (A3010
	  ports only exist on the A3010; ioeb.c ignores them elsewhere.)*/
	if (abox_controls.mode != ABOX_CTRL_KEYS)
	{
		snprintf(joystick_if, sizeof(joystick_if), "%s", abox_controls_mode_name(abox_controls.mode));
		joystick_type = joystick_get_type(joystick_if);
		joystick_if_init();
	}
	resolve_layout();
	game_polls = 0;
	abox_pad_native_joysticks();
}

/*With controller layouts off, Arculator's own joystick code reads the
  first two controllers (stick or d-pad axes, first buttons) into the
  game's emulated joysticks; with them on, this file does it from the
  layout, so Arculator's mapping is left unused.*/
void abox_pad_native_joysticks(void)
{
	int c, d;
	for (c = 0; c < 2; c++)
	{
		joystick_state[c].plat_joystick_nr = !abox_settings.pad_layouts && c < joysticks_present ? c + 1 : 0;
		for (d = 0; d < 8; d++)
		{
			joystick_state[c].axis_mapping[d] = d;
			joystick_state[c].button_mapping[d] = d;
		}
	}
}

/* -------------------------------------------------------------- controllers */

void abox_pad_init(void)
{
	char path[ABOX_PATH_MAX];

	if (ready)
		return;
	/*Extra controller mappings: user/gamecontrollerdb.txt, if present
	  (community database: github.com/mdqinc/SDL_GameControllerDB)*/
	abox_user_path(path, sizeof(path), "gamecontrollerdb.txt");
	if (abox_file_exists(path))
		SDL_GameControllerAddMappingsFromFile(path);
	SDL_GameControllerEventState(SDL_IGNORE); /*we poll; don't fill the event queue*/
	memset(&abox_overlay, 0, sizeof(abox_overlay));
	ready = 1;
}

enum { PAGE_MAIN, PAGE_SETTINGS, PAGE_GUIDE, PAGE_DISCS, PAGE_PICTURE, PAGE_ABOUT, PAGE_FIND, PAGE_HELP };
static void open_page(int page);

/*For screenshots and testing without a pad: ABOX_SHOW=menu or keyboard
  opens that overlay when a game starts.*/
void abox_pad_debug_show(void)
{
	const char *show = getenv("ABOX_SHOW");
	if (show && !strcmp(show, "menu"))
		abox_overlay.menu_open = 1;
	else if (show && (!strcmp(show, "guide") || !strcmp(show, "discs") || !strcmp(show, "settings")))
	{
		abox_overlay.menu_open = 1;
		open_page(!strcmp(show, "guide") ? PAGE_GUIDE : !strcmp(show, "discs") ? PAGE_DISCS : PAGE_SETTINGS);
	}
	else if (show && !strcmp(show, "keyboard"))
		abox_overlay.kb_open = 1;
}

/*Opens new pads and closes ones that have gone.*/
static void rescan_pads(void)
{
	int c, n, open_count = 0;
	char msg[96];

	for (c = 0; c < MAX_PADS; c++)
	{
		if (pads[c] && !SDL_GameControllerGetAttached(pads[c]))
		{
			snprintf(msg, sizeof(msg), "Controller disconnected: %s",
				 SDL_GameControllerName(pads[c]) ? SDL_GameControllerName(pads[c]) : "pad");
			SDL_GameControllerClose(pads[c]);
			pads[c] = NULL;
			abox_toast(msg);
		}
	}
	n = SDL_NumJoysticks();
	for (c = 0; c < n; c++)
	{
		SDL_JoystickID id;
		int k, known = 0, slot = -1;

		if (!SDL_IsGameController(c))
			continue;
		id = SDL_JoystickGetDeviceInstanceID(c);
		for (k = 0; k < MAX_PADS; k++)
		{
			if (pads[k] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[k])) == id)
				known = 1;
			else if (!pads[k] && slot < 0)
				slot = k;
		}
		if (known || slot < 0)
			continue;
		pads[slot] = SDL_GameControllerOpen(c);
		if (pads[slot])
		{
			snprintf(msg, sizeof(msg), "Controller %d connected: %s", slot + 1,
				 SDL_GameControllerName(pads[slot]) ? SDL_GameControllerName(pads[slot]) : "pad");
			abox_toast(msg);
		}
	}
	for (c = 0; c < MAX_PADS; c++)
		open_count += pads[c] != NULL;
	abox_overlay.pads = open_count;
	pad_count_shown = open_count;
}

/*While the left stick steers, the right stick moves the pointer the
  ordinary way (menus, and games like E-Type that also use the pointer)*/
static int point_x, point_y;
static int steer_with_pointer(void);

static void read_pad(SDL_GameController *p, int *s, int *rx, int *ry)
{
	int b;
	Sint16 lx, ly;

	for (b = 0; b <= ABOX_PAD_RIGHT; b++)
		s[b] |= SDL_GameControllerGetButton(p, (SDL_GameControllerButton)b) ? 1 : 0;
	/*One stick moves the mouse; the other works like the d-pad*/
	if (abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT)
	{
		lx = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTX);
		ly = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTY);
	}
	else
	{
		lx = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
		ly = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
	}
	/*A layout that gives the right stick its own keys (a camera, say) gets
	  them instead of a second d-pad*/
	if (abox_controls.mouse_stick != ABOX_MOUSE_STICK_RIGHT &&
	    (acts[ABOX_PAD_RS_UP].type || acts[ABOX_PAD_RS_DOWN].type || acts[ABOX_PAD_RS_LEFT].type || acts[ABOX_PAD_RS_RIGHT].type))
	{
		Sint16 rx2 = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTX);
		Sint16 ry2 = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTY);
		if (rx2 < -AXIS_PRESS) s[ABOX_PAD_RS_LEFT] = 1;
		if (rx2 > AXIS_PRESS)  s[ABOX_PAD_RS_RIGHT] = 1;
		if (ry2 < -AXIS_PRESS) s[ABOX_PAD_RS_UP] = 1;
		if (ry2 > AXIS_PRESS)  s[ABOX_PAD_RS_DOWN] = 1;
		if (abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT)
			lx = ly = 0; /*the right stick was the second d-pad*/
	}
	else if (steer_with_pointer())
	{
		int x = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTX);
		int y = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTY);
		if (abs(x) > abs(point_x)) point_x = x;
		if (abs(y) > abs(point_y)) point_y = y;
		lx = ly = 0; /*not a second d-pad*/
	}
	if (lx < -AXIS_PRESS) s[ABOX_PAD_LEFT] = 1;
	if (lx > AXIS_PRESS)  s[ABOX_PAD_RIGHT] = 1;
	if (ly < -AXIS_PRESS) s[ABOX_PAD_UP] = 1;
	if (ly > AXIS_PRESS)  s[ABOX_PAD_DOWN] = 1;
	if (SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > AXIS_PRESS)
		s[ABOX_PAD_LT] = 1;
	if (SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > AXIS_PRESS)
		s[ABOX_PAD_RT] = 1;
	if (abox_controls.mouse_stick != ABOX_MOUSE_STICK_NONE)
	{
		int left = abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT;
		int x = SDL_GameControllerGetAxis(p, left ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX);
		int y = SDL_GameControllerGetAxis(p, left ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_RIGHTY);
		if (abs(x) > abs(*rx)) *rx = x;
		if (abs(y) > abs(*ry)) *ry = y;
	}
}

/*Right stick -> mouse: dead zone, then a curve so small moves are precise.*/
/*Mouse speed 1-10 as a scale: each step about 30% more, 5 = 1.0*/
static float speed_scale(void)
{
	int s = abox_controls.mouse_speed < 1 ? 1 : abox_controls.mouse_speed > 10 ? 10 : abox_controls.mouse_speed;
	return powf(1.3f, (float)(s - 5));
}

/*Stick deflection 0..1 after a round dead zone, rescaled so it still
  starts from zero at the edge of the dead zone (no jump).*/
static float stick_amount(int x, int y, float *ux, float *uy)
{
	float mag = sqrtf((float)x * x + (float)y * y), v;
	if (mag < MOUSE_DEADZONE)
	{
		*ux = *uy = 0;
		return 0;
	}
	v = (mag - MOUSE_DEADZONE) / (32767.0f - MOUSE_DEADZONE);
	*ux = x / mag;
	*uy = y / mag;
	return v > 1.0f ? 1.0f : v;
}

static float steer_x, steer_y; /*where the steering stick has put the mouse*/

static void emit(float dx, float dy)
{
	mouse_fx += dx;
	mouse_fy += dy;
	mouse_dx += (int)mouse_fx;
	mouse_dy += (int)mouse_fy;
	mouse_fx -= (int)mouse_fx;
	mouse_fy -= (int)mouse_fy;
}

/*Called every 10 ms with the stick that moves the mouse*/
static int steer_with_pointer(void)
{
	return abox_controls.mouse_style == ABOX_MOUSE_STYLE_STEER && abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT &&
	       !(acts[ABOX_PAD_RS_UP].type || acts[ABOX_PAD_RS_DOWN].type || acts[ABOX_PAD_RS_LEFT].type || acts[ABOX_PAD_RS_RIGHT].type);
}

/*Pointer movement: speed rises with the cube of how far the stick is
  pushed, so small pushes are slow and precise. At speed 5 a full push
  crosses about 400 screen pixels a second.*/
static void pointer_move(int x, int y)
{
	float ux, uy, v = stick_amount(x, y, &ux, &uy);
	if (v > 0)
	{
		float speed = v * v * v * 4.0f * speed_scale(); /*per 10 ms*/
		emit(speed * ux, speed * uy);
	}
}

static void stick_to_mouse(int x, int y)
{
	float ux, uy, v = stick_amount(x, y, &ux, &uy);

	if (abox_controls.mouse_style == ABOX_MOUSE_STYLE_STEER)
	{
		/*Steering: the stick's position is the mouse's position. A gentle
		  curve gives fine control near the middle; letting go brings the
		  mouse back to where it started. The reach is 40 mouse units at
		  speed 5 (1-10 scales it).*/
		float reach = 40.0f * speed_scale(), curve = v * (0.35f + 0.65f * v);
		float tx = ux * curve * reach, ty = uy * curve * reach;
		/*ease towards the target so a flick isn't a jump*/
		float dx = (tx - steer_x) * 0.5f, dy = (ty - steer_y) * 0.5f;
		if (fabsf(tx - steer_x) < 0.5f && fabsf(ty - steer_y) < 0.5f)
			dx = tx - steer_x, dy = ty - steer_y;
		steer_x += dx;
		steer_y += dy;
		emit(dx, dy);
		if (steer_with_pointer())
			pointer_move(point_x, point_y);
		point_x = point_y = 0;
		return;
	}
	steer_x = steer_y = 0;
	point_x = point_y = 0;
	(void)ux;
	(void)uy;
	if (v > 0)
		pointer_move(x, y);
}

void abox_pad_take_mouse(int *dx, int *dy)
{
	*dx += mouse_dx;
	*dy += mouse_dy;
	mouse_dx = mouse_dy = 0;
}

int abox_pad_mouse_buttons(void)
{
	return mouse_buttons_pad;
}

/* --------------------------------------------------------------------- menu */

static const char *const screen_short[ABOX_SCREEN_COUNT] = { "Stretch", "4:3", "Square pixels", "Sharp (integer)" };
static const char *const mode_short[ABOX_CTRL_MODE_COUNT] = { "Keyboard keys", "Joystick: RTFM", "Joystick: Serial Port",
							       "Joystick: A3010", "Joystick: GamesPad" };
static const char *const layout_names[ABOX_LAYOUT_COUNT] = { "Your own", "Made for this game", "Standard",
							      "Point and click", "Mouse steering" };
/*Short button names for the guide, in ABOX_PAD_* order*/
static const char *const pad_short[ABOX_PAD_COUNT] = { "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3",
						       "LB", "RB", "Up", "Down", "Left", "Right", "LT", "RT",
						       "R.Up", "R.Down", "R.Left", "R.Right" };

/*The menu has three pages: the main one, controller settings (the
  technical options, kept out of the way), and the button guide.*/
enum { MI_RESUME, MI_LAYOUT, MI_GUIDE, MI_DISC, MI_SCREEN, MI_FULLSCREEN, MI_FRAME, MI_MONITOR, MI_SMOOTH, MI_VSYNC, MI_PICTURE_SAVE, MI_SHADER, MI_BEZEL, MI_BEZEL_PICK, MI_FASTLOAD,
       MI_PADSETTINGS, MI_KEYBOARD, MI_RESET, MI_QUIT, MI_CARD, MI_DISCFIND, MI_FIND_PREV, MI_FIND_NEXT, MI_HELP, MI_HELP_PREV, MI_HELP_NEXT, MI_STATE_SAVE, MI_STATE_LOAD,
       MI_BACK, MI_CONTROLLER, MI_MOUSE, MI_STICK, MI_STYLE, MI_NOTE, MI_PICTURE, MI_PADLAYOUTS, MI_PADNOTE, MI_ABOUT,
       MI_LINE, /*guide lines: MI_LINE + n*/
       MI_DISCITEM = MI_LINE + 64, /*disc list: MI_DISCITEM + n*/
       MI_ABOUTLINE = MI_DISCITEM + 64, /*about this copy: MI_ABOUTLINE + n*/
       MI_HELPLINE = MI_ABOUTLINE + 16, /*instructions, the lines on this page: MI_HELPLINE + n*/
       MI_FINDITEM = MI_ABOUTLINE + 64 /*Find manually: MI_FINDITEM + n*/ };

#define GUIDE_MAX 32
static char guide[GUIDE_MAX][96];
static int guide_lines;

static int guide_button[GUIDE_MAX]; /*pad button on each line, -1 for notes*/
static void save_game_controls(void);

static void build_guide(void)
{
	int b, j;
	guide_lines = 0;
	for (b = 0; b < ABOX_PAD_COUNT && guide_lines < GUIDE_MAX - 4; b++)
	{
		const char *act = abox_controls.action[b], *job = "";
		if (abox_pad_button_reserved(b))
			continue;
		for (j = 0; j < abox_layout_choice.jobs && act[0]; j++)
			if (!strcasecmp(abox_layout_choice.job_key[j], act) ||
			    (!strncasecmp(act, "Left ", 5) && !strcasecmp(abox_layout_choice.job_key[j], act + 5)))
				job = abox_layout_choice.job_name[j];
		guide_button[guide_lines] = b;
		if (!act[0])
			snprintf(guide[guide_lines++], sizeof(guide[0]), "%-6s -", pad_short[b]);
		else if (job[0])
			snprintf(guide[guide_lines++], sizeof(guide[0]), "%-6s %s (%s)", pad_short[b], job, act);
		else
			snprintf(guide[guide_lines++], sizeof(guide[0]), "%-6s %s", pad_short[b], act);
	}
	if (abox_controls.mouse_stick != ABOX_MOUSE_STICK_NONE)
	{
		guide_button[guide_lines] = -1;
		snprintf(guide[guide_lines++], sizeof(guide[0]), "%-6s moves the mouse",
			 abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT ? "L.stk" : "R.stk");
	}
	guide_button[guide_lines] = -1;
	snprintf(guide[guide_lines++], sizeof(guide[0]), "%-6s this menu    %-5s keyboard", "Guide", "Back");
	guide_button[guide_lines] = -1;
	snprintf(guide[guide_lines++], sizeof(guide[0]), "Hold Back+Start to quit");
}

/*Choices offered with Left/Right on a button (any key: A, then pick it).
  Escape isn't one: it quits many games, so it isn't offered for a button*/
static const char *const quick_choices[] = {
	"", "Space", "Return", "Ctrl", "Shift", "Alt", "Up", "Down", "Left", "Right", "Z", "X", "'", "/", "P", "M", "Tab",
	"Mouse Select", "Mouse Menu", "Mouse Adjust", "Mouse Select+Adjust",
	"Joy Up", "Joy Down", "Joy Left", "Joy Right", "Joy Fire 1", "Joy Fire 2", "Joy Fire 3", "Joy Fire 4",
};

static void set_button(int b, const char *action)
{
	char msg[96];
	snprintf(abox_controls.action[b], sizeof(abox_controls.action[b]), "%s", action);
	abox_pad_apply_controls();
	save_game_controls();
	build_guide();
	snprintf(msg, sizeof(msg), "%s now %s", pad_short[b], action[0] ? action : "does nothing");
	abox_toast(msg);
}

static void cycle_button(int b, int dir)
{
	int n = (int)(sizeof(quick_choices) / sizeof(quick_choices[0])), i, cur = -1, k;
	for (i = 0; i < n; i++)
		if (!strcasecmp(quick_choices[i], abox_controls.action[b]))
			cur = i;
	for (k = 0; k < n; k++)
	{
		cur = (cur + (dir < 0 ? n - 1 : 1) + n) % n;
		/*joystick actions only when the controller acts as a joystick*/
		if (!strncmp(quick_choices[cur], "Joy ", 4) && abox_controls.mode == ABOX_CTRL_KEYS)
			continue;
		break;
	}
	set_button(b, quick_choices[cur]);
}

/*The key name a picked on-screen key stands for (Acorn names where the
  game database uses them)*/
static void key_name_for(int scancode, char *out, size_t size)
{
	static const char *const acorn[][2] = {
		{ "Left Shift", "Shift" }, { "Left Ctrl", "Ctrl" }, { "Left Alt", "Alt" },
		{ "End", "Copy" }, { "Pause", "Break" }, { "PrintScreen", "Print" }
	};
	const char *n = SDL_GetScancodeName((SDL_Scancode)scancode);
	size_t k;
	for (k = 0; k < sizeof(acorn) / sizeof(acorn[0]); k++)
		if (!strcmp(n, acorn[k][0]))
			n = acorn[k][1];
	snprintf(out, size, "%s", n);
}


/*Discs of the game (the save disc, if any, is listed last)*/
static int game_discs(void)
{
	int n = abox_discs.count;
	if (n > 0 && abox_is_save_disc(abox_discs.path[n - 1]))
		n--;
	return n;
}

static void disc_name(int k, char *out, size_t size)
{
	int own = abox_discs.game_count > 0 && abox_discs.game_count < game_discs() ? abox_discs.game_count : game_discs();
	if (k >= game_discs())
		snprintf(out, size, "Save disc");
	else if (abox_discs.found[k])
		snprintf(out, size, "The disc you found");
	else if (k >= own)
		snprintf(out, size, "Add-on: %s", abox_discs.addon_name[k][0] ? abox_discs.addon_name[k] : "extra disc");
	else if (own == 1)
		snprintf(out, size, "Game disc");
	else
		snprintf(out, size, "Disc %d of %d", k + 1, own);
}

static void disc_inserted(void)
{
	char name[48], msg[160];
	disc_name(abox_discs.current, name, sizeof(name));
	snprintf(msg, sizeof(msg), "%s is in the drive%s", name,
		 abox_discs.current >= game_discs() ? " (blank: let the game format it if it asks)" : "");
	abox_toast(msg);
}

/*Automatic disc swap. FileCore asks for a disc by its name with OS_UpCall
  (MediumNotPresent / MediumNotKnown) and keeps asking until it's there, as
  a real machine shows "Please insert disc X" until the player swaps. The
  name is noted here (CPU thread) and matched against the names of the
  game's discs in abox_pad_poll.*/
static volatile int disc_wanted_new;
static char disc_wanted_name[16];

void abox_disc_wanted(const char *name)
{
	if (strcmp(disc_wanted_name, name) || !disc_wanted_new)
	{
		snprintf(disc_wanted_name, sizeof(disc_wanted_name), "%s", name);
		disc_wanted_new = 1;
	}
}

static int name_same(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	return !*a && !*b;
}

static void disc_wanted_poll(void)
{
	static char names[ABOX_MAX_DISCS + 1][11];
	static char named_path[ABOX_MAX_DISCS + 1][ABOX_PATH_MAX];
	static char told[16];
	char want[16];
	int k;
	if (!disc_wanted_new)
		return;
	snprintf(want, sizeof(want), "%s", disc_wanted_name);
	disc_wanted_new = 0;
	for (k = 0; k < abox_discs.count && k <= ABOX_MAX_DISCS; k++)
	{
		if (strcmp(named_path[k], abox_discs.path[k]))
		{
			snprintf(named_path[k], ABOX_PATH_MAX, "%s", abox_discs.path[k]);
			if (abox_disc_file_name(abox_discs.path[k], names[k]))
				names[k][0] = 0;
		}
		if (names[k][0] && name_same(names[k], want))
		{
			if (k != abox_discs.current && abox_insert_disc_hook)
			{
				abox_discs.current = k;
				abox_insert_disc_hook(abox_discs.path[k]);
				disc_inserted();
				fprintf(stderr, "abox: game asked for disc %s: disc %d put in\n", want, k + 1);
			}
			return;
		}
	}
	/*Not one of this game's discs: say what it wants, once per name*/
	if (strcmp(told, want))
	{
		char msg[96];
		snprintf(told, sizeof(told), "%s", want);
		snprintf(msg, sizeof(msg), "The game wants the disc called %s: pick it under Disc in the menu", want);
		abox_toast(msg);
		fprintf(stderr, "abox: game asked for disc %s: not in the set\n", want);
	}
}

/*Automatic disc swap, second way: a game that loads a file by name that
  isn't on the disc in the drive but is on another of its discs gets that
  disc put in first (called by the CPU on OS_File loads and catalogue
  reads, and OS_Find opens). This covers games with their own "insert
  disc 2" screen that look for a file of disc 2 when the player carries
  on. Only the game's own discs count; the save disc is never swapped out.*/
static uint8_t *swap_image[ABOX_MAX_DISCS + 1];
static size_t swap_size[ABOX_MAX_DISCS + 1];
static char swap_path[ABOX_MAX_DISCS + 1][ABOX_PATH_MAX];

static const uint8_t *swap_disc(int k, size_t *size)
{
	if (strcmp(swap_path[k], abox_discs.path[k]))
	{
		FILE *f;
		long len;
		free(swap_image[k]);
		swap_image[k] = NULL;
		swap_size[k] = 0;
		snprintf(swap_path[k], ABOX_PATH_MAX, "%s", abox_discs.path[k]);
		if ((f = fopen(abox_discs.path[k], "rb")))
		{
			fseek(f, 0, SEEK_END);
			len = ftell(f);
			fseek(f, 0, SEEK_SET);
			if (len > 0 && len <= 8 * 1024 * 1024 && (swap_image[k] = malloc(len)))
			{
				swap_size[k] = fread(swap_image[k], 1, len, f);
				{
					size_t l = strlen(abox_discs.path[k]);
					if (l > 4 && !strcasecmp(abox_discs.path[k] + l - 4, ".jfd"))
					{
						size_t as = 0;
						uint8_t *adf = abox_jfd_to_adf(swap_image[k], swap_size[k], &as);
						free(swap_image[k]);
						swap_image[k] = adf;
						swap_size[k] = adf ? as : 0;
					}
				}
			}
			fclose(f);
		}
	}
	*size = swap_size[k];
	return swap_image[k];
}

/*Is the file on disc k? Tried from the root, and inside each folder of
  the root for names relative to an application's folder.*/
static int on_disc(int k, const char *path, int from_root)
{
	size_t size;
	const uint8_t *d = swap_disc(k, &size);
	char names[48][11], full[600];
	int n, c;
	if (!d)
		return 0;
	if (abox_adf_path_exists(d, size, path) > 0)
		return 1;
	if (from_root)
		return 0;
	n = abox_adf_root_names(d, size, names, 48);
	for (c = 0; c < n; c++)
	{
		snprintf(full, sizeof(full), "%s.%s", names[c], path);
		if (abox_adf_path_exists(d, size, full) > 0)
			return 1;
	}
	return 0;
}

int abox_log_swi_now; /*test scripts (ABOX_LOG_SWI): from the first level load on*/

void abox_disc_file_wanted(const char *name)
{
	char path[128];
	const char *p = name, *dollar;
	int own, k, from_root = 0, found = -1;
	static int log = -1;

	if (log < 0)
		log = getenv("ABOX_LOG_FILES") != NULL;
	if (log)
		fprintf(stderr, "abox: file %s\n", name);
	{
		/*test scripts: ABOX_LOG_SWI logs SWIs from the first file whose
		  name holds ABOX_LOG_SWI_AFTER (default "Level1")*/
		const char *after = getenv("ABOX_LOG_SWI_AFTER");
		if (strstr(name, after ? after : "Level1"))
			abox_log_swi_now = 1;
	}
	own = abox_discs.game_count > 0 ? abox_discs.game_count : abox_discs.count - 1;
	if (own < 2 || !abox_insert_disc_hook || abox_discs.current >= own)
		return;
	/*"ADFS::0.$.Data.L2", ":0.$.L2", "$.L2": from the root;
	  "<Game$Dir>.L2", "Data.L2": relative, so tried in each root folder*/
	while (*name == ' ' || *name == '"')
		name++;
	p = name;
	if (!strncasecmp(name, "hostfs:", 7) || !strncasecmp(name, "resources:", 10) || strstr(name, "Wimp$"))
		return;
	{
		/*"WindowManager:Sprites", "System:Modules.X": a path variable of
		  RISC OS's own, not the floppy (Pandora's Box: the Wimp looking
		  for its sprites put disc 2 in before the game could start). Only
		  "adfs:" or a bare ":0"/":Disc" name the floppy*/
		size_t w = strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_$");
		if (w > 0 && name[w] == ':' && !(w == 4 && !strncasecmp(name, "adfs", 4)))
			return;
	}
	if ((dollar = strstr(p, "$.")))
	{
		p = dollar + 2;
		from_root = 1;
	}
	else
	{
		const char *colon = strrchr(p, ':');
		if (colon)
			p = colon + 1;
		if (*p == '<')
		{
			const char *close = strchr(p, '>');
			if (!close)
				return;
			p = close + 1;
			if (*p == '.')
				p++;
		}
		while (*p == '@' || *p == '^' || *p == '.')
			p++;
	}
	/*the name ends at a space ("*Load name 9600" passes the whole tail)*/
	snprintf(path, sizeof(path), "%.*s", (int)strcspn(p, " \""), p);
	if (!path[0])
		return;
	if (on_disc(abox_discs.current, path, from_root))
		return;
	for (k = 0; k < own; k++)
		if (k != abox_discs.current && on_disc(k, path, from_root))
		{
			if (found >= 0)
				return; /*on more than one other disc: leave it to the player*/
			found = k;
		}
	if (found < 0)
		return;
	abox_discs.current = found;
	abox_insert_disc_hook(abox_discs.path[found]);
	disc_inserted();
	fprintf(stderr, "abox: game looked for %s: disc %d put in\n", name, found + 1);
}

/*A game said it needs more memory or a screen mode this machine hasn't
  got: start it again on a bigger one, once, in its first five minutes,
  unless the player chose the machine. The quit waits 2 s so the message
  is seen.*/


void abox_game_error(const char *text)
{
	const char *bigger;
	char msg[160];
	const abox_profile_t *p;
	fprintf(stderr, "abox: game error: %s (machine %s %dK, retry %s)\n", text, abox_machine_running, abox_machine_running_kb, abox_machine_retry_allowed ? "allowed" : "off");
	/*"File 'System:modules.ABCLib' not found": a module from the RISC OS
	  System resources the player hasn't added. Said in the game, and the
	  library explains how to add it when the game ends.*/
	{
		const char *m = NULL;
		size_t at;
		for (at = 0; text[at] && !m; at++)
			if (!strncasecmp(text + at, "System:modules.", 15))
				m = text + at;
		if (m && !abox_missing_module[0])
		{
			size_t n = strcspn(m + 15, "' \"");
			if (n > 0 && n < sizeof(abox_missing_module))
			{
				snprintf(abox_missing_module, sizeof(abox_missing_module), "%.*s", (int)n, m + 15);
				snprintf(msg, sizeof(msg), "THIS GAME NEEDS %s FROM THE RISC OS !SYSTEM: QUIT TO SEE HOW TO ADD IT", abox_missing_module);
				abox_toast_ms(msg, 8000);
			}
		}
		/*"File 'Standard' not found": the game asked !PlayIt for its
		  standard sound driver (<PlayIt$Path>Standard), and !PlayIt isn't
		  added*/
		if (!m && !abox_missing_module[0] && strstr(text, "'Standard' not found") &&
		    !abox_system_module_present("!PlayIt"))
		{
			snprintf(abox_missing_module, sizeof(abox_missing_module), "!PlayIt");
			abox_toast_ms("THIS GAME NEEDS !PLAYIT FOR ITS SOUNDS: QUIT TO SEE HOW TO ADD IT", 8000);
			fprintf(stderr, "abox: game needs !PlayIt\n");
		}
		/*"!65host cannot be found": a BBC Micro game run through Acorn's
		  6502 emulator, which isn't added (BBCGames)*/
		char low[160];
		size_t k;
		for (k = 0; text[k] && k < sizeof(low) - 1; k++)
			low[k] = (char)tolower((unsigned char)text[k]);
		low[k] = 0;
		if (!abox_missing_module[0] && strstr(low, "65host cannot be found") &&
		    !abox_system_module_present("!65Host"))
		{
			snprintf(abox_missing_module, sizeof(abox_missing_module), "!65Host");
			abox_toast_ms("THIS BBC MICRO GAME NEEDS ACORN'S !65HOST: QUIT TO SEE HOW TO ADD IT", 8000);
			fprintf(stderr, "abox: game needs !65Host\n");
		}
	}
	if (!abox_machine_retry_allowed || abox_machine_retry[0] || SDL_GetTicks() - game_started_ms > 5 * 60 * 1000)
		return;
	bigger = abox_bigger_machine_for(text, abox_machine_running, abox_machine_running_kb, abox_machine_running_ro3);
	if (!bigger || !strcmp(bigger, abox_machine_running) || !(p = abox_profile_find(bigger)))
		return;
	snprintf(abox_machine_retry, sizeof(abox_machine_retry), "%s", bigger);
	snprintf(msg, sizeof(msg), "This game needs a bigger machine: starting it again on the %s", p->label);
	abox_toast_ms(msg, 4000);
	machine_retry_quit_at = poll_count + 200;
	fprintf(stderr, "abox: restarting on %s\n", bigger);
}

/*"Find manually...": the disc images in the folder the game came from,
  for discs the library couldn't match to this game. Shown a screenful at
  a time.*/
#define FIND_MAX 256
#define FIND_PAGE 12
#define HELP_PAGE 16 /*instruction lines shown at once*/
static int help_offset;
static char find_names[FIND_MAX][96];
static int find_count, find_offset;

static int find_cmp(const void *a, const void *b) { return SDL_strcasecmp((const char *)a, (const char *)b); }

static void find_scan(void)
{
	DIR *d = abox_discs.source_dir[0] ? opendir(abox_discs.source_dir) : NULL;
	struct dirent *e;
	find_count = 0;
	if (!d)
		return;
	while ((e = readdir(d)) != NULL && find_count < FIND_MAX)
	{
		size_t l = strlen(e->d_name);
		if (e->d_name[0] == '.' || l >= sizeof(find_names[0]) ||
		    (!abox_is_game_file(e->d_name) && !abox_is_zip_file(e->d_name)))
			continue;
		memcpy(find_names[find_count++], e->d_name, l + 1);
	}
	closedir(d);
	qsort(find_names, (size_t)find_count, sizeof(find_names[0]), find_cmp);
}

/*Is this name the disc now in the drive (the copy is named after it)?*/
static int find_is_current(int k)
{
	const char *cur = abox_discs.path[abox_discs.current], *base = cur + strlen(cur);
	while (base > cur && base[-1] != '/' && base[-1] != '\\')
		base--;
	return !strcmp(base, find_names[k]);
}

/*The items on the current page*/
static int page_items(int *ids)
{
	int n = 0, i;
	switch (abox_overlay.menu_page)
	{
		case PAGE_SETTINGS: /*Controls: which layout, the buttons, the sticks*/
		ids[n++] = MI_BACK;
		ids[n++] = MI_PADLAYOUTS;
		if (!abox_settings.pad_layouts)
		{
			/*only the emulated joystick is left to choose*/
			ids[n++] = MI_CONTROLLER;
			ids[n++] = MI_PADNOTE;
			break;
		}
		ids[n++] = MI_LAYOUT;
		ids[n++] = MI_GUIDE;
		ids[n++] = MI_CONTROLLER;
		ids[n++] = MI_STICK;
		ids[n++] = MI_STYLE;
		ids[n++] = MI_MOUSE;
		if (abox_layout_choice.current != ABOX_LAYOUT_OWN)
			ids[n++] = MI_NOTE;
		break;
		case PAGE_PICTURE: /*how the game looks*/
		ids[n++] = MI_BACK;
		ids[n++] = MI_FULLSCREEN;
		if (!fullscreen)
			ids[n++] = MI_FRAME;
		ids[n++] = MI_SCREEN;
		ids[n++] = MI_SHADER;
		ids[n++] = MI_BEZEL;
		ids[n++] = MI_BEZEL_PICK;
		ids[n++] = MI_SMOOTH;
		ids[n++] = MI_VSYNC;
		ids[n++] = MI_MONITOR;
		ids[n++] = MI_PICTURE_SAVE;
		break;
		case PAGE_HELP: /*the game's own instructions, a page at a time*/
		ids[n++] = MI_BACK;
		if (help_offset > 0)
			ids[n++] = MI_HELP_PREV;
		for (i = help_offset; i < abox_help_count && i < help_offset + HELP_PAGE; i++)
			ids[n++] = MI_HELPLINE + (i - help_offset);
		if (help_offset + HELP_PAGE < abox_help_count)
			ids[n++] = MI_HELP_NEXT;
		break;
		case PAGE_GUIDE:
		ids[n++] = MI_BACK;
		for (i = 0; i < guide_lines; i++)
			ids[n++] = MI_LINE + i;
		break;
		case PAGE_ABOUT: /*what the game database knows about this copy*/
		ids[n++] = MI_BACK;
		for (i = 0; i < ABOX_COPY_LINES && abox_copy_about[i][0]; i++)
			ids[n++] = MI_ABOUTLINE + i;
		break;
		case PAGE_DISCS:
		ids[n++] = MI_BACK;
		for (i = 0; i < abox_discs.count && i <= ABOX_MAX_DISCS; i++)
			ids[n++] = MI_DISCITEM + i;
		if (abox_discs.source_dir[0])
			ids[n++] = MI_DISCFIND;
		break;
		case PAGE_FIND:
		ids[n++] = MI_BACK;
		if (find_offset > 0)
			ids[n++] = MI_FIND_PREV;
		for (i = find_offset; i < find_count && i < find_offset + FIND_PAGE; i++)
			ids[n++] = MI_FINDITEM + i;
		if (find_offset + FIND_PAGE < find_count)
			ids[n++] = MI_FIND_NEXT;
		break;
		default:
		/*playing the game, then settings (submenus), then stopping*/
		ids[n++] = MI_RESUME;
		if (abox_discs.count > 1) /*game discs and the save disc*/
			ids[n++] = MI_DISC;
		ids[n++] = MI_KEYBOARD;
		ids[n++] = MI_PADSETTINGS;
		ids[n++] = MI_PICTURE;
		ids[n++] = MI_FASTLOAD;
		ids[n++] = MI_STATE_SAVE;
		ids[n++] = MI_STATE_LOAD;
		/*(the expansion card is a Game settings choice in the library: it
		  only changes when the game next starts)*/
		if (abox_help_count > 0)
			ids[n++] = MI_HELP;
		if (abox_copy_about[0][0])
			ids[n++] = MI_ABOUT;
		ids[n++] = MI_RESET;
		ids[n++] = MI_QUIT;
		break;
	}
	return n;
}

static int item_at(int i)
{
	int ids[64], n = page_items(ids);
	return i >= 0 && i < n ? ids[i] : -1;
}

/*The page a page was opened from (for drawing it beside), or -1*/
int abox_menu_parent(void)
{
	switch (abox_overlay.menu_page)
	{
		case PAGE_SETTINGS: case PAGE_PICTURE: case PAGE_DISCS: case PAGE_ABOUT: case PAGE_HELP:
		return PAGE_MAIN;
		case PAGE_GUIDE: return PAGE_SETTINGS;
		case PAGE_FIND:  return PAGE_DISCS;
	}
	return -1;
}

/*Where the item that opened the current page is on that page*/
int abox_menu_parent_sel(void)
{
	int opener = abox_overlay.menu_page == PAGE_SETTINGS ? MI_PADSETTINGS : abox_overlay.menu_page == PAGE_PICTURE ? MI_PICTURE
		   : abox_overlay.menu_page == PAGE_DISCS ? MI_DISC : abox_overlay.menu_page == PAGE_ABOUT ? MI_ABOUT
		   : abox_overlay.menu_page == PAGE_HELP ? MI_HELP : abox_overlay.menu_page == PAGE_GUIDE ? MI_GUIDE : MI_DISCFIND;
	int page = abox_overlay.menu_page, ids[64], n, k, sel = 0;
	abox_overlay.menu_page = abox_menu_parent();
	n = page_items(ids);
	for (k = 0; k < n; k++)
		if (ids[k] == opener)
			sel = k;
	abox_overlay.menu_page = page;
	return sel;
}

int abox_menu_count(void)
{
	int ids[64];
	return page_items(ids);
}

int abox_menu_item(int i) { return item_at(i); }

int abox_menu_selectable(int i)
{
	int id = item_at(i);
	if (id >= MI_LINE && id < MI_DISCITEM)
		return id - MI_LINE < guide_lines && guide_button[id - MI_LINE] >= 0; /*a button you can change*/
	return id >= 0 && id != MI_NOTE && id != MI_PADNOTE &&
	       (id < MI_LINE || (id >= MI_DISCITEM && id < MI_ABOUTLINE) || id >= MI_FINDITEM);
}

int abox_menu_dim(int i)
{
	return item_at(i) == MI_NOTE || item_at(i) == MI_PADNOTE || (item_at(i) >= MI_ABOUTLINE && item_at(i) < MI_HELPLINE);
}

int abox_menu_submenu(int i)
{
	int id = item_at(i);
	return id == MI_PADSETTINGS || id == MI_PICTURE || id == MI_GUIDE || id == MI_ABOUT || id == MI_DISC || id == MI_DISCFIND || id == MI_HELP;
}

/*a dotted line under this item, between groups (RISC OS menus have these)*/
int abox_menu_separator(int i)
{
	int id = item_at(i), next = item_at(i + 1);
	if (next < 0)
		return 0;
	if (id == MI_BACK)
		return 1;
	if (abox_overlay.menu_page == PAGE_MAIN)
		return id == MI_KEYBOARD || id == MI_FASTLOAD;
	if (abox_overlay.menu_page == PAGE_SETTINGS)
		return id == MI_PADLAYOUTS || id == MI_GUIDE || id == MI_MOUSE;
	return 0;
}

const char *abox_menu_title(void)
{
	static char title[96];
	if (abox_overlay.menu_page == PAGE_SETTINGS)
		return "Controls";
	if (abox_overlay.menu_page == PAGE_PICTURE)
		return "Picture";
	if (abox_overlay.menu_page == PAGE_DISCS)
		return "Disc drive";
	if (abox_overlay.menu_page == PAGE_FIND)
		return "Find a disc in the game's folder";
	if (abox_overlay.menu_page == PAGE_ABOUT)
		return "About this copy";
	if (abox_overlay.menu_page == PAGE_HELP)
	{
		snprintf(title, sizeof(title), "Instructions (%.40s)", abox_help_file);
		return title;
	}
	if (abox_overlay.menu_page == PAGE_GUIDE)
	{
		snprintf(title, sizeof(title), "Buttons: %.60s", abox_layout_choice.game_title[0] ? abox_layout_choice.game_title : "this game");
		return title;
	}
	/*the main page is the game's own menu: its name on top*/
	if (abox_layout_choice.game_title[0])
	{
		snprintf(title, sizeof(title), "%.60s", abox_layout_choice.game_title);
		return title;
	}
	return ABOX_NAME;
}

const char *abox_osk_help(int wide)
{
	static char help[96];
	if (abox_overlay.kb_assign)
	{
		snprintf(help, sizeof(help), "Key for %s:  A choose  B cancel", pad_short[(abox_overlay.kb_assign - 1) % ABOX_PAD_COUNT]);
		return help;
	}
	return wide ? "D-pad move  A press  X shift  Y ctrl  LB bksp  RB space  B close" : "A press  X shift  Y ctrl  B close";
}

const char *abox_menu_help(void)
{
	if (abox_overlay.menu_by_desk)
		switch (abox_overlay.menu_page)
		{
			case PAGE_SETTINGS:
			case PAGE_PICTURE:  return "Up/Down choose \xb7 Return select \xb7 Left/Right change \xb7 Esc back";
			case PAGE_DISCS:    return "Return put in the drive \xb7 Esc back";
			case PAGE_FIND:     return "Return put in the drive \xb7 Esc back";
			case PAGE_ABOUT:    return "Esc back";
			case PAGE_HELP:     return "Return on More or Earlier turns the page \xb7 Esc back";
			case PAGE_GUIDE:    return "Return pick a key \xb7 Esc back";
			default:            return "Up/Down choose \xb7 Return select \xb7 Left/Right change \xb7 Esc resume";
		}
	switch (abox_overlay.menu_page)
	{
		case PAGE_SETTINGS:
		case PAGE_PICTURE:  return "Up/Down choose \xb7 A select \xb7 Left/Right change \xb7 B back";
		case PAGE_DISCS:    return "A put in the drive \xb7 B back";
		case PAGE_FIND:     return "A put in the drive \xb7 B back";
		case PAGE_ABOUT:    return "B back";
		case PAGE_HELP:     return "A on More or Earlier turns the page \xb7 B back";
		case PAGE_GUIDE:    return "A pick a key \xb7 Left/Right other choices \xb7 B back";
		default:            return "Up/Down choose \xb7 A select \xb7 Left/Right change \xb7 B resume";
	}
}

static int layouts_available(void)
{
	int k, n = 0;
	for (k = 0; k < ABOX_LAYOUT_COUNT; k++)
		n += abox_layout_choice.have[k] != 0;
	return n;
}

void abox_menu_label(int i, char *out, size_t size)
{
	int item = item_at(i);
	switch (item)
	{
		case MI_RESUME:     snprintf(out, size, "Resume"); break;
		case MI_LAYOUT:
		snprintf(out, size, layouts_available() > 1 ? "Layout: < %s >" : "Layout: %s",
			 layout_names[abox_layout_choice.current % ABOX_LAYOUT_COUNT]);
		break;
		case MI_GUIDE:      snprintf(out, size, "Buttons: see and change"); break;
		case MI_PICTURE:
		{
			/*"Picture: 4:3, Archimedes CRT"*/
			char name[ABOX_SHADER_NAME_MAX];
			snprintf(name, sizeof(name), "%s", abox_settings.shader[0] ? abox_settings.shader : "sharp pixels");
			if (strlen(name) > 7 && !SDL_strcasecmp(name + strlen(name) - 7, ".slangp"))
				name[strlen(name) - 7] = 0;
			snprintf(out, size, "Picture: %s, %.24s", screen_short[abox_settings.screen % ABOX_SCREEN_COUNT], name);
			break;
		}
		case MI_DISC:
		{
			char name[48];
			disc_name(abox_discs.current, name, sizeof(name));
			snprintf(out, size, "%s in the drive", name);
			break;
		}
		case MI_SCREEN:     snprintf(out, size, "Screen: < %s >", screen_short[abox_settings.screen % ABOX_SCREEN_COUNT]); break;
		case MI_FULLSCREEN: snprintf(out, size, "Fullscreen: < %s >", fullscreen ? "On" : "Off"); break;
		case MI_FRAME:      snprintf(out, size, "Window frame: < %s >", abox_settings.borderless ? "Off" : "On"); break;
		case MI_MONITOR:
		{
			int n = SDL_GetNumVideoDisplays();
			if (abox_settings.monitor < 0 || abox_settings.monitor >= n)
				snprintf(out, size, "Monitor: < Automatic >");
			else
			{
				const char *name = SDL_GetDisplayName(abox_settings.monitor);
				snprintf(out, size, "Monitor: < %d%s%.20s >", abox_settings.monitor + 1, name ? " " : "", name ? name : "");
			}
			break;
		}
		case MI_SMOOTH:     snprintf(out, size, "Smoothing: < %s >", abox_settings.smoothing ? "On" : "Off"); break;
		case MI_VSYNC:      snprintf(out, size, "No tearing (vsync): < %s >", abox_settings.vsync ? "On" : "Off"); break;
		case MI_PICTURE_SAVE: snprintf(out, size, "Take library picture"); break;
		case MI_BEZEL:      snprintf(out, size, "Bezel: < %s >", abox_settings.bezel_on ? "On" : "Off"); break;
		case MI_BEZEL_PICK:
		{
			char name[96];
			snprintf(name, sizeof(name), "%s", abox_settings.bezel[0] ? abox_settings.bezel : "None");
			if (strlen(name) > 4 && !SDL_strcasecmp(name + strlen(name) - 4, ".png"))
				name[strlen(name) - 4] = 0;
			snprintf(out, size, "Bezel picture: < %.24s >", name);
			break;
		}
		case MI_SHADER:
		{
			char name[ABOX_SHADER_NAME_MAX];
			const char *s = shader_pick_pending ? shader_pick : abox_settings.shader;
			snprintf(name, sizeof(name), "%s", s[0] ? s : "None");
			if (strlen(name) > 7 && !SDL_strcasecmp(name + strlen(name) - 7, ".slangp"))
				name[strlen(name) - 7] = 0;
			snprintf(out, size, "Shader: < %.24s >", name);
			break;
		}
		case MI_FASTLOAD:   snprintf(out, size, "Fast loading\t< %s >", abox_game_fast_mode == ABOX_FAST_OFF ? "Off"
					 : abox_game_fast_mode == ABOX_FAST_STARTUP ? "Start-up only" : "Always"); break;
		case MI_CARD:
		{
			/*the saved choice for this game; the fitted one changes when the game next starts*/
			char choice[32] = "";
			int i;
			abox_game_setting_get(abox_current_game_id, "card", choice, sizeof(choice));
			i = abox_card_find(choice);
			snprintf(out, size, "Expansion card: < %.30s >%s", !choice[0] ? "Automatic" : !strcmp(choice, "none") ? "None"
				 : i >= 0 ? abox_card_label(i) : choice,
				 strcmp(choice[0] ? choice : "auto", abox_card[0] ? abox_card : "none") && (choice[0] || abox_card[0]) ? " (next start)" : "");
			break;
		}
		case MI_PADSETTINGS:
		{
			/*"Controls: own layout (manual)": which layout is in use*/
			static const char *const short_names[ABOX_LAYOUT_COUNT] = { "your own layout", "own layout", "standard layout",
										   "point and click", "mouse steering" };
			int k = abox_layout_choice.current % ABOX_LAYOUT_COUNT;
			const char *from = !strcmp(abox_layout_choice.status, "from-manual") ? " (manual)"
					   : !strcmp(abox_layout_choice.status, "tested") ? " (tested)"
					   : !strcmp(abox_layout_choice.status, "from-reference") ? " (published)" : "";
			if (!abox_settings.pad_layouts)
				snprintf(out, size, "Controls: keyboard and mouse");
			else
				snprintf(out, size, "Controls: %s%s", short_names[k], k == 1 ? from : "");
			break;
		}
		case MI_ABOUT:      snprintf(out, size, "About this copy"); break;
		case MI_HELP:       snprintf(out, size, "Instructions"); break;
		case MI_STATE_SAVE: snprintf(out, size, "Save state: < Slot %d >", abox_state_slot); break;
		case MI_STATE_LOAD:
		{
			char path[ABOX_PATH_MAX], rel[ABOX_PATH_MAX];
			struct stat st;
			snprintf(rel, sizeof(rel), "states/%s-%d.state", abox_current_game_id[0] ? abox_current_game_id : "machine", abox_state_slot);
			abox_user_path(path, sizeof(path), rel);
			if (!stat(path, &st))
			{
				char when[32];
				strftime(when, sizeof(when), "%d %b %H:%M", localtime(&st.st_mtime));
				snprintf(out, size, "Load state: < Slot %d >\t%s", abox_state_slot, when);
			}
			else
				snprintf(out, size, "Load state: < Slot %d >\tempty", abox_state_slot);
			break;
		}
		case MI_HELP_PREV:  snprintf(out, size, "^ Earlier"); break;
		case MI_HELP_NEXT:  snprintf(out, size, "v More (lines %d-%d of %d)", help_offset + 1,
					     help_offset + HELP_PAGE < abox_help_count ? help_offset + HELP_PAGE : abox_help_count, abox_help_count); break;
		case MI_KEYBOARD:   snprintf(out, size, "On-screen keyboard"); break;
		case MI_RESET:      snprintf(out, size, "Reset the machine"); break;
		case MI_QUIT:       snprintf(out, size, abox_launch_mode == ABOX_LAUNCH_LIBRARY ? "Back to the library" : "Quit game"); break;
		case MI_BACK:       snprintf(out, size, "< Back"); break;
		case MI_CONTROLLER: snprintf(out, size, "Controller acts as: < %s >", mode_short[abox_controls.mode % ABOX_CTRL_MODE_COUNT]); break;
		case MI_MOUSE:      snprintf(out, size, "Mouse speed: < %d >", abox_controls.mouse_speed); break;
		case MI_STICK:      snprintf(out, size, "Stick that moves the mouse: < %s >", abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT ? "Left"
					 : abox_controls.mouse_stick == ABOX_MOUSE_STICK_NONE ? "None" : "Right"); break;
		case MI_STYLE:      snprintf(out, size, "Stick works as: < %s >", abox_controls.mouse_style == ABOX_MOUSE_STYLE_STEER
					 ? "Steering (springs back)" : "Pointer"); break;
		case MI_NOTE:       snprintf(out, size, "(Changing these makes your own layout)"); break;
		case MI_PADLAYOUTS: snprintf(out, size, "Controller layouts: < %s > (all games)", abox_settings.pad_layouts ? "On" : "Off"); break;
		case MI_PADNOTE:    snprintf(out, size, abox_controls.mode == ABOX_CTRL_KEYS
					 ? "(Off: play with keyboard and mouse)" : "(Off: the controller is only the joystick)"); break;
		default:
		if (item >= MI_HELPLINE && item < MI_FINDITEM && help_offset + (item - MI_HELPLINE) < abox_help_count)
			snprintf(out, size, "%s", abox_help_text[help_offset + (item - MI_HELPLINE)]);
		else if (item >= MI_ABOUTLINE && item - MI_ABOUTLINE < ABOX_COPY_LINES)
			snprintf(out, size, "%s", abox_copy_about[item - MI_ABOUTLINE]);
		else if (item >= MI_DISCITEM && item - MI_DISCITEM < abox_discs.count)
		{
			int k = item - MI_DISCITEM;
			const char *path = abox_discs.path[k], *base = path + strlen(path);
			while (base > path && base[-1] != '/' && base[-1] != '\\')
				base--;
			/*as in the signed-off design: "Disc 2 · name", with "in drive" on
			  the right of the one in the drive*/
			const char *in = k == abox_discs.current ? "\tin drive" : "";
			if (k >= game_discs())
				snprintf(out, size, "Save disc (blank, for games that save)%s", in);
			else if (abox_discs.found[k])
				snprintf(out, size, "Found \xb7 %.40s%s", base, in);
			else if (abox_discs.game_count > 0 && k >= abox_discs.game_count)
				snprintf(out, size, "Add-on \xb7 %.38s%s", abox_discs.addon_name[k][0] ? abox_discs.addon_name[k] : base, in);
			else
				snprintf(out, size, "Disc %d \xb7 %.44s%s", k + 1, base, in);
		}
		else if (item >= MI_FINDITEM && item - MI_FINDITEM < find_count)
			snprintf(out, size, "%s %.56s", find_is_current(item - MI_FINDITEM) ? ">" : " ", find_names[item - MI_FINDITEM]);
		else if (item == MI_DISCFIND)
			snprintf(out, size, "Find manually...");
		else if (item == MI_FIND_PREV)
			snprintf(out, size, "  ^ Earlier ones");
		else if (item == MI_FIND_NEXT)
			snprintf(out, size, "  v More (%d of %d shown)", find_offset + FIND_PAGE, find_count);
		else if (item >= MI_LINE && item - MI_LINE < guide_lines)
			snprintf(out, size, "%s", guide[item - MI_LINE]);
		else
			out[0] = 0;
	}
}

static void open_page(int page)
{
	if (page == PAGE_GUIDE)
		build_guide();
	abox_overlay.menu_page = page;
	abox_overlay.menu_sel = 0;
}

/*Changes made in the menu become this game's own layout*/
static void save_game_controls(void)
{
	abox_controls_save(&abox_controls, abox_current_game_id[0] ? abox_current_game_id : NULL);
	if (abox_current_game_id[0])
	{
		if (abox_layout_choice.current != ABOX_LAYOUT_OWN)
			abox_toast("Saved as your own layout for this game");
		abox_layout_choice.layout[ABOX_LAYOUT_OWN] = abox_controls;
		abox_layout_choice.have[ABOX_LAYOUT_OWN] = 1;
		abox_layout_choice.current = ABOX_LAYOUT_OWN;
	}
}

/*dir: -1 left, +1 right, 0 activate (A)*/
static void menu_change(int i, int dir)
{
	int n, item = item_at(i);

	switch (item)
	{
		case MI_RESUME:
		if (!dir)
			abox_overlay.menu_open = 0;
		break;
		case MI_BACK:
		if (!dir)
		{
			int back_to = abox_overlay.menu_page == PAGE_SETTINGS ? MI_PADSETTINGS
				    : abox_overlay.menu_page == PAGE_PICTURE ? MI_PICTURE
				    : abox_overlay.menu_page == PAGE_DISCS ? MI_DISC
				    : abox_overlay.menu_page == PAGE_FIND ? MI_DISCFIND
				    : abox_overlay.menu_page == PAGE_ABOUT ? MI_ABOUT
				    : abox_overlay.menu_page == PAGE_HELP ? MI_HELP : MI_GUIDE, k, ids[64], cnt;
			/*the button guide is inside Controls*/
			open_page(abox_overlay.menu_page == PAGE_GUIDE ? PAGE_SETTINGS
				  : abox_overlay.menu_page == PAGE_FIND ? PAGE_DISCS : PAGE_MAIN);
			cnt = page_items(ids);
			for (k = 0; k < cnt; k++)
				if (ids[k] == back_to)
					abox_overlay.menu_sel = k;
		}
		break;
		case MI_GUIDE:
		if (!dir)
			open_page(PAGE_GUIDE);
		break;
		case MI_PADSETTINGS:
		if (!dir)
			open_page(PAGE_SETTINGS);
		break;
		case MI_PICTURE:
		if (!dir)
			open_page(PAGE_PICTURE);
		break;
		case MI_ABOUT:
		if (!dir)
			open_page(PAGE_ABOUT);
		break;
		case MI_LAYOUT:
		{
			/*Switch between the layouts this game has; the one picked is
			  used for the game from now on*/
			static const char *const names[ABOX_LAYOUT_COUNT] = { "your own", "the layout made for this game", "the standard",
									      "the point and click", "the mouse steering" };
			int k, next = abox_layout_choice.current;
			if (!dir)
				dir = 1;
			for (k = 0; k < ABOX_LAYOUT_COUNT; k++)
			{
				next = (next + (dir < 0 ? ABOX_LAYOUT_COUNT - 1 : 1)) % ABOX_LAYOUT_COUNT;
				if (abox_layout_choice.have[next])
					break;
			}
			if (next == abox_layout_choice.current || !abox_layout_choice.have[next])
				break;
			abox_layout_choice.current = next;
			abox_controls = abox_layout_choice.layout[next];
			abox_pad_apply_controls();
			if (abox_current_game_id[0])
			{
				/*Remember the choice: the automatic order (own, database,
				  standard) gives the database's when there's no own file;
				  standard over the database's needs saving as the game's*/
				if (next == ABOX_LAYOUT_OWN || next >= ABOX_LAYOUT_POINTCLICK ||
				    (next == ABOX_LAYOUT_STANDARD && abox_layout_choice.have[ABOX_LAYOUT_DATABASE]))
					abox_controls_save(&abox_controls, abox_current_game_id);
				else
					abox_controls_delete(abox_current_game_id);
			}
			{
				char msg[96];
				snprintf(msg, sizeof(msg), "Using %s layout", names[next]);
				abox_toast(msg);
			}
			break;
		}
		case MI_DISC:
		if (!dir)
		{
			open_page(PAGE_DISCS);
			abox_overlay.menu_sel = abox_discs.current + 1;
			break;
		}
		if (abox_discs.count > 1)
		{
			char msg[96];
			abox_discs.current = (abox_discs.current + (dir < 0 ? abox_discs.count - 1 : 1)) % abox_discs.count;
			if (abox_insert_disc_hook)
				abox_insert_disc_hook(abox_discs.path[abox_discs.current]);
			(void)msg;
			disc_inserted();
		}
		break;
		case MI_SCREEN:
		abox_settings.screen = (abox_settings.screen + (dir < 0 ? ABOX_SCREEN_COUNT - 1 : 1)) % ABOX_SCREEN_COUNT;
		video_fullscreen_scale = abox_settings.screen;
		abox_settings_save(&abox_settings);
		break;
		case MI_FULLSCREEN:
		abox_fullscreen_request = fullscreen ? ABOX_FS_LEAVE : ABOX_FS_ENTER;
		abox_settings.fullscreen = !fullscreen;
		abox_settings_save(&abox_settings);
		break;
		case MI_MONITOR:
		n = SDL_GetNumVideoDisplays();
		if (n < 1)
			n = 1;
		/*cycle: automatic, 1 .. n*/
		abox_settings.monitor += dir < 0 ? -1 : 1;
		if (abox_settings.monitor >= n)
			abox_settings.monitor = -1;
		if (abox_settings.monitor < -1)
			abox_settings.monitor = n - 1;
		abox_settings_save(&abox_settings);
		if (fullscreen)
			abox_fullscreen_request = ABOX_FS_MOVE;
		break;
		case MI_SHADER:
		{
			/*None, then each preset in the shaders folder*/
			static char names[ABOX_MAX_SHADERS][ABOX_SHADER_NAME_MAX];
			char folder[ABOX_PATH_MAX];
			int count, cur = -1, c;
			abox_shader_folder(folder, sizeof(folder));
			count = abox_shader_list(folder, names, ABOX_MAX_SHADERS);
			for (c = 0; c < count; c++)
				if (!strcmp(names[c], shader_pick_pending ? shader_pick : abox_settings.shader))
					cur = c;
			cur += dir < 0 ? -1 : 1;
			if (cur >= count)
				cur = -1;
			if (cur < -1)
				cur = count - 1;
			/*Stepping through the list only shows the names: the one you stop
			  on is loaded 0.6 s later. Loading each one on the way (a CRT
			  preset takes a few seconds to build) made getting back to None
			  take ages.*/
			snprintf(shader_pick, sizeof(shader_pick), "%s", cur >= 0 ? names[cur] : "");
			shader_pick_pending = 1;
			shader_pick_at = SDL_GetTicks();
			break;
		}
		case MI_BEZEL:
		abox_settings.bezel_on = !abox_settings.bezel_on;
		if (abox_settings.bezel_on)
		{
			static char names[ABOX_MAX_BEZELS][96];
			int count = abox_bezel_list(names, ABOX_MAX_BEZELS), c, have = 0;
			for (c = 0; c < count; c++)
				have = have || !strcmp(names[c], abox_settings.bezel);
			if (!count)
			{
				abox_settings.bezel_on = 0;
				abox_toast("No bezels yet: put PNG pictures in the bezels folder");
			}
			else if (!have)
				memcpy(abox_settings.bezel, names[0], sizeof(abox_settings.bezel));
		}
		abox_settings_save(&abox_settings);
		break;
		case MI_BEZEL_PICK:
		{
			/*each picture in the bezels folder; choosing one turns bezels on*/
			static char names[ABOX_MAX_BEZELS][96];
			int count = abox_bezel_list(names, ABOX_MAX_BEZELS), cur = -1, c;
			if (!count)
			{
				abox_toast("No bezels yet: put PNG pictures in the bezels folder");
				break;
			}
			for (c = 0; c < count; c++)
				if (!strcmp(names[c], abox_settings.bezel))
					cur = c;
			cur += dir < 0 ? -1 : 1;
			if (cur >= count)
				cur = 0;
			if (cur < 0)
				cur = count - 1;
			memcpy(abox_settings.bezel, names[cur], sizeof(abox_settings.bezel));
			abox_settings.bezel_on = 1;
			abox_settings_save(&abox_settings);
			break;
		}
		case MI_PICTURE_SAVE:
		if (!dir)
		{
			/*the frame drawn after the menu closes*/
			abox_overlay.menu_open = 0;
			abox_picture_request = 2;
		}
		break;
		case MI_FRAME:
		abox_settings.borderless = !abox_settings.borderless;
		abox_settings_save(&abox_settings);
		abox_frame_request = 1;
		break;
		case MI_VSYNC:
		abox_settings.vsync = !abox_settings.vsync;
		abox_settings_save(&abox_settings);
		if (video_renderer_live_change(abox_settings.vsync, -1))
			arc_renderer_reset();
		break;
		case MI_SMOOTH:
		abox_settings.smoothing = !abox_settings.smoothing;
		video_linear_filtering = abox_settings.smoothing;
		abox_settings_save(&abox_settings);
		if (video_renderer_live_change(-1, abox_settings.smoothing))
			arc_renderer_reset();
		break;
		case MI_CONTROLLER:
		{
			int speed = abox_controls.mouse_speed, stick = abox_controls.mouse_stick;
			int m = (abox_controls.mode + (dir < 0 ? ABOX_CTRL_MODE_COUNT - 1 : 1)) % ABOX_CTRL_MODE_COUNT;
			abox_controls_defaults(&abox_controls, m);
			abox_controls.mouse_speed = speed;
			abox_controls.mouse_stick = stick;
			abox_pad_apply_controls();
			save_game_controls();
			break;
		}
		case MI_MOUSE:
		abox_controls.mouse_speed += dir < 0 ? -1 : 1;
		if (abox_controls.mouse_speed < 1) abox_controls.mouse_speed = 1;
		if (abox_controls.mouse_speed > 10) abox_controls.mouse_speed = 10;
		save_game_controls();
		break;
		case MI_STICK:
		abox_controls.mouse_stick = (abox_controls.mouse_stick + (dir < 0 ? 2 : 1)) % 3;
		save_game_controls();
		break;
		case MI_STYLE:
		abox_controls.mouse_style = !abox_controls.mouse_style;
		steer_x = steer_y = 0;
		save_game_controls();
		break;
		case MI_CARD:
		{
			/*Automatic, None, then each installed card*/
			char choice[32] = "";
			const char *opts[2 + 32];
			int n = 0, cur = 0, c;
			opts[n++] = "";
			opts[n++] = "none";
			for (c = 0; c < abox_card_count() && n < 2 + 32; c++)
				if (abox_card_installed(exname, c))
					opts[n++] = abox_card_id(c);
			abox_game_setting_get(abox_current_game_id, "card", choice, sizeof(choice));
			for (c = 0; c < n; c++)
				if (!strcmp(opts[c], choice))
					cur = c;
			cur = (cur + (dir < 0 ? n - 1 : 1)) % n;
			abox_game_setting_set(abox_current_game_id, "card", opts[cur][0] ? opts[cur] : NULL);
			break;
		}
		case MI_PADLAYOUTS:
		/*For every game: on, the controller follows each game's layout;
		  off, it's only the game's joystick (Arculator's own mapping)*/
		abox_settings.pad_layouts = !abox_settings.pad_layouts;
		abox_settings_save(&abox_settings);
		abox_pad_native_joysticks();
		abox_toast(abox_settings.pad_layouts ? "Controller layouts on, for all games"
			   : "Controller layouts off, for all games: keyboard, mouse and joystick only");
		break;
		case MI_FASTLOAD:
		/*Always -> Start-up only -> Off, remembered for this game*/
		abox_game_fast_mode = (abox_game_fast_mode + (dir < 0 ? 1 : 2)) % 3;
		abox_fast_load = abox_game_fast_mode == ABOX_FAST_ALWAYS;
		if (abox_game_fast_mode == ABOX_FAST_OFF)
			abox_turbo_ms = 0;
		abox_game_fast_load_set(abox_current_game_id, abox_game_fast_mode);
		break;
		case MI_KEYBOARD:
		if (!dir)
		{
			abox_overlay.menu_open = 0;
			abox_overlay.kb_open = 1;
		}
		break;
		case MI_DISCFIND:
		if (!dir)
		{
			int k;
			find_scan();
			find_offset = 0;
			for (k = 0; k < find_count; k++)
				if (find_is_current(k))
					find_offset = k - k % FIND_PAGE;
			open_page(PAGE_FIND);
			abox_overlay.menu_sel = 1;
			for (k = 0; k < find_count; k++)
				if (find_is_current(k))
					abox_overlay.menu_sel = 1 + (find_offset > 0) + (k - find_offset);
			if (!find_count)
				abox_toast("No disc images in the game's folder");
		}
		break;
		case MI_STATE_SAVE:
		case MI_STATE_LOAD:
		if (dir)
			abox_state_slot = (abox_state_slot - 1 + (dir < 0 ? 3 : 1)) % 4 + 1;
		else
		{
			abox_state_request = item == MI_STATE_SAVE ? ABOX_STATE_SAVE : ABOX_STATE_LOAD;
			abox_overlay.menu_open = 0;
		}
		break;
		case MI_HELP:
		if (!dir)
		{
			help_offset = 0;
			open_page(PAGE_HELP);
			abox_overlay.menu_sel = 0;
		}
		break;
		case MI_HELP_PREV:
		case MI_HELP_NEXT:
		if (!dir)
		{
			int ids[64], cnt, k;
			help_offset += item == MI_HELP_NEXT ? HELP_PAGE : -HELP_PAGE;
			if (help_offset < 0)
				help_offset = 0;
			/*stay on the same button, wherever it is now*/
			cnt = page_items(ids);
			for (k = 0; k < cnt; k++)
				if (ids[k] == item)
					abox_overlay.menu_sel = k;
			if (abox_overlay.menu_sel >= cnt)
				abox_overlay.menu_sel = cnt - 1;
		}
		break;
		case MI_FIND_PREV:
		case MI_FIND_NEXT:
		if (!dir)
		{
			find_offset += item == MI_FIND_NEXT ? FIND_PAGE : -FIND_PAGE;
			if (find_offset < 0)
				find_offset = 0;
			abox_overlay.menu_sel = item == MI_FIND_NEXT ? 2 : 1;
		}
		break;
		case MI_RESET:
		if (!dir)
		{
			abox_reset_request = 1;
			abox_overlay.menu_open = 0;
			abox_toast("Machine reset");
		}
		break;
		case MI_QUIT:
		if (!dir)
		{
			abox_overlay.menu_open = 0;
			abox_quit_request = 1;
		}
		break;
		default:
		if (item >= MI_LINE && item < MI_DISCITEM && item - MI_LINE < guide_lines && guide_button[item - MI_LINE] >= 0)
		{
			int b = guide_button[item - MI_LINE];
			if (dir)
				cycle_button(b, dir);
			else
			{
				/*Pick any key from the on-screen keyboard*/
				abox_overlay.kb_assign = b + 1;
				abox_overlay.kb_open = 1;
				abox_overlay.menu_open = 0;
			}
			break;
		}
		if (item >= MI_FINDITEM && item - MI_FINDITEM < find_count && !dir)
		{
			/*put it in: a protected copy like the game's own discs, added to
			  the disc list (before the save disc) so it stays to swap back*/
			char src[ABOX_PATH_MAX], copy[ABOX_PATH_MAX], err[256];
			int k = item - MI_FINDITEM, at = -1, c;
			if (strlen(abox_discs.source_dir) + strlen(find_names[k]) + 2 > sizeof(src))
				break;
			{
				size_t dl = strlen(abox_discs.source_dir), nl = strlen(find_names[k]);
				memcpy(src, abox_discs.source_dir, dl);
				src[dl] = ABOX_SEP;
				memcpy(src + dl + 1, find_names[k], nl + 1);
			}
			for (c = 0; c < abox_discs.count; c++)
			{
				const char *p = abox_discs.path[c], *b = p + strlen(p);
				while (b > p && b[-1] != '/' && b[-1] != '\\')
					b--;
				if (!strcmp(b, find_names[k]))
					at = c;
			}
			if (at < 0)
			{
				if (abox_prepare_save_disc(src, copy, sizeof(copy), err, sizeof(err)))
				{
					abox_toast(err);
					break;
				}
				/*the save disc is last: the new one goes before it*/
				int save = abox_discs.count > 0 && abox_is_save_disc(abox_discs.path[abox_discs.count - 1]);
				if (abox_discs.count >= ABOX_MAX_DISCS + 1)
					at = abox_discs.count - 1 - save; /*full: replaces the last game disc slot*/
				else
				{
					at = abox_discs.count - save;
					if (save)
					{
						memcpy(abox_discs.path[at + 1], abox_discs.path[at], ABOX_PATH_MAX);
						abox_discs.found[at + 1] = 0;
					}
					abox_discs.count++;
				}
				snprintf(abox_discs.path[at], ABOX_PATH_MAX, "%s", copy);
				abox_discs.found[at] = 1;
				abox_discs.addon_name[at][0] = 0;
			}
			abox_discs.current = at;
			if (abox_insert_disc_hook)
				abox_insert_disc_hook(abox_discs.path[at]);
			disc_inserted();
			abox_overlay.menu_open = 0;
			break;
		}
		if (item >= MI_DISCITEM && item - MI_DISCITEM < abox_discs.count && !dir)
		{
			char msg[96];
			abox_discs.current = item - MI_DISCITEM;
			if (abox_insert_disc_hook)
				abox_insert_disc_hook(abox_discs.path[abox_discs.current]);
			(void)msg;
			disc_inserted();
			abox_overlay.menu_open = 0; /*back to the game*/
		}
		break;
	}
}

/* --------------------------------------------------------------------- poll */

static int pressed(const int *s, int b) { return s[b] && !prev[b]; }

/*D-pad navigation with auto-repeat, for the menu and keyboard.*/
static int nav_dir(const int *s)
{
	int d, dir = -1;
	for (d = ABOX_PAD_UP; d <= ABOX_PAD_RIGHT; d++)
		if (s[d])
			dir = d;
	if (dir < 0)
	{
		nav_dir_prev = -1;
		return -1;
	}
	if (dir != nav_dir_prev)
	{
		nav_dir_prev = dir;
		nav_repeat_ms = 350;
		return dir;
	}
	nav_repeat_ms -= 10;
	if (nav_repeat_ms <= 0)
	{
		nav_repeat_ms = 90;
		return dir;
	}
	return -1;
}

static void release_osk_key(void)
{
	kb_key_down = -1;
}

/* ------------------------------------------- the menu by keyboard and mouse */

/*For playing at a desk: Ctrl+End opens and closes the in-game menu (the
  Archimedes has no such key: End is its Copy key, and Ctrl+End is
  Arculator's "free the mouse"). In the menu the arrow keys, Return and
  Escape work like the d-pad, A and B; the mouse points and clicks, and a
  click outside the menu closes it, as on RISC OS.*/
static int desk_prev[512], desk_mask[512], desk_freed, desk_was_open, desk_left_prev;
static int desk_last_mx = -1, desk_last_my = -1; /*the pointer only chooses once it moves*/
static int desk_rewind; /*Ctrl+Home held: rewind (abox_rewind.c)*/

static void menu_move(int up)
{
	int count = abox_menu_count(), k;
	for (k = 0; k < count; k++) /*skip lines that can't be chosen*/
	{
		abox_overlay.menu_sel = (abox_overlay.menu_sel + (up ? count - 1 : 1)) % count;
		if (abox_menu_selectable(abox_overlay.menu_sel))
			break;
	}
}

static void menu_back(void)
{
	if (abox_overlay.menu_page != PAGE_MAIN)
	{
		int k, ids[64], cnt = page_items(ids);
		for (k = 0; k < cnt; k++)
			if (ids[k] == MI_BACK)
			{
				menu_change(k, 0); /*as choosing "< Back"*/
				return;
			}
		open_page(PAGE_MAIN);
	}
	else
		abox_overlay.menu_open = 0;
}

static void desk_menu_input(void)
{
	int ctrl = key[SDL_SCANCODE_LCTRL] || key[SDL_SCANCODE_RCTRL], c;
	int down[512];
#define DESK_PRESSED(sc) (key[sc] && !desk_prev[sc])

	for (c = 0; c < 512; c++)
		down[c] = key[c];
	desk_rewind = ctrl && key[SDL_SCANCODE_HOME];
	if (ctrl && DESK_PRESSED(SDL_SCANCODE_END))
	{
		abox_overlay.menu_by_desk = 1;
		abox_overlay.menu_open = !abox_overlay.menu_open;
		if (abox_overlay.menu_open)
			open_page(PAGE_MAIN);
		abox_overlay.kb_open = 0;
		release_osk_key();
	}
	else if (abox_overlay.menu_open && !abox_overlay.kb_assign)
	{
		static const int desk_keys[] = { SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
						 SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_SPACE,
						 SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE };
		size_t k;
		for (k = 0; k < sizeof(desk_keys) / sizeof(desk_keys[0]); k++)
			if (DESK_PRESSED(desk_keys[k]))
				abox_overlay.menu_by_desk = 1;
		if (DESK_PRESSED(SDL_SCANCODE_UP))
			menu_move(1);
		else if (DESK_PRESSED(SDL_SCANCODE_DOWN))
			menu_move(0);
		else if (DESK_PRESSED(SDL_SCANCODE_LEFT))
			menu_change(abox_overlay.menu_sel, -1);
		else if (DESK_PRESSED(SDL_SCANCODE_RIGHT))
			menu_change(abox_overlay.menu_sel, 1);
		else if (DESK_PRESSED(SDL_SCANCODE_RETURN) || DESK_PRESSED(SDL_SCANCODE_KP_ENTER) || DESK_PRESSED(SDL_SCANCODE_SPACE))
			menu_change(abox_overlay.menu_sel, 0);
		else if (DESK_PRESSED(SDL_SCANCODE_ESCAPE) || DESK_PRESSED(SDL_SCANCODE_BACKSPACE))
			menu_back();
	}

	/*The mouse, once the menu has been drawn*/
	if (abox_overlay.menu_open && !abox_overlay.kb_assign && abox_overlay.menu_w > 0)
	{
		int mx, my, ww, wh, left;
		if (abox_window_pointer(&mx, &my, &ww, &wh, &left) && ww > 0 && wh > 0)
		{
			/*client pixels to output pixels (they differ on high-DPI screens)*/
			int ox = (int)((long long)mx * abox_overlay.out_w / ww), oy = (int)((long long)my * abox_overlay.out_h / wh);
			int inside = ox >= abox_overlay.menu_x && ox < abox_overlay.menu_x + abox_overlay.menu_w &&
				     oy >= abox_overlay.menu_y && oy < abox_overlay.menu_y + abox_overlay.menu_h;
			int line = abox_overlay.menu_line_h > 0 && oy >= abox_overlay.menu_items_y
				   ? (oy - abox_overlay.menu_items_y) / abox_overlay.menu_line_h : -1;
			int on_item = inside && line >= 0 && line < abox_menu_count() && abox_menu_selectable(line);
			if (!desk_was_open)
				desk_last_mx = mx, desk_last_my = my; /*where it was when the menu opened*/
			if (on_item && (mx != desk_last_mx || my != desk_last_my))
			{
				abox_overlay.menu_sel = line; /*pointing chooses*/
				abox_overlay.menu_by_desk = 1;
			}
			desk_last_mx = mx;
			desk_last_my = my;
			if (left && !desk_left_prev)
			{
				int tool = abox_overlay.menu_title_h;
				if (!inside)
					abox_overlay.menu_open = 0; /*click outside: back to the game*/
				else if (oy < abox_overlay.menu_y + tool && ox < abox_overlay.menu_x + tool)
					menu_back(); /*the title bar's back icon*/
				else if (oy < abox_overlay.menu_y + tool && ox < abox_overlay.menu_x + 2 * tool)
					abox_overlay.menu_open = 0; /*its close icon*/
				else if (on_item)
				{
					/*a setting with < choices >: the click's side picks the way*/
					char label[160];
					abox_menu_label(line, label, sizeof(label));
					if (strchr(label, '<') && ox < abox_overlay.menu_x + abox_overlay.menu_w / 2)
						menu_change(line, -1);
					else if (strchr(label, '<'))
						menu_change(line, 1);
					else
						menu_change(line, 0);
				}
			}
			desk_left_prev = left;
		}
	}
	else
		desk_left_prev = 1; /*a click that opened nothing doesn't count*/

	/*The mouse: free while the menu is up (if the game had it), taken
	  back after*/
	if (abox_overlay.menu_open && !desk_was_open)
	{
		desk_freed = mouse_capture_active();
		if (desk_freed)
			abox_mouse_request = ABOX_MOUSE_FREE;
	}
	if (!abox_overlay.menu_open && desk_was_open)
	{
		if (desk_freed)
			abox_mouse_request = ABOX_MOUSE_CAPTURE;
		desk_freed = 0;
		/*keys still held from the menu don't reach the game*/
		for (c = 0; c < 512; c++)
			desk_mask[c] = down[c];
	}
	desk_was_open = abox_overlay.menu_open;

	memcpy(desk_prev, down, sizeof(desk_prev));
	for (c = 0; c < 512; c++)
	{
		if (!down[c])
			desk_mask[c] = 0;
		if (desk_mask[c] || abox_overlay.menu_open || (ctrl && (c == SDL_SCANCODE_END || c == SDL_SCANCODE_HOME)))
			key[c] = 0;
	}
#undef DESK_PRESSED
}

/* ------------------------------------------------- typing for the player */

/*RISC OS 2 can't run a start-up file (no HostFS), so the start command is
  typed at the desktop's F12 command line instead, a key at a time, as a
  player would. Keys as Arculator maps a PC keyboard: ":" is Shift and ";",
  "$" and "!" are Shift with 4 and 1.*/
static char autotype_text[256];
static int autotype_pos = -1;
static Uint32 autotype_at;

void abox_autotype_start(const char *text, int delay_ms)
{
	snprintf(autotype_text, sizeof(autotype_text), "%s", text ? text : "");
	autotype_pos = autotype_text[0] ? 0 : -1;
	autotype_at = 0;
	autotype_at = (Uint32)delay_ms; /*counted from the first poll*/
}

static int autotype_key(char ch, int *shift)
{
	*shift = 0;
	if (ch >= 'a' && ch <= 'z')
		return SDL_SCANCODE_A + (ch - 'a');
	if (ch >= 'A' && ch <= 'Z')
		return *shift = 1, SDL_SCANCODE_A + (ch - 'A');
	if (ch >= '1' && ch <= '9')
		return SDL_SCANCODE_1 + (ch - '1');
	switch (ch)
	{
		case '0': return SDL_SCANCODE_0;
		case ' ': return SDL_SCANCODE_SPACE;
		case '.': return SDL_SCANCODE_PERIOD;
		case '-': return SDL_SCANCODE_MINUS;
		case ':': return *shift = 1, SDL_SCANCODE_SEMICOLON;
		case '$': return *shift = 1, SDL_SCANCODE_4;
		case '!': return *shift = 1, SDL_SCANCODE_1;
		case '\r': return SDL_SCANCODE_RETURN;
		case '\f': return SDL_SCANCODE_F12;
	}
	return -1;
}

static void autotype_poll(void)
{
	static Uint32 first;
	Uint32 now = SDL_GetTicks(), t;
	int step, shift, sc;

	if (autotype_pos < 0)
		return;
	if (!first)
		first = now;
	if (now - first < autotype_at)
		return;
	/*each key: 120 ms down, 120 ms up (F12's command line takes a moment)*/
	t = now - first - autotype_at;
	step = (int)(t / 120);
	autotype_pos = step / 2;
	if (autotype_pos >= (int)strlen(autotype_text))
	{
		autotype_pos = -1;
		return;
	}
	if (step & 1)
		return;
	sc = autotype_key(autotype_text[autotype_pos], &shift);
	if (sc < 0)
		return;
	key[sc] = 1;
	if (shift)
		key[SDL_SCANCODE_LSHIFT] = 1;
}

void abox_pad_poll(void)
{
	int s[ABOX_PAD_COUNT], c, rx = 0, ry = 0, any_other = 0;
	int joy_dir[2][4], joy_fire[2][8];
	autotype_poll();
	disc_wanted_poll();
	if (shader_pick_pending && SDL_GetTicks() - shader_pick_at >= 600)
	{
		shader_pick_pending = 0;
		snprintf(abox_settings.shader, sizeof(abox_settings.shader), "%s", shader_pick);
		abox_settings_save(&abox_settings);
		if (shader_pick[0] && !abox_shader_available())
			abox_toast("Shaders need librashader.dll in the program folder");
		/*the shader changes on the next frame; a new renderer only if
		  this one isn't OpenGL*/
		if (shader_pick[0] && abox_shader_available() && !video_renderer_is_opengl())
			arc_renderer_reset();
	}
	if (machine_retry_quit_at && poll_count >= machine_retry_quit_at)
	{
		machine_retry_quit_at = 0;
		abox_quit_request = 1;
	}

	desk_menu_input();
	if (!ready)
		return;
	if (poll_count++ % (getenv("ABOX_LOG_PC") ? 5 : 50) == 0) /*every 0.5 s*/
	{
		static int log_joy = -1;
		rescan_pads();
		/*test scripts: whether the game reads the emulated joystick*/
		if (log_joy < 0)
			log_joy = getenv("ABOX_LOG_JOY") != NULL;
		if (log_joy)
			fprintf(stderr, "abox: joystick reads %d after %d s\n", abox_joystick_reads, poll_count / 100);
		/*test scripts: ABOX_DUMP_APP=<s> saves application memory (&8000 up,
		  512K) to user/logs/app.bin once, after s seconds, to read a game
		  whose code is compressed on the disc*/
		{
			const char *at = getenv("ABOX_DUMP_APP");
			static int done;
			if (at && !done && poll_count / 100 >= atoi(at))
			{
				extern uint8_t abox_read_byte(uint32_t a);
				FILE *f = abox_fopen_log("app.bin", "wb");
				uint32_t a;
				done = 1;
				if (f)
				{
					for (a = 0x8000; a < 0x8000 + 512 * 1024; a++)
						fputc(abox_read_byte(a), f);
					fclose(f);
				}
			}
		}
		/*test scripts: where the emulated CPU is, to find what a stuck game waits on*/
		if (getenv("ABOX_LOG_PC"))
		{
			extern uint32_t armregs[16];
			fprintf(stderr, "abox: pc %08X lr %08X r0 %08X r1 %08X r2 %08X at %d s\n", armregs[15] & 0x3fffffc, armregs[14] & 0x3fffffc, armregs[0], armregs[1], armregs[2], poll_count / 100);
		}
		/*test scripts: ABOX_TEST_DISCS="70:1,120:2" swaps to the set's disc 2
		  70 s and disc 3 120 s after the game started (real seconds, counted
		  from its first poll), as a player would from the menu*/
		{
			const char *plan = getenv("ABOX_TEST_DISCS");
			static Uint32 started;
			static int last_now = -1;
			int now;
			if (!started)
				started = SDL_GetTicks();
			now = (int)((SDL_GetTicks() - started) / 1000); /*real time: start-up is fast-forwarded*/
			if (now == last_now)
				plan = NULL;
			last_now = now;
			/*"i6:1": disc 2 once the drive has been quiet for 6 s (the game is
			  waiting at its "insert disc 2" screen), each such entry once*/
			extern unsigned abox_disc_reads;
			static unsigned seen_reads;
			static int quiet_since = -1, used_mask;
			int entry = 0;
			if (plan && abox_disc_reads != seen_reads)
			{
				seen_reads = abox_disc_reads;
				quiet_since = now;
			}
			while (plan && *plan)
			{
				int at = atoi(plan + (*plan == 'i')), to = -1;
				if (*plan == 'i')
				{
					const char *c2 = strchr(plan, ':');
					int dest = c2 ? atoi(c2 + 1) : -1;
					if (!(used_mask & (1 << entry)) && quiet_since >= 0 && seen_reads && now - quiet_since >= at &&
					    dest >= 0 && dest < abox_discs.count && dest != abox_discs.current &&
					    !abox_is_save_disc(abox_discs.path[dest]) && abox_insert_disc_hook)
					{
						used_mask |= 1 << entry;
						abox_discs.current = dest;
						abox_insert_disc_hook(abox_discs.path[dest]);
						disc_inserted();
						fprintf(stderr, "abox: test swapped to disc %d (drive quiet)\n", dest + 1);
						quiet_since = now; /*the next entry waits for its own quiet spell*/
						break;
					}
					if (!(used_mask & (1 << entry)))
						break; /*entries go in order*/
					entry++;
					plan = strchr(plan, ',');
					if (plan)
						plan++;
					continue;
				}
				entry++;
				const char *c = strchr(plan, ':');
				if (c)
					to = atoi(c + 1);
				if (at == now && to >= 0 && to < abox_discs.count &&
				    to != abox_discs.current && !abox_is_save_disc(abox_discs.path[to]) && abox_insert_disc_hook)
				{
					abox_discs.current = to;
					abox_insert_disc_hook(abox_discs.path[to]);
					disc_inserted();
					fprintf(stderr, "abox: test swapped to disc %d\n", to + 1);
				}
				plan = strchr(plan, ',');
				if (plan)
					plan++;
			}
		}
	}
	/*20 seconds in (title screens are up by then): the library's picture,
	  if this game has none yet*/
	/*Library picture for a game that has none: a candidate frame every 3
	  seconds from 10 s to 2 minutes in (the video code keeps the best)*/
	if (abox_picture_auto && !abox_overlay.menu_open && !abox_overlay.kb_open)
	{
		game_polls++;
		if (game_polls >= 1000 && game_polls <= 12000 && game_polls % 300 == 0)
			abox_picture_request = 1;
	}
	SDL_GameControllerUpdate();

	memset(s, 0, sizeof(s));
	memset(joy_dir, 0, sizeof(joy_dir));
	memset(joy_fire, 0, sizeof(joy_fire));
	mouse_buttons_pad = 0;
	/*Two players on a keyboard game: the second controller is player 2*/
	int two_player = abox_player2.count && abox_controls.mode == ABOX_CTRL_KEYS && pads[1];
	int s2[ABOX_PAD_COUNT], rx2 = 0, ry2 = 0;
	memset(s2, 0, sizeof(s2));
	for (c = 0; c < MAX_PADS; c++)
		if (pads[c])
		{
			if (two_player && c == 1)
				read_pad(pads[c], s2, &rx2, &ry2);
			else
				read_pad(pads[c], s, &rx, &ry);
		}
	if (two_player && (s2[ABOX_PAD_GUIDE] || s2[ABOX_PAD_SELECT]))
	{
		/*player 2 can open the menu and keyboard too*/
		s[ABOX_PAD_GUIDE] |= s2[ABOX_PAD_GUIDE];
		s[ABOX_PAD_SELECT] |= s2[ABOX_PAD_SELECT];
	}

	/* ---- hotkeys ---- */
	for (c = 0; c < ABOX_PAD_COUNT; c++)
		if (c != ABOX_PAD_SELECT && c != ABOX_PAD_GUIDE && s[c])
			any_other = 1;

	if (pressed(s, ABOX_PAD_SELECT))
		select_combo = 0;
	if (s[ABOX_PAD_SELECT] && any_other)
		select_combo = 1;
	if (s[ABOX_PAD_SELECT] && s[ABOX_PAD_START])
	{
		quit_ms += 10;
		abox_overlay.quit_progress = quit_ms * 1000 / 1000;
		if (quit_ms >= 1000)
		{
			abox_quit_request = 1;
			quit_ms = 0;
			abox_overlay.quit_progress = 0;
		}
	}
	else
	{
		quit_ms = 0;
		abox_overlay.quit_progress = 0;
	}
	/*Select + LB held: rewind (abox_rewind.c)*/
	abox_rewind_held = ((s[ABOX_PAD_SELECT] && s[ABOX_PAD_LB]) || desk_rewind) && !abox_overlay.menu_open;
	if (s[ABOX_PAD_SELECT] && pressed(s, ABOX_PAD_Y))
	{
		abox_overlay.menu_open = !abox_overlay.menu_open;
		abox_overlay.menu_by_desk = 0;
		if (abox_overlay.menu_open)
			open_page(PAGE_MAIN);
		abox_overlay.kb_open = 0;
	}
	if (s[ABOX_PAD_SELECT] && pressed(s, ABOX_PAD_X))
	{
		abox_fullscreen_request = fullscreen ? ABOX_FS_LEAVE : ABOX_FS_ENTER;
		abox_settings.fullscreen = !fullscreen;
		abox_settings_save(&abox_settings);
	}
	if (!s[ABOX_PAD_SELECT] && prev[ABOX_PAD_SELECT] && !select_combo)
	{
		abox_overlay.kb_open = !abox_overlay.kb_open;
		abox_overlay.menu_open = 0;
		release_osk_key();
	}
	if (pressed(s, ABOX_PAD_GUIDE))
		guide_combo = 0;
	if (s[ABOX_PAD_GUIDE] && any_other)
		guide_combo = 1;
	if (!s[ABOX_PAD_GUIDE] && prev[ABOX_PAD_GUIDE] && !guide_combo)
	{
		abox_overlay.menu_open = !abox_overlay.menu_open;
		abox_overlay.menu_by_desk = 0;
		if (abox_overlay.menu_open)
			open_page(PAGE_MAIN);
		abox_overlay.kb_open = 0;
		release_osk_key();
	}

	/* ---- menu: the game is paused, the pad drives the menu ---- */
	if (abox_overlay.menu_open)
	{
		int d = nav_dir(s), count = abox_menu_count(), k;
		for (k = 0; k < ABOX_PAD_COUNT; k++)
			if (s[k] && !prev[k])
				abox_overlay.menu_by_desk = 0; /*the controller's help again*/
		if (abox_overlay.menu_sel >= count)
			abox_overlay.menu_sel = 0;
		if (d == ABOX_PAD_UP || d == ABOX_PAD_DOWN)
			for (k = 0; k < count; k++) /*skip lines that can't be chosen*/
			{
				abox_overlay.menu_sel = (abox_overlay.menu_sel + (d == ABOX_PAD_UP ? count - 1 : 1)) % count;
				if (abox_menu_selectable(abox_overlay.menu_sel))
					break;
			}
		else if (d == ABOX_PAD_LEFT)
			menu_change(abox_overlay.menu_sel, -1);
		else if (d == ABOX_PAD_RIGHT)
			menu_change(abox_overlay.menu_sel, 1);
		if (pressed(s, ABOX_PAD_A) && !s[ABOX_PAD_SELECT])
			menu_change(abox_overlay.menu_sel, 0);
		if (pressed(s, ABOX_PAD_B) || pressed(s, ABOX_PAD_START))
			menu_back(); /*B on a page goes back, on the main one closes*/
		memcpy(prev, s, sizeof(prev));
		return; /*no game input while the menu is open*/
	}

	/* ---- on-screen keyboard: d-pad moves, A types; the game keeps running ---- */
	if (abox_overlay.kb_open && abox_overlay.kb_assign)
	{
		/*Choosing a key for a button: the game stays paused*/
		int d = nav_dir(s), b = abox_overlay.kb_assign - 1, line = abox_overlay.menu_sel;
		if (d >= 0)
			osk_move(d);
		if (pressed(s, ABOX_PAD_A) || pressed(s, ABOX_PAD_B))
		{
			if (pressed(s, ABOX_PAD_A))
			{
				char name[32];
				key_name_for(abox_osk_layout[abox_overlay.kb_index].scancode, name, sizeof(name));
				set_button(b, name);
			}
			abox_overlay.kb_assign = 0;
			abox_overlay.kb_open = 0;
			abox_overlay.menu_open = 1;
			abox_overlay.menu_page = PAGE_GUIDE;
			abox_overlay.menu_sel = line; /*back on the same button*/
		}
		memcpy(prev, s, sizeof(prev));
		return;
	}
	if (abox_overlay.kb_open)
	{
		int d = nav_dir(s);
		if (d >= 0)
			osk_move(d);
		if (pressed(s, ABOX_PAD_X))
			abox_overlay.kb_shift = !abox_overlay.kb_shift;
		if (pressed(s, ABOX_PAD_Y))
			abox_overlay.kb_ctrl = !abox_overlay.kb_ctrl;
		if (pressed(s, ABOX_PAD_B))
		{
			abox_overlay.kb_open = 0;
			abox_overlay.kb_shift = abox_overlay.kb_ctrl = 0;
		}
		kb_key_down = s[ABOX_PAD_A] ? abox_osk_layout[abox_overlay.kb_index].scancode : -1;
		if (kb_key_down >= 0)
			key[kb_key_down] = 1;
		if (abox_overlay.kb_shift)
			key[SDL_SCANCODE_LSHIFT] = 1;
		if (abox_overlay.kb_ctrl)
			key[SDL_SCANCODE_LCTRL] = 1;
		if (s[ABOX_PAD_LB])
			key[SDL_SCANCODE_BACKSPACE] = 1;
		if (s[ABOX_PAD_RB])
			key[SDL_SCANCODE_SPACE] = 1;
		/*mouse keeps working*/
		stick_to_mouse(rx, ry);
		if (s[ABOX_PAD_RT]) mouse_buttons_pad |= 1;
		if (s[ABOX_PAD_LT]) mouse_buttons_pad |= 2;
		memcpy(prev, s, sizeof(prev));
		return;
	}

	/* ---- the game ---- */
	if (!abox_settings.pad_layouts)
	{
		/*Layouts off: the controller only opens the menu and keyboard
		  (above); the game's joystick is read by Arculator's own code*/
		memcpy(prev, s, sizeof(prev));
		return;
	}
	for (c = 0; c < ABOX_PAD_COUNT; c++)
	{
		if (!s[c] || abox_pad_button_reserved(c))
			continue;
		if (s[ABOX_PAD_SELECT] || (s[ABOX_PAD_GUIDE] && c != ABOX_PAD_START))
			continue; /*buttons used in a hotkey combo don't reach the game*/
		switch (acts[c].type)
		{
			case ACT_KEY:
			if (acts[c].value > 0 && acts[c].value < 512)
				key[acts[c].value] = 1;
			break;
			case ACT_MOUSE:
			mouse_buttons_pad |= acts[c].value;
			break;
			case ACT_JOY_DIR:
			joy_dir[0][acts[c].value] = 1;
			break;
			case ACT_JOY_FIRE:
			joy_fire[0][acts[c].value] = 1;
			break;
			default:
			break;
		}
	}
	if (two_player && !s2[ABOX_PAD_SELECT] && !s2[ABOX_PAD_GUIDE])
		for (c = 0; c < ABOX_PAD_COUNT; c++)
			if (s2[c] && acts2[c].type == ACT_KEY && acts2[c].value > 0 && acts2[c].value < 512)
				key[acts2[c].value] = 1;
	stick_to_mouse(rx, ry);

	/*Emulated joystick interface: player 1 from all pads' layout above;
	  a second pad also drives joystick 2 directly.*/
	if (abox_controls.mode != ABOX_CTRL_KEYS)
	{
		int j;
		if (pads[1])
		{
			int s2[ABOX_PAD_COUNT], dummy_x = 0, dummy_y = 0;
			memset(s2, 0, sizeof(s2));
			read_pad(pads[1], s2, &dummy_x, &dummy_y);
			joy_dir[1][0] = s2[ABOX_PAD_UP];
			joy_dir[1][1] = s2[ABOX_PAD_DOWN];
			joy_dir[1][2] = s2[ABOX_PAD_LEFT];
			joy_dir[1][3] = s2[ABOX_PAD_RIGHT];
			joy_fire[1][0] = s2[ABOX_PAD_A];
			joy_fire[1][1] = s2[ABOX_PAD_B];
		}
		for (j = 0; j < 2; j++)
		{
			int b;
			joystick_state[j].axis[0] = joy_dir[j][2] ? -32767 : joy_dir[j][3] ? 32767 : 0;
			joystick_state[j].axis[1] = joy_dir[j][0] ? -32767 : joy_dir[j][1] ? 32767 : 0;
			for (b = 0; b < 8; b++)
				joystick_state[j].button[b] = joy_fire[j][b];
		}
	}
	memcpy(prev, s, sizeof(prev));
}

int abox_pad_paused(void)
{
	return abox_overlay.menu_open || abox_overlay.kb_assign;
}

/*Moves the window onto the chosen monitor before it goes fullscreen.*/
void abox_place_on_monitor(SDL_Window *window)
{
	SDL_Rect b;
	int w, h;

	if (!window || abox_settings.monitor < 0 || abox_settings.monitor >= SDL_GetNumVideoDisplays())
		return;
	if (SDL_GetDisplayBounds(abox_settings.monitor, &b))
		return;
	SDL_GetWindowSize(window, &w, &h);
	SDL_SetWindowPosition(window, b.x + (b.w > w ? (b.w - w) / 2 : 0), b.y + (b.h > h ? (b.h - h) / 2 : 0));
}
