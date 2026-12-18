/*Arculator 2.2 by Sarah Walker
  Win32-specific main window handling*/
#define BITMAP __win_bitmap
#include <windows.h>
#undef BITMAP
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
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

#ifndef LONG_PARAM
#define LONG_PARAM wxIntPtr
#endif

#ifndef INT_PARAM
#define INT_PARAM wxInt32
#endif

void wx_winsendmessage(void *window, int msg, INT_PARAM wParam, LONG_PARAM lParam);

static void *wx_window_ptr;
static char szClassName[ ] = "WindowsApp";
static HWND ghwnd = NULL;
static HMENU menu = 0;
static HINSTANCE hinstance;
static HANDLE main_thread_h;
static HANDLE ui_thread_h;
/*Archimedes' Box: set when each thread has really finished (the window
  thread's arc_close saves the discs), so stopping can wait for both while
  the window system keeps running; and the emulation loop's last time
  round, for the freeze watchdog. (_beginthread handles close themselves
  when the thread ends, so they can't be waited on.)*/
static volatile int main_done = 1, ui_done = 1;
static volatile unsigned int main_beat;
static RECT arcclip, oldclip;

static SDL_mutex *main_thread_mutex = NULL;

LRESULT CALLBACK WindowProcedure (HWND, UINT, WPARAM, LPARAM);

static int winsizex = 0, winsizey = 0;
static int win_doresize = 0;
static int win_dofullscreen = 0;
static int abox_leave_fullscreen = 0, abox_reenter_fullscreen = 0;
void arc_send_close(void);
static int win_renderer_reset = 0;

static int pause_main_thread = 0;

static int infocus = 0;

void updatewindowsize(int x, int y)
{
	winsizex = (x*(video_scale + 1)) / 2;
	winsizey = (y*(video_scale + 1)) / 2;
	win_doresize = 1;
}

static void window_create(void *wx_menu)
{
	WNDCLASSEX wincl;
	HMENU native_menu;
	int count, c;

	hinstance = (HINSTANCE)GetModuleHandle(NULL);

	/* The Window structure */
	wincl.hInstance = hinstance;
	wincl.lpszClassName = szClassName;
	wincl.lpfnWndProc = WindowProcedure;      /* This function is called by windows */
	wincl.style = CS_DBLCLKS;                 /* Catch double-clicks */
	wincl.cbSize = sizeof(WNDCLASSEX);

	/* Use default icon and mouse-pointer */
	/*Archimedes' Box: the program's icon on the game window too*/
	wincl.hIcon = LoadIcon(hinstance, "ICON_ACORN");
	wincl.hIconSm = LoadIcon(hinstance, "ICON_ACORN");
	wincl.hCursor = NULL;//LoadCursor (NULL, IDC_ARROW);
	wincl.lpszMenuName = NULL;                 /* No menu */
	wincl.cbClsExtra = 0;                      /* No extra bytes after the window class */
	wincl.cbWndExtra = 0;                      /* structure or the window instance */
	/* Use Windows's default color as the background of the window */
	wincl.hbrBackground = (HBRUSH) COLOR_BACKGROUND;

	menu = CreateMenu();//wx_getnativemenu(wx_menu);//NULL;//LoadMenu(hThisInstance,TEXT("MainMenu"));
	native_menu = (HMENU)wx_getnativemenu(wx_menu);
	count = GetMenuItemCount(native_menu);

	for (c = 0; c < count; c++)
	{
		char label[256];
		MENUITEMINFO info;

		memset(&info, 0, sizeof(MENUITEMINFO));
		info.cbSize = sizeof(MENUITEMINFO);
		info.fMask = MIIM_TYPE | MIIM_ID;
		info.fType = MFT_STRING;
		info.cch = 256;
		info.dwTypeData = label;
		if (GetMenuItemInfo(native_menu, c, 1, &info))
			AppendMenu(menu, MF_STRING | MF_POPUP, (UINT)GetSubMenu(native_menu, c), info.dwTypeData);
	}

	/* Register the window class, and if it fails quit the program */
	if (!RegisterClassEx(&wincl))
		fatal("Can not register window class\n");

	/* The class is registered, let's create the program*/
	ghwnd = CreateWindowEx (
	   0,                   /* Extended possibilites for variation */
	   szClassName,         /* Classname */
	   "Arculator " VERSION_STRING,    /* Title Text */
	   WS_OVERLAPPEDWINDOW&~(WS_MAXIMIZEBOX|WS_SIZEBOX), /* default window */
	   CW_USEDEFAULT,       /* Windows decides the position */
	   CW_USEDEFAULT,       /* where the window ends up on the screen */
	   800+(GetSystemMetrics(SM_CXFIXEDFRAME)*2),/* The programs width */
	   600+(GetSystemMetrics(SM_CYFIXEDFRAME)*2)+GetSystemMetrics(SM_CYMENUSIZE)+GetSystemMetrics(SM_CYCAPTION)+2, /* and height in pixels */
	   HWND_DESKTOP,        /* The window is a child-window to desktop */
	   menu,                /* Menu */
	   hinstance,           /* Program Instance handler */
	   NULL                 /* No Window Creation data */
	   );

	/* Make the window visible on the screen */
	ShowWindow(ghwnd, 1);
	abox_force_foreground(ghwnd);
}


