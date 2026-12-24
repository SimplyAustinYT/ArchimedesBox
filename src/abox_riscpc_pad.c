/*Archimedes' Box - the controller on the Risc PC

  RPCEmu, the Risc PC, has no joystick or controller support: it reads
  the PC's keyboard and mouse. While it runs, this reads the controllers
  and plays the game's controller layout (the same one the Archimedes
  uses: keys, Mouse Select/Menu/Adjust, a stick for the pointer) as key
  presses and mouse moves sent to the PC, which RPCEmu's window gets as
  if they were typed (X11's XTest on Linux, SendInput on Windows).

  Licensed under GPL v2.0, see COPYING.*/
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#endif

#include "abox.h"

extern void rpclog(const char *format, ...);

#define PADS 4
#define AXIS_PRESS 16000

/*SDL scancode -> the PC key: X11 keysym, or the PC (set 1) scan code with
  0x100 for an extended (E0) key*/
#ifdef _WIN32
#define K(sdl, x, scan) { sdl, 0, scan }
#else
#define K(sdl, x, scan) { sdl, XK_##x, scan }
#endif
static const struct { int sdl; unsigned long xkey; int scan; } keys[] = {
	K(SDL_SCANCODE_A, a, 0x1e), K(SDL_SCANCODE_B, b, 0x30), K(SDL_SCANCODE_C, c, 0x2e),
	K(SDL_SCANCODE_D, d, 0x20), K(SDL_SCANCODE_E, e, 0x12), K(SDL_SCANCODE_F, f, 0x21),
	K(SDL_SCANCODE_G, g, 0x22), K(SDL_SCANCODE_H, h, 0x23), K(SDL_SCANCODE_I, i, 0x17),
	K(SDL_SCANCODE_J, j, 0x24), K(SDL_SCANCODE_K, k, 0x25), K(SDL_SCANCODE_L, l, 0x26),
	K(SDL_SCANCODE_M, m, 0x32), K(SDL_SCANCODE_N, n, 0x31), K(SDL_SCANCODE_O, o, 0x18),
	K(SDL_SCANCODE_P, p, 0x19), K(SDL_SCANCODE_Q, q, 0x10), K(SDL_SCANCODE_R, r, 0x13),
	K(SDL_SCANCODE_S, s, 0x1f), K(SDL_SCANCODE_T, t, 0x14), K(SDL_SCANCODE_U, u, 0x16),
	K(SDL_SCANCODE_V, v, 0x2f), K(SDL_SCANCODE_W, w, 0x11), K(SDL_SCANCODE_X, x, 0x2d),
	K(SDL_SCANCODE_Y, y, 0x15), K(SDL_SCANCODE_Z, z, 0x2c),
	K(SDL_SCANCODE_1, 1, 0x02), K(SDL_SCANCODE_2, 2, 0x03), K(SDL_SCANCODE_3, 3, 0x04),
	K(SDL_SCANCODE_4, 4, 0x05), K(SDL_SCANCODE_5, 5, 0x06), K(SDL_SCANCODE_6, 6, 0x07),
	K(SDL_SCANCODE_7, 7, 0x08), K(SDL_SCANCODE_8, 8, 0x09), K(SDL_SCANCODE_9, 9, 0x0a),
	K(SDL_SCANCODE_0, 0, 0x0b),
	K(SDL_SCANCODE_RETURN, Return, 0x1c), K(SDL_SCANCODE_ESCAPE, Escape, 0x01),
	K(SDL_SCANCODE_BACKSPACE, BackSpace, 0x0e), K(SDL_SCANCODE_TAB, Tab, 0x0f),
	K(SDL_SCANCODE_SPACE, space, 0x39), K(SDL_SCANCODE_MINUS, minus, 0x0c),
	K(SDL_SCANCODE_EQUALS, equal, 0x0d), K(SDL_SCANCODE_LEFTBRACKET, bracketleft, 0x1a),
	K(SDL_SCANCODE_RIGHTBRACKET, bracketright, 0x1b), K(SDL_SCANCODE_BACKSLASH, backslash, 0x2b),
	K(SDL_SCANCODE_SEMICOLON, semicolon, 0x27), K(SDL_SCANCODE_APOSTROPHE, apostrophe, 0x28),
	K(SDL_SCANCODE_GRAVE, grave, 0x29), K(SDL_SCANCODE_COMMA, comma, 0x33),
	K(SDL_SCANCODE_PERIOD, period, 0x34), K(SDL_SCANCODE_SLASH, slash, 0x35),
	K(SDL_SCANCODE_F1, F1, 0x3b), K(SDL_SCANCODE_F2, F2, 0x3c), K(SDL_SCANCODE_F3, F3, 0x3d),
	K(SDL_SCANCODE_F4, F4, 0x3e), K(SDL_SCANCODE_F5, F5, 0x3f), K(SDL_SCANCODE_F6, F6, 0x40),
	K(SDL_SCANCODE_F7, F7, 0x41), K(SDL_SCANCODE_F8, F8, 0x42), K(SDL_SCANCODE_F9, F9, 0x43),
	K(SDL_SCANCODE_F10, F10, 0x44), K(SDL_SCANCODE_F11, F11, 0x57), K(SDL_SCANCODE_F12, F12, 0x58),
	K(SDL_SCANCODE_INSERT, Insert, 0x152), K(SDL_SCANCODE_HOME, Home, 0x147),
	K(SDL_SCANCODE_PAGEUP, Page_Up, 0x149), K(SDL_SCANCODE_DELETE, Delete, 0x153),
	K(SDL_SCANCODE_END, End, 0x14f), K(SDL_SCANCODE_PAGEDOWN, Page_Down, 0x151),
	K(SDL_SCANCODE_RIGHT, Right, 0x14d), K(SDL_SCANCODE_LEFT, Left, 0x14b),
	K(SDL_SCANCODE_DOWN, Down, 0x150), K(SDL_SCANCODE_UP, Up, 0x148),
	K(SDL_SCANCODE_KP_DIVIDE, KP_Divide, 0x135), K(SDL_SCANCODE_KP_MULTIPLY, KP_Multiply, 0x37),
	K(SDL_SCANCODE_KP_MINUS, KP_Subtract, 0x4a), K(SDL_SCANCODE_KP_PLUS, KP_Add, 0x4e),
	K(SDL_SCANCODE_KP_ENTER, KP_Enter, 0x11c), K(SDL_SCANCODE_KP_1, KP_1, 0x4f),
	K(SDL_SCANCODE_KP_2, KP_2, 0x50), K(SDL_SCANCODE_KP_3, KP_3, 0x51), K(SDL_SCANCODE_KP_4, KP_4, 0x4b),
	K(SDL_SCANCODE_KP_5, KP_5, 0x4c), K(SDL_SCANCODE_KP_6, KP_6, 0x4d), K(SDL_SCANCODE_KP_7, KP_7, 0x47),
	K(SDL_SCANCODE_KP_8, KP_8, 0x48), K(SDL_SCANCODE_KP_9, KP_9, 0x49), K(SDL_SCANCODE_KP_0, KP_0, 0x52),
	K(SDL_SCANCODE_KP_PERIOD, KP_Decimal, 0x53),
	K(SDL_SCANCODE_LCTRL, Control_L, 0x1d), K(SDL_SCANCODE_LSHIFT, Shift_L, 0x2a),
	K(SDL_SCANCODE_LALT, Alt_L, 0x38), K(SDL_SCANCODE_RCTRL, Control_R, 0x11d),
	K(SDL_SCANCODE_RSHIFT, Shift_R, 0x36), K(SDL_SCANCODE_RALT, Alt_R, 0x138),
};

