/*Arculator 2.2 by Sarah Walker
  Generic SDL-based main window handling*/
#include <sys/time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wx/defs.h>
#include "arc.h"
#include "abox.h"
#include "abox_pad.h"
#include "debugger.h"
#include "disc.h"
#include "ioc.h"
#include "plat_input.h"
#include "plat_video.h"
#include "vidc.h"
#include "video.h"
#include "video_sdl2.h"

static int winsizex = 0, winsizey = 0;
static int win_doresize = 0;
static int win_dofullscreen = 0;
static int abox_leave_fullscreen = 0, abox_reenter_fullscreen = 0;
static int win_dosetresize = 0;
static int win_renderer_reset = 0;

void updatewindowsize(int x, int y)
{
	winsizex = (x*(video_scale + 1)) / 2;
	winsizey = (y*(video_scale + 1)) / 2;
	win_doresize = 1;
}

static void sdl_enable_mouse_capture()
{
	mouse_capture_enable();
	SDL_SetWindowGrab(sdl_main_window, SDL_TRUE);
	mousecapture = 1;
	updatemips = 1;
}

static void sdl_disable_mouse_capture()
{
	SDL_SetWindowGrab(sdl_main_window, SDL_FALSE);
	mouse_capture_disable();
	mousecapture = 0;
	updatemips = 1;
}

static volatile int quited = 0;
static volatile int pause_main_thread = 0;

static SDL_mutex *main_thread_mutex = NULL;

static volatile int main_thread_done = 1;
/*Archimedes' Box: SDL_GetTicks() each time round the loop, so the window
  side can tell a frozen emulator from a busy one*/
