/*Archimedes' Box - game library window

  Lists every disc image found in the user's game folders. Folders are
  rescanned each time the library opens, so new games appear automatically.
  Double-click (or Enter) plays a game.

  Licensed under GPL v2.0, see COPYING.*/
#include <wx/listctrl.h>
#include <wx/srchctrl.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include "wx-library.h"
#include "wx-launch.h"

extern "C"
{
	#include "abox.h"
}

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
	void OnQuit(wxCommandEvent &event) { EndModal(LIBRARY_QUIT); }
	void OnClose(wxCloseEvent &event) { EndModal(LIBRARY_QUIT); }

	char folders[ABOX_MAX_LIBRARY_FOLDERS][ABOX_PATH_MAX];
	int folder_count;
	abox_game_list_t games;
	wxArrayInt shown; /*list row -> index into games*/

	wxSearchCtrl *search;
	wxListCtrl *list;
	wxStaticText *status;
	wxChoice *profile_choice;
	wxCheckBox *fullscreen_check;
	wxCheckBox *autoboot_check;
};

enum
{
	ID_ADD_FOLDER = wxID_HIGHEST + 100,
	ID_REMOVE_FOLDER,
	ID_ADVANCED
};

/*Remembered between visits while the program runs.*/
static int last_profile = 0;
static bool last_fullscreen = false;
static bool last_autoboot = true;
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

	list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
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
	options->Add(autoboot_check, 0, wxALIGN_CENTER_VERTICAL);
	top->Add(options, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);

	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	wxButton *play = new wxButton(this, wxID_OK, "&Play");
	buttons->Add(play, 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_ADD_FOLDER, "&Add folder..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_REMOVE_FOLDER, "&Remove folder..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, wxID_REFRESH, "Re&fresh"), 0, wxRIGHT, 6);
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
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnQuit, this, wxID_EXIT);
	Bind(wxEVT_CLOSE_WINDOW, &GameLibraryDialog::OnClose, this);
	Bind(wxEVT_LIST_ITEM_ACTIVATED, &GameLibraryDialog::OnActivate, this);
	search->Bind(wxEVT_TEXT, &GameLibraryDialog::OnSearch, this);

	LoadLibrary();
	ShowGames();
	CentreOnScreen();
	list->SetFocus();
}

GameLibraryDialog::~GameLibraryDialog()
{
	abox_game_list_free(&games);
}

void GameLibraryDialog::LoadLibrary()
{
	abox_game_list_free(&games);
	folder_count = abox_library_load_folders(folders, ABOX_MAX_LIBRARY_FOLDERS);
	for (int c = 0; c < folder_count; c++)
		abox_scan_folder(folders[c], &games);
	abox_game_list_sort(&games);
}

void GameLibraryDialog::ShowGames()
{
	wxString filter = search->GetValue().Lower();

	list->Freeze();
	list->DeleteAllItems();
	shown.Clear();
	for (int c = 0; c < games.count; c++)
	{
		wxString name = wxString::FromUTF8(games.games[c].name);
		if (name.empty())
			name = wxString(games.games[c].name);
		if (!filter.empty() && !name.Lower().Contains(filter))
			continue;
		long row = list->InsertItem(list->GetItemCount(), name);
		list->SetItem(row, 1, wxFileName(wxString(games.games[c].path)).GetPath());
		shown.Add(c);
	}
	list->Thaw();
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

	if (!folder_count)
		status->SetLabel("No game folders yet. Click \"Add folder...\" and choose a folder containing "
				 "Archimedes disc images (.adf, .apd, .hfe, .scp, or zipped).");
	else if (!games.count)
		status->SetLabel(wxString::Format("No games found in your %d folder(s). Supported files: .adf, .adl, .apd, .hfe, .scp, .fdi, or a .zip holding one.", folder_count));
	else
	{
		wxString label = wxString::Format("%d game(s) in %d folder(s)", games.count, folder_count);
		if (!filter.empty())
			label += wxString::Format(", %d shown", (int)shown.size());
		status->SetLabel(label + ". Double-click a game or press Enter to play.");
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
	abox_autoboot = last_autoboot ? 1 : 0;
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

void GameLibraryDialog::OnAddFolder(wxCommandEvent &event)
{
	if (folder_count >= ABOX_MAX_LIBRARY_FOLDERS)
	{
		AboxShowError(wxString::Format("The library can hold up to %d folders. Remove one first.", ABOX_MAX_LIBRARY_FOLDERS), this);
		return;
	}
	wxDirDialog dlg(this, "Choose a folder containing Archimedes games", "", wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
	if (dlg.ShowModal() != wxID_OK)
		return;
	wxString path = dlg.GetPath();
	if (path.length() >= ABOX_PATH_MAX)
	{
		AboxShowError("That folder's path is too long.", this);
		return;
	}
	for (int c = 0; c < folder_count; c++)
	{
		if (path == wxString(folders[c]))
			return; /*already in the library*/
	}
	strcpy(folders[folder_count++], path.mb_str());
	if (abox_library_save_folders(folders, folder_count))
		AboxShowError("Could not save the library settings. Check that the user folder is not read-only.", this);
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
