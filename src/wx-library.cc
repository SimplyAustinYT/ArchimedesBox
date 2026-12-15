/*Archimedes' Box - game library window

  Lists every disc image found in the user's game folders. Folders are
  scanned once when the program starts (so new games appear automatically),
  when a folder is added or removed, and when Refresh is clicked. Coming back
  from a game reuses the list already in memory. Zips that haven't changed
  come from user/library-cache.txt, so scans are quick. A progress window appears if a scan takes a while. Double-click (or
  Enter) plays a game.

  Licensed under GPL v2.0, see COPYING.*/
#include <wx/listctrl.h>
#include <wx/srchctrl.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/progdlg.h>
#include <wx/dnd.h>
#include <wx/filedlg.h>
#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <SDL.h>
#include <vector>
#include <cstring>
#include <cstdlib>
#include "wx-library.h"
#include "wx-launch.h"
#include "wx-controls.h"

extern "C"
{
	#include "abox.h"
	#include "abox_shader.h"
	#include "arc.h"
	#include "romload.h"
}

/*Virtual list: rows are drawn on demand, so big libraries show instantly.*/
class GameListCtrl : public wxListCtrl
{
public:
	GameListCtrl(wxWindow *parent, abox_game_list_t *games, wxArrayInt *shown)
		: wxListCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_VIRTUAL),
		  games(games), shown(shown) {}

	wxString OnGetItemText(long item, long column) const override
	{
		if (item < 0 || item >= (long)shown->size())
			return "";
		const abox_game_t *g = &games->games[(*shown)[item]];
		if (column == 0)
		{
			wxString name = wxString::FromUTF8(g->name);
			return name.empty() ? wxString(g->name) : name;
		}
		return wxFileName(wxString(g->path)).GetPath();
	}

private:
	abox_game_list_t *games;
	wxArrayInt *shown;
};

class GameLibraryDialog : public wxDialog
{
public:
	GameLibraryDialog(wxWindow *parent);
	~GameLibraryDialog();

private:
	void LoadLibrary(bool rescan = true);
	void ShowGames();
	void PlaySelected();
	int SelectedGame();

	void OnPlay(wxCommandEvent &event) { PlaySelected(); }
	void OnActivate(wxListEvent &event) { PlaySelected(); }
	void OnAddFolder(wxCommandEvent &event);
	void OnRemoveFolder(wxCommandEvent &event);
	void OnRefresh(wxCommandEvent &event) { LoadLibrary(); ShowGames(); }
	void OnSearch(wxCommandEvent &event) { ShowGames(); }
	void OnAdvanced(wxCommandEvent &event) { SaveOptions(); EndModal(LIBRARY_ADVANCED); }
	void OnRomFolder(wxCommandEvent &event) { AboxOpenRomFolder(ChosenProfile()); ShowGames(); }
	void OnGameSelected(wxListEvent &event) { LoadGameMachine(); }
	void OnMachine(wxCommandEvent &event);
	void LoadGameMachine();
	const abox_profile_t *ChosenProfile();
	AboxGameMachine machine;
	bool machine_known = false;
	void OnAddRom(wxCommandEvent &event);
	void OnControls(wxCommandEvent &event);
	void SaveOptions();
public:
	void DropFiles(const wxArrayString &files);
private:
	bool AddFolder(const wxString &path);
	void OnQuit(wxCommandEvent &event) { SaveOptions(); EndModal(LIBRARY_QUIT); }
	void OnClose(wxCloseEvent &event) { SaveOptions(); EndModal(LIBRARY_QUIT); }

	char folders[ABOX_MAX_LIBRARY_FOLDERS][ABOX_PATH_MAX];
	int folder_count;
	abox_game_list_t games;
	wxArrayInt shown; /*list row -> index into games*/
	bool scan_cancelled = false;
	wxString rom_message; /*ROMs just installed, or problems found*/

	wxSearchCtrl *search;
	GameListCtrl *list;
	wxStaticText *status;
	wxCheckBox *fastload_check;
	wxChoice *screen_choice;
	wxChoice *shader_choice;
	wxArrayString shader_files;
	wxChoice *monitor_choice;
	wxChoice *profile_choice;
	wxCheckBox *fullscreen_check;
	wxCheckBox *autoboot_check;
};

enum
{
	ID_ADD_FOLDER = wxID_HIGHEST + 100,
	ID_REMOVE_FOLDER,
	ID_ADVANCED,
	ID_ROM_FOLDER,
	ID_ADD_ROM,
	ID_CONTROLS
};