/*Archimedes' Box: puts a window of ours in front and gives it the keyboard.
  Between the library closing and the game window opening (and back) none
  of our windows is showing for a moment, so Windows hands the foreground
  to the shell (the Start menu or taskbar flashes) and the new window opens
  behind everything. Joining the foreground thread's input for the call is
  the documented way to be allowed to take the foreground back.*/
void abox_force_foreground(void *window)
{
	HWND h = (HWND)window;
	HWND fg = GetForegroundWindow();
	DWORD me = GetCurrentThreadId();
	DWORD them = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
	if (!h)
		return;
	if (IsIconic(h))
		ShowWindow(h, SW_RESTORE);
	if (them && them != me)
		AttachThreadInput(me, them, TRUE);
	BringWindowToTop(h);
	SetForegroundWindow(h);
	SetActiveWindow(h);
	SetFocus(h);
	if (them && them != me)
		AttachThreadInput(me, them, FALSE);
}

static volatile int quited = 0;
/*Archimedes' Box: set by the window thread when focus is lost, handled by the
  emulation thread (which owns the SDL window)*/
static volatile int abox_release_mouse_request = 0;

/*Hands the mouse back to Windows: no grab, no clipping, cursor visible.
  Called on the emulation thread.*/
static void abox_release_mouse(void)
{
	mouse_capture_disable();
	mousecapture = 0;
	ClipCursor(NULL);
	SDL_ShowCursor(SDL_ENABLE);
	updatemips = 1;
}

/*Takes the mouse for the game: kept inside the window (fullscreen: the
  whole screen), hidden, moving the emulated mouse*/
static void abox_capture_mouse(void)
{
	if (!fullscreen)
	{
		GetClipCursor(&oldclip);
		GetWindowRect(ghwnd, &arcclip);
		arcclip.left += GetSystemMetrics(SM_CXFIXEDFRAME) + 10;
		arcclip.right -= GetSystemMetrics(SM_CXFIXEDFRAME) + 10;
		arcclip.top += GetSystemMetrics(SM_CXFIXEDFRAME) + GetSystemMetrics(SM_CYMENUSIZE) + GetSystemMetrics(SM_CYCAPTION) + 10;
		arcclip.bottom -= GetSystemMetrics(SM_CXFIXEDFRAME) + 10;
		ClipCursor(&arcclip);
		mousecapture = 1;
	}
	updatemips = 1;
	mouse_capture_enable();
}

