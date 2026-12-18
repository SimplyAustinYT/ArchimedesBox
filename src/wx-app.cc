/*Arculator 2.1 by Sarah Walker
  wxApp implementation
  Menus are also handled here*/
#include <sstream>
#include <thread>
#include <chrono>
#include <SDL.h>

#ifdef _WIN32
#define BITMAP WINDOWS_BITMAP
#include "wx-app.h"
#include <wx/xrc/xmlres.h>
#include <wx/event.h>
#include <wx/filename.h>

#include <windows.h>
#include <windowsx.h>
#undef BITMAP
#else
#include "wx-app.h"
#include <wx/xrc/xmlres.h>
#include <wx/event.h>
#endif

#include "wx-config.h"
#include "wx-config_sel.h"
#include "wx-console.h"
#include "wx-library.h"
#include "wx-launch.h"
#include "wx-riscos.h"
#include "abox_update.h"

extern "C"
{
	#include "arc.h"
	#include "abox.h"
	#include "abox_crash.h"
	#include "abox_gamedb.h"
	#include "abox_pad.h"
	#include "config.h"
	#include "debugger.h"
	#include "disc.h"
	#include "plat_joystick.h"
	#include "plat_video.h"
	#include "romload.h"
	#include "sound.h"
	#include "video.h"
}

extern void InitXmlResource();

wxDEFINE_EVENT(WX_STOP_EMULATION_EVENT, wxCommandEvent);
wxDEFINE_EVENT(WX_POPUP_MENU_EVENT, PopupMenuEvent);
wxDEFINE_EVENT(WX_UPDATE_MENU_EVENT, UpdateMenuEvent);
wxDEFINE_EVENT(WX_PRINT_ERROR_EVENT, wxCommandEvent);
#ifdef _WIN32
wxDEFINE_EVENT(WX_WIN_SEND_MESSAGE_EVENT, WinSendMessageEvent);
#endif

wxBEGIN_EVENT_TABLE(Frame, wxFrame)
wxEND_EVENT_TABLE()

wxIMPLEMENT_APP_NO_MAIN(App);

App::App()
{
	this->frame = NULL;
}

void App::OnEventLoopEnter(wxEventLoopBase *loop)
{
	AboxNoteLoopEnter(loop);
	wxApp::OnEventLoopEnter(loop);
}

void App::OnAssertFailure(const wxChar *file, int line, const wxChar *func, const wxChar *cond, const wxChar *msg)
{
	rpclog("Archimedes' Box: wxWidgets check failed: %s:%d in %s(): %s: %s\n",
	       (const char *)wxString(file).utf8_str(), line, (const char *)wxString(func).utf8_str(),
	       (const char *)wxString(cond).utf8_str(), (const char *)wxString(msg).utf8_str());
	wxApp::OnAssertFailure(file, line, func, cond, msg);
}

/*Archimedes' Box: how the last run ended, said plainly once. If it keeps
  crashing as it starts, offer one start without the display extras
  (shader, bezel, fullscreen), which are the settings most likely to stop a
  graphics driver.*/