enum { NONE, KEY, MOUSE };
typedef struct { int type, value; } act_t;

/*A layout's action as a key (SDL scancode) or mouse buttons (1 Select,
  2 Adjust, 4 Menu); joystick actions do nothing, the Risc PC has none*/
static act_t action_of(const char *a)
{
	static const char *const acorn[][2] = {
		{ "Shift", "Left Shift" }, { "Ctrl", "Left Ctrl" }, { "Alt", "Left Alt" },
		{ "Copy", "End" }, { "Print", "PrintScreen" }
	};
	act_t r = { NONE, 0 };
	size_t k;
	if (!a[0] || !strncmp(a, "Joy ", 4))
		return r;
	if (!strcmp(a, "Mouse Select")) { r.type = MOUSE; r.value = 1; return r; }
	if (!strcmp(a, "Mouse Adjust")) { r.type = MOUSE; r.value = 2; return r; }
	if (!strcmp(a, "Mouse Menu")) { r.type = MOUSE; r.value = 4; return r; }
	if (!strcmp(a, "Mouse Select+Adjust")) { r.type = MOUSE; r.value = 3; return r; }
	for (k = 0; k < sizeof(acorn) / sizeof(acorn[0]); k++)
		if (!strcmp(a, acorn[k][0]))
			a = acorn[k][1];
	r.value = SDL_GetScancodeFromName(a);
	r.type = r.value != SDL_SCANCODE_UNKNOWN ? KEY : NONE;
	return r;
}

#ifndef _WIN32
static Display *dpy;
#endif