/*The pointer over the game window, for the in-game menu*/
int abox_window_pointer(int *x, int *y, int *w, int *h, int *left)
{
	POINT pt;
	RECT rc;
	if (!ghwnd || !GetCursorPos(&pt) || !ScreenToClient(ghwnd, &pt) || !GetClientRect(ghwnd, &rc))
		return 0;
	if (pt.x < 0 || pt.y < 0 || pt.x >= rc.right || pt.y >= rc.bottom || GetForegroundWindow() != ghwnd)
		return 0;
	*x = pt.x;
	*y = pt.y;
	*w = rc.right;
	*h = rc.bottom;
	*left = (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
	return 1;
}

/*Archimedes' Box: Windows normally wakes sleeping threads every 15.6 ms,
  so Sleep(1) sleeps ~16 ms and GetTickCount moves in 16 ms steps. The
  emulator runs 10 ms slices, which then come in uneven bursts (judder).
  Ask for 1 ms timer precision while the game runs (winmm, loaded here so
  nothing else has to link it), and time slices with the precise counter.*/
typedef UINT (WINAPI *abox_time_period_fn)(UINT);
static HMODULE abox_winmm;

static void abox_timer_precision(int on)
{
	abox_time_period_fn fn;
	if (!abox_winmm)
		abox_winmm = LoadLibraryA("winmm.dll");
	if (!abox_winmm)
		return;
	fn = (abox_time_period_fn)(void *)GetProcAddress(abox_winmm, on ? "timeBeginPeriod" : "timeEndPeriod");
	if (fn)
		fn(1);
}

void mainthread(LPVOID param)
{
	int frames = 0;
	long long draw_count = 0; /*microseconds of emulation owed*/
	LARGE_INTEGER freq, old_time, new_time;
	DWORD current_thread = GetCurrentThreadId();
	DWORD window_thread = GetWindowThreadProcessId(ghwnd, NULL);

	AttachThreadInput(window_thread, current_thread, TRUE);

	if (!video_renderer_init(ghwnd))
	{
		MessageBox(ghwnd, "Video renderer init failed", "Arculator error", MB_OK);
		exit(-1);
	}
	input_init();

	arc_update_menu();

	abox_timer_precision(1);
	QueryPerformanceFrequency(&freq);
	QueryPerformanceCounter(&old_time);
	while (!quited)
	{
		main_beat = SDL_GetTicks();
		/*test scripts: ABOX_TEST_CRASH=<seconds> crashes on purpose,
		  ABOX_TEST_FREEZE=<seconds> stops this thread (see wx-sdl2.c)*/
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
					Sleep(1000);
		}
		QueryPerformanceCounter(&new_time);
		draw_count += (new_time.QuadPart - old_time.QuadPart) * 1000000 / freq.QuadPart;
		old_time = new_time;

		SDL_LockMutex(main_thread_mutex);
		/*Archimedes' Box: while fast-forwarding, run without waiting*/
		if ((draw_count > 0 || abox_turbo_active()) && !pause_main_thread)
		{
			if (abox_turbo_active())
				draw_count = 0;
			else
				draw_count -= 10000; /*one 10 ms slice*/
			if (draw_count > 80000) /*far behind (window dragged...): don't race to catch up*/
				draw_count = 0;

			arc_run();

			frames++;
			SDL_UnlockMutex(main_thread_mutex);
		}
		else
		{
			SDL_UnlockMutex(main_thread_mutex);
			Sleep(1);
		}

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
		/*Archimedes' Box: the window frame setting (in-game menu, Picture):
		  without it the window has no border, title bar or menu, for a
		  clean window beside other programs or for capture*/
		if (abox_frame_request && !fullscreen)
		{
			abox_frame_request = 0;
			/*The game window is ours (SDL draws into it), so its frame is
			  changed the Windows way: the same style it was made with, or
			  a plain popup window with no frame, title bar or menu*/
			{
				LONG style = GetWindowLong(ghwnd, GWL_STYLE);
				const LONG framed = WS_OVERLAPPEDWINDOW & ~(WS_MAXIMIZEBOX | WS_SIZEBOX);
				style &= ~(framed | WS_POPUP);
				style |= abox_settings.borderless ? WS_POPUP : framed;
				SetMenu(ghwnd, abox_settings.borderless ? NULL : menu);
				SetWindowLong(ghwnd, GWL_STYLE, style);
				SetWindowPos(ghwnd, NULL, 0, 0, 0, 0,
				             SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
			}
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
				SDL_GetWindowPosition(sdl_main_window, &rect.x, &rect.y);
				SDL_SetWindowSize(sdl_main_window, want_x, winsizey);
				SDL_SetWindowPosition(sdl_main_window, rect.x, rect.y);
			}
		}

		/*Archimedes' Box: never keep the mouse when the window isn't the one
		  in use (minimised, hidden, another window in front)*/
		if (abox_release_mouse_request ||
		    ((mouse_capture_active() || mousecapture) &&
		     (GetForegroundWindow() != ghwnd || IsIconic(ghwnd) || !IsWindowVisible(ghwnd))))
		{
			abox_release_mouse_request = 0;
			if (mouse_capture_active() || mousecapture)
				abox_release_mouse();
		}

		/*Archimedes' Box: the in-game menu frees the mouse to be clicked,
		  and takes it back after*/
		if (abox_mouse_request == ABOX_MOUSE_FREE)
		{
			abox_mouse_request = ABOX_MOUSE_NONE;
			if (mouse_capture_active() || mousecapture)
				abox_release_mouse();
		}
		else if (abox_mouse_request == ABOX_MOUSE_CAPTURE)
		{
			abox_mouse_request = ABOX_MOUSE_NONE;
			if (!mousecapture && GetForegroundWindow() == ghwnd)
				abox_capture_mouse();
		}

		/*Archimedes' Box: requests from the controller / in-game menu*/
		if (abox_quit_request)
		{
			abox_quit_request = 0;
			/*Give the mouse and the screen back first, then close*/
			abox_release_mouse();
			if (fullscreen)
			{
				SDL_SetWindowFullscreen(sdl_main_window, 0);
				fullscreen = 0;
			}
			arc_send_close();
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
			{
				abox_leave_fullscreen = 1; /*leave, then re-enter on the new monitor*/
				abox_reenter_fullscreen = 1;
			}
		}

		if (win_dofullscreen)
		{
			win_dofullscreen = 0;

			SetMenu(ghwnd, 0);
			abox_place_on_monitor(sdl_main_window);
			SDL_RaiseWindow(sdl_main_window);
			SDL_SetWindowFullscreen(sdl_main_window, SDL_WINDOW_FULLSCREEN_DESKTOP);
			mouse_capture_enable();
			fullscreen = 1;

		}

		if (win_renderer_reset)
		{
			win_renderer_reset = 0;

			if (!video_renderer_reinit(ghwnd))
			{
				MessageBox(ghwnd, "Video renderer init failed", "Arculator error", MB_OK);
				exit(-1);
			}
		}

		/*(Ctrl-End opens the in-game menu now: Full screen is there)*/
		if (abox_leave_fullscreen)
		{
			mouse_capture_disable();
			SDL_SetWindowFullscreen(sdl_main_window, 0);
			if (!abox_settings.borderless)
				SetMenu(ghwnd, menu);
			abox_frame_request = 1;

			fullscreen=0;
			if (fullborders) updatewindowsize(800,600);
			else             updatewindowsize(672,544);
		}
		if (abox_reenter_fullscreen && !fullscreen)
		{
			abox_reenter_fullscreen = 0;
			win_dofullscreen = 1;
		}

		if (updatemips)
		{
			char s[80];
			if (abox_turbo_active())
				sprintf(s, "%s - %s", ABOX_NAME, abox_turbo_state() == ABOX_TURBO_STARTING ? "Starting game..." : "Fast loading...");
			else
				sprintf(s, "%s - %i%% - %s", ABOX_NAME, inssec, mousecapture ? "Press CTRL-END to release mouse" : "Click to capture mouse");
			vidc_framecount = 0;
			if (!fullscreen) SetWindowText(ghwnd, s);
			updatemips=0;
		}
	}

	abox_release_mouse();
	if (fullscreen)
	{
		SDL_SetWindowFullscreen(sdl_main_window, 0);
		fullscreen = 0;
	}
	video_renderer_close();
	ClipCursor(NULL);
	AttachThreadInput(current_thread, window_thread, FALSE);
	abox_timer_precision(0);
	main_done = 1;
}