/*Dropping files on the library: ROM files/archives are installed, folders
  are added to the library.*/
class LibraryDropTarget : public wxFileDropTarget
{
public:
	LibraryDropTarget(GameLibraryDialog *dlg) : dlg(dlg) {}
	bool OnDropFiles(wxCoord x, wxCoord y, const wxArrayString &files) override
	{
		dlg->CallAfter([this, files]() { dlg->DropFiles(files); });
		return true;
	}
private:
	GameLibraryDialog *dlg;
};

/*Options are kept in user/settings.cfg (abox_settings).*/
static wxString last_game; /*Selected again when the library reopens*/

GameLibraryDialog::GameLibraryDialog(wxWindow *parent)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " - Game Library"),
		   wxDefaultPosition, wxSize(760, 560), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
	memset(&games, 0, sizeof(games));
	folder_count = 0;

	wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);

	wxBoxSizer *search_row = new wxBoxSizer(wxHORIZONTAL);
	search = new wxSearchCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
	search->SetDescriptiveText("Search games");
	search_row->Add(search, 1, wxEXPAND);
	top->Add(search_row, 0, wxEXPAND | wxALL, 8);

	list = new GameListCtrl(this, &games, &shown);
	list->AppendColumn("Game", wxLIST_FORMAT_LEFT, 300);
	list->AppendColumn("Location", wxLIST_FORMAT_LEFT, 400);
	top->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);

	status = new wxStaticText(this, wxID_ANY, "");
	top->Add(status, 0, wxEXPAND | wxALL, 8);

	wxBoxSizer *options = new wxBoxSizer(wxHORIZONTAL);
	options->Add(new wxStaticText(this, wxID_ANY, "Machine for this game:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	profile_choice = new wxChoice(this, wxID_ANY);
	profile_choice->Append("Automatic (best for this game)");
	for (int c = 0; c < abox_profile_count(); c++)
		profile_choice->Append(wxString::FromUTF8(abox_profile_get(c)->label));
	profile_choice->SetSelection(0);
	profile_choice->SetToolTip("Saved for each game. Automatic uses the game database's choice, or the A3010 "
				   "for games played with its joystick port, else the A3000.");
	options->Add(profile_choice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	fullscreen_check = new wxCheckBox(this, wxID_ANY, "Play fullscreen");
	fullscreen_check->SetValue(abox_settings.fullscreen != 0);
	options->Add(fullscreen_check, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	autoboot_check = new wxCheckBox(this, wxID_ANY, "Start games automatically");
	autoboot_check->SetValue(abox_settings.autoboot != 0);
	autoboot_check->SetToolTip("Runs the game straight away instead of stopping at the RISC OS desktop. "
				   "Works on RISC OS 3 machines (A3000, A3010, A5000).");
	options->Add(autoboot_check, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	fastload_check = new wxCheckBox(this, wxID_ANY, "Fast loading");
	fastload_check->SetToolTip("Ticked: games load at full speed. Unticked: only the start-up is sped up. "
				   "Each game can have its own choice in the in-game menu (Guide button).");
	fastload_check->SetValue(abox_settings.fast_load != 0);
	fastload_check->SetToolTip("Speeds the emulator up while the floppy drive is loading, "
				   "so games load in seconds instead of at real floppy speed.");
	options->Add(fastload_check, 0, wxALIGN_CENTER_VERTICAL);
	top->Add(options, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

	wxBoxSizer *display = new wxBoxSizer(wxHORIZONTAL);
	display->Add(new wxStaticText(this, wxID_ANY, "Screen:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	screen_choice = new wxChoice(this, wxID_ANY);
	for (int c = 0; c < ABOX_SCREEN_COUNT; c++)
		screen_choice->Append(wxString::FromUTF8(abox_screen_mode_label(c)));
	screen_choice->SetSelection(abox_settings.screen);
	screen_choice->SetToolTip("Shape of the picture in fullscreen. 4:3 matches the monitors of the time.");
	display->Add(screen_choice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	display->Add(new wxStaticText(this, wxID_ANY, "Shader:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	shader_choice = new wxChoice(this, wxID_ANY);
	shader_choice->Append("None (sharp pixels)");
	shader_files.Add("");
	{
		static char names[ABOX_MAX_SHADERS][ABOX_SHADER_NAME_MAX];
		char folder[ABOX_PATH_MAX];
		abox_shader_folder(folder, sizeof(folder));
		int count = abox_shader_list(folder, names, ABOX_MAX_SHADERS);
		for (int c = 0; c < count; c++)
		{
			wxString label = wxString::FromUTF8(names[c]);
			label = label.Left(label.length() - 7); /*without .slangp*/
			shader_choice->Append(label);
			shader_files.Add(wxString::FromUTF8(names[c]));
		}
	}
	shader_choice->SetSelection(0);
	for (size_t c = 1; c < shader_files.size(); c++)
		if (shader_files[c] == wxString::FromUTF8(abox_settings.shader))
			shader_choice->SetSelection((int)c);
	shader_choice->SetToolTip("Screen effects such as a CRT look (RetroArch slang presets in the shaders folder). "
				  "Needs OpenGL 3.3 graphics. Can also be changed in the in-game menu.");
	display->Add(shader_choice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	display->Add(new wxStaticText(this, wxID_ANY, "Monitor:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	monitor_choice = new wxChoice(this, wxID_ANY);
	monitor_choice->Append("Automatic");
	for (int c = 0; c < SDL_GetNumVideoDisplays(); c++)
	{
		const char *name = SDL_GetDisplayName(c);
		monitor_choice->Append(wxString::Format("%d: %s", c + 1, name ? wxString::FromUTF8(name) : wxString("Monitor")));
	}
	monitor_choice->SetSelection(abox_settings.monitor + 1 < (int)monitor_choice->GetCount() ? abox_settings.monitor + 1 : 0);
	monitor_choice->SetToolTip("Which monitor fullscreen games use.");
	display->Add(monitor_choice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	display->Add(new wxButton(this, ID_CONTROLS, "&Controls..."), 0, wxALIGN_CENTER_VERTICAL);
	top->Add(display, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	wxButton *play = new wxButton(this, wxID_OK, "&Play");
	buttons->Add(play, 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_ADD_FOLDER, "&Add folder..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_REMOVE_FOLDER, "&Remove folder..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, wxID_REFRESH, "Re&fresh"), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_ADD_ROM, "Add R&OM..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_ROM_FOLDER, "ROM fol&der"), 0, wxRIGHT, 6);
	buttons->AddStretchSpacer();
	buttons->Add(new wxButton(this, ID_ADVANCED, "Ad&vanced (Arculator)..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, wxID_EXIT, "&Quit"), 0);
	top->Add(buttons, 0, wxEXPAND | wxALL, 8);

	SetSizer(top);
	play->SetDefault();
	SetEscapeId(wxID_EXIT);

	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnPlay, this, wxID_OK);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnAddFolder, this, ID_ADD_FOLDER);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnRemoveFolder, this, ID_REMOVE_FOLDER);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnRefresh, this, wxID_REFRESH);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnAdvanced, this, ID_ADVANCED);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnRomFolder, this, ID_ROM_FOLDER);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnAddRom, this, ID_ADD_ROM);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnControls, this, ID_CONTROLS);
	SetDropTarget(new LibraryDropTarget(this));
	list->SetDropTarget(new LibraryDropTarget(this));
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnQuit, this, wxID_EXIT);
	Bind(wxEVT_CLOSE_WINDOW, &GameLibraryDialog::OnClose, this);
	Bind(wxEVT_LIST_ITEM_ACTIVATED, &GameLibraryDialog::OnActivate, this);
	search->Bind(wxEVT_TEXT, &GameLibraryDialog::OnSearch, this);
	profile_choice->Bind(wxEVT_CHOICE, &GameLibraryDialog::OnMachine, this);
	Bind(wxEVT_LIST_ITEM_SELECTED, &GameLibraryDialog::OnGameSelected, this);

	LoadLibrary(false); /*scans only the first time in this run*/
	ShowGames();
	CentreOnScreen();
	list->SetFocus();
}

GameLibraryDialog::~GameLibraryDialog()
{
	abox_game_list_free(&games);
}

/*Progress for a folder scan. The window only appears if the scan is still
  running after a moment, so quick rescans don't flash a dialog.*/
struct ScanProgress
{
	wxWindow *parent;
	wxProgressDialog *dlg;
	wxStopWatch watch;
	long last_update;
	wxString folder;
};

static int scan_progress(void *user, int files_checked, int games_found, const char *folder)
{
	ScanProgress *p = (ScanProgress *)user;
	long now = p->watch.Time();

	if (folder)
		p->folder = wxString(folder);
	if (now < 300 || now - p->last_update < 100)
		return 0;
	p->last_update = now;
	wxString msg = wxString::Format("Looking for games... %d found so far (%d files checked)\n%s",
					games_found, files_checked, p->folder);
	if (!p->dlg)
	{
		p->dlg = new wxProgressDialog(wxString::FromUTF8(ABOX_NAME " - Scanning game folders"),
					      msg + "\n\n", 100, p->parent,
					      wxPD_APP_MODAL | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME | wxPD_SMOOTH);
	}
	return p->dlg->Pulse(msg) ? 0 : 1;
}

/*The last scan's results, kept for the rest of this run of the program*/
static std::vector<abox_game_t> session_games;
static wxString session_folders;
static bool session_valid = false;

static wxString folder_signature(char folders[][ABOX_PATH_MAX], int count)
{
	wxString sig;
	for (int c = 0; c < count; c++)
		sig << wxString::FromUTF8(folders[c]) << "\n";
	return sig;
}

void GameLibraryDialog::LoadLibrary(bool rescan)
{
	ScanProgress progress;

	AboxRefreshRoms();
	wxString roms = AboxTakeRomReport();
	if (!roms.empty())
		rom_message = roms;
	abox_game_list_free(&games);
	shown.Clear();
	folder_count = abox_library_load_folders(folders, ABOX_MAX_LIBRARY_FOLDERS);
	if (!rescan && session_valid && session_folders == folder_signature(folders, folder_count))
	{
		/*Back from a game: the folders were scanned earlier in this run*/
		if (!session_games.empty())
		{
			games.games = (abox_game_t *)malloc(session_games.size() * sizeof(abox_game_t));
			if (games.games)
			{
				memcpy(games.games, session_games.data(), session_games.size() * sizeof(abox_game_t));
				games.count = games.capacity = (int)session_games.size();
			}
		}
		scan_cancelled = false;
		abox_game_list_sort(&games);
		return;
	}
	progress.parent = IsShown() ? (wxWindow *)this : NULL;
	progress.dlg = NULL;
	progress.last_update = 0;
	{
		wxBusyCursor busy;
		scan_cancelled = abox_scan_folders(folders, folder_count, &games, scan_progress, &progress) != 0;
	}
	delete progress.dlg;
	abox_game_list_sort(&games);
	session_games.assign(games.games, games.games + games.count);
	session_folders = folder_signature(folders, folder_count);
	session_valid = !scan_cancelled;
}

void GameLibraryDialog::ShowGames()
{
	wxString filter = search->GetValue().Lower();

	shown.Clear();
	for (int c = 0; c < games.count; c++)
	{
		if (!filter.empty())
		{
			wxString name = wxString::FromUTF8(games.games[c].name);
			if (name.empty())
				name = wxString(games.games[c].name);
			if (!name.Lower().Contains(filter))
				continue;
		}
		shown.Add(c);
	}
	list->SetItemCount((long)shown.size());
	list->Refresh();
	if (list->GetItemCount())
	{
		long select = 0;
		for (size_t c = 0; c < shown.size(); c++)
		{
			if (wxString(games.games[shown[c]].path) == last_game)
			{
				select = (long)c;
				break;
			}
		}
		list->SetItemState(select, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
		list->EnsureVisible(select);
	}

	wxString rom_note;
	const abox_profile_t *profile = ChosenProfile();
	if (!rom_message.empty())
		rom_note = rom_message + "\n";
	if (profile && !AboxRomsInstalled(profile))
		rom_note += wxString::Format("RISC OS ROM needed for this machine (%s): click \"Add ROM...\" and pick the ROM "
					    "file or the .zip/.7z it came in, or drag it onto this window. Games can't start without it.\n",
					    profile->rom_set);

	if (!folder_count)
		status->SetLabel(rom_note + "No game folders yet. Click \"Add folder...\" and choose a folder containing "
				 "Archimedes disc images (.adf, .apd, .hfe, .scp, or zipped).");
	else if (!games.count)
		status->SetLabel(rom_note + wxString::Format("No games found in your %d folder(s). Supported files: .adf, .adl, .apd, .hfe, .scp, .fdi, or a .zip holding one.", folder_count));
	else
	{
		wxString label = wxString::Format("%d game(s) in %d folder(s)", games.count, folder_count);
		if (!filter.empty())
			label += wxString::Format(", %d shown", (int)shown.size());
		if (scan_cancelled)
			label += " (scan stopped early - click Refresh to finish it)";
		status->SetLabel(rom_note + label + ". Double-click a game or press Enter to play.");
	}
	status->Wrap(GetClientSize().x - 16);
	Layout();
}

int GameLibraryDialog::SelectedGame()
{
	long row = list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
	if (row < 0 || row >= (long)shown.size())
		return -1;
	return shown[row];
}

void GameLibraryDialog::PlaySelected()
{
	int index = SelectedGame();
	if (index < 0)
	{
		wxBell();
		return;
	}
	SaveOptions();
	abox_autoboot = abox_settings.autoboot;
	abox_fast_load = abox_settings.fast_load;
	last_game = wxString(games.games[index].path);
	if (AboxPrepareLaunch(last_game, NULL, ABOX_LAUNCH_LIBRARY, this))
	{
		abox_start_fullscreen = abox_settings.fullscreen;
		EndModal(LIBRARY_PLAY);
	}
}

void GameLibraryDialog::SaveOptions()
{
	abox_settings.fullscreen = fullscreen_check->GetValue() ? 1 : 0;
	abox_settings.autoboot = autoboot_check->GetValue() ? 1 : 0;
	abox_settings.fast_load = fastload_check->GetValue() ? 1 : 0;
	abox_settings.screen = screen_choice->GetSelection();
	if (shader_choice->GetSelection() >= 0)
		snprintf(abox_settings.shader, sizeof(abox_settings.shader), "%s",
			 (const char *)shader_files[shader_choice->GetSelection()].utf8_str());
	abox_settings.monitor = monitor_choice->GetSelection() - 1;
	abox_settings_save(&abox_settings);
}

/*The selected game's machine setting, shown in the Machine list*/
void GameLibraryDialog::LoadGameMachine()
{
	int index = SelectedGame(), sel = 0;
	machine_known = index >= 0 && AboxGetGameMachine(wxString(games.games[index].path), &machine);
	if (machine_known)
	{
		const char *why = machine.why == ABOX_MACHINE_WHY_DATABASE ? ", from the game database"
				: machine.why == ABOX_MACHINE_WHY_JOYSTICK ? ", for its joystick port" : "";
		profile_choice->SetString(0, wxString::Format("Automatic (%s%s)", wxString::FromUTF8(machine.automatic->id).Upper(), why));
		for (int c = 0; c < abox_profile_count(); c++)
			if (!strcmp(abox_profile_get(c)->id, machine.choice))
				sel = c + 1;
	}
	else
		profile_choice->SetString(0, "Automatic (best for this game)");
	profile_choice->SetSelection(sel);
}

const abox_profile_t *GameLibraryDialog::ChosenProfile()
{
	const abox_profile_t *p = abox_profile_get(profile_choice->GetSelection() - 1);
	if (p)
		return p;
	return machine_known ? machine.automatic : abox_profile_default();
}

void GameLibraryDialog::OnMachine(wxCommandEvent &event)
{
	const abox_profile_t *p = abox_profile_get(profile_choice->GetSelection() - 1);
	if (machine_known && abox_game_setting_set(machine.key, "machine", p ? p->id : NULL))
		AboxShowError("Could not save this game's settings. Check that the user folder is not read-only.", this);
	if (machine_known)
		snprintf(machine.choice, sizeof(machine.choice), "%s", p ? p->id : "");
	ShowGames();
}

void GameLibraryDialog::OnControls(wxCommandEvent &event)
{
	int index = SelectedGame();
	char id[ABOX_GAME_ID_MAX] = "";
	wxString name;

	wxString path;

	if (index >= 0 && abox_game_id(games.games[index].path, id, sizeof(id)) == 0)
	{
		name = wxString::FromUTF8(games.games[index].name);
		path = wxString(games.games[index].path);
	}
	ShowControlsDialog(this, name, id[0] ? id : NULL, path);
}

bool GameLibraryDialog::AddFolder(const wxString &path)
{
	if (folder_count >= ABOX_MAX_LIBRARY_FOLDERS)
	{
		AboxShowError(wxString::Format("The library can hold up to %d folders. Remove one first.", ABOX_MAX_LIBRARY_FOLDERS), this);
		return false;
	}
	if (path.length() >= ABOX_PATH_MAX)
	{
		AboxShowError("That folder's path is too long.", this);
		return false;
	}
	for (int c = 0; c < folder_count; c++)
	{
		if (abox_folder_contains(folders[c], path.mb_str()))
		{
			wxMessageBox(wxString::Format("That folder is already in your library%s:\n%s",
				     abox_folder_contains(path.mb_str(), folders[c]) ? "" : " (it's inside this one, which is searched with all its folders)",
				     wxString(folders[c])), wxString::FromUTF8(ABOX_NAME), wxOK | wxICON_INFORMATION, this);
			return false;
		}
	}
	strcpy(folders[folder_count++], path.mb_str());
	{
		/*Folders inside the new one are now covered by it*/
		int before = folder_count;
		folder_count = abox_library_tidy_folders(folders, folder_count);
		if (folder_count < before)
			wxMessageBox(wxString::Format("%d folder(s) already in your library are inside this one, so they've "
				     "been merged into it (every game is still listed, once).", before - folder_count),
				     wxString::FromUTF8(ABOX_NAME), wxOK | wxICON_INFORMATION, this);
	}
	if (abox_library_save_folders(folders, folder_count))
		AboxShowError("Could not save the library settings. Check that the user folder is not read-only.", this);
	return true;
}

void GameLibraryDialog::OnAddFolder(wxCommandEvent &event)
{
	wxDirDialog dlg(this, "Choose a folder containing Archimedes games", "", wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
	if (dlg.ShowModal() != wxID_OK)
		return;
	if (AddFolder(dlg.GetPath()))
	{
		LoadLibrary();
		ShowGames();
	}
}

void GameLibraryDialog::OnAddRom(wxCommandEvent &event)
{
	wxFileDialog dlg(this, "Choose your RISC OS ROM file(s), or the .zip/.7z they came in", "", "",
			 "ROM files and archives (*.rom;*.bin;*.zip;*.7z;*.rar)|*.rom;*.bin;*.zip;*.7z;*.rar|All files (*.*)|*.*",
			 wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
	if (dlg.ShowModal() != wxID_OK)
		return;
	wxArrayString files;
	dlg.GetPaths(files);
	int installed = 0;
	wxString report = AboxImportRomFiles(files, &installed);
	rom_message = report;
	wxMessageBox(report.empty() ? wxString("No RISC OS ROM was found in those files.") : report,
		     wxString::FromUTF8(ABOX_NAME), wxOK | wxCENTRE | (installed ? wxICON_INFORMATION : wxICON_WARNING), this);
	ShowGames();
}

void GameLibraryDialog::DropFiles(const wxArrayString &files)
{
	wxArrayString others;
	int folders_added = 0, installed = 0;

	for (size_t c = 0; c < files.size(); c++)
	{
		if (wxDirExists(files[c]))
			folders_added += AddFolder(files[c]) ? 1 : 0;
		else
			others.Add(files[c]);
	}
	wxString report;
	if (!others.empty())
	{
		report = AboxImportRomFiles(others, &installed);
		if (!installed)
		{
			/*Not ROMs: dropped games add their folder to the library*/
			for (size_t c = 0; c < others.size(); c++)
				if (abox_is_launchable_file(others[c].mb_str()))
					folders_added += AddFolder(wxFileName(others[c]).GetPath()) ? 1 : 0;
			if (folders_added)
				report.clear();
		}
	}
	if (!report.empty())
	{
		rom_message = report;
		wxMessageBox(report, wxString::FromUTF8(ABOX_NAME), wxOK | wxCENTRE | (installed ? wxICON_INFORMATION : wxICON_WARNING), this);
	}
	if (folders_added)
		LoadLibrary();
	ShowGames();
}

void GameLibraryDialog::OnRemoveFolder(wxCommandEvent &event)
{
	if (!folder_count)
		return;
	wxArrayString choices;
	for (int c = 0; c < folder_count; c++)
		choices.Add(wxString(folders[c]));
	int index = wxGetSingleChoiceIndex("Remove which folder from the library?\n(The games themselves are not deleted.)",
					   wxString::FromUTF8(ABOX_NAME), choices, this);
	if (index < 0)
		return;
	for (int c = index; c < folder_count - 1; c++)
		strcpy(folders[c], folders[c + 1]);
	folder_count--;
	abox_library_save_folders(folders, folder_count);
	LoadLibrary();
	ShowGames();
}

int ShowGameLibrary(wxWindow *parent)
{
	GameLibraryDialog dlg(parent);
	return dlg.ShowModal();
}