static void TellAboutLastRun()
{
	const abox_crash_previous_t *p = abox_crash_previous();
	wxString game;
	if (p->game[0])
	{
		/*the layout key "db-<id>": the game's own title from the database*/
		const char *id = !strncmp(p->game, "db-", 3) ? p->game + 3 : p->game;
		int e = abox_gamedb_find(id);
		game = wxString::Format(" while running %s", wxString::FromUTF8(e >= 0 ? abox_gamedb_title(e) : id));
	}
	char logs[ABOX_PATH_MAX];
	abox_user_path(logs, sizeof(logs), "logs");
	if (p->happened == ABOX_LAST_RUN_OK)
		return;
	if (!strcmp(p->phase, "starting") && p->start_count >= 2 && p->happened != ABOX_LAST_RUN_STOPPED)
	{
		wxArrayString b;
		b.Add("Start safely");
		b.Add("Start normally");
		if (AboxRoMessage(nullptr, "Archimedes' Box",
			wxString::Format("ARCHIMEDES' BOX HAS CRASHED AS IT STARTED %d TIMES IN A ROW. START ONCE WITHOUT THE SHADER, BEZEL AND FULLSCREEN?\n\n"
					 "Your settings aren't changed: this start just leaves them out. If it works, try switching them back on one at a time.",
					 p->start_count), b, nullptr, "error") == 0)
		{
			abox_settings_keep_mask |= ABOX_KEEP_SHADER | ABOX_KEEP_BEZEL | ABOX_KEEP_FULLSCREEN;
			abox_settings.shader[0] = 0;
			abox_settings.bezel_on = 0;
			abox_settings.fullscreen = 0;
			abox_start_fullscreen = 0;
			rpclog("Archimedes' Box: safe start (no shader, bezel or fullscreen)\n");
		}
		return;
	}
	wxString text;
	if (p->happened == ABOX_LAST_RUN_CRASHED)
		text = wxString::Format("ARCHIMEDES' BOX CRASHED LAST TIME%s. A REPORT WAS SAVED: SENDING IT HELPS FIX IT.\n\n"
					"It's %s in the logs folder. Post it in the Simply Austin Discord, or attach it to an issue on GitHub.",
					game, wxFileName(wxString::FromUTF8(p->report)).GetFullName());
	else if (p->happened == ABOX_LAST_RUN_STOPPED)
		text = wxString::Format("ARCHIMEDES' BOX HAD TO CLOSE LAST TIME%s: %s.\n\nThe details are in archimedesbox.log in the logs folder.",
					game, wxString::FromUTF8(p->reason));
	else
		return; /*ended from outside (Task Manager, power cut): nothing useful to say*/
	wxArrayString b;
	b.Add("OK");
	b.Add("Open the logs folder");
	if (AboxRoMessage(nullptr, "Archimedes' Box", text, b, nullptr, "error") == 1)
		wxLaunchDefaultApplication(wxString::FromUTF8(logs));
}

bool App::OnInit()
{
	AboxStartModalTracking(); /*every modal window is seen opening and closing*/
	wxImage::AddHandler( new wxPNGHandler );
	wxXmlResource::Get()->InitAllHandlers();
	InitXmlResource();

	/*Archimedes' Box: no start-up message about missing ROMs. The library
	  shows the ROM status, and a launch explains what a game needs.*/
	AboxRefreshRoms(); /*unpacks/files any ROM archives in the roms folder*/

	/*Controllers keep working when the window isn't focused (front ends,
	  overlays, a second monitor)*/
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	/*Don't minimise a fullscreen game when another window takes focus*/
	SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
	SDL_Init(SDL_INIT_EVERYTHING);
	joystick_init();
	abox_pad_init();

	frame = new Frame(this, "null frame", wxPoint(500, 500),
			wxSize(100, 100));
#ifdef _WIN32
	frame->SetIcon(wxICON(ICON_ACORN));
#endif
	TellAboutLastRun();
	frame->Start();
	return true;
}

static void *main_frame = NULL;
void *main_menu = NULL;

static wxMenuItem *find_item(int id)
{
#ifdef UI_WX
	return ((wxMenuBar *)main_menu)->FindItem(id);
#else
	return ((wxMenu *)main_menu)->FindItem(id);
#endif
}

Frame::Frame(App* app, const wxString& title, const wxPoint& pos,
		const wxSize& size) :
		wxFrame(NULL, wxID_ANY, title, pos, size, 0)
{
	main_frame = this;

#ifdef UI_WX
	this->menu = wxXmlResource::Get()->LoadMenuBar(wxT("main_menu_bar"));
	main_menu = this->menu;
#else
	this->menu = wxXmlResource::Get()->LoadMenu(wxT("main_menu"));
	main_menu = this->menu;
#endif

	Bind(wxEVT_MENU, &Frame::OnMenuCommand, this);
	Bind(WX_POPUP_MENU_EVENT, &Frame::OnPopupMenuEvent, this);
	Bind(WX_UPDATE_MENU_EVENT, &Frame::OnUpdateMenuEvent, this);
	Bind(WX_STOP_EMULATION_EVENT, &Frame::OnStopEmulationEvent, this);
	Bind(WX_PRINT_ERROR_EVENT, &Frame::OnPrintErrorEvent, this);
#ifdef _WIN32
	Bind(WX_WIN_SEND_MESSAGE_EVENT, &Frame::OnWinSendMessageEvent, this);
#endif

	CenterOnScreen();
}

Frame::~Frame()
{
	main_frame = NULL;
}

static void StartWatchdog();