static void arc_main_thread(LPVOID wx_menu)
{
	MSG messages;

	rpclog("Arculator startup\n");

	window_create(wx_menu);

	if (arc_init())
	{
		MessageBox(NULL, "Configured ROM set is not available.\nConfiguration could not be run.", "Arculator", MB_OK);

		arc_close();
		UnregisterClass(szClassName, hinstance);
		main_done = 1; /*never started*/
		ui_done = 1;
		arc_stop_emulation();

		return;
	}

	arc_update_menu();

	main_thread_h = (HANDLE)_beginthread(mainthread, 0, NULL);

	while (GetMessage(&messages, NULL, 0, 0))
	{
		/* Translate virtual-key messages into character messages */
		TranslateMessage(&messages);
		/* Send message to WindowProcedure */
		DispatchMessage(&messages);

	}

	/*the window has gone: stop the emulation loop before arc_close frees
	  what it is using (it used to carry on until the program's stop
	  event was handled, racing arc_close)*/
	quited = 1;
	while (!main_done)
		Sleep(5);
	arc_close();
	UnregisterClass(szClassName, hinstance);
	ui_done = 1;
}

void arc_start_main_thread(void *wx_window, void *wx_menu)
{
	quited = 0;
	pause_main_thread = 0;
	main_done = 0;
	ui_done = 0;
	main_beat = SDL_GetTicks();
	main_thread_mutex = SDL_CreateMutex();
	wx_window_ptr = wx_window;
	ui_thread_h = (HANDLE)_beginthread(arc_main_thread, 0, wx_menu);
}