static volatile Uint32 main_thread_beat;
Uint32 arc_main_thread_beat(void)
{
	return main_thread_beat;
}
static int arc_main_thread(void *p)
{
	main_thread_done = 0;
	rpclog("Arculator startup\n");

	arc_init();

	if (!video_renderer_init(NULL))
	{
		fatal("Video renderer init failed");
	}
	input_init();

	arc_update_menu();

	struct timeval tp;
	time_t last_seconds = 0;

	while (!quited)
	{
		main_thread_beat = SDL_GetTicks();
		LOG_EVENT_LOOP("event loop\n");
		if (gettimeofday(&tp, NULL) == -1)
		{
			perror("gettimeofday");
			fatal("gettimeofday failed\n");
		}
		else if (!last_seconds)
		{
			last_seconds = tp.tv_sec;
			rpclog("start time = %d\n", last_seconds);
		}
		else if (last_seconds != tp.tv_sec)
		{
			updateins();
			last_seconds = tp.tv_sec;
		}
		SDL_Event e;
		while (SDL_PollEvent(&e) != 0)
		{
			if (e.type == SDL_QUIT)
			{
//                                quited = 1;
				arc_stop_emulation();
			}
			if (e.type == SDL_MOUSEBUTTONUP)
			{
				if (e.button.button == SDL_BUTTON_LEFT && !mousecapture && !abox_overlay.menu_open)
				{
					rpclog("Mouse click -- enabling mouse capture\n");
					sdl_enable_mouse_capture();
				}
				else if (e.button.button == SDL_BUTTON_RIGHT && !mousecapture && !abox_overlay.menu_open)
				{
					arc_popup_menu();
				}
			}
			if (e.type == SDL_WINDOWEVENT)
			{
				switch (e.window.event)
				{
					case SDL_WINDOWEVENT_FOCUS_LOST:
					case SDL_WINDOWEVENT_MINIMIZED:
					case SDL_WINDOWEVENT_HIDDEN:
					if (mousecapture)
					{
						rpclog("Focus lost -- disabling mouse capture\n");
						sdl_disable_mouse_capture();
					}
					break;

					default:
					break;
				}
			}
		}

		/*Resize window to match screen mode*/
		/*Archimedes' Box: with a bezel on, the window is 16:9 (the bezel
		  fills it, the game sits in its 4:3 middle)*/
		{
			static int bezel_was = -1;
			int bezel_now = abox_settings.bezel_on && abox_settings.bezel[0];
			if (bezel_now != bezel_was)
			{
				bezel_was = bezel_now;
				if (winsizey)
					win_doresize = 1;
			}
		}
		/*Archimedes' Box: the window frame setting (in-game menu, Picture)*/
		if (abox_frame_request && !fullscreen)
		{
			abox_frame_request = 0;
			SDL_SetWindowBordered(sdl_main_window, abox_settings.borderless ? SDL_FALSE : SDL_TRUE);
			win_doresize = 1;
		}
		if (!fullscreen && win_doresize)
		{
			SDL_Rect rect;
			int want_x = abox_settings.bezel_on && abox_settings.bezel[0] ? (winsizey * 16 + 8) / 9 : winsizex;

			win_doresize = 0;

			SDL_GetWindowSize(sdl_main_window, &rect.w, &rect.h);
			if (rect.w != want_x || rect.h != winsizey)
			{
				rpclog("Resizing window to %d, %d\n", winsizex, winsizey);
				SDL_GetWindowPosition(sdl_main_window, &rect.x, &rect.y);
				SDL_SetWindowSize(sdl_main_window, want_x, winsizey);
				SDL_SetWindowPosition(sdl_main_window, rect.x, rect.y);
			}
		}

		/*Archimedes' Box: requests from the controller / in-game menu*/
		if (abox_quit_request)
		{
			abox_quit_request = 0;
			/*Give the mouse and the screen back first, then stop*/
			if (mousecapture)
				sdl_disable_mouse_capture();
			if (fullscreen)
			{
				SDL_SetWindowFullscreen(sdl_main_window, 0);
				fullscreen = 0;
			}
			arc_stop_emulation();
		}
		abox_leave_fullscreen = 0;
		if (abox_fullscreen_request)
		{
			int r = abox_fullscreen_request;
			abox_fullscreen_request = ABOX_FS_NONE;
			if (r == ABOX_FS_ENTER && !fullscreen)
				win_dofullscreen = 1;
			else if (r == ABOX_FS_LEAVE && fullscreen)
				abox_leave_fullscreen = 1;
			else if (r == ABOX_FS_MOVE && fullscreen)
				abox_leave_fullscreen = abox_reenter_fullscreen = 1;
		}

		/*Toggle fullscreen with RWIN-Enter (Alt-Enter, Cmd-Enter),
		  or enter by selecting Fullscreen from the menu.*/
		if (win_dofullscreen ||
			(key[KEY_RWIN] && key[KEY_ENTER] && !fullscreen)
		)
		{
			win_dofullscreen = 0;

			abox_place_on_monitor(sdl_main_window);
			SDL_RaiseWindow(sdl_main_window);
			SDL_SetWindowFullscreen(sdl_main_window, SDL_WINDOW_FULLSCREEN_DESKTOP);
			sdl_enable_mouse_capture();
			fullscreen = 1;
		} else if (fullscreen && (abox_leave_fullscreen
			/*(Ctrl-End opens the in-game menu now: Full screen is there)*/
			/*Toggle with RWIN-Enter*/
			|| (key[KEY_RWIN] && key[KEY_ENTER])
		))
		{
			SDL_SetWindowFullscreen(sdl_main_window, 0);
			sdl_disable_mouse_capture();

			fullscreen=0;
			abox_frame_request = 1;
			if (fullborders) updatewindowsize(800,600);
			else             updatewindowsize(672,544);
		}
		/*The in-game menu frees the mouse to be clicked, and takes it back*/
		if (abox_mouse_request == ABOX_MOUSE_FREE)
		{
			abox_mouse_request = ABOX_MOUSE_NONE;
			if (mousecapture)
				sdl_disable_mouse_capture();
		}
		else if (abox_mouse_request == ABOX_MOUSE_CAPTURE)
		{
			abox_mouse_request = ABOX_MOUSE_NONE;
			if (!mousecapture)
				sdl_enable_mouse_capture();
		}
		if (abox_reenter_fullscreen && !fullscreen)
		{
			abox_reenter_fullscreen = 0;
			win_dofullscreen = 1;
		}

		if (win_renderer_reset)
		{
			win_renderer_reset = 0;

			if (!video_renderer_reinit(NULL))
				fatal("Video renderer init failed");
		}

		/*test scripts: ABOX_TEST_CRASH=<seconds> crashes on purpose, to
		  check the crash report; ABOX_TEST_FREEZE=<seconds> stops the
		  emulation thread, to check closing and the watchdog*/
		{
			static Uint32 test_t0;
			static const char *crash_at = (const char *)-1, *freeze_at;
			if (crash_at == (const char *)-1)
			{
				crash_at = getenv("ABOX_TEST_CRASH");
				freeze_at = getenv("ABOX_TEST_FREEZE");
				test_t0 = SDL_GetTicks();
			}
			if (crash_at && SDL_GetTicks() - test_t0 > (Uint32)atoi(crash_at) * 1000)
				*(volatile int *)0 = 0;
			if (freeze_at && SDL_GetTicks() - test_t0 > (Uint32)atoi(freeze_at) * 1000)
				for (;;)
					SDL_Delay(1000);
		}

		// Run for 10 ms of processor time
		SDL_LockMutex(main_thread_mutex);
		if (!pause_main_thread)
			arc_run();
		SDL_UnlockMutex(main_thread_mutex);

		// Sleep to make it up to 10 ms of real time
		static Uint32 last_timer_ticks = 0;
		static int timer_offset = 0;
		Uint32 current_timer_ticks = SDL_GetTicks();
		Uint32 ticks_since_last = current_timer_ticks - last_timer_ticks;
		last_timer_ticks = current_timer_ticks;
		timer_offset += 10 - (int)ticks_since_last;
		// rpclog("timer_offset now %d; %d ticks since last; delaying %d\n", timer_offset, ticks_since_last, 10 - ticks_since_last);
		if (timer_offset > 100 || timer_offset < -100)
		{
			timer_offset = 0;
		}
		else if (abox_turbo_active())
		{
			timer_offset = 0; /*Archimedes' Box fast-forward: don't wait*/
		}
		else if (timer_offset > 0)
		{
			SDL_Delay(timer_offset);
		}

		if (updatemips)
		{
			char s[80];

			if (abox_turbo_active())
				sprintf(s, "%s - %s", ABOX_NAME, abox_turbo_state() == ABOX_TURBO_STARTING ? "Starting game..." : "Fast loading...");
			else
				sprintf(s, "%s - %i%% - %s", ABOX_NAME, inssec, mousecapture ? "Press CTRL-END to release mouse" : "Click to capture mouse");
			vidc_framecount = 0;
			if (!fullscreen)
				SDL_SetWindowTitle(sdl_main_window, s);
			updatemips=0;
		}
	}
	rpclog("SHUTTING DOWN\n");

	arc_close();

	input_close();

	video_renderer_close();

	SDL_DestroyWindow(sdl_main_window);

	main_thread_done = 1;
	return 0;
}

