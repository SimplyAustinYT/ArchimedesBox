/*Archimedes' Box controller test: drives abox_pad.c with an SDL virtual
  game controller that is "switched on" after the program has started, as a
  wireless pad would be. Needs SDL2 >= 2.24 (virtual controllers); runs
  headless with SDL_VIDEODRIVER=dummy. Build: make -C tests pad*/
#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include "abox.h"
#include "abox_pad.h"
#include "plat_joystick.h"

/*Stubs for the emulator parts abox_pad.c talks to*/
int key[512];
int fullscreen = 0;
int video_fullscreen_scale = 1;
int video_linear_filtering = 0;
char joystick_if[16] = "none";
int joystick_type = 0;
joystick_t joystick_state[4];
static int renderer_resets;
void arc_renderer_reset(void) { renderer_resets++; }
int joystick_get_type(char *name) { (void)name; return 1; }
void joystick_if_init(void) {}

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static SDL_Joystick *vjoy;

/*One 10 ms emulation slice*/
static void slice(void)
{
	memset(key, 0, sizeof(key)); /*keyboard_poll_host() copies the real keyboard first*/
	abox_pad_poll();
}

static void slices(int n) { while (n--) slice(); }

static void press(int button, int down)
{
	SDL_JoystickSetVirtualButton(vjoy, button, down);
}