/*Archimedes' Box: starts the selected game, entering fullscreen if asked.*/
void Frame::RunEmulator()
{
	/*Fast-forward past the RISC OS start-up when the game auto-boots*/
	abox_turbo_ms = abox_autoboot_active && abox_game_fast_mode != ABOX_FAST_OFF ? abox_boot_ff_ms : 0;
	abox_overlay.menu_open = abox_overlay.kb_open = 0;
	abox_overlay.kb_shift = abox_overlay.kb_ctrl = 0;
	if (abox_launch_mode != ABOX_LAUNCH_NONE)
		abox_pad_apply_controls();
	else
	{
		/*Classic Arculator configs: the pad still gives mouse, menu and
		  hotkeys, with the default layout*/
		abox_current_game_id[0] = 0;
		abox_controls_load(&abox_controls, NULL);
		abox_controls.mode = ABOX_CTRL_KEYS;
		abox_pad_apply_controls();
	}
	abox_pad_debug_show();
	abox_overlay_reset_font();
	if (abox_launch_mode != ABOX_LAUNCH_NONE && abox_launch_note[0])
		abox_toast_ms(abox_launch_note, 6000);
	/*"starting" until the game has run for a few seconds: a crash before
	  then (a shader or graphics driver failing as the window opens) counts
	  towards offering a safe start*/
	abox_crash_phase("starting");
	arc_start_main_thread(this, this->menu);
	StartWatchdog();
	if (abox_start_fullscreen)
		arc_enter_fullscreen();
}

/*Archimedes' Box: the game library is the start screen. Its "Advanced"
  button opens Arculator's classic configuration picker.*/
/*Archimedes' Box: a newer build is mentioned once, while the library is
  open (never over a game): the start-up check runs in the background, so
  this looks for its answer every second for the first half minute.*/
static int library_open;
static void WatchForProgramUpdate()
{
	static wxTimer *t;
	static int ticks;
	if (t)
		return;
	t = new wxTimer();
	t->Bind(wxEVT_TIMER, [](wxTimerEvent &) {
		long b = abox_program_update_found;
		if (++ticks > 30)
		{
			t->Stop();
			return;
		}
		if (b <= 0 || !library_open || AboxModalDepth() > 1)
			return;
		t->Stop();
		abox_program_update_found = 0;
		abox_program_update_seen(b); /*said once, whatever the answer*/
		wxArrayString buttons;
		buttons.Add("Open the download page");
		buttons.Add("Not now");
		if (AboxRoMessage(nullptr, "Archimedes' Box",
				  "A NEWER ARCHIMEDES' BOX IS READY TO DOWNLOAD.\n\n"
				  "Download it from its page, unzip it and copy it over this folder: your games, "
				  "saves and settings in the user folder stay as they are.", buttons) == 0)
			wxLaunchDefaultBrowser(abox_program_page_url(exname));
	});
	t->Start(1000);
}

void Frame::ShowStartScreen()
{
	abox_crash_phase("library");
	WatchForProgramUpdate();
	library_open = 1;
	int r = ShowGameLibrary(this);
	library_open = 0;
	switch (r)
	{
		case LIBRARY_PLAY:
		RunEmulator();
		break;

		case LIBRARY_ADVANCED:
		abox_launch_mode = ABOX_LAUNCH_NONE;
		abox_start_fullscreen = 0;
		abox_autoboot_active = 0;
		if (!ShowConfigSelection())
			RunEmulator();
		else
			ShowStartScreen();
		break;

		default:
		Quit(0);
		break;
	}
}

void Frame::Start()
{
	if (strlen(machine_config_name) != 0)
		RunEmulator();
	else
		ShowStartScreen();
}

/*Archimedes' Box: however the program is closed, it is gone within a few
  seconds. If anything holds it open (a window left hidden, a thread stuck
  in a driver), it is ended anyway, after writing why to the log.*/
static void ExitWithin(int seconds)
{
	static bool started = false;
	if (started)
		return;
	started = true;
	std::thread([seconds]() {
		std::this_thread::sleep_for(std::chrono::seconds(seconds));
		rpclog("Archimedes' Box: still open %d s after closing; ending it\n", seconds);
		abox_hard_exit(0);
	}).detach();
}

/*Archimedes' Box: the freeze watchdog. The emulation thread notes the time
  each time round its loop (every 10 ms); if that stops for 15 seconds the
  game has frozen the emulator (its window no longer answers, even to being
  closed), so the player is told and can close the program cleanly instead
  of having to end it in Task Manager.*/