static SDL_Thread *main_thread;
void arc_start_main_thread(void *wx_window, void *wx_menu)
{
	quited = 0;
	pause_main_thread = 0;
	main_thread_done = 0;
	main_thread_beat = SDL_GetTicks();
	main_thread_mutex = SDL_CreateMutex();
	main_thread = SDL_CreateThread(arc_main_thread, "Main Thread", (void *)NULL);
}

void arc_stop_main_thread()
{
	quited = 1;
	SDL_WaitThread(main_thread, NULL);
	SDL_DestroyMutex(main_thread_mutex);
	main_thread_mutex = NULL;
}

/*Archimedes' Box: stopping in two halves, so the window system keeps
  running (and a "closing" window can be shown) while the emulation
  thread saves discs and shuts down*/
void arc_request_stop_main_thread()
{
	quited = 1;
}

int arc_main_thread_stopped()
{
	return main_thread_done;
}

void arc_finish_stop_main_thread()
{
	SDL_WaitThread(main_thread, NULL);
	SDL_DestroyMutex(main_thread_mutex);
	main_thread_mutex = NULL;
}

void arc_pause_main_thread()
{
	SDL_LockMutex(main_thread_mutex);
	pause_main_thread = 1;
	SDL_UnlockMutex(main_thread_mutex);
}

void arc_resume_main_thread()
{
	SDL_LockMutex(main_thread_mutex);
	pause_main_thread = 0;
	SDL_UnlockMutex(main_thread_mutex);
}

void arc_do_reset()
{
	debugger_start_reset();
	SDL_LockMutex(main_thread_mutex);
	arc_reset();
	SDL_UnlockMutex(main_thread_mutex);
	debugger_end_reset();
}

void arc_disc_change(int drive, char *fn)
{
	int is_indebug = indebug;

	rpclog("arc_disc_change: drive=%i fn=%s\n", drive, fn);

	if (!is_indebug)
		SDL_LockMutex(main_thread_mutex);

	disc_close(drive);
	strcpy(discname[drive], fn);
	disc_load(drive, discname[drive]);
	ioc_discchange(drive);

	if (!is_indebug)
		SDL_UnlockMutex(main_thread_mutex);
}

void arc_disc_eject(int drive)
{
	int is_indebug = indebug;

	rpclog("arc_disc_eject: drive=%i\n", drive);

	if (!is_indebug)
		SDL_LockMutex(main_thread_mutex);

	ioc_discchange(drive);
	disc_close(drive);
	discname[drive][0] = 0;

	if (!is_indebug)
		SDL_UnlockMutex(main_thread_mutex);
}

void arc_renderer_reset()
{
	win_renderer_reset = 1;
}

void arc_set_display_mode(int new_display_mode)
{
	int is_indebug = indebug;

	if (!is_indebug)
		SDL_LockMutex(main_thread_mutex);

	display_mode = new_display_mode;
	clearbitmap();
	setredrawall();

	if (!is_indebug)
		SDL_UnlockMutex(main_thread_mutex);
}

void arc_set_dblscan(int new_dblscan)
{
	int is_indebug = indebug;

	if (!is_indebug)
		SDL_LockMutex(main_thread_mutex);

	dblscan = new_dblscan;
	clearbitmap();

	if (!is_indebug)
		SDL_UnlockMutex(main_thread_mutex);
}

void arc_set_resizeable()
{
	win_dosetresize = 1;
}

void arc_enter_fullscreen()
{
	win_dofullscreen = 1;
}

/*The pointer over the game window, for the in-game menu*/
int abox_window_pointer(int *x, int *y, int *w, int *h, int *left)
{
	Uint32 b;
	if (!sdl_main_window || SDL_GetMouseFocus() != (SDL_Window *)sdl_main_window)
		return 0;
	b = SDL_GetMouseState(x, y);
	SDL_GetWindowSize((SDL_Window *)sdl_main_window, w, h);
	*left = (b & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
	return 1;
}
