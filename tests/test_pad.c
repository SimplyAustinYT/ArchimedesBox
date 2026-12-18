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
char exname[512] = "./"; /*the program folder (expansion cards)*/
int fullscreen = 0;
int video_fullscreen_scale = 1;
int video_linear_filtering = 0;
char joystick_if[16] = "none";
int joystick_type = 0;
joystick_t joystick_state[4];
int joysticks_present = 1;
unsigned abox_disc_reads; /*disc.c: sector reads, for the test disc-swap hook*/
uint32_t armregs[16]; /*the PC log hook in abox_pad.c*/
uint8_t abox_read_byte(uint32_t a) { (void)a; return 0; } /*the memory dump hook*/
static int captured, ptr_x = -1, ptr_y, ptr_left;
int mouse_capture_active(void) { return captured; }
/*the game window is 640x512 here*/
int abox_window_pointer(int *x, int *y, int *w, int *h, int *left)
{
	if (ptr_x < 0)
		return 0;
	*x = ptr_x; *y = ptr_y; *w = 640; *h = 512; *left = ptr_left;
	return 1;
}
static int renderer_resets;
void arc_renderer_reset(void) { renderer_resets++; }
/*Shaders: the test has none installed*/
#include "abox_shader.h"
int abox_shader_available(void) { return 0; }
int video_renderer_is_opengl(void) { return 0; }
int video_renderer_live_change(int vsync, int smooth) { (void)vsync; (void)smooth; return -1; }
void abox_shader_folder(char *out, size_t size) { snprintf(out, size, "test_tmp_shaders"); }
int abox_shader_list(const char *folder, char names[][ABOX_SHADER_NAME_MAX], int max) { (void)folder; if (max < 1) return 0; snprintf(names[0], ABOX_SHADER_NAME_MAX, "CRT Beam.slangp"); return 1; }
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

/*A slice with these keys held on the PC keyboard (0-terminated)*/
static void kslice(const int *held)
{
	memset(key, 0, sizeof(key));
	while (held && *held)
		key[*held++] = 1;
	abox_pad_poll();
}
static void press(int button, int down);

static char inserted[64];
static void fake_insert(const char *path) { snprintf(inserted, sizeof(inserted), "%s", path); }