static wxTimer *watchdog;
static wxLongLong watchdog_started;
static bool game_settled;
static void StartWatchdog()
{
	watchdog_started = wxGetLocalTimeMillis();
	game_settled = false;
	if (!watchdog)
	{
		watchdog = new wxTimer();
		watchdog->Bind(wxEVT_TIMER, [](wxTimerEvent &) {
			static bool asking;
			Uint32 quiet = SDL_GetTicks() - arc_main_thread_beat();
			if (!game_settled && quiet < 2000 && wxGetLocalTimeMillis() - watchdog_started > 6000)
			{
				game_settled = true;
				abox_crash_phase("playing");
			}
			if (asking || quiet < 15000 || arc_main_thread_stopped())
				return;
			asking = true;
			rpclog("Archimedes' Box: the emulator hasn't run for %u s (frozen)\n", (unsigned)(quiet / 1000));
			wxArrayString b;
			b.Add("Close Archimedes' Box");
			b.Add("Wait");
			if (AboxRoMessage(nullptr, "Archimedes' Box",
				"THE GAME HAS STOPPED RESPONDING. CLOSE ARCHIMEDES' BOX, THEN START THE GAME AGAIN.\n\n"
				"The emulator hasn't run for 15 seconds, so the game window won't answer, even to being closed. "
				"Choose Wait if it's loading something big from a slow network drive.", b, nullptr, "error") == 0)
			{
				abox_note_unclean_exit("the game stopped responding");
				abox_hard_exit(1);
			}
			asking = false;
		});
	}
	watchdog->Start(1000);
}

void Frame::Quit(bool stop_emulator)
{
	ExitWithin(10);
	Destroy();
	/*don't rely on this being the last window: end the program's loop*/
	wxTheApp->ExitMainLoop();
}

/*Stops the emulation thread while the window system keeps running. After
  a moment a small window says what's happening, so a game window that has
  gone never looks like a program that has quit. Returns false if the
  thread doesn't stop at all (the game has frozen the emulator).*/
static bool StopEmulation(bool closing_program)
{
	wxLongLong t0 = wxGetLocalTimeMillis();
	AboxRoProgress *dlg = nullptr;
	arc_request_stop_main_thread();
	while (!arc_main_thread_stopped())
	{
		long ms = (long)(wxGetLocalTimeMillis() - t0).GetValue();
		if (!dlg && ms > 400)
			dlg = new AboxRoProgress(nullptr, "Archimedes' Box",
				closing_program ? "CLOSING ARCHIMEDES' BOX.\n\nSaving the game's discs and settings. This window goes when it has finished."
						: "STOPPING THE GAME.\n\nSaving its discs and settings.", false);
		if (dlg)
			dlg->Spin();
		if (ms > 20000)
		{
			rpclog("Archimedes' Box: the emulation thread didn't stop in 20 s\n");
			if (dlg)
				dlg->Destroy();
			return false;
		}
		wxMilliSleep(25);
	}
	arc_finish_stop_main_thread();
	if (dlg)
		dlg->Destroy();
	return true;
}

void Frame::OnStopEmulationEvent(wxCommandEvent &event)
{
	wxLongLong t0 = wxGetLocalTimeMillis();
	CloseConsoleWindow();
	if (watchdog)
		watchdog->Stop();
	if (!StopEmulation(abox_launch_mode == ABOX_LAUNCH_DIRECT && !abox_machine_retry[0]))
	{
		/*the game froze the emulator: it can't be stopped cleanly, so the
		  program closes (the next start says what happened)*/
		abox_note_unclean_exit("the game stopped responding and couldn't be stopped");
		AboxShowError("THE GAME STOPPED RESPONDING, SO ARCHIMEDES' BOX HAS TO CLOSE. START IT AGAIN TO CARRY ON.\n\n"
			      "The game's discs may not have been saved. The details are in the logs folder (archimedesbox.log).", nullptr);
		abox_hard_exit(1);
	}
	rpclog("Archimedes' Box: game stopped in %d ms\n", (int)(wxGetLocalTimeMillis() - t0).GetValue());

	debug_end();

	/*Archimedes' Box: a game started by a front end or the command line
	  closes the program when it stops (what front ends expect); a game
	  started from the library returns to the library.*/
	/*the keys it checked, for the Controls window's suggestion*/
	if (abox_launch_mode != ABOX_LAUNCH_NONE && abox_current_game_id[0])
		abox_keys_save(abox_current_game_id);
	/*The game said it needs a bigger machine: remember that machine for
	  it (as if chosen in the library, controls unchanged) and start it again*/
	if (abox_machine_retry[0] && abox_launch_mode != ABOX_LAUNCH_NONE)
	{
		if (abox_current_game_id[0])
			abox_game_setting_set(abox_current_game_id, "machine", abox_machine_retry);
		if (AboxRelaunchBigger(this))
		{
			RunEmulator();
			return;
		}
		abox_machine_retry[0] = 0;
	}
	/*It stopped for a module from the RISC OS System resources: how to add it*/
	if (abox_missing_module[0] && abox_launch_mode != ABOX_LAUNCH_NONE)
		AboxSystemModuleMissing(this);
	if (abox_launch_mode == ABOX_LAUNCH_DIRECT)
	{
		Quit(0);
		return;
	}
	if (abox_launch_mode == ABOX_LAUNCH_LIBRARY)
	{
		machine_config_name[0] = 0;
		ShowStartScreen();
		return;
	}

	if (!ShowConfigSelection())
		RunEmulator();
	else
		ShowStartScreen();
}