void arc_stop_main_thread()
{
	quited = 1;
	while (!main_done)
		Sleep(5);
	SDL_DestroyMutex(main_thread_mutex);
	main_thread_mutex = NULL;
}

void arc_request_stop_main_thread()
{
	quited = 1;
}

/*both threads: the emulation loop, and the window thread's arc_close*/
int arc_main_thread_stopped()
{
	return main_done && ui_done;
}

void arc_finish_stop_main_thread()
{
	SDL_DestroyMutex(main_thread_mutex);
	main_thread_mutex = NULL;
}

unsigned int arc_main_thread_beat(void)
{
	return main_beat;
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

void arc_enter_fullscreen()
{
	win_dofullscreen = 1;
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

#define TIMER_1SEC 1
LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)                  /* handle the messages */
	{
		case WM_CREATE:
		SetTimer(hwnd, TIMER_1SEC, 1000, NULL);
		break;

		case WM_COMMAND:
		/* pass through commands to wx window */
		wx_winsendmessage(wx_window_ptr, message, wParam, lParam);
		return 0;

		case WM_SETFOCUS:
		infocus=1;
		break;
		case WM_KILLFOCUS:
		infocus=0;
		/*Archimedes' Box: free the cursor straight away, whatever captured it
		  (a click, or fullscreen); the emulation thread finishes the release*/
		ClipCursor(NULL);
		abox_release_mouse_request = 1;
		break;
		case WM_SIZE:
		if (wParam == SIZE_MINIMIZED)
		{
			ClipCursor(NULL);
			abox_release_mouse_request = 1;
		}
		break;
		case WM_CLOSE:
		ClipCursor(NULL);
		abox_release_mouse_request = 1;
		break;
		case WM_LBUTTONUP:
		/*(not while the in-game menu is up: clicks are for it)*/
		if (!mousecapture && !fullscreen && !pause_main_thread && GetForegroundWindow() == hwnd && !abox_overlay.menu_open)
			abox_capture_mouse();
		break;

		case WM_TIMER:
		if (wParam == TIMER_1SEC)
			updateins();
		break;

		case WM_DESTROY:
		ClipCursor(NULL);
		arc_stop_emulation();
		SetMenu(hwnd, 0);
		PostMessage(hwnd, WM_QUIT, 0, 0);
		break;
	}
	return DefWindowProc (hwnd, message, wParam, lParam);
}

void arc_send_close()
{
	PostMessage(ghwnd, WM_CLOSE, 0, 0);
}