static void send_key(int sdl, int down)
{
	size_t k;
	for (k = 0; k < sizeof(keys) / sizeof(keys[0]); k++)
		if (keys[k].sdl == sdl)
			break;
	if (k == sizeof(keys) / sizeof(keys[0]))
		return;
#ifdef _WIN32
	{
		INPUT in;
		memset(&in, 0, sizeof(in));
		in.type = INPUT_KEYBOARD;
		in.ki.wScan = (WORD)(keys[k].scan & 0xff);
		in.ki.dwFlags = KEYEVENTF_SCANCODE | (keys[k].scan & 0x100 ? KEYEVENTF_EXTENDEDKEY : 0) | (down ? 0 : KEYEVENTF_KEYUP);
		SendInput(1, &in, sizeof(in));
	}
#else
	{
		KeyCode code = XKeysymToKeycode(dpy, keys[k].xkey);
		if (code)
			XTestFakeKeyEvent(dpy, code, down ? True : False, 0);
	}
#endif
}

static void send_buttons(int now, int before)
{
	static const int bit[3] = { 1, 4, 2 }; /*Select, Menu, Adjust = left, middle, right*/
	int i;
	for (i = 0; i < 3; i++)
	{
		int b = bit[i];
		if ((now & b) == (before & b))
			continue;
#ifdef _WIN32
		{
			static const DWORD dn[3] = { MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_MIDDLEDOWN, MOUSEEVENTF_RIGHTDOWN };
			static const DWORD up[3] = { MOUSEEVENTF_LEFTUP, MOUSEEVENTF_MIDDLEUP, MOUSEEVENTF_RIGHTUP };
			INPUT in;
			memset(&in, 0, sizeof(in));
			in.type = INPUT_MOUSE;
			in.mi.dwFlags = (now & b) ? dn[i] : up[i];
			SendInput(1, &in, sizeof(in));
		}
#else
		XTestFakeButtonEvent(dpy, (unsigned)(i + 1), (now & b) ? True : False, 0);
#endif
	}
}

static void send_move(int dx, int dy)
{
	if (!dx && !dy)
		return;
#ifdef _WIN32
	{
		INPUT in;
		memset(&in, 0, sizeof(in));
		in.type = INPUT_MOUSE;
		in.mi.dx = dx;
		in.mi.dy = dy;
		in.mi.dwFlags = MOUSEEVENTF_MOVE;
		SendInput(1, &in, sizeof(in));
	}
#else
	XTestFakeRelativeMotionEvent(dpy, dx, dy, 0);
#endif
}

/*Stick deflection -> pixels a step: a dead zone, then a curve so small
  moves are precise; mouse_speed 1-10 as in the Archimedes' layouts*/
static int stick_step(int v)
{
	float f = v / 32767.0f, s = abox_controls.mouse_speed < 1 ? 5.0f : (float)abox_controls.mouse_speed;
	float a = fabsf(f);
	if (a < 0.2f)
		return 0;
	a = (a - 0.2f) / 0.8f;
	return (int)((f < 0 ? -1 : 1) * a * a * 12.0f * powf(1.3f, s - 5.0f) + (f < 0 ? -0.5f : 0.5f));
}

/*Requests to RPCEmu's window (ABOX_RPC_REQUEST names the file it watches)*/
static void request(const char *text)
{
	const char *f = getenv("ABOX_RPC_REQUEST");
	FILE *fp;
	if (!f || !*f)
		return;
	fp = fopen(f, "w");
	if (!fp)
		return;
	fputs(text, fp);
	fclose(fp);
}

/*Select+RB / Select+LB: the next or previous disc of the game's set in
  drive 0 (the game's own discs, then its add-on and save discs)*/
static void swap_disc(int step)
{
	char text[ABOX_PATH_MAX + 16];
	int n = abox_discs.count;
	if (n < 2)
		return;
	abox_discs.current = (abox_discs.current + step + n) % n;
	snprintf(text, sizeof(text), "disc0 %s", abox_discs.path[abox_discs.current]);
	request(text);
	rpclog("Archimedes' Box: Risc PC disc %d of %d: %s\n", abox_discs.current + 1, n, abox_discs.path[abox_discs.current]);
}

int abox_riscpc_pad_run(int (*running)(void *), void *child)
{
	SDL_GameController *pads[PADS] = { NULL };
	act_t acts[ABOX_PAD_COUNT];
	int held[ABOX_PAD_COUNT] = { 0 }, mouse_before = 0, b, i;
	int combo_rb = 0, combo_lb = 0, quit_sent = 0;
	Uint32 quit_since = 0;
	if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0)
		return -1;
#ifndef _WIN32
	dpy = XOpenDisplay(NULL);
	if (!dpy)
		return -1;