void Frame::OnPrintErrorEvent(wxCommandEvent &event)
{
	AboxRoError(this, event.GetString());
}

void Frame::UpdateMenu()
{
	char menuitem[80];
	wxMenuItem *item = find_item(XRCID("IDM_SOUND_ENABLE"));
	item->Check(soundena);
	item = find_item(XRCID("IDM_SOUND_STEREO"));
	item->Check(stereo);
	if (sound_filter == 0)
		item = find_item(XRCID("IDM_FILTER_ORIGINAL"));
	else if (sound_filter == 1)
		item = find_item(XRCID("IDM_FILTER_REDUCED"));
	else if (sound_filter == 2)
		item = find_item(XRCID("IDM_FILTER_MORE_REDUCED"));
	item->Check(true);

	if (disc_noise_gain == 0)
		item = find_item(XRCID("IDM_DISC_NOISE[1]"));
	else if (disc_noise_gain == -2)
		item = find_item(XRCID("IDM_DISC_NOISE[2]"));
	else if (disc_noise_gain == -4)
		item = find_item(XRCID("IDM_DISC_NOISE[3]"));
	else if (disc_noise_gain == -6)
		item = find_item(XRCID("IDM_DISC_NOISE[4]"));
	else
		item = find_item(XRCID("IDM_DISC_NOISE[0]"));
	item->Check(true);

	if (dblscan)
		item = find_item(XRCID("IDM_BLIT_SCALE"));
	else
		item = find_item(XRCID("IDM_BLIT_SCAN"));
	item->Check(true);
	if (display_mode == DISPLAY_MODE_NO_BORDERS)
		item = find_item(XRCID("IDM_VIDEO_NO_BORDERS"));
	else if (display_mode == DISPLAY_MODE_NATIVE_BORDERS)
		item = find_item(XRCID("IDM_VIDEO_NATIVE_BORDERS"));
	else
		item = find_item(XRCID("IDM_VIDEO_TV"));
	item->Check(true);
	if (video_fullscreen_scale == FULLSCR_SCALE_FULL)
		item = find_item(XRCID("IDM_VIDEO_FS_FULL"));
	else if (video_fullscreen_scale == FULLSCR_SCALE_43)
		item = find_item(XRCID("IDM_VIDEO_FS_43"));
	else if (video_fullscreen_scale == FULLSCR_SCALE_SQ)
		item = find_item(XRCID("IDM_VIDEO_FS_SQ"));
	else if (video_fullscreen_scale == FULLSCR_SCALE_INT)
		item = find_item(XRCID("IDM_VIDEO_FS_INT"));
	item->Check(true);
	if (video_linear_filtering)
		item = find_item(XRCID("IDM_VIDEO_SCALE_LINEAR"));
	else
		item = find_item(XRCID("IDM_VIDEO_SCALE_NEAREST"));
	item->Check(true);
	if (video_black_level == BLACK_LEVEL_ACORN)
		item = find_item(XRCID("IDM_BLACK_ACORN"));
	else
		item = find_item(XRCID("IDM_BLACK_NORMAL"));
	item->Check(true);
	sprintf(menuitem, "IDM_VIDEO_SCALE[%d]", video_scale);
	item = find_item(XRCID(menuitem));
	item->Check(true);

	item = find_item(XRCID("IDM_DRIVER_AUTO"));
	item->Enable(video_renderer_available(RENDERER_AUTO) ? true : false);
	item->Check((selected_video_renderer == RENDERER_AUTO) ? true : false);
	item = find_item(XRCID("IDM_DRIVER_DIRECT3D"));
	item->Enable(video_renderer_available(RENDERER_DIRECT3D) ? true : false);
	item->Check((selected_video_renderer == RENDERER_DIRECT3D) ? true : false);
	item = find_item(XRCID("IDM_DRIVER_OPENGL"));
	item->Enable(video_renderer_available(RENDERER_OPENGL) ? true : false);
	item->Check((selected_video_renderer == RENDERER_OPENGL) ? true : false);
	item = find_item(XRCID("IDM_DRIVER_SOFTWARE"));
	item->Enable(video_renderer_available(RENDERER_SOFTWARE) ? true : false);
	item->Check((selected_video_renderer == RENDERER_SOFTWARE) ? true : false);

	item = find_item(XRCID("IDM_DEBUGGER_ENABLE"));
	item->Check(debug);
}