int main(void)
{
	SDL_VirtualJoystickDesc desc;
	int dev, dx = 0, dy = 0;

	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (SDL_Init(SDL_INIT_GAMECONTROLLER | SDL_INIT_VIDEO))
	{
		printf("SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	abox_init_user_dir("test_tmp/padprog/");
	abox_settings_defaults(&abox_settings);
	abox_controls_defaults(&abox_controls, ABOX_CTRL_KEYS);
	abox_pad_init();
	abox_pad_apply_controls();

	/*No pad yet: nothing happens*/
	slices(60);
	CHECK(abox_overlay.pads == 0);

	/*Switch a pad on mid-game*/
	memset(&desc, 0, sizeof(desc));
	desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
	desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
	desc.naxes = SDL_CONTROLLER_AXIS_MAX;
	desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
	desc.name = "Test Pad";
	dev = SDL_JoystickAttachVirtualEx(&desc);
	CHECK(dev >= 0);
	vjoy = SDL_JoystickOpen(dev);
	CHECK(vjoy != NULL);
	/*A virtual axis rests at 0, which the controller layer reads as a
	  half-pulled trigger; real pads report released triggers as 0.*/
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
	slices(60); /*within half a second it's found*/
	CHECK(abox_overlay.pads == 1);
	CHECK(strstr(abox_overlay.toast, "connected") != NULL);

	/*A = Space, d-pad = cursor keys, RT = mouse Select*/
	press(SDL_CONTROLLER_BUTTON_A, 1); slice();
	CHECK(key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(!key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 1); slice();
	CHECK(key[SDL_SCANCODE_LEFT]);
	press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0); slice();
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTY, -30000); slice();
	CHECK(key[SDL_SCANCODE_UP]); /*left stick works like the d-pad*/
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTY, 0); slice();
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767); slice();
	CHECK(abox_pad_mouse_buttons() & 1);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768); slice();
	CHECK(!(abox_pad_mouse_buttons() & 1));

	/*Right stick moves the mouse*/
	abox_pad_take_mouse(&dx, &dy);
	dx = dy = 0;
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTX, 32767);
	slices(10);
	abox_pad_take_mouse(&dx, &dy);
	CHECK(dx > 20 && dy == 0);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTX, 0); slice();
	dx = 0; abox_pad_take_mouse(&dx, &dy);
	slices(5); dx = 0; abox_pad_take_mouse(&dx, &dy);
	CHECK(dx == 0); /*dead zone: stops when released*/

	/*Guide tap: menu opens, game paused and gets no input*/
	press(SDL_CONTROLLER_BUTTON_GUIDE, 1); slice();
	CHECK(!abox_overlay.menu_open); /*opens on release*/
	press(SDL_CONTROLLER_BUTTON_GUIDE, 0); slice();
	CHECK(abox_overlay.menu_open && abox_pad_paused());
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); /*A on "Resume"*/
	CHECK(!key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(!abox_overlay.menu_open);

	/*Menu: switch layout (item 1): standard <-> database, then back*/
	memset(&abox_layout_choice, 0, sizeof(abox_layout_choice));
	abox_layout_choice.have[ABOX_LAYOUT_STANDARD] = abox_layout_choice.have[ABOX_LAYOUT_DATABASE] = 1;
	abox_layout_choice.layout[ABOX_LAYOUT_STANDARD] = abox_controls;
	abox_layout_choice.layout[ABOX_LAYOUT_DATABASE] = abox_controls;
	abox_layout_choice.layout[ABOX_LAYOUT_DATABASE].mouse_speed = 8;
	abox_layout_choice.current = ABOX_LAYOUT_STANDARD;
	press(SDL_CONTROLLER_BUTTON_GUIDE, 1); slice(); press(SDL_CONTROLLER_BUTTON_GUIDE, 0); slice();
	press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0); slice();
	CHECK(abox_overlay.menu_sel == 1);
	press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0); slice();
	CHECK(abox_layout_choice.current == ABOX_LAYOUT_DATABASE && abox_controls.mouse_speed == 8);
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_layout_choice.current == ABOX_LAYOUT_STANDARD && abox_controls.mouse_speed != 8);

	/*Screen shape (item 2) with right*/
	press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0); slice();
	CHECK(abox_overlay.menu_sel == 2);
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_settings.screen == ABOX_SCREEN_SQUARE && video_fullscreen_scale == ABOX_SCREEN_SQUARE);
	{
		char path[ABOX_PATH_MAX];
		abox_user_path(path, sizeof(path), "settings.cfg");
		CHECK(abox_file_exists(path)); /*menu changes are saved*/
	}
	/*Controller mode (item 6): keys -> RTFM joystick*/
	for (int guard = 0; guard < 20 && abox_overlay.menu_sel != 6; guard++) { press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0); slice(); }
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_controls.mode == ABOX_CTRL_RTFM && !strcmp(joystick_if, "rtfm"));
	press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
	CHECK(!abox_overlay.menu_open);
	/*Now the pad is a joystick*/
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); press(SDL_CONTROLLER_BUTTON_A, 1); slice();
	CHECK(joystick_state[0].axis[0] == 32767 && joystick_state[0].button[0] == 1);
	CHECK(!key[SDL_SCANCODE_RIGHT] && !key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(joystick_state[0].axis[0] == 0 && joystick_state[0].button[0] == 0);
	abox_controls_defaults(&abox_controls, ABOX_CTRL_KEYS);
	abox_pad_apply_controls();

	/*Select tap: on-screen keyboard; d-pad moves, A types*/
	press(SDL_CONTROLLER_BUTTON_BACK, 1); slice(); press(SDL_CONTROLLER_BUTTON_BACK, 0); slice();
	CHECK(abox_overlay.kb_open);
	abox_overlay.kb_index = 0; /*Esc*/
	press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0); slice();
	press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0); slice();
	CHECK(abox_osk_layout[abox_overlay.kb_index].row == 2);
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	press(SDL_CONTROLLER_BUTTON_A, 1); slice();
	CHECK(key[abox_osk_layout[abox_overlay.kb_index].scancode]);
	CHECK(!key[SDL_SCANCODE_DOWN]); /*navigation doesn't reach the game*/
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	press(SDL_CONTROLLER_BUTTON_X, 1); slice(); press(SDL_CONTROLLER_BUTTON_X, 0); slice();
	CHECK(key[SDL_SCANCODE_LSHIFT]); /*sticky shift*/
	press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
	CHECK(!abox_overlay.kb_open && !key[SDL_SCANCODE_LSHIFT]);

	/*Select + X: fullscreen request; not a keyboard toggle*/
	press(SDL_CONTROLLER_BUTTON_BACK, 1); slice();
	press(SDL_CONTROLLER_BUTTON_X, 1); slice();
	CHECK(abox_fullscreen_request == ABOX_FS_ENTER);
	CHECK(!key[SDL_SCANCODE_LCTRL]); /*X's own key isn't sent during the combo*/
	press(SDL_CONTROLLER_BUTTON_X, 0); slice(); press(SDL_CONTROLLER_BUTTON_BACK, 0); slice();
	CHECK(!abox_overlay.kb_open);
	abox_fullscreen_request = 0;

	/*Select + Start: held 1 s to quit; a short press doesn't*/
	press(SDL_CONTROLLER_BUTTON_BACK, 1); press(SDL_CONTROLLER_BUTTON_START, 1);
	slices(50);
	CHECK(!abox_quit_request && abox_overlay.quit_progress > 0);
	press(SDL_CONTROLLER_BUTTON_START, 0); slice();
	CHECK(abox_overlay.quit_progress == 0);
	press(SDL_CONTROLLER_BUTTON_START, 1);
	slices(101);
	CHECK(abox_quit_request);
	press(SDL_CONTROLLER_BUTTON_BACK, 0); press(SDL_CONTROLLER_BUTTON_START, 0); slice();
	CHECK(!abox_overlay.kb_open); /*releasing Select after a combo isn't a tap*/

	/*Left stick as the mouse (E-Type, Lander); the right stick is then the d-pad.
	  Layouts can use Acorn key names (Shift, Copy...).*/
	abox_controls_defaults(&abox_controls, ABOX_CTRL_KEYS);
	abox_controls.mouse_stick = ABOX_MOUSE_STICK_LEFT;
	strcpy(abox_controls.action[ABOX_PAD_X], "Shift");
	strcpy(abox_controls.action[ABOX_PAD_Y], "Copy");
	abox_pad_apply_controls();
	dx = dy = 0; abox_pad_take_mouse(&dx, &dy); dx = dy = 0;
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTX, -32767);
	slices(10);
	abox_pad_take_mouse(&dx, &dy);
	CHECK(dx < -20 && !key[SDL_SCANCODE_LEFT]);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTX, 0);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTY, -30000); slice();
	CHECK(key[SDL_SCANCODE_UP]);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTY, 0); slice();
	press(SDL_CONTROLLER_BUTTON_X, 1); press(SDL_CONTROLLER_BUTTON_Y, 1); slice();
	CHECK(key[SDL_SCANCODE_LSHIFT] && key[SDL_SCANCODE_END]);
	press(SDL_CONTROLLER_BUTTON_X, 0); press(SDL_CONTROLLER_BUTTON_Y, 0); slice();
	abox_controls_defaults(&abox_controls, ABOX_CTRL_KEYS);
	abox_pad_apply_controls();

	/*Switch the pad off: noticed, and nothing stays pressed*/
	SDL_JoystickClose(vjoy);
	SDL_JoystickDetachVirtual(dev);
	slices(60);
	CHECK(abox_overlay.pads == 0);
	CHECK(strstr(abox_overlay.toast, "disconnected") != NULL);

	SDL_Quit();
	if (failures)
	{
		printf("%d controller check(s) failed\n", failures);
		return 1;
	}
	printf("All controller tests passed\n");
	return 0;
}