#endif
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		acts[b] = action_of(abox_pad_button_reserved(b) ? "" : abox_controls.action[b]);
	while (running(child))
	{
		int now[ABOX_PAD_COUNT] = { 0 }, mx = 0, my = 0, mouse = 0;
		SDL_GameControllerUpdate();
		/*controllers plugged in (or out) while it runs*/
		for (i = 0; i < SDL_NumJoysticks() && i < PADS; i++)
			if (SDL_IsGameController(i) && !pads[i])
				pads[i] = SDL_GameControllerOpen(i);
		for (i = 0; i < PADS; i++)
		{
			SDL_GameController *p = pads[i];
			int left_mouse = abox_controls.mouse_stick == ABOX_MOUSE_STICK_LEFT;
			int lx, ly, rx, ry;
			if (!p)
				continue;
			if (!SDL_GameControllerGetAttached(p))
			{
				SDL_GameControllerClose(p);
				pads[i] = NULL;
				continue;
			}
			for (b = 0; b <= ABOX_PAD_RIGHT; b++)
				now[b] |= SDL_GameControllerGetButton(p, (SDL_GameControllerButton)b) ? 1 : 0;
			now[ABOX_PAD_LT] |= SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > AXIS_PRESS;
			now[ABOX_PAD_RT] |= SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > AXIS_PRESS;
			/*one stick moves the pointer, the other works like the d-pad*/
			lx = SDL_GameControllerGetAxis(p, left_mouse ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX);
			ly = SDL_GameControllerGetAxis(p, left_mouse ? SDL_CONTROLLER_AXIS_RIGHTY : SDL_CONTROLLER_AXIS_LEFTY);
			rx = SDL_GameControllerGetAxis(p, left_mouse ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX);
			ry = SDL_GameControllerGetAxis(p, left_mouse ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_RIGHTY);
			now[ABOX_PAD_LEFT] |= lx < -AXIS_PRESS;
			now[ABOX_PAD_RIGHT] |= lx > AXIS_PRESS;
			now[ABOX_PAD_UP] |= ly < -AXIS_PRESS;
			now[ABOX_PAD_DOWN] |= ly > AXIS_PRESS;
			if (abox_controls.mouse_stick == ABOX_MOUSE_STICK_NONE)
			{
				now[ABOX_PAD_RS_LEFT] |= rx < -AXIS_PRESS;
				now[ABOX_PAD_RS_RIGHT] |= rx > AXIS_PRESS;
				now[ABOX_PAD_RS_UP] |= ry < -AXIS_PRESS;
				now[ABOX_PAD_RS_DOWN] |= ry > AXIS_PRESS;
			}
			else
			{
				mx += stick_step(rx);
				my += stick_step(ry);
			}
		}
		/*Select (Back) is Archimedes' Box's own: Select+RB and Select+LB
		  change the disc, holding Select+Start closes the Risc PC*/
		if (now[ABOX_PAD_SELECT])
		{
			if (now[ABOX_PAD_RB] && !combo_rb)
				swap_disc(1);
			if (now[ABOX_PAD_LB] && !combo_lb)
				swap_disc(-1);
			if (now[ABOX_PAD_START])
			{
				if (!quit_since)
					quit_since = SDL_GetTicks();
				else if (SDL_GetTicks() - quit_since > 1000 && !quit_sent)
				{
					request("quit");
					quit_sent = 1;
				}
			}
			else
				quit_since = 0;
			combo_rb = now[ABOX_PAD_RB];
			combo_lb = now[ABOX_PAD_LB];
			/*the buttons held with Select aren't played to the game*/
			now[ABOX_PAD_RB] = now[ABOX_PAD_LB] = now[ABOX_PAD_START] = 0;
		}
		else
		{
			combo_rb = combo_lb = 0;
			quit_since = 0;
		}
		for (b = 0; b < ABOX_PAD_COUNT; b++)
		{
			if (acts[b].type == MOUSE && now[b])
				mouse |= acts[b].value;
			if (acts[b].type == KEY && now[b] != held[b])
				send_key(acts[b].value, now[b]);
			held[b] = now[b];
		}
		send_buttons(mouse, mouse_before);
		mouse_before = mouse;
		send_move(mx, my);
#ifndef _WIN32
		XFlush(dpy);
#endif
		SDL_Delay(16);
	}
	/*nothing left held down*/
	for (b = 0; b < ABOX_PAD_COUNT; b++)
		if (acts[b].type == KEY && held[b])
			send_key(acts[b].value, 0);
	send_buttons(0, mouse_before);
	for (i = 0; i < PADS; i++)
		if (pads[i])
			SDL_GameControllerClose(pads[i]);
#ifndef _WIN32
	XCloseDisplay(dpy);
	dpy = NULL;
#endif
	return 0;
}