void Frame::OnPopupMenuEvent(PopupMenuEvent &event)
{
	wxWindow *window = event.GetWindow();
	wxMenu *menu = event.GetMenu();

	UpdateMenu();

	window->PopupMenu(menu);
}

static void ChangeDisc(int drive)
{
	wxString old_fn(discname[drive]);

	wxFileDialog dlg(NULL, "Select a disc image", "", old_fn,
			"All disc images|*.adf;*.img;*.fdi;*.apd;*.hfe;*.scp;*.ssd;*.dsd|FDI Disc Image|*.fdi|APD Disc Image|*.apd|ADFS Disc Image|*.adf|DOS Disc Image|*.img|HFE Disc Image|*.hfe|SCP Disc Image|*.scp|Single sided DFS Disc Image|*.ssd|Double sided DFS Disc Image|*.dsd|All Files|*.*",
			wxFD_OPEN | wxFD_FILE_MUST_EXIST);

	if (dlg.ShowModal() == wxID_OK)
	{
		char new_fn[512];
		wxString new_fn_str = dlg.GetPath();

		strcpy(new_fn, new_fn_str.mb_str());
		arc_disc_change(drive, new_fn);
	}
}

#ifdef _WIN32
extern "C" void arc_send_close();
#endif

void OnMenuCommandCommon( wxCommandEvent &event, wxWindow *parent)
{
	if (event.GetId() == XRCID("IDM_FILE_EXIT"))
	{
#ifdef _WIN32
		arc_send_close();
#else
		arc_stop_emulation();
#endif
	}
	else if (event.GetId() == XRCID("IDM_FILE_RESET"))
	{
		arc_do_reset();
	}
	else if (event.GetId() == XRCID("IDM_DISC_CHANGE_0"))
	{
		ChangeDisc(0);
	}
	else if (event.GetId() == XRCID("IDM_DISC_CHANGE_1"))
	{
		ChangeDisc(1);
	}
	else if (event.GetId() == XRCID("IDM_DISC_CHANGE_2"))
	{
		ChangeDisc(2);
	}
	else if (event.GetId() == XRCID("IDM_DISC_CHANGE_3"))
	{
		ChangeDisc(3);
	}
	else if (event.GetId() == XRCID("IDM_DISC_EJECT_0"))
	{
		arc_disc_eject(0);
	}
	else if (event.GetId() == XRCID("IDM_DISC_EJECT_1"))
	{
		arc_disc_eject(1);
	}
	else if (event.GetId() == XRCID("IDM_DISC_EJECT_2"))
	{
		arc_disc_eject(2);
	}
	else if (event.GetId() == XRCID("IDM_DISC_EJECT_3"))
	{
		arc_disc_eject(3);
	}
	else if (event.GetId() == XRCID("IDM_DISC_NOISE[0]") || event.GetId() == XRCID("IDM_DISC_NOISE[1]") ||
		 event.GetId() == XRCID("IDM_DISC_NOISE[2]") || event.GetId() == XRCID("IDM_DISC_NOISE[3]") ||
		 event.GetId() == XRCID("IDM_DISC_NOISE[4]"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		if (event.GetId() == XRCID("IDM_DISC_NOISE[0]"))
			disc_noise_gain = DISC_NOISE_DISABLED;
		else if (event.GetId() == XRCID("IDM_DISC_NOISE[1]"))
			disc_noise_gain = -2 * 0;
		else if (event.GetId() == XRCID("IDM_DISC_NOISE[2]"))
			disc_noise_gain = -2 * 1;
		else if (event.GetId() == XRCID("IDM_DISC_NOISE[3]"))
			disc_noise_gain = -2 * 2;
		else
			disc_noise_gain = -2 * 3;
	}
	else if (event.GetId() == XRCID("IDM_SOUND_ENABLE"))
	{
		soundena ^= 1;

		wxMenuItem *item = find_item(event.GetId());
		item->Check(soundena);
	}
	else if (event.GetId() == XRCID("IDM_SOUND_STEREO"))
	{
		stereo ^= 1;

		wxMenuItem *item = find_item(event.GetId());
		item->Check(stereo);
	}
	else if (event.GetId() == XRCID("IDM_SOUND_GAIN[0]") || event.GetId() == XRCID("IDM_SOUND_GAIN[1]") ||
		 event.GetId() == XRCID("IDM_SOUND_GAIN[2]") || event.GetId() == XRCID("IDM_SOUND_GAIN[3]") ||
		 event.GetId() == XRCID("IDM_SOUND_GAIN[4]") || event.GetId() == XRCID("IDM_SOUND_GAIN[5]") ||
		 event.GetId() == XRCID("IDM_SOUND_GAIN[6]") || event.GetId() == XRCID("IDM_SOUND_GAIN[7]") ||
		 event.GetId() == XRCID("IDM_SOUND_GAIN[8]") || event.GetId() == XRCID("IDM_SOUND_GAIN[9]"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		if (event.GetId() == XRCID("IDM_SOUND_GAIN[0]"))
			sound_gain = 2 * 0;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[1]"))
			sound_gain = 2 * 1;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[2]"))
			sound_gain = 2 * 2;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[3]"))
			sound_gain = 2 * 3;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[4]"))
			sound_gain = 2 * 4;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[5]"))
			sound_gain = 2 * 5;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[6]"))
			sound_gain = 2 * 6;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[7]"))
			sound_gain = 2 * 7;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[8]"))
			sound_gain = 2 * 8;
		else if (event.GetId() == XRCID("IDM_SOUND_GAIN[9]"))
			sound_gain = 2 * 9;
	}
	else if (event.GetId() == XRCID("IDM_FILTER_ORIGINAL"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		sound_filter = 0;
		sound_update_filter();
	}
	else if (event.GetId() == XRCID("IDM_FILTER_REDUCED"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		sound_filter = 1;
		sound_update_filter();
	}
	else if (event.GetId() == XRCID("IDM_FILTER_MORE_REDUCED"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		sound_filter = 2;
		sound_update_filter();
	}
	else if (event.GetId() == XRCID("IDM_SETTINGS_CONFIGURE") && !indebug)
	{
		arc_pause_main_thread();
		ShowConfig(true);
		arc_resume_main_thread();
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_FULLSCR") && !indebug)
	{
		if (firstfull)
		{
			firstfull = 0;

			arc_pause_main_thread();
			{
				static const wxString ok_word("OK");
				AboxRoMessage(NULL, "Fullscreen", "Ctrl+End opens the menu: Full screen there goes back to a window.",
					      wxArrayString(1, &ok_word));
			}
			arc_resume_main_thread();
		}
		arc_enter_fullscreen();
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_NO_BORDERS"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		arc_set_display_mode(DISPLAY_MODE_NO_BORDERS);
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_NATIVE_BORDERS"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		arc_set_display_mode(DISPLAY_MODE_NATIVE_BORDERS);
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_TV"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		arc_set_display_mode(DISPLAY_MODE_TV);
	}
	else if (event.GetId() == XRCID("IDM_DRIVER_AUTO"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		selected_video_renderer = RENDERER_AUTO;
		arc_renderer_reset();
	}
	else if (event.GetId() == XRCID("IDM_DRIVER_DIRECT3D"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		selected_video_renderer = RENDERER_DIRECT3D;
		arc_renderer_reset();
	}
	else if (event.GetId() == XRCID("IDM_DRIVER_OPENGL"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		selected_video_renderer = RENDERER_OPENGL;
		arc_renderer_reset();
	}
	else if (event.GetId() == XRCID("IDM_DRIVER_SOFTWARE"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		selected_video_renderer = RENDERER_SOFTWARE;
		arc_renderer_reset();
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_SCALE_NEAREST"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_linear_filtering = 0;
		arc_renderer_reset();
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_SCALE_LINEAR"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_linear_filtering = 1;
		arc_renderer_reset();
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[0]") || event.GetId() == XRCID("IDM_VIDEO_SCALE[1]") ||
		 event.GetId() == XRCID("IDM_VIDEO_SCALE[2]") || event.GetId() == XRCID("IDM_VIDEO_SCALE[3]") ||
		 event.GetId() == XRCID("IDM_VIDEO_SCALE[4]") || event.GetId() == XRCID("IDM_VIDEO_SCALE[5]") ||
		 event.GetId() == XRCID("IDM_VIDEO_SCALE[6]") || event.GetId() == XRCID("IDM_VIDEO_SCALE[7]"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		if (event.GetId() == XRCID("IDM_VIDEO_SCALE[0]"))
			video_scale = 0;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[1]"))
			video_scale = 1;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[2]"))
			video_scale = 2;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[3]"))
			video_scale = 3;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[4]"))
			video_scale = 4;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[5]"))
			video_scale = 5;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[6]"))
			video_scale = 6;
		else if (event.GetId() == XRCID("IDM_VIDEO_SCALE[7]"))
			video_scale = 7;
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_FS_FULL"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_fullscreen_scale = FULLSCR_SCALE_FULL;
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_FS_43"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_fullscreen_scale = FULLSCR_SCALE_43;
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_FS_SQ"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_fullscreen_scale = FULLSCR_SCALE_SQ;
	}
	else if (event.GetId() == XRCID("IDM_VIDEO_FS_INT"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_fullscreen_scale = FULLSCR_SCALE_INT;
	}
	else if (event.GetId() == XRCID("IDM_BLIT_SCAN"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		arc_set_dblscan(0);
	}
	else if (event.GetId() == XRCID("IDM_BLIT_SCALE"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		arc_set_dblscan(1);
	}
	else if (event.GetId() == XRCID("IDM_BLACK_ACORN"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_black_level = BLACK_LEVEL_ACORN;
		vidc_redopalette();
	}
	else if (event.GetId() == XRCID("IDM_BLACK_NORMAL"))
	{
		wxMenuItem *item = find_item(event.GetId());
		item->Check(true);

		video_black_level = BLACK_LEVEL_NORMAL;
		vidc_redopalette();
	}
	else if (event.GetId() == XRCID("IDM_DEBUGGER_ENABLE"))
	{
		wxMenuItem *item = find_item(event.GetId());

		if (!debugon)
		{
			arc_pause_main_thread();
			debugon = 1;
			debug = 1;
			debug_start();
			ShowConsoleWindow(parent);
			arc_resume_main_thread();
		}
		else
		{
			debug = 0;
			CloseConsoleWindow();
			debug_end();
		}

		item->Check(debugon);
	}
	else if (event.GetId() == XRCID("IDM_DEBUGGER_BREAK"))
	{
		debug = 1;
	}
}

void Frame::OnMenuCommand(wxCommandEvent &event)
{
	OnMenuCommandCommon(event, this);
}

extern "C" void arc_stop_emulation()
{
	wxCommandEvent* event = new wxCommandEvent(WX_STOP_EMULATION_EVENT, wxID_ANY);
	event->SetEventObject((wxWindow*)main_frame);
	wxQueueEvent((wxWindow*)main_frame, event);
}

extern "C" void arc_popup_menu()
{
	PopupMenuEvent *event = new PopupMenuEvent((wxWindow *)main_frame, (wxMenu *)main_menu);
	wxQueueEvent((wxWindow *)main_frame, event);
}

extern "C" void *wx_getnativemenu(void *menu)
{
#ifdef _WIN32
	return ((wxMenu*)menu)->GetHMenu();
#endif
	return 0;
}

extern "C" void arc_update_menu()
{
	UpdateMenuEvent *event = new UpdateMenuEvent(); //(wxMenu *)menu);
	wxQueueEvent((wxWindow *)main_frame, event);
}

void Frame::OnUpdateMenuEvent(UpdateMenuEvent &event)
{
	UpdateMenu();
}

extern "C" void arc_print_error(const char *format, ...)
{
	wxCommandEvent *event = new wxCommandEvent(WX_PRINT_ERROR_EVENT, wxID_ANY);
	char buf[1024];
	va_list ap;

	va_start(ap, format);
	vsprintf(buf, format, ap);
	va_end(ap);

	event->SetString(wxString(buf));
	wxQueueEvent((wxWindow *)main_frame, event);
}

#ifdef _WIN32
static void *wx_getnativewindow(void *window)
{
	return ((wxWindow *)window)->GetHWND();
}

extern "C" void wx_winsendmessage(void *window, int msg, INT_PARAM wParam, LONG_PARAM lParam)
{
	WinSendMessageEvent *event = new WinSendMessageEvent(wx_getnativewindow(window), msg, wParam, lParam);
	wxQueueEvent((wxWindow *)window, event);
}

void Frame::OnWinSendMessageEvent(WinSendMessageEvent& event)
{
	SendMessage((HWND)event.GetHWND(), event.GetMessage(), event.GetWParam(), event.GetLParam());
}
#endif
