/*Archimedes' Box - game library window

  Lists every disc image found in the user's game folders. Folders are
  rescanned each time the library opens, so new games appear automatically;
  zips that haven't changed come from user/library-cache.txt, so rescans are
  quick. A progress window appears if a scan takes a while. Double-click (or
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
#include "wx-library.h"
#include "wx-launch.h"

extern "C"
{
	#include "abox.h"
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
	void LoadLibrary();
	void ShowGames();
	void PlaySelected();
	int SelectedGame();

	void OnPlay(wxCommandEvent &event) { PlaySelected(); }
	void OnActivate(wxListEvent &event) { PlaySelected(); }
	void OnAddFolder(wxCommandEvent &event);
	void OnRemoveFolder(wxCommandEvent &event);
	void OnRefresh(wxCommandEvent &event) { LoadLibrary(); ShowGames(); }
	void OnSearch(wxCommandEvent &event) { ShowGames(); }
	void OnAdvanced(wxCommandEvent &event) { EndModal(LIBRARY_ADVANCED); }
	void OnRomFolder(wxCommandEvent &event) { AboxOpenRomFolder(abox_profile_get(profile_choice->GetSelection())); ShowGames(); }
	void OnAddRom(wxCommandEvent &event);
public:
	void DropFiles(const wxArrayString &files);
private:
	bool AddFolder(const wxString &path);
	void OnQuit(wxCommandEvent &event) { EndModal(LIBRARY_QUIT); }
	void OnClose(wxCloseEvent &event) { EndModal(LIBRARY_QUIT); }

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
	ID_ADD_ROM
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

/*Remembered between visits while the program runs.*/
static int last_profile = 0;
static bool last_fullscreen = false;
static bool last_autoboot = true;
static bool last_fastload = true;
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
	options->Add(new wxStaticText(this, wxID_ANY, "Machine:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	profile_choice = new wxChoice(this, wxID_ANY);
	for (int c = 0; c < abox_profile_count(); c++)
		profile_choice->Append(wxString::FromUTF8(abox_profile_get(c)->label));
	profile_choice->SetSelection(last_profile);
	options->Add(profile_choice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	fullscreen_check = new wxCheckBox(this, wxID_ANY, "Play fullscreen");
	fullscreen_check->SetValue(last_fullscreen);
	options->Add(fullscreen_check, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	autoboot_check = new wxCheckBox(this, wxID_ANY, "Start games automatically");
	autoboot_check->SetValue(last_autoboot);
	autoboot_check->SetToolTip("Runs the game straight away instead of stopping at the RISC OS desktop. "
				   "Works on RISC OS 3 machines (A3000, A3010, A5000).");
	options->Add(autoboot_check, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 16);
	fastload_check = new wxCheckBox(this, wxID_ANY, "Fast loading");
	fastload_check->SetValue(last_fastload);
	fastload_check->SetToolTip("Speeds the emulator up while the floppy drive is loading, "
				   "so games load in seconds instead of at real floppy speed.");
	options->Add(fastload_check, 0, wxALIGN_CENTER_VERTICAL);
	top->Add(options, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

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
	SetDropTarget(new LibraryDropTarget(this));
	list->SetDropTarget(new LibraryDropTarget(this));
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnQuit, this, wxID_EXIT);
	Bind(wxEVT_CLOSE_WINDOW, &GameLibraryDialog::OnClose, this);
	Bind(wxEVT_LIST_ITEM_ACTIVATED, &GameLibraryDialog::OnActivate, this);
	search->Bind(wxEVT_TEXT, &GameLibraryDialog::OnSearch, this);
	profile_choice->Bind(wxEVT_CHOICE, &GameLibraryDialog::OnSearch, this);

	LoadLibrary();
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

void GameLibraryDialog::LoadLibrary()
{
	ScanProgress progress;

	AboxRefreshRoms();
	wxString roms = AboxTakeRomReport();
	if (!roms.empty())
		rom_message = roms;
	abox_game_list_free(&games);
	shown.Clear();
	folder_count = abox_library_load_folders(folders, ABOX_MAX_LIBRARY_FOLDERS);
	progress.parent = IsShown() ? (wxWindow *)this : NULL;
	progress.dlg = NULL;
	progress.last_update = 0;
	{
		wxBusyCursor busy;
		scan_cancelled = abox_scan_folders(folders, folder_count, &games, scan_progress, &progress) != 0;
	}
	delete progress.dlg;
	abox_game_list_sort(&games);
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
	const abox_profile_t *profile = abox_profile_get(profile_choice->GetSelection());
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
	last_profile = profile_choice->GetSelection();
	last_fullscreen = fullscreen_check->GetValue();
	last_autoboot = autoboot_check->GetValue();
	last_fastload = fastload_check->GetValue();
	abox_autoboot = last_autoboot ? 1 : 0;
	abox_fast_load = last_fastload ? 1 : 0;
	const abox_profile_t *profile = abox_profile_get(last_profile);
	if (!profile)
		profile = abox_profile_default();

	last_game = wxString(games.games[index].path);
	if (AboxPrepareLaunch(last_game, profile, ABOX_LAUNCH_LIBRARY, this))
	{
		abox_start_fullscreen = last_fullscreen ? 1 : 0;
		EndModal(LIBRARY_PLAY);
	}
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
		if (path == wxString(folders[c]))
			return false; /*already in the library*/
	}
	strcpy(folders[folder_count++], path.mb_str());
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