/*Moves the menu selection to the item whose label starts with text*/
static int go_to(const char *text)
{
	char label[160];
	for (int guard = 0; guard < 40; guard++)
	{
		abox_menu_label(abox_overlay.menu_sel, label, sizeof(label));
		if (!strncmp(label, text, strlen(text)))
			return 1;
		press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0); slice();
	}
	return 0;
}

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

	/*A = Space, d-pad = Z X ' /, RT = mouse Select*/
	press(SDL_CONTROLLER_BUTTON_A, 1); slice();
	CHECK(key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(!key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 1); slice();
	CHECK(key[SDL_SCANCODE_Z]);
	press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0); slice();
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTY, -30000); slice();
	CHECK(key[SDL_SCANCODE_APOSTROPHE]); /*left stick works like the d-pad*/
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
	/*A small push moves slowly (fine aiming)*/
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTX, 14000);
	slices(10);
	dx = 0; abox_pad_take_mouse(&dx, &dy);
	CHECK(dx >= 0 && dx <= 3);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTX, 0); slices(3);
	dx = dy = 0; abox_pad_take_mouse(&dx, &dy); dx = dy = 0;

	/*Steering: the stick's position is the mouse's, and it springs back*/
	abox_controls.mouse_style = ABOX_MOUSE_STYLE_STEER;
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTX, 32767);
	slices(30);
	dx = 0; abox_pad_take_mouse(&dx, &dy);
	CHECK(dx >= 38 && dx <= 41); /*reach 40 at speed 5*/
	slices(30);
	dx = 0; abox_pad_take_mouse(&dx, &dy);
	CHECK(dx == 0); /*held: stays put, doesn't keep going*/
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTX, 0);
	slices(30);
	dx = 0; abox_pad_take_mouse(&dx, &dy);
	CHECK(dx <= -38 && dx >= -41); /*let go: back to the middle*/
	abox_controls.mouse_style = ABOX_MOUSE_STYLE_POINTER;

	/*Guide tap: menu opens, game paused and gets no input*/
	press(SDL_CONTROLLER_BUTTON_GUIDE, 1); slice();
	CHECK(!abox_overlay.menu_open); /*opens on release*/
	press(SDL_CONTROLLER_BUTTON_GUIDE, 0); slice();
	CHECK(abox_overlay.menu_open && abox_pad_paused());
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); /*A on "Resume"*/
	CHECK(!key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(!abox_overlay.menu_open);

	/*Menu > Controls: switch layout (item 1): standard <-> database, then back*/
	memset(&abox_layout_choice, 0, sizeof(abox_layout_choice));
	abox_layout_choice.have[ABOX_LAYOUT_STANDARD] = abox_layout_choice.have[ABOX_LAYOUT_DATABASE] = 1;
	abox_layout_choice.layout[ABOX_LAYOUT_STANDARD] = abox_controls;
	abox_layout_choice.layout[ABOX_LAYOUT_DATABASE] = abox_controls;
	abox_layout_choice.layout[ABOX_LAYOUT_DATABASE].mouse_speed = 8;
	abox_layout_choice.current = ABOX_LAYOUT_STANDARD;
	press(SDL_CONTROLLER_BUTTON_GUIDE, 1); slice(); press(SDL_CONTROLLER_BUTTON_GUIDE, 0); slice();
	CHECK(go_to("Controls"));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_overlay.menu_page == 1 && !strcmp(abox_menu_title(), "Controls"));
	CHECK(go_to("Layout:"));
	CHECK(abox_overlay.menu_sel == 2); /*after Back and the all-games switch*/
	press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0); slice();
	CHECK(abox_layout_choice.current == ABOX_LAYOUT_DATABASE && abox_controls.mouse_speed == 8);
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_layout_choice.current == ABOX_LAYOUT_STANDARD && abox_controls.mouse_speed != 8);

	/*Back to the main menu, then Picture: screen shape with right*/
	press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
	CHECK(abox_overlay.menu_page == 0);
	CHECK(go_to("Picture"));
	CHECK(abox_menu_submenu(abox_overlay.menu_sel));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_overlay.menu_page == 4 && !strcmp(abox_menu_title(), "Picture"));
	CHECK(go_to("Screen"));
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_settings.screen == ABOX_SCREEN_SQUARE && video_fullscreen_scale == ABOX_SCREEN_SQUARE);
	{
		char path[ABOX_PATH_MAX];
		abox_user_path(path, sizeof(path), "settings.cfg");
		CHECK(abox_file_exists(path)); /*menu changes are saved*/
	}
	/*Shader: None, then each preset. The renderer is kept (it's OpenGL from
	  the start where shaders can run): no blank screen while it changes*/
	{
		int resets = renderer_resets;
		abox_settings.shader[0] = 0;
		CHECK(go_to("Shader"));
		/*stepping only shows the name; the shader you stop on is loaded
		  0.6 s later, so passing others on the way costs nothing*/
		press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
		CHECK(abox_settings.shader[0] == 0);
		SDL_Delay(650); slice();
		CHECK(!strcmp(abox_settings.shader, "CRT Beam.slangp") && renderer_resets == resets);
		press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
		SDL_Delay(650); slice();
		CHECK(abox_settings.shader[0] == 0);
	}
	/*Button guide: what each button does, with the game's own names*/
	abox_layout_choice.jobs = 1;
	strcpy(abox_layout_choice.job_key[0], "Space");
	strcpy(abox_layout_choice.job_name[0], "Thrust");
	strcpy(abox_layout_choice.game_title, "Test Game");
	press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
	CHECK(go_to("Controls"));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(go_to("Buttons: see and change"));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_overlay.menu_page == 2 && !strcmp(abox_menu_title(), "Buttons: Test Game"));
	{
		char label[160];
		int found = 0;
		for (int i = 0; i < abox_menu_count(); i++)
		{
			abox_menu_label(i, label, sizeof(label));
			if (strstr(label, "A") == label && strstr(label, "Thrust (Space)"))
				found = 1;
		}
		CHECK(found);
	}
	/*Change a button: Left/Right for common choices...*/
	strcpy(abox_current_game_id, "t-testgame");
	CHECK(go_to("A      Thrust"));
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(!strcmp(abox_controls.action[ABOX_PAD_A], "Return"));
	CHECK(abox_layout_choice.current == ABOX_LAYOUT_OWN); /*becomes your own layout*/
	/*...or A, then pick any key from the on-screen keyboard*/
	{
		int line = abox_overlay.menu_sel, z = -1;
		press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
		CHECK(abox_overlay.kb_open && abox_overlay.kb_assign == ABOX_PAD_A + 1 && abox_pad_paused());
		for (int k = 0; k < abox_osk_count; k++)
			if (!strcmp(abox_osk_layout[k].label, "Z"))
				z = k;
		abox_overlay.kb_index = z;
		press(SDL_CONTROLLER_BUTTON_A, 1); slice();
		CHECK(!key[SDL_SCANCODE_Z]); /*picking a key doesn't press it in the game*/
		press(SDL_CONTROLLER_BUTTON_A, 0); slice();
		CHECK(!strcmp(abox_controls.action[ABOX_PAD_A], "Z"));
		CHECK(!abox_overlay.kb_open && abox_overlay.menu_open && abox_overlay.menu_sel == line);
		/*B cancels without changing anything*/
		press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
		press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
		CHECK(!strcmp(abox_controls.action[ABOX_PAD_A], "Z") && abox_overlay.menu_open);
		/*Ctrl from the keyboard is saved with its Acorn name*/
		press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
		for (int k = 0; k < abox_osk_count; k++)
			if (!strcmp(abox_osk_layout[k].label, "Ctrl"))
				abox_overlay.kb_index = k;
		press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
		CHECK(!strcmp(abox_controls.action[ABOX_PAD_A], "Ctrl"));
	}
	abox_controls_delete("t-testgame");
	abox_controls_defaults(&abox_controls, ABOX_CTRL_KEYS);
	abox_pad_apply_controls();
	CHECK(go_to("< Back"));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_overlay.menu_page == 1); /*the button guide is inside Controls*/
	press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
	CHECK(abox_overlay.menu_page == 0);

	/*Multi-disc game: swap discs from the menu*/
	abox_discs.count = 2;
	abox_discs.current = 0;
	strcpy(abox_discs.path[0], "disc1.adf");
	strcpy(abox_discs.path[1], "disc2.adf");
	abox_insert_disc_hook = fake_insert;
	CHECK(go_to("Disc 1 of 2 in the drive"));
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_discs.current == 1 && !strcmp(inserted, "disc2.adf"));
	/*A opens the list of discs; choosing one puts it in and resumes*/
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_overlay.menu_page == 3 && abox_overlay.menu_sel == 2);
	{
		char label[160];
		abox_menu_label(1, label, sizeof(label));
		CHECK(!strcmp(label, "Disc 1 \xb7 disc1.adf"));
		abox_menu_label(2, label, sizeof(label));
		CHECK(!strcmp(label, "Disc 2 \xb7 disc2.adf\tin drive"));
	}
	press(SDL_CONTROLLER_BUTTON_DPAD_UP, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_UP, 0); slice();
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_discs.current == 0 && !strcmp(inserted, "disc1.adf") && !abox_overlay.menu_open);
	press(SDL_CONTROLLER_BUTTON_GUIDE, 1); slice(); press(SDL_CONTROLLER_BUTTON_GUIDE, 0); slice();
	CHECK(abox_overlay.menu_open && abox_overlay.menu_page == 0);
	abox_discs.count = 1;

	/*Controller settings page: keys -> RTFM joystick*/
	strcpy(abox_current_game_id, "t-testgame");
	CHECK(go_to("Controls"));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(abox_overlay.menu_page == 1);
	CHECK(go_to("Controller acts as"));
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(abox_controls.mode == ABOX_CTRL_RTFM && !strcmp(joystick_if, "rtfm"));
	CHECK(abox_layout_choice.current == ABOX_LAYOUT_OWN); /*changes here make your own layout*/
	press(SDL_CONTROLLER_BUTTON_B, 1); slice(); press(SDL_CONTROLLER_BUTTON_B, 0); slice();
	CHECK(abox_overlay.menu_open && abox_overlay.menu_page == 0); /*B: back to the main page*/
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

	/*Controller layouts off (all games): the pad presses no keys and the
	  game's joystick is left to Arculator's own mapping*/
	abox_overlay.menu_open = 1;
	abox_overlay.menu_page = 0;
	abox_overlay.menu_sel = 0;
	CHECK(go_to("Controls"));
	press(SDL_CONTROLLER_BUTTON_A, 1); slice(); press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	CHECK(go_to("Controller layouts: < On >"));
	press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1); slice(); press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0); slice();
	CHECK(!abox_settings.pad_layouts);
	CHECK(joystick_state[0].plat_joystick_nr == 1 && joystick_state[1].plat_joystick_nr == 0);
	CHECK(abox_menu_count() == 4); /*Back, the switch, Controller acts as, a note*/
	abox_overlay.menu_open = 0;
	press(SDL_CONTROLLER_BUTTON_A, 1); slice();
	CHECK(!key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();
	press(SDL_CONTROLLER_BUTTON_GUIDE, 1); slice(); press(SDL_CONTROLLER_BUTTON_GUIDE, 0); slice();
	CHECK(abox_overlay.menu_open); /*the menu still opens*/
	abox_overlay.menu_open = 0;
	abox_settings.pad_layouts = 1;
	abox_pad_apply_controls();
	CHECK(joystick_state[0].plat_joystick_nr == 0);
	press(SDL_CONTROLLER_BUTTON_A, 1); slice();
	CHECK(key[SDL_SCANCODE_SPACE]);
	press(SDL_CONTROLLER_BUTTON_A, 0); slice();

	/*The menu by keyboard: Ctrl+End opens it (and frees the mouse), arrows
	  move, Escape closes, and the keys don't reach the game*/
	{
		const int ctrl_end[] = { SDL_SCANCODE_LCTRL, SDL_SCANCODE_END, 0 }, down[] = { SDL_SCANCODE_DOWN, 0 },
			  esc[] = { SDL_SCANCODE_ESCAPE, 0 };
		captured = 1;
		kslice(ctrl_end);
		CHECK(abox_overlay.menu_open && abox_overlay.menu_sel == 0 && abox_overlay.menu_by_desk);
		CHECK(!key[SDL_SCANCODE_END] && abox_mouse_request == ABOX_MOUSE_FREE);
		abox_mouse_request = ABOX_MOUSE_NONE;
		captured = 0;
		kslice(NULL);
		kslice(down);
		CHECK(abox_overlay.menu_sel == 1 && !key[SDL_SCANCODE_DOWN]);
		kslice(NULL);
		kslice(esc);
		CHECK(!abox_overlay.menu_open && abox_mouse_request == ABOX_MOUSE_CAPTURE);
		CHECK(!key[SDL_SCANCODE_ESCAPE]); /*held from the menu: not the game's*/
		kslice(esc);
		CHECK(!key[SDL_SCANCODE_ESCAPE]);
		kslice(NULL);
		kslice(esc);
		CHECK(key[SDL_SCANCODE_ESCAPE]); /*a new press is the game's again*/
		abox_mouse_request = ABOX_MOUSE_NONE;

		/*and by mouse: pointing chooses, a click outside closes it*/
		kslice(NULL);
		ptr_x = 5; ptr_y = 5; ptr_left = 0;
		kslice(ctrl_end);
		kslice(NULL); /*drawn by the video code in the program: here, by hand*/
		abox_overlay.menu_x = 200; abox_overlay.menu_y = 100; abox_overlay.menu_w = 240; abox_overlay.menu_h = 300;
		abox_overlay.menu_title_h = 20; abox_overlay.menu_items_y = 124; abox_overlay.menu_line_h = 20;
		abox_overlay.out_w = 640; abox_overlay.out_h = 512;
		CHECK(abox_overlay.menu_sel == 0); /*not moved yet: nothing chosen*/
		ptr_x = 300; ptr_y = 124 + 20 * 2 + 5;
		kslice(NULL);
		CHECK(abox_overlay.menu_sel == 2);
		ptr_x = 5; ptr_y = 5; ptr_left = 1;
		kslice(NULL);
		CHECK(!abox_overlay.menu_open);
		ptr_left = 0; ptr_x = -1;
		kslice(NULL);
	}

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
	CHECK(dx < -20 && !key[SDL_SCANCODE_Z]);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTX, 0);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTY, -30000); slice();
	CHECK(key[SDL_SCANCODE_APOSTROPHE]);
	SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_RIGHTY, 0); slice();
	press(SDL_CONTROLLER_BUTTON_X, 1); press(SDL_CONTROLLER_BUTTON_Y, 1); slice();
	CHECK(key[SDL_SCANCODE_LSHIFT] && key[SDL_SCANCODE_END]);
	press(SDL_CONTROLLER_BUTTON_X, 0); press(SDL_CONTROLLER_BUTTON_Y, 0); slice();
	abox_controls_defaults(&abox_controls, ABOX_CTRL_KEYS);
	abox_pad_apply_controls();

	/*Two players on a keyboard game: a second pad plays player 2's keys*/
	{
		SDL_VirtualJoystickDesc d2 = desc;
		int dev2;
		SDL_Joystick *v2;
		d2.name = "Test Pad 2";
		dev2 = SDL_JoystickAttachVirtualEx(&d2);
		CHECK(dev2 >= 0);
		v2 = SDL_JoystickOpen(dev2);
		SDL_JoystickSetVirtualAxis(v2, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
		SDL_JoystickSetVirtualAxis(v2, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
		slices(60);
		CHECK(abox_overlay.pads == 2);
		/*no player 2 layout: both pads are player 1*/
		SDL_JoystickSetVirtualButton(v2, SDL_CONTROLLER_BUTTON_A, 1); slice();
		CHECK(key[SDL_SCANCODE_SPACE]);
		SDL_JoystickSetVirtualButton(v2, SDL_CONTROLLER_BUTTON_A, 0); slice();
		/*with one: pad 2 presses player 2's keys, pad 1 stays player 1*/
		memset(&abox_player2, 0, sizeof(abox_player2));
		snprintf(abox_player2.action[ABOX_PAD_A], 32, "Return");
		snprintf(abox_player2.action[ABOX_PAD_LEFT], 32, "Keypad 1");
		abox_player2.count = 2;
		abox_pad_apply_controls();
		SDL_JoystickSetVirtualButton(v2, SDL_CONTROLLER_BUTTON_A, 1); slice();
		CHECK(key[SDL_SCANCODE_RETURN] && !key[SDL_SCANCODE_SPACE]);
		SDL_JoystickSetVirtualButton(v2, SDL_CONTROLLER_BUTTON_A, 0);
		SDL_JoystickSetVirtualButton(v2, SDL_CONTROLLER_BUTTON_DPAD_LEFT, 1); slice();
		CHECK(key[SDL_SCANCODE_KP_1] && !key[SDL_SCANCODE_LEFT]);
		SDL_JoystickSetVirtualButton(v2, SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0); slice();
		press(SDL_CONTROLLER_BUTTON_A, 1); slice();
		CHECK(key[SDL_SCANCODE_SPACE] && !key[SDL_SCANCODE_RETURN]);
		press(SDL_CONTROLLER_BUTTON_A, 0); slice();
		memset(&abox_player2, 0, sizeof(abox_player2));
		abox_pad_apply_controls();
		SDL_JoystickClose(v2);
		SDL_JoystickDetachVirtual(dev2);
		slices(60);
		CHECK(abox_overlay.pads == 1);
	}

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
