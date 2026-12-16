/*Archimedes' Box - game library window

  Lists every disc image found in the user's game folders. Folders are
  scanned once when the program starts (so new games appear automatically),
  when a folder is added or removed, and when Refresh is clicked. Coming back
  from a game reuses the list already in memory. Zips that haven't changed
  come from user/library-cache.txt, so scans are quick. A progress window appears if a scan takes a while. Double-click (or
  Enter) plays a game.

  Licensed under GPL v2.0, see COPYING.*/
#include <wx/display.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/progdlg.h>
#include <wx/dnd.h>
#include <wx/filedlg.h>
#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <wx/filefn.h>
#include <wx/log.h>
#include <SDL.h>
#include <vector>
#include <map>
#include <string>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include "wx-library.h"
#include "wx-launch.h"
#include "wx-controls.h"
#include "wx-riscos.h"
#include "wx-padnav.h"
#include "abox_gamedb.h"

extern "C"
{
	#include "abox.h"
	#include "abox_shader.h"
	#include "arc.h"
	#include "romload.h"
}

/*One entry per game: its copies and versions are picked from a list next
  to Play. Later discs of a multi-disc set aren't listed (disc 1 starts it;
  the others are swapped in from the in-game menu).*/
/*What the game database says about one copy (by its checksum)*/
struct CopyInfo
{
	bool known = false;     /*its checksum is in the database*/
	abox_dump_info_t dump;  /*if known*/
	int rank = 60;          /*abox_dump_rank: lower is better*/
	wxString verdict;       /*"Good", "Cracked", "Bad dump", "Unknown"...*/
	int mark = AboxRoMarkUnknown;
};

struct GameGroup
{
	wxString title;
	std::vector<int> versions; /*indexes into games*/
	wxArrayString labels;      /*one per version*/
	std::vector<CopyInfo> copies; /*one per version*/
	bool all_bad = false;      /*every copy is a bad dump*/
	int entry = -1;            /*game database entry*/
	int show = 0;              /*SHOW_GAMES... (what kind of disc)*/
};

/*The kinds of disc the library can show (the left-hand list)*/
enum
{
	SHOW_GAMES, SHOW_PLAYABLE_DEMOS, SHOW_DEMOS, SHOW_APPS, SHOW_EDUCATIONAL, SHOW_MAGAZINES, SHOW_OTHER,
	SHOW_ALL, SHOW_FAVOURITES, SHOW_RECENT, SHOW_UNLISTED, SHOW_BAD, SHOW_COUNT
};
static const char *const show_names[SHOW_COUNT] = {
	"Games", "Playable demos", "Demos", "Applications", "Educational", "Magazine discs", "Other discs",
	"Everything", "* Favourites", "Recently played", "Not in any list", "Bad dumps only"
};

static int show_for_category(const char *c)
{
	if (!strcmp(c, "game"))             return SHOW_GAMES;
	if (!strcmp(c, "game-demo"))        return SHOW_PLAYABLE_DEMOS;
	if (!strcmp(c, "demo"))             return SHOW_DEMOS;
	if (!strcmp(c, "application") || !strcmp(c, "utility")) return SHOW_APPS;
	if (!strcmp(c, "educational"))      return SHOW_EDUCATIONAL;
	if (!strcmp(c, "magazine"))         return SHOW_MAGAZINES;
	return SHOW_OTHER;
}

/*The words for a kind of disc under its name ("1993 - Gremlin - Game")*/
static const char *category_label(const char *c)
{
	static const char *const names[][2] = {
		{ "game", "Game" }, { "game-demo", "Playable demo" }, { "demo", "Demo" }, { "application", "Application" },
		{ "utility", "Utility" }, { "educational", "Educational" }, { "magazine", "Magazine disc" },
		{ "collection", "Collection" }, { "operating-system", "Operating system" }, { "data", "Data disc" },
		{ "blank", "Blank disc" }, { "unknown", "Disc" } };
	for (const auto &n : names)
		if (!strcmp(c, n[0]))
			return n[1];
	return "Disc";
}

/*Magazine discs and collections open on the desktop, with a choice of what
  to run on them*/
static bool opens_as_disc(const GameGroup &g)
{
	return g.show == SHOW_MAGAZINES || (g.entry >= 0 && !strcmp(abox_gamedb_category(g.entry), "collection"));
}

/*TOSEC marks bad dumps "[b]", "[b1]", "[b2]"...: they usually don't load*/
static bool is_bad_dump(const char *name)
{
	for (const char *p = strstr(name, "[b"); p; p = strstr(p + 1, "[b"))
	{
		const char *q = p + 2;
		while (*q >= '0' && *q <= '9')
			q++;
		if (*q == ']')
			return true;
	}
	return false;
}

/*Favourites and play history, by game title (lower case), in
  user/library-history.txt: "favourite<TAB>last played<TAB>seconds<TAB>title"*/
struct GameHistory
{
	bool favourite = false;
	long long last_played = 0; /*time_t*/
	long long seconds = 0;
};
static std::map<wxString, GameHistory> history;
static bool history_loaded = false;
static wxString playing_title; /*the game started from the library, for its play time*/
static time_t playing_since;

static wxString history_file()
{
	char path[ABOX_PATH_MAX];
	abox_user_path(path, sizeof(path), "library-history.txt");
	return wxString(path);
}

static void history_load()
{
	if (history_loaded)
		return;
	history_loaded = true;
	FILE *f = fopen(history_file().mb_str(), "rb");
	if (!f)
		return;
	char line[512];
	while (fgets(line, sizeof(line), f))
	{
		int fav = 0;
		long long last = 0, secs = 0;
		char *t = line;
		if (sscanf(line, "%d\t%lld\t%lld\t", &fav, &last, &secs) != 3)
			continue;
		for (int tabs = 0; *t && tabs < 3; t++)
			if (*t == '\t')
				tabs++;
		wxString title = wxString::FromUTF8(t).Trim();
		if (title.empty())
			continue;
		GameHistory &h = history[title.Lower()];
		h.favourite = fav != 0;
		h.last_played = last;
		h.seconds = secs < 0 ? 0 : secs;
	}
	fclose(f);
}

static void history_save()
{
	wxString path = history_file(), tmp = path + ".new";
	FILE *f = fopen(tmp.mb_str(), "wb");
	if (!f)
		return;
	for (auto &e : history)
		if (e.second.favourite || e.second.last_played || e.second.seconds)
			fprintf(f, "%d\t%lld\t%lld\t%s\n", e.second.favourite ? 1 : 0, e.second.last_played,
				e.second.seconds, (const char *)e.first.utf8_str());
	if (fclose(f) == 0)
	{
		wxLogNull quiet; /*no error boxes for a history file*/
		if (!wxRenameFile(tmp, path, true))
			wxRemoveFile(tmp);
	}
}

/*Called when the library opens: adds the time spent in the game just played*/
static void history_finish_playing()
{
	if (playing_title.empty())
		return;
	long long secs = (long long)(time(NULL) - playing_since);
	if (secs > 0 && secs < 7 * 24 * 3600)
		history[playing_title.Lower()].seconds += secs;
	playing_title.clear();
	history_save();
}

static wxString played_text(const GameHistory &h)
{
	if (!h.last_played)
		return "Not played yet";
	long long m = h.seconds / 60;
	wxString spent = m >= 60 ? wxString::Format("%lldh %02lldm", m / 60, m % 60) : wxString::Format("%lld min", m);
	long long days = ((long long)time(NULL) - h.last_played) / 86400;
	wxString when = days <= 0 ? wxString("today") : days == 1 ? wxString("yesterday") : wxString::Format("%lld days ago", days);
	return "Played " + spent + ", last " + when;
}

class GameLibraryDialog : public wxDialog
{
public:
	GameLibraryDialog(wxWindow *parent);
	~GameLibraryDialog();

private:
	void LoadLibrary(bool rescan = true);
	void BuildGroups();
	void ShowGames();
	void PlaySelected(const wxString &run_program = wxString());
	int SelectedGame();
	int SelectedGroup();
	void ShowGameDetails();
	void FirstStart();

	void OnPlay(wxCommandEvent &event) { PlaySelected(); }
	/*A controller drives the library too (wx-padnav.cc)*/
	bool OnPad(const AboxPadPress &p);
	void UpdateHints();
	wxSizer *pad_hint_row = nullptr, *key_hint_row = nullptr;
	AboxRoLabel *pad_hint = nullptr, *key_hint = nullptr;
	wxSizer *hint_parent = nullptr;
	void OnActivate(wxCommandEvent &event) { PlaySelected(); }
	void OnAddFolder(wxCommandEvent &event);
	void OnRemoveFolder(wxCommandEvent &event);
	void OnRefresh(wxCommandEvent &event) { LoadLibrary(); ShowGames(); }
	void OnSearch(wxCommandEvent &event) { ShowGames(); }
	void OnAdvanced(wxCommandEvent &event) { SaveOptions(); EndModal(LIBRARY_ADVANCED); }
	void OnOptions(wxCommandEvent &event);
	void OnRomFolder(wxCommandEvent &event) { AboxOpenRomFolder(ChosenProfile()); ShowGames(); }
	void OnGameSelected(wxCommandEvent &event) { ShowGameDetails(); }
	void OnVersion(wxCommandEvent &event);
	void OnMachine(wxCommandEvent &event);
	void OnCard(wxCommandEvent &event);
	void LoadGameMachine();
	const abox_profile_t *ChosenProfile();
	AboxGameMachine machine;
	bool machine_known = false;
	void OnAddRom(wxCommandEvent &event);
	bool ChooseRom();
	void OnControls(wxCommandEvent &event);
	void SaveOptions();
	void UpdateStatus();
public:
	void DropFiles(const wxArrayString &files);
private:
	bool AddFolder(const wxString &path);
	void OnQuit(wxCommandEvent &event) { SaveOptions(); EndModal(LIBRARY_QUIT); }
	void OnClose(wxCloseEvent &event) { SaveOptions(); EndModal(LIBRARY_QUIT); }

	char folders[ABOX_MAX_LIBRARY_FOLDERS][ABOX_PATH_MAX];
	int folder_count;
	abox_game_list_t games;
	std::vector<GameGroup> groups;
	std::vector<int> shown;              /*list row -> index into groups*/
	std::map<wxString, int> version_pick; /*title -> chosen version, this session*/
	bool scan_cancelled = false;
	wxString rom_message; /*ROMs just installed, or problems found*/

	wxTextCtrl *search;
	AboxRoList *show_list;     /*what kind of disc is shown (SHOW_*)*/
	int show_counts[SHOW_COUNT] = {};
	AboxRoList *copy_list;     /*the copies of the chosen game*/
	AboxRoLabel *copy_heading, *copy_detail, *copy_note, *meta_label, *programs_heading;
	AboxRoList *program_list;  /*magazine discs: the programs on the disc*/
	wxArrayString programs;
	AboxRoButton *play_button, *controls_button;
	void ShowCopy();
	void ShowAbout();
	int ShowMode() { int s = show_list->GetSelection(); return s < 0 ? SHOW_GAMES : s; }
	AboxRoCheck *favourite_check;
	AboxRoLabel *played_label;
	AboxRoPicture *picture;
	AboxRoList *list;
	AboxRoLabel *status;
	AboxRoLabel *game_title;
	AboxRoChoice *profile_choice;
	AboxRoChoice *card_choice;
};

enum
{
	ID_ADD_FOLDER = wxID_HIGHEST + 100,
	ID_REMOVE_FOLDER,
	ID_ADVANCED,
	ID_ROM_FOLDER,
	ID_ADD_ROM,
	ID_CONTROLS,
	ID_OPTIONS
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

static wxArrayString one_button(const wxString &label)
{
	wxArrayString a;
	a.Add(label);
	return a;
}

static wxBoxSizer *labelled(wxWindow *parent, const wxString &label, wxWindow *control, int label_chars = 14)
{
	wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
	AboxRoLabel *l = new AboxRoLabel(parent, label);
	l->SetMinSize(wxSize(label_chars * AboxRo::CharWidth(), AboxRo::LineHeight()));
	row->Add(l, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	row->Add(control, 1, wxALIGN_CENTER_VERTICAL);
	return row;
}

static AboxRoLabel *heading(wxWindow *parent, const wxString &text)
{
	return new AboxRoLabel(parent, text, true);
}

GameLibraryDialog::GameLibraryDialog(wxWindow *parent)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " - Game Library"),
		   wxDefaultPosition, wxDefaultSize, AboxRoStyle())
{
	memset(&games, 0, sizeof(games));
	folder_count = 0;
	SetBackgroundColour(AboxRo::grey1);
	int gap = 8 * AboxRo::Scale();

	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);
	wxBoxSizer *columns = new wxBoxSizer(wxHORIZONTAL);

	/*Left: what kind of disc to show, under the information icon*/
	wxBoxSizer *side = new wxBoxSizer(wxVERTICAL);
	search = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
	search->SetBackgroundColour(AboxRo::white);
	search->SetHint("Name, publisher or year");
	int find_h = search->GetBestSize().y > AboxRo::LineHeight() + 8 * AboxRo::Scale()
		     ? search->GetBestSize().y : AboxRo::LineHeight() + 8 * AboxRo::Scale();
	{
		AboxRoLogo *info = new AboxRoLogo(this, "info", 20);
		info->SetMinSize(wxSize(42 * AboxRo::Scale() / 2 * 2, find_h > 20 * AboxRo::Scale() ? find_h : 20 * AboxRo::Scale()));
		info->SetToolTip("About Archimedes' Box");
		info->SetCursor(wxCursor(wxCURSOR_HAND));
		info->Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &) { CallAfter([this]() { ShowAbout(); }); });
		side->Add(info, 0, wxALIGN_LEFT | wxBOTTOM, gap);
	}
	side->Add(new AboxRoLabel(this, "Show"), 0, wxBOTTOM | wxTOP, gap / 2);
	show_list = new AboxRoList(this, [this](size_t row) -> wxString {
		if (row >= SHOW_COUNT)
			return wxString();
		return wxString::Format("%s\t%d", show_names[row], show_counts[row]);
	});
	show_list->SetColumns({ 5 });
	show_list->SetRows(SHOW_COUNT);
	show_list->SetSelection(SHOW_GAMES);
	show_list->SetMinSize(wxSize(26 * AboxRo::CharWidth(), -1));
	show_list->SetToolTip("What kind of disc to list. LT/RT on a controller.");
	side->Add(show_list, 1, wxEXPAND);
	columns->Add(side, 0, wxEXPAND | wxRIGHT, 2 * gap);

	/*Middle: find, and the games*/
	wxBoxSizer *left = new wxBoxSizer(wxVERTICAL);
	{
		wxBoxSizer *find_row = labelled(this, "Find:", search, 6);
		left->Add(find_row, 0, wxEXPAND | wxBOTTOM, gap);
	}
	list = new AboxRoList(this, [this](size_t row) -> wxString {
		if (row >= shown.size())
			return wxString();
		const GameGroup &g = groups[shown[row]];
		auto h = history.find(g.title.Lower());
		bool fav = h != history.end() && h->second.favourite;
		wxString name = (fav ? "* " : "") + g.title;
		if (g.versions.size() > 1)
			name += wxString::Format(" - %d copies", (int)g.versions.size());
		int year = g.entry >= 0 ? abox_gamedb_year(g.entry) : 0;
		return name + "\t" + (year ? wxString::Format("%d", year) : wxString()) + "\t" +
		       (g.copies.empty() ? wxString() : g.copies[0].verdict);
	});
	list->SetColumns({ 4, 11 });
	list->SetRowStyle([this](size_t row, int col) -> wxColour {
		if (col != 2 || row >= shown.size() || list->IsSelected(row))
			return AboxRo::black;
		const GameGroup &g = groups[shown[row]];
		int m = g.copies.empty() ? AboxRoMarkUnknown : g.copies[0].mark;
		return m == AboxRoMarkGood ? wxColour(0x16, 0x70, 0x1a) : m == AboxRoMarkBad ? wxColour(0xb0, 0x20, 0x2a)
		       : m == AboxRoMarkPartly ? wxColour(0x9a, 0x5b, 0x00) : AboxRo::grey5;
	}, [this](size_t row) -> int {
		if (row >= shown.size() || groups[shown[row]].copies.empty())
			return AboxRoMarkNone;
		return groups[shown[row]].copies[0].mark;
	});
	{
		AboxRoListHeader *header = new AboxRoListHeader(this, list, "Name\tYear\tYour copy");
		header->SetToolTip("Your copy: Good is a clean copy in a published list (TOSEC, No-Intro, MAME, Redump). "
				   "Alternate or Cracked: changed, but listed. Unlisted or Unknown: in no list. "
				   "Bad dump: damaged when it was copied.");
		left->Add(header, 0, wxEXPAND);
	}
	left->Add(list, 1, wxEXPAND);
	/*How the controller works, with icons drawn in the RISC OS style*/
	{
		auto guide_row = [&](const char *sprite, const wxString &text, AboxRoLabel **label) {
			wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
			row->Add(new AboxRoLogo(this, sprite, 34), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
			*label = new AboxRoLabel(this, text);
			row->Add(*label, 1, wxALIGN_CENTER_VERTICAL);
			left->Add(row, 0, wxEXPAND | wxTOP, gap / 2);
			return row;
		};
		/*filled in by UpdateHints: the controller's buttons when one is
		  connected, else the keyboard's*/
		pad_hint_row = guide_row("pad", "", &pad_hint);
		key_hint_row = guide_row("keyboard", "", &key_hint);
		hint_parent = left;
	}
	columns->Add(left, 3, wxEXPAND | wxRIGHT, 2 * gap);

	/*Right: everything about the chosen game, and only that. Settings for
	  every game are in Options.*/
	wxBoxSizer *right = new wxBoxSizer(wxVERTICAL);
	picture = new AboxRoPicture(this);
	picture->SetToolTip("A picture of the game, taken 20 seconds in the first time you play it. "
			    "To use another screen, choose Picture > Take library picture in the in-game menu.");
	/*the picture takes the room the rest leaves (it stays 4:3 inside)*/
	picture->SetKeepShape(false);
	picture->SetMinSize(wxSize(-1, 140 * AboxRo::Scale()));
	right->Add(picture, 1, wxEXPAND | wxBOTTOM, 2 * gap);
	game_title = new AboxRoLabel(this, "");
	right->Add(game_title, 0, wxEXPAND);
	meta_label = new AboxRoLabel(this, "", true);
	right->Add(meta_label, 0, wxEXPAND | wxBOTTOM, gap / 2);
	{
		wxBoxSizer *fav_row = new wxBoxSizer(wxHORIZONTAL);
		played_label = new AboxRoLabel(this, "");
		fav_row->Add(played_label, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
		favourite_check = new AboxRoCheck(this, "Favourite");
		favourite_check->SetToolTip("Favourites are marked * in the list, and can be shown on their own.");
		fav_row->Add(favourite_check, 0, wxALIGN_CENTER_VERTICAL);
		right->Add(fav_row, 0, wxEXPAND | wxBOTTOM, 2 * gap);
	}
	/*The copies of this game, best first: the first is picked for you*/
	copy_heading = new AboxRoLabel(this, "Copy to play");
	right->Add(copy_heading, 0, wxEXPAND | wxBOTTOM, gap / 2);
	copy_list = new AboxRoList(this, [this](size_t row) -> wxString {
		int g = SelectedGroup();
		if (g < 0 || row >= groups[g].labels.size())
			return wxString();
		return groups[g].labels[row] + "\t" + groups[g].copies[row].verdict;
	});
	copy_list->SetColumns({ 11 });
	copy_list->SetRowStyle([](size_t, int) { return AboxRo::black; }, [this](size_t row) -> int {
		int g = SelectedGroup();
		return g < 0 || row >= groups[g].copies.size() ? AboxRoMarkNone : groups[g].copies[row].mark;
	});
	copy_list->SetToolTip("Each copy of this game you have, best first. Pick one to play it; the choice is remembered while the program runs.");
	right->Add(copy_list, 0, wxEXPAND);
	copy_detail = new AboxRoLabel(this, "", true);
	right->Add(copy_detail, 0, wxEXPAND | wxTOP, gap / 2);
	copy_note = new AboxRoLabel(this, "The best copy is picked for you; pick another and it's remembered.", true);
	right->Add(copy_note, 0, wxEXPAND | wxBOTTOM, gap);
	/*Magazine discs and collections: the programs on the disc*/
	programs_heading = new AboxRoLabel(this, "Programs on this disc");
	right->Add(programs_heading, 0, wxEXPAND | wxBOTTOM, gap / 2);
	program_list = new AboxRoList(this, [this](size_t row) -> wxString {
		return row < programs.size() ? programs[row] : wxString();
	});
	program_list->SetMinSize(wxSize(-1, 4 * (AboxRo::LineHeight() + 6 * AboxRo::Scale()) + 2));
	right->Add(program_list, 0, wxEXPAND | wxBOTTOM, gap);
	profile_choice = new AboxRoChoice(this, 20);
	profile_choice->Append("Automatic (best for this game)");
	for (int c = 0; c < abox_profile_count(); c++)
		profile_choice->Append(wxString::FromUTF8(abox_profile_get(c)->label));
	profile_choice->SetSelection(0);
	profile_choice->SetToolTip("Saved for each game. Automatic uses the game database's choice, else the A3010 "
				   "(the standard machine, with joystick ports).");
	right->Add(labelled(this, "Machine:", profile_choice, 9), 0, wxEXPAND | wxBOTTOM, gap);
	card_choice = new AboxRoChoice(this, 20);
	card_choice->Append("Automatic (none)");
	card_choice->Append("None");
	for (int c = 0; c < abox_card_count(); c++)
	{
		wxString label = wxString::FromUTF8(abox_card_label(c));
		if (!abox_card_installed(exname, c))
			label += abox_card_rom(c)[0] ? wxString::Format(" - needs %s", abox_card_rom(c)) : wxString(" - not installed");
		card_choice->Append(label);
	}
	card_choice->SetSelection(0);
	card_choice->SetToolTip("An expansion card fitted inside the machine, saved for each game. Automatic fits the one the "
				"game database asks for (almost every game needs none). Cards that need their own ROM say so: copy the ROM "
				"into that card's folder in the podules folder.");
	right->Add(labelled(this, "Card:", card_choice, 9), 0, wxEXPAND | wxBOTTOM, 2 * gap);
	{
		wxBoxSizer *play_row = new wxBoxSizer(wxHORIZONTAL);
		play_button = new AboxRoButton(this, wxID_OK, "Play", true);
		controls_button = new AboxRoButton(this, ID_CONTROLS, "Controls...");
		play_row->Add(play_button, 1, wxRIGHT, gap);
		play_row->Add(controls_button, 1, wxALIGN_CENTER_VERTICAL);
		right->Add(play_row, 0, wxEXPAND);
	}
	columns->Add(right, 2, wxEXPAND);
	content->Add(columns, 1, wxEXPAND | wxBOTTOM, gap);

	status = new AboxRoLabel(this, "");
	content->Add(status, 0, wxEXPAND | wxBOTTOM, gap);

	/*Bottom: the game folders on the left, the program on the right*/
	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	buttons->Add((new AboxRoButton(this, ID_ADD_FOLDER, "Add folder..."))->SetSprite("small_dir"), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, ID_REMOVE_FOLDER, "Remove folder..."), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, wxID_REFRESH, "Refresh"), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->AddStretchSpacer();
	buttons->Add((new AboxRoButton(this, ID_OPTIONS, "Options..."))->SetSprite("!configure"), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, wxID_EXIT, "Quit"), 0, wxALIGN_CENTER_VERTICAL);
	content->Add(buttons, 0, wxEXPAND);

	SetSizer(AboxRoFrame(this, wxString::FromUTF8(ABOX_NAME " - Game Library"), content));
#ifdef _WIN32
	SetIcon(wxICON(ICON_ACORN));
#endif
	/*Big enough for everything: most of the screen, up to 1280x860*/
	{
		wxRect area = wxDisplay(wxDisplay::GetFromWindow(parent) >= 0 ? (unsigned)wxDisplay::GetFromWindow(parent) : 0u).GetClientArea();
		int w = area.width * 85 / 100, h = area.height * 85 / 100;
		if (w > 1280 * AboxRo::Scale()) w = 1280 * AboxRo::Scale();
		if (h > 860 * AboxRo::Scale()) h = 860 * AboxRo::Scale();
		SetMinSize(wxSize(900 < area.width ? 900 : area.width, 600 < area.height ? 600 : area.height));
		SetSize(w, h);
	}
	SetEscapeId(wxID_EXIT);

	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnPlay, this, wxID_OK);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnAddFolder, this, ID_ADD_FOLDER);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnRemoveFolder, this, ID_REMOVE_FOLDER);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnRefresh, this, wxID_REFRESH);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnAdvanced, this, ID_ADVANCED);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnOptions, this, ID_OPTIONS);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnRomFolder, this, ID_ROM_FOLDER);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnAddRom, this, ID_ADD_ROM);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnControls, this, ID_CONTROLS);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnQuit, this, wxID_EXIT);
	SetDropTarget(new LibraryDropTarget(this));
	list->SetDropTarget(new LibraryDropTarget(this));
	Bind(wxEVT_CLOSE_WINDOW, &GameLibraryDialog::OnClose, this);
	list->Bind(wxEVT_LISTBOX, &GameLibraryDialog::OnGameSelected, this);
	AboxPadNav::SetHandler(this, [this](const AboxPadPress &p) { return OnPad(p); });
	AboxPadNav::SetConnectionWatcher(this, [this]() { UpdateHints(); });
	list->Bind(wxEVT_LISTBOX_DCLICK, &GameLibraryDialog::OnActivate, this);
	search->Bind(wxEVT_TEXT, &GameLibraryDialog::OnSearch, this);
	show_list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) { ShowGames(); });
	copy_list->Bind(wxEVT_LISTBOX, &GameLibraryDialog::OnVersion, this);
	copy_list->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent &) { PlaySelected(); });
	program_list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &) { ShowCopy(); });
	program_list->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent &) {
		wxCommandEvent ev(wxEVT_BUTTON, ID_CONTROLS);
		ProcessEvent(ev);
	});
	favourite_check->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
		int g = SelectedGroup();
		if (g < 0)
			return;
		history[groups[g].title.Lower()].favourite = favourite_check->GetValue();
		history_save();
		if (ShowMode() == SHOW_FAVOURITES)
			ShowGames();
		else
			list->Refresh();
	});
	search->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &e) {
		/*Down from the search box goes to the list; Return plays*/
		if (e.GetKeyCode() == WXK_DOWN) list->SetFocus();
		else if (e.GetKeyCode() == WXK_RETURN) PlaySelected();
		else e.Skip();
	});
	profile_choice->Bind(wxEVT_CHOICE, &GameLibraryDialog::OnMachine, this);
	card_choice->Bind(wxEVT_CHOICE, &GameLibraryDialog::OnCard, this);
	Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &e) {
		if (e.GetKeyCode() == WXK_ESCAPE) { SaveOptions(); EndModal(LIBRARY_QUIT); }
		else e.Skip();
	});

	history_load();
	history_finish_playing();
	LoadLibrary(false); /*scans only the first time in this run*/
	ShowGames();
	UpdateHints();
	CentreOnScreen();
	list->SetFocus();
	CallAfter(&GameLibraryDialog::FirstStart);
}

GameLibraryDialog::~GameLibraryDialog()
{
	AboxPadNav::SetHandler(this, nullptr);
	AboxPadNav::SetConnectionWatcher(this, nullptr);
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
	shown.clear();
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
		BuildGroups();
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
	BuildGroups();
	session_games.assign(games.games, games.games + games.count);
	session_folders = folder_signature(folders, folder_count);
	session_valid = !scan_cancelled;
}

/*Which database game a library file is, or -1, and its checksum. Every
  file is read once (its disc image's SHA-1), so its copy can be judged
  against the published lists: a known checksum settles which game it is.
  Otherwise its name, then the programs on the disc. The answers are kept
  in user/library-ids.txt with the file's size and date, so a file is only
  read again when it changes.*/
struct DiscId
{
	long long size, mtime;
	std::string id;   /*database id, or "-" for not in the database*/
	std::string sha1; /*"" if the file couldn't be read*/
};
static std::map<std::string, DiscId> disc_ids;
static bool disc_ids_loaded = false, disc_ids_dirty = false;

static bool is_sha1(const char *s)
{
	for (int k = 0; k < 40; k++)
		if (!isxdigit((unsigned char)s[k]))
			return false;
	return s[40] == 0;
}

static void disc_ids_load()
{
	char path[ABOX_PATH_MAX], line[ABOX_PATH_MAX + 200];
	disc_ids_loaded = true;
	abox_user_path(path, sizeof(path), "library-ids.txt");
	FILE *f = fopen(path, "rt");
	if (!f)
		return;
	while (fgets(line, sizeof(line), f))
	{
		long long size, mtime;
		char id[128], sum[64];
		int pos = 0;
		/*"size date id sha1 path"; files from before checksums ("size date
		  id path") are read again*/
		if (sscanf(line, "%lld %lld %127s %63s %n", &size, &mtime, id, sum, &pos) < 4 || !pos)
			continue;
		if (!is_sha1(sum) && strcmp(sum, "-"))
			continue;
		std::string p(line + pos);
		while (!p.empty() && (p.back() == '\n' || p.back() == '\r'))
			p.pop_back();
		if (!p.empty())
			disc_ids[p] = DiscId{size, mtime, id, strcmp(sum, "-") ? std::string(sum) : std::string()};
	}
	fclose(f);
}

static void disc_ids_save()
{
	char path[ABOX_PATH_MAX];
	if (!disc_ids_dirty)
		return;
	abox_user_path(path, sizeof(path), "library-ids.txt");
	FILE *f = fopen(path, "wt");
	if (!f)
		return;
	for (const auto &e : disc_ids)
		if (e.first.find('\n') == std::string::npos)
			fprintf(f, "%lld %lld %s %s %s\n", e.second.size, e.second.mtime, e.second.id.c_str(),
				e.second.sha1.empty() ? "-" : e.second.sha1.c_str(), e.first.c_str());
	fclose(f);
	disc_ids_dirty = false;
}

/*The file's size and date, for the cache*/
static void file_stamp(const char *path, long long *size, long long *mtime)
{
	wxFileName fn(wxString::FromUTF8(path));
	*size = fn.FileExists() ? (long long)fn.GetSize().GetValue() : -1;
	*mtime = fn.FileExists() ? (long long)fn.GetModificationTime().GetTicks() : -1;
}

static bool disc_id_cached(const abox_game_t &g)
{
	if (!disc_ids_loaded)
		disc_ids_load();
	long long size, mtime;
	file_stamp(g.path, &size, &mtime);
	auto hit = disc_ids.find(g.path);
	return hit != disc_ids.end() && hit->second.size == size && hit->second.mtime == mtime;
}

static int library_game_id(const abox_game_t &g, std::string *sha1)
{
	if (!disc_ids_loaded)
		disc_ids_load();
	long long size, mtime;
	file_stamp(g.path, &size, &mtime);
	auto hit = disc_ids.find(g.path);
	if (hit != disc_ids.end() && hit->second.size == size && hit->second.mtime == mtime)
	{
		*sha1 = hit->second.sha1;
		/*a known checksum wins (the database may have learnt it since)*/
		int by_sum = sha1->empty() ? -1 : abox_gamedb_dump_info(-1, sha1->c_str(), NULL);
		if (by_sum >= 0)
			return by_sum;
		return hit->second.id == "-" ? -1 : abox_gamedb_find(hit->second.id.c_str());
	}
	int ambiguous = 0, idx = abox_gamedb_identify_name(g.name, &ambiguous);
	abox_disc_info_t info;
	sha1->clear();
	if (abox_disc_fingerprint(g.path, &info) == 0)
	{
		*sha1 = info.sha1;
		int by_sum = abox_gamedb_dump_info(-1, info.sha1, NULL);
		if (by_sum >= 0)
			idx = by_sum;
		else if (idx < 0)
		{
			abox_match_t how;
			idx = abox_gamedb_identify(&info, &how);
			if (ambiguous && how == ABOX_MATCH_TITLE)
				idx = -1; /*the name alone can't tell these apart*/
		}
	}
	if (size >= 0)
	{
		disc_ids[g.path] = DiscId{size, mtime, idx >= 0 ? std::string(abox_gamedb_id(idx)) : std::string("-"), *sha1};
		disc_ids_dirty = true;
	}
	return idx;
}

/*What's known about a copy: from its checksum, else its file name*/
static CopyInfo copy_info(int entry, const std::string &sha1, const char *name)
{
	CopyInfo c;
	memset(&c.dump, 0, sizeof(c.dump));
	c.known = !sha1.empty() && abox_gamedb_dump_info(entry, sha1.c_str(), &c.dump) >= 0;
	if (!c.known && !sha1.empty())
		c.known = abox_gamedb_dump_info(-1, sha1.c_str(), &c.dump) >= 0;
	if (c.known)
	{
		c.rank = abox_dump_rank(&c.dump, 0);
		c.verdict = abox_dump_verdict(&c.dump, 0);
	}
	else
	{
		/*not in the database: the name's TOSEC flags are all there is*/
		c.rank = abox_dump_rank(NULL, 1);
		c.verdict = "Unknown";
		if (is_bad_dump(name))
		{
			c.rank = 90;
			c.verdict = "Bad dump";
		}
	}
	c.mark = c.verdict == "Good" || c.verdict == "Verified" ? AboxRoMarkGood
		 : c.verdict == "Bad dump" ? AboxRoMarkBad
		 : c.verdict == "Unknown" || c.verdict == "Unlisted" ? AboxRoMarkUnknown : AboxRoMarkPartly;
	return c;
}

/*How good a copy is, for choosing the one to play: a clean dump first,
  then alternates and fixes, demos and bad dumps last*/
static int copy_rank(const char *name)
{
	int rank = 0;
	if (is_bad_dump(name))
		rank += 100;
	wxString lower = wxString::FromUTF8(name).Lower();
	if (lower.Contains("(demo") || lower.Contains("(preview"))
		rank += 50;
	static const char *const flags[] = { "[a", "[h", "[cr", "[t", "[f", "[m", "[o", "[p", "(Alt)", NULL };
	for (int k = 0; flags[k]; k++)
		if (strstr(name, flags[k]))
			rank += 5;
	return rank;
}

/*Groups the scanned files by game: files the database recognises go under
  that game (so different games that share a name stay apart, and renamed
  copies come together); others by their title. Later discs of a set are
  left out.*/
void GameLibraryDialog::BuildGroups()
{
	std::map<std::string, int> first_disc; /*disc set -> lowest disc number found*/
	std::map<wxString, size_t> by_title;
	char key[ABOX_PATH_MAX], title[128], version[128];

	groups.clear();
	for (int c = 0; c < games.count; c++)
	{
		const char *base = strrchr(games.games[c].path, ABOX_SEP);
		int n = abox_game_disc_key(base ? base + 1 : games.games[c].path, key, sizeof(key));
		if (n && (!first_disc.count(key) || first_disc[key] > n))
			first_disc[key] = n;
	}
	/*Each file's checksum (read once, then kept): a window shows progress
	  when there are many new files*/
	std::vector<int> ids(games.count, -1);
	std::vector<std::string> sums(games.count);
	{
		int fresh = 0;
		for (int c = 0; c < games.count; c++)
			fresh += !disc_id_cached(games.games[c]);
		wxProgressDialog *checking = NULL;
		if (fresh > 25 && IsShownOnScreen())
			checking = new wxProgressDialog(wxString::FromUTF8(ABOX_NAME), "Checking your discs against the game database...",
							games.count, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_SMOOTH);
		for (int c = 0; c < games.count; c++)
		{
			ids[c] = library_game_id(games.games[c], &sums[c]);
			if (checking && c % 10 == 0)
				checking->Update(c);
		}
		delete checking;
	}
	/*Discs the database numbers: only the first disc of each set is listed*/
	std::map<int, int> entry_first_disc;
	std::vector<int> disc_no(games.count, 0);
	for (int c = 0; c < games.count; c++)
	{
		abox_dump_info_t d;
		if (ids[c] >= 0 && !sums[c].empty() && abox_gamedb_dump_info(ids[c], sums[c].c_str(), &d) >= 0 && d.disc > 0)
		{
			disc_no[c] = d.disc;
			if (!entry_first_disc.count(ids[c]) || entry_first_disc[ids[c]] > d.disc)
				entry_first_disc[ids[c]] = d.disc;
		}
	}
	for (int c = 0; c < games.count; c++)
	{
		const char *base = strrchr(games.games[c].path, ABOX_SEP);
		int n = abox_game_disc_key(base ? base + 1 : games.games[c].path, key, sizeof(key));
		if (n && first_disc[key] != n)
			continue; /*disc 2 and on: swapped in from the in-game menu*/
		if (disc_no[c] > 1 && entry_first_disc[ids[c]] < disc_no[c])
			continue; /*the same, by the database's disc numbers*/
		abox_game_title(games.games[c].name, title, sizeof(title));
		wxString t = wxString::FromUTF8(title);
		if (t.empty())
			t = wxString(title);
		wxString k;
		int idx = ids[c];
		if (idx >= 0)
		{
			/*the database's game: its own name, so "Invaders" by different
			  authors are different lines*/
			k = "db:" + wxString::FromUTF8(abox_gamedb_id(idx));
			t = wxString::FromUTF8(abox_gamedb_title(idx));
		}
		else
		{
			/*Group by letters and digits only, so "Chocks Away - Extra Missions"
			  and "Chocks Away Extra Missions" are one game*/
			/*...and a version number on the end ("Chess 3D v1.33") doesn't make
			  a different game either*/
			wxString plain = t;
			{
				int sp = plain.Find(' ', true);
				if (sp > 0)
				{
					wxString last = plain.Mid(sp + 1).Lower();
					bool version = last.length() >= 2 && last[0] == 'v' && wxIsdigit(last[1]);
					for (size_t c = 1; version && c < last.length(); c++)
						if (!wxIsdigit(last[c]) && last[c] != '.')
							version = false;
					if (version)
						plain = plain.Left(sp);
				}
			}
			for (wxUniChar ch : plain.Lower())
				if (wxIsalnum(ch))
					k += ch;
			if (k.empty())
				k = t.Lower();
			k = "t:" + k;
		}
		if (!by_title.count(k))
		{
			by_title[k] = groups.size();
			GameGroup g;
			g.title = t;
			g.entry = idx;
			g.show = show_for_category(idx >= 0 ? abox_gamedb_category(idx) : "game");
			groups.push_back(g);
		}
		GameGroup &g = groups[by_title[k]];
		abox_game_version(games.games[c].name, version, sizeof(version));
		wxString label = wxString::FromUTF8(version);
		/*renamed copies: the file's own title tells them apart*/
		if (idx >= 0 && !wxString::FromUTF8(title).IsSameAs(t, false) && !wxString::FromUTF8(title).empty())
			label = wxString::FromUTF8(title) + (label == "Standard" ? wxString() : " " + label);
		g.versions.push_back(c);
		g.labels.Add(label);
		g.copies.push_back(copy_info(idx, sums[c], games.games[c].name));
	}
	disc_ids_save();
	/*A file the database didn't recognise whose title is a recognised game's
	  name goes with that game ("Cycloids (1993) (Software 42) F1010301.jfd")*/
	{
		std::map<wxString, size_t> db_by_plain;
		auto plain_of = [](const wxString &t) {
			wxString k;
			for (wxUniChar ch : t.Lower())
				if (wxIsalnum(ch))
					k += ch;
			return k;
		};
		for (const auto &kv : by_title)
			if (kv.first.StartsWith("db:"))
				db_by_plain[plain_of(groups[kv.second].title)] = kv.second;
		std::vector<bool> gone(groups.size(), false);
		for (const auto &kv : by_title)
		{
			if (!kv.first.StartsWith("t:"))
				continue;
			auto to = db_by_plain.find(kv.first.Mid(2));
			if (to == db_by_plain.end())
				continue;
			GameGroup &from = groups[kv.second], &into = groups[to->second];
			for (size_t c = 0; c < from.versions.size(); c++)
			{
				into.versions.push_back(from.versions[c]);
				into.labels.Add(from.labels[c]);
				into.copies.push_back(from.copies[c]);
			}
			gone[kv.second] = true;
		}
		std::vector<GameGroup> kept;
		for (size_t c = 0; c < groups.size(); c++)
			if (!gone[c])
				kept.push_back(groups[c]);
		groups.swap(kept);
	}
	/*Bad dumps marked; the best copy first (it's the default): clean dumps,
	  then alternates and fixes, demos and bad dumps last*/
	for (GameGroup &g : groups)
	{
		std::vector<size_t> order(g.versions.size());
		for (size_t c = 0; c < order.size(); c++)
			order[c] = c;
		/*by what the database knows of each copy, then by its name's flags*/
		std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
			if (g.copies[a].rank != g.copies[b].rank)
				return g.copies[a].rank < g.copies[b].rank;
			return copy_rank(games.games[g.versions[a]].name) < copy_rank(games.games[g.versions[b]].name);
		});
		std::vector<int> v;
		wxArrayString l;
		std::vector<CopyInfo> ci;
		g.all_bad = true;
		for (size_t c : order)
		{
			v.push_back(g.versions[c]);
			l.Add(g.labels[c]);
			ci.push_back(g.copies[c]);
			g.all_bad = g.all_bad && g.copies[c].verdict == "Bad dump";
		}
		g.versions = v;
		g.labels = l;
		g.copies = ci;
	}
	/*A game you only have demos of is a playable demo*/
	for (GameGroup &g : groups)
	{
		bool demos = !g.copies.empty();
		for (const CopyInfo &c : g.copies)
			demos = demos && c.verdict == "Demo";
		if (demos && g.show == SHOW_GAMES)
			g.show = SHOW_PLAYABLE_DEMOS;
	}
	/*Versions with the same label: tell them apart by their folder*/
	for (GameGroup &g : groups)
		for (size_t a = 0; a < g.labels.size(); a++)
		{
			bool dup = false;
			for (size_t b = 0; b < g.labels.size(); b++)
				dup = dup || (a != b && g.labels[a] == g.labels[b]);
			if (dup)
			{
				wxFileName fn(wxString(games.games[g.versions[a]].path));
				wxString dir = fn.GetDirCount() ? fn.GetDirs().Last() : wxString();
				g.labels[a] += " - " + dir + " - " + fn.GetFullName();
			}
		}
	std::sort(groups.begin(), groups.end(), [](const GameGroup &a, const GameGroup &b) {
		return a.title.CmpNoCase(b.title) < 0;
	});
}

/*Is this game in what the left-hand list shows?*/
static bool in_show(const GameGroup &g, int mode)
{
	switch (mode)
	{
		case SHOW_ALL: return true;
		case SHOW_FAVOURITES:
		{
			auto h = history.find(g.title.Lower());
			return h != history.end() && h->second.favourite;
		}
		case SHOW_RECENT:
		{
			auto h = history.find(g.title.Lower());
			return h != history.end() && h->second.last_played;
		}
		case SHOW_UNLISTED:
			/*no copy is in a published list (or the database doesn't know it)*/
			for (const CopyInfo &c : g.copies)
				if (c.known && !(c.dump.flags & ABOX_DUMP_UNLISTED))
					return false;
			return true;
		case SHOW_BAD: return g.all_bad;
		default: return g.show == mode;
	}
}

void GameLibraryDialog::ShowGames()
{
	wxString filter = search->GetValue().Lower();
	int select = -1;

	int mode = ShowMode();
	for (int m = 0; m < SHOW_COUNT; m++)
		show_counts[m] = 0;
	for (const GameGroup &g : groups)
		for (int m = 0; m < SHOW_COUNT; m++)
			show_counts[m] += in_show(g, m);
	show_list->Refresh();
	shown.clear();
	for (size_t c = 0; c < groups.size(); c++)
	{
		const GameGroup &g = groups[c];
		if (!filter.empty() && !g.title.Lower().Contains(filter))
		{
			/*the publisher and the year find it too*/
			wxString more;
			if (g.entry >= 0)
				more = wxString::FromUTF8(abox_gamedb_publisher(g.entry)).Lower() + " " +
				       wxString::Format("%d", abox_gamedb_year(g.entry));
			if (!more.Contains(filter))
				continue;
		}
		if (!in_show(g, mode))
			continue;
		for (int v : g.versions)
			if (select < 0 && wxString(games.games[v].path) == last_game)
				select = (int)shown.size();
		shown.push_back((int)c);
	}
	if (mode == SHOW_RECENT)
	{
		/*latest first*/
		int sel_group = select >= 0 ? shown[select] : -1;
		std::stable_sort(shown.begin(), shown.end(), [this](int a, int b) {
			return history[groups[a].title.Lower()].last_played > history[groups[b].title.Lower()].last_played;
		});
		select = -1;
		for (size_t c = 0; c < shown.size(); c++)
			if (shown[c] == sel_group)
				select = (int)c;
	}
	int previous = list->GetSelection();
	list->SetRows(shown.size());
	if (!shown.empty())
	{
		if (select < 0)
			select = previous >= 0 && previous < (int)shown.size() ? previous : 0;
		list->SetSelection(select);
		list->ScrollToRow(select);
	}
	ShowGameDetails();
	UpdateStatus();
}

void GameLibraryDialog::UpdateStatus()
{
	wxString filter = search->GetValue();
	wxString rom_note;
	const abox_profile_t *profile = ChosenProfile();
	if (!rom_message.empty())
		rom_note = rom_message + "\n";
	if (profile && !AboxRomsInstalled(profile))
		rom_note += wxString::Format("RISC OS ROM needed for this machine (%s): click \"Options...\", then \"Add ROM...\", and pick the ROM "
					    "file or the .zip/.7z it came in, or drag it onto this window. Games can't start without it.\n",
					    profile->rom_set);
	if (!folder_count)
		status->SetLabel(rom_note + "No game folders yet. Click \"Add folder...\" or drag a folder of Archimedes "
				 "disc images (.adf, .apd, .hfe, .scp, or zipped) onto this window.");
	else if (!games.count)
		status->SetLabel(rom_note + wxString::Format("No games found in your %d folder(s). Supported files: .adf, .adl, .apd, .hfe, .scp, .fdi, .jfd, a .zip holding one, or a CD-ROM image (.iso).", folder_count));
	else
	{
		wxString label = wxString::Format("%d game(s) in %d folder(s)", (int)groups.size(), folder_count);
		if (!filter.empty())
			label += wxString::Format(", %d shown", (int)shown.size());
		if (scan_cancelled)
			label += " (scan stopped early - click Refresh to finish it)";
		status->SetLabel(rom_note + label + ". Double-click a game or press Return to play.");
	}
	Layout();
}

int GameLibraryDialog::SelectedGroup()
{
	int row = list->GetSelection();
	if (row < 0 || row >= (int)shown.size())
		return -1;
	return shown[row];
}

int GameLibraryDialog::SelectedGame()
{
	int g = SelectedGroup();
	if (g < 0 || groups[g].versions.empty())
		return -1;
	int v = version_pick.count(groups[g].title) ? version_pick[groups[g].title] : -1;
	if (v < 0 || v >= (int)groups[g].versions.size())
	{
		v = 0;
		for (size_t c = 0; c < groups[g].versions.size(); c++)
			if (wxString(games.games[groups[g].versions[c]].path) == last_game)
				v = (int)c;
	}
	return groups[g].versions[v];
}

/*The chosen game: its picture, name, copies (best first) and machine*/
void GameLibraryDialog::ShowGameDetails()
{
	int g = SelectedGroup();
	if (g < 0)
	{
		game_title->SetLabel(games.count ? "" : "No games yet");
		meta_label->SetLabel("");
		played_label->SetLabel("");
		favourite_check->Show(false);
		picture->SetPicture("");
		picture->SetEmptyText("No game chosen", "Add a folder of games to start . . .");
		copy_list->SetRows(0);
		for (wxWindow *w : { (wxWindow *)copy_heading, (wxWindow *)copy_list, (wxWindow *)copy_detail, (wxWindow *)copy_note,
				     (wxWindow *)programs_heading, (wxWindow *)program_list })
			w->Show(false);
		LoadGameMachine();
		Layout();
		return;
	}
	const GameGroup &gr = groups[g];
	game_title->SetLabel(gr.title);
	{
		wxString meta;
		if (gr.entry >= 0)
		{
			int year = abox_gamedb_year(gr.entry);
			wxString pub = wxString::FromUTF8(abox_gamedb_publisher(gr.entry));
			if (year)
				meta = wxString::Format("%d", year);
			if (!pub.empty())
				meta += (meta.empty() ? "" : " - ") + pub;
			meta += (meta.empty() ? "" : " - ") + wxString(category_label(abox_gamedb_category(gr.entry)));
		}
		else
			meta = "Not in the game database";
		meta_label->SetLabel(meta);
	}
	{
		auto h = history.find(gr.title.Lower());
		GameHistory none;
		const GameHistory &gh = h != history.end() ? h->second : none;
		played_label->SetLabel(played_text(gh));
		char pic[ABOX_PATH_MAX];
		abox_picture_file(gr.title.utf8_str(), pic, sizeof(pic));
		picture->SetPicture(wxString(pic));
		if (opens_as_disc(gr))
			picture->SetEmptyText("No picture of this disc yet", "Open the disc to take one . . .");
		else
			picture->SetEmptyText("No picture of this game yet", "Play it to take one . . .");
		favourite_check->Show(true);
		favourite_check->SetValue(gh.favourite);
	}
	int game = SelectedGame();
	size_t rows = gr.versions.size();
	copy_list->SetRows(rows);
	for (size_t c = 0; c < rows; c++)
		if (gr.versions[c] == game)
			copy_list->SetSelection((int)c);
	int row_h = AboxRo::LineHeight() + 6 * AboxRo::Scale();
	copy_list->SetMinSize(wxSize(-1, (int)(rows < 4 ? rows : 4) * row_h + 2));
	copy_heading->Show(true);
	copy_list->Show(true);
	copy_detail->Show(true);
	copy_note->Show(rows > 1);
	/*Magazine discs and collections: what's on the disc, to run one*/
	bool disc = opens_as_disc(gr);
	programs.Clear();
	if (disc && game >= 0)
	{
		abox_disc_info_t info;
		if (abox_disc_fingerprint(games.games[game].path, &info) == 0)
			for (int n = 0; n < info.name_count; n++)
				if (info.names[n][0] == '!' && strcasecmp(info.names[n], "!Boot") && strcasecmp(info.names[n], "!System"))
					programs.Add(wxString::FromUTF8(info.names[n]));
	}
	program_list->SetRows(programs.size());
	if (!programs.empty())
		program_list->SetSelection(0);
	programs_heading->Show(disc && !programs.empty());
	program_list->Show(disc && !programs.empty());
	ShowCopy();
	LoadGameMachine();
	Layout();
}

/*The chosen copy's details under the list, and what the buttons do*/
void GameLibraryDialog::ShowCopy()
{
	int g = SelectedGroup(), row = copy_list->GetSelection();
	if (g < 0)
		return;
	const GameGroup &gr = groups[g];
	if (row >= 0 && row < (int)gr.copies.size())
	{
		const CopyInfo &c = gr.copies[row];
		char lists[64] = "";
		wxString text;
		if (c.known)
			abox_dump_lists_text(c.dump.lists, lists, sizeof(lists));
		if (c.verdict == "Bad dump")
			text = "Bad dump: damaged when it was copied, it may not load";
		else if (!c.known)
			text = "Its checksum isn't in any published list";
		else if (c.dump.flags & ABOX_DUMP_UNLISTED)
			text = c.dump.flags & ABOX_DUMP_MAINTAINER ? "In no published list: a checked copy" : "In no published list";
		else
			text = c.verdict + " dump - " + wxString::FromUTF8(lists);
		if (c.known && c.dump.disc > 0)
			text += wxString::Format(" - disc %d", c.dump.disc);
		const char *words = gr.entry >= 0 ? abox_protection_words(abox_gamedb_protection(gr.entry)) : NULL;
		if (words && !(c.known && (c.dump.flags & (ABOX_DUMP_CRACKED | ABOX_DUMP_FIXED))))
			text += ". It asks for " + wxString::FromUTF8(words) + " at the start";
		copy_detail->SetLabel(text);
	}
	if (opens_as_disc(gr))
	{
		/*open the disc on the desktop, or run one of its programs*/
		play_button->SetLabel("Open disc");
		int p = program_list->GetSelection();
		controls_button->SetLabel(p >= 0 && p < (int)programs.size() ? "Run " + programs[p] : wxString("Controls..."));
	}
	else
	{
		play_button->SetLabel("Play");
		controls_button->SetLabel("Controls...");
	}
	play_button->InvalidateBestSize();
	controls_button->InvalidateBestSize();
	Layout();
}

void GameLibraryDialog::OnVersion(wxCommandEvent &event)
{
	int g = SelectedGroup();
	if (g >= 0)
		version_pick[groups[g].title] = copy_list->GetSelection();
	ShowCopy();
	LoadGameMachine();
	UpdateStatus();
}

void GameLibraryDialog::PlaySelected(const wxString &run_program)
{
	int index = SelectedGame();
	if (index < 0)
	{
		wxBell();
		return;
	}
	int g = SelectedGroup(), row = copy_list->GetSelection();
	if (g >= 0 && row >= 0 && row < (int)groups[g].copies.size() && groups[g].copies[row].verdict == "Bad dump")
	{
		/*A bad dump: offer the best copy that isn't one*/
		int good = -1;
		for (size_t c = 0; c < groups[g].copies.size() && good < 0; c++)
			if (groups[g].copies[c].verdict != "Bad dump")
				good = (int)c;
		wxArrayString buttons;
		if (good >= 0)
			buttons.Add("Play the " + groups[g].copies[good].verdict.Lower() + " copy");
		buttons.Add("Play this one");
		buttons.Add("Cancel");
		int pick = AboxRoMessage(this, groups[g].title,
					 "This copy is a bad dump: it was damaged when it was copied, so it may not load, "
					 "or may crash part-way through." +
					 (good >= 0 ? wxString(" You have a better copy of this game.") : wxString(" You have no other copy.")),
					 buttons, nullptr, "error");
		if (pick < 0 || buttons[pick] == "Cancel")
			return;
		if (good >= 0 && pick == 0)
		{
			copy_list->SetSelection(good);
			version_pick[groups[g].title] = good;
			index = groups[g].versions[good];
		}
	}
	/*Magazine discs and collections: Play opens the disc on the desktop*/
	abox_launch_choice[0] = 0;
	if (g >= 0 && opens_as_disc(groups[g]))
		snprintf(abox_launch_choice, sizeof(abox_launch_choice), "%s",
			 run_program.empty() ? "*disc" : (const char *)run_program.utf8_str());
	SaveOptions();
	abox_autoboot = abox_settings.autoboot;
	abox_fast_load = abox_settings.fast_load;
	last_game = wxString(games.games[index].path);
	{
		int g = SelectedGroup();
		if (g >= 0)
		{
			playing_title = groups[g].title;
			playing_since = time(NULL);
			history[playing_title.Lower()].last_played = (long long)playing_since;
			history_save();
		}
	}
	if (AboxPrepareLaunch(last_game, NULL, ABOX_LAUNCH_LIBRARY, this))
	{
		abox_start_fullscreen = abox_settings.fullscreen;
		EndModal(LIBRARY_PLAY);
	}
}

void GameLibraryDialog::SaveOptions()
{
	abox_settings_save(&abox_settings);
}

/*Options: settings for every game (the picture, starting games), the
  RISC OS ROMs and Arculator's own settings. Saved when it closes.*/
void GameLibraryDialog::OnOptions(wxCommandEvent &event)
{
	enum { ID_O_ADD_ROM = wxID_HIGHEST + 300, ID_O_ROM_FOLDER, ID_O_ADVANCED };
	wxDialog dlg(this, wxID_ANY, wxString::FromUTF8(ABOX_NAME " - Options"), wxDefaultPosition, wxDefaultSize, AboxRoStyle());
	dlg.SetBackgroundColour(AboxRo::grey1);
	int gap = 8 * AboxRo::Scale();
	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);

	content->Add(heading(&dlg, "Picture"), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoChoice *screen_choice = new AboxRoChoice(&dlg, 40);
	for (int c = 0; c < ABOX_SCREEN_COUNT; c++)
		screen_choice->Append(wxString::FromUTF8(abox_screen_mode_label(c)));
	screen_choice->SetSelection(abox_settings.screen);
	screen_choice->SetToolTip("Shape of the picture in fullscreen. 4:3 matches the monitors of the time.");
	content->Add(labelled(&dlg, "Screen:", screen_choice, 10), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoChoice *shader_choice = new AboxRoChoice(&dlg, 40);
	wxArrayString shader_files;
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
			shader_choice->Append(label.Left(label.length() - 7)); /*without .slangp*/
			shader_files.Add(wxString::FromUTF8(names[c]));
		}
	}
	shader_choice->SetSelection(0);
	for (size_t c = 1; c < shader_files.size(); c++)
		if (shader_files[c] == wxString::FromUTF8(abox_settings.shader))
			shader_choice->SetSelection((int)c);
	shader_choice->SetToolTip("Screen effects such as a CRT look (RetroArch slang presets in the shaders folder). "
				  "Needs OpenGL 3.3 graphics. Can also be changed in the in-game menu.");
	content->Add(labelled(&dlg, "Shader:", shader_choice, 10), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoChoice *monitor_choice = new AboxRoChoice(&dlg, 40);
	monitor_choice->Append("Automatic");
	for (int c = 0; c < SDL_GetNumVideoDisplays(); c++)
	{
		const char *name = SDL_GetDisplayName(c);
		monitor_choice->Append(wxString::Format("%d: %s", c + 1, name ? wxString::FromUTF8(name) : wxString("Monitor")));
	}
	monitor_choice->SetSelection(abox_settings.monitor + 1 < (int)monitor_choice->GetCount() ? abox_settings.monitor + 1 : 0);
	monitor_choice->SetToolTip("Which monitor fullscreen games use.");
	content->Add(labelled(&dlg, "Monitor:", monitor_choice, 10), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoCheck *fullscreen_check = new AboxRoCheck(&dlg, "Play fullscreen");
	fullscreen_check->SetValue(abox_settings.fullscreen != 0);
	content->Add(fullscreen_check, 0, wxBOTTOM, gap);
	static const wxString size_note_ok("OK");
	AboxRoChoice *size_choice = new AboxRoChoice(&dlg, 40);
	size_choice->Append("Automatic (by screen size)");
	size_choice->Append("1 - small");
	size_choice->Append("2 - like a RISC OS screen at double size");
	size_choice->Append("3 - large (big screens)");
	size_choice->Append("4 - very large");
	size_choice->SetSelection(abox_settings.ui_scale >= 0 && abox_settings.ui_scale <= 4 ? abox_settings.ui_scale : 0);
	size_choice->SetToolTip("How many screen pixels make one RISC OS pixel in these windows. Bigger sizes match the "
				"emulated desktop more closely but need a big screen. Takes effect when the program next starts.");
	content->Add(labelled(&dlg, "Window size:", size_choice, 10), 0, wxEXPAND | wxBOTTOM, 3 * gap);

	content->Add(heading(&dlg, "Starting games"), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoCheck *autoboot_check = new AboxRoCheck(&dlg, "Start games automatically");
	autoboot_check->SetValue(abox_settings.autoboot != 0);
	autoboot_check->SetToolTip("Runs the game straight away instead of stopping at the RISC OS desktop. "
				   "Works on RISC OS 3 machines (A3000, A3010, A5000).");
	content->Add(autoboot_check, 0, wxBOTTOM, gap);
	AboxRoCheck *fastload_check = new AboxRoCheck(&dlg, "Fast loading");
	fastload_check->SetToolTip("Ticked: games load at full speed. Unticked: only the start-up is sped up. "
				   "Each game can have its own choice in the in-game menu (Guide button).");
	fastload_check->SetValue(abox_settings.fast_load != 0);
	content->Add(fastload_check, 0, wxBOTTOM, 3 * gap);

	content->Add(heading(&dlg, "Controller"), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoCheck *layouts_check = new AboxRoCheck(&dlg, "Controller layouts for each game");
	layouts_check->SetValue(abox_settings.pad_layouts != 0);
	layouts_check->SetToolTip("Ticked: the controller presses each game's keys and moves its mouse, "
				  "using the layout made for that game.");
	content->Add(layouts_check, 0, wxBOTTOM, gap / 2);
	/*(broken into lines: a long label would make the window as wide)*/
	content->Add(new AboxRoLabel(&dlg, "Untick to play with keyboard and mouse: a controller or\n"
				      "joystick is then only the game's joystick, where it has one.\n"
				      "The library and the in-game menu still work with a controller.", true),
		     0, wxEXPAND | wxBOTTOM, 3 * gap);

	content->Add(heading(&dlg, "RISC OS ROMs"), 0, wxEXPAND | wxBOTTOM, gap);
	{
		wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
		row->Add((new AboxRoButton(&dlg, ID_O_ADD_ROM, "Add ROM..."))->SetSprite("romapps"), 0, wxRIGHT, gap);
		row->Add((new AboxRoButton(&dlg, ID_O_ROM_FOLDER, "Open ROM folder"))->SetSprite("small_dir"), 0);
		content->Add(row, 0, wxBOTTOM, 3 * gap);
	}

	content->Add(heading(&dlg, "Emulator"), 0, wxEXPAND | wxBOTTOM, gap);
	content->Add(new AboxRoButton(&dlg, ID_O_ADVANCED, "Arculator settings..."), 0, wxBOTTOM, 3 * gap);

	wxBoxSizer *close_row = new wxBoxSizer(wxHORIZONTAL);
	close_row->AddStretchSpacer();
	close_row->Add(new AboxRoButton(&dlg, wxID_OK, "Close", true), 0);
	content->Add(close_row, 0, wxEXPAND);

	bool advanced = false;
	dlg.Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { ChooseRom(); }, ID_O_ADD_ROM);
	dlg.Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { AboxOpenRomFolder(ChosenProfile()); }, ID_O_ROM_FOLDER);
	dlg.Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { advanced = true; dlg.EndModal(wxID_OK); }, ID_O_ADVANCED);
	dlg.SetSizer(AboxRoFrame(&dlg, wxString::FromUTF8(ABOX_NAME " - Options"), content));
	dlg.Fit();
	dlg.CentreOnParent();
	dlg.SetEscapeId(wxID_OK);
	dlg.ShowModal();

	abox_settings.fullscreen = fullscreen_check->GetValue() ? 1 : 0;
	abox_settings.autoboot = autoboot_check->GetValue() ? 1 : 0;
	abox_settings.fast_load = fastload_check->GetValue() ? 1 : 0;
	abox_settings.pad_layouts = layouts_check->GetValue() ? 1 : 0;
	abox_settings.screen = screen_choice->GetSelection();
	if (shader_choice->GetSelection() >= 0)
		snprintf(abox_settings.shader, sizeof(abox_settings.shader), "%s",
			 (const char *)shader_files[shader_choice->GetSelection()].utf8_str());
	abox_settings.monitor = monitor_choice->GetSelection() - 1;
	if (size_choice->GetSelection() != abox_settings.ui_scale)
	{
		abox_settings.ui_scale = size_choice->GetSelection();
		AboxRoMessage(this, "Window size", "The new window size takes effect when Archimedes' Box next starts.",
			      wxArrayString(1, &size_note_ok));
	}
	abox_settings_save(&abox_settings);
	UpdateHints(); /*controller layouts may have changed*/
	ShowGames(); /*the ROM message may have changed*/
	if (advanced)
		EndModal(LIBRARY_ADVANCED);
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

	/*Expansion card: Automatic, None, then each card*/
	sel = 0;
	if (machine_known)
	{
		int db = abox_card_find(machine.db_card);
		card_choice->SetString(0, db >= 0 ? wxString::Format("Automatic (%s)", wxString::FromUTF8(abox_card_label(db)))
						  : wxString("Automatic (none)"));
		if (!strcmp(machine.card, "none"))
			sel = 1;
		else if (abox_card_find(machine.card) >= 0)
			sel = 2 + abox_card_find(machine.card);
	}
	else
		card_choice->SetString(0, "Automatic (none)");
	card_choice->SetSelection(sel);
}

void GameLibraryDialog::OnCard(wxCommandEvent &event)
{
	static const wxString ok_word("OK");
	int sel = card_choice->GetSelection();
	const char *value = sel == 1 ? "none" : sel >= 2 ? abox_card_id(sel - 2) : NULL;
	if (sel >= 2 && !abox_card_installed(exname, sel - 2))
		AboxRoMessage(this, "Expansion card", wxString::Format("%s isn't installed. %s", wxString::FromUTF8(abox_card_label(sel - 2)),
			abox_card_rom(sel - 2)[0] ? wxString::Format("It needs its ROM: copy %s into podules\\%s in the program folder.",
							abox_card_rom(sel - 2), abox_card_id(sel - 2))
						 : wxString("It's missing from the podules folder.")),
			wxArrayString(1, &ok_word));
	if (machine_known && abox_game_setting_set(machine.key, "card", value))
		AboxShowError("Could not save this game's settings. Check that the user folder is not read-only.", this);
	if (machine_known)
		snprintf(machine.card, sizeof(machine.card), "%s", value ? value : "");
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
	UpdateStatus();
}

void GameLibraryDialog::OnControls(wxCommandEvent &event)
{
	/*On a magazine disc this button runs the program chosen on it*/
	{
		int g = SelectedGroup(), p = program_list->GetSelection();
		if (g >= 0 && opens_as_disc(groups[g]) && p >= 0 && p < (int)programs.size() && program_list->IsShown())
		{
			PlaySelected(programs[p]);
			return;
		}
	}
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

/*Asks for ROM files; true if a ROM was installed*/
bool GameLibraryDialog::ChooseRom()
{
	wxFileDialog dlg(this, "Choose your RISC OS ROM file(s), or the .zip/.7z they came in", "", "",
			 "ROM files and archives (*.rom;*.bin;*.zip;*.7z;*.rar)|*.rom;*.bin;*.zip;*.7z;*.rar|All files (*.*)|*.*",
			 wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
	if (dlg.ShowModal() != wxID_OK)
		return false;
	wxArrayString files;
	dlg.GetPaths(files);
	int installed = 0;
	wxString report = AboxImportRomFiles(files, &installed);
	rom_message = report;
	AboxRoMessage(this, wxString::FromUTF8(ABOX_NAME), report.empty() ? wxString("No RISC OS ROM was found in those files.") : report,
		      one_button("OK"));
	if (installed)
	{
		AboxRo::ReloadFont();
		Refresh();
	}
	UpdateStatus();
	return installed != 0;
}

void GameLibraryDialog::OnAddRom(wxCommandEvent &event)
{
	ChooseRom();
}

/*First start: no ROM yet, then no games yet. Each is explained, and the
  file or folder can be dragged straight onto the message.*/
void GameLibraryDialog::FirstStart()
{
	const abox_profile_t *standard = abox_profile_default();
	while (!AboxRomsInstalled(standard))
	{
		wxArrayString buttons;
		buttons.Add("Choose ROM file...");
		buttons.Add("Open ROM folder");
		buttons.Add("Later");
		bool got = false;
		int pick = AboxRoMessage(this, "Welcome to Archimedes' Box",
			"Welcome! To play games, Archimedes' Box needs a RISC OS ROM: a copy of the operating system "
			"that was built into the Archimedes, on chips inside the computer. Nothing can start without it.\n\n"
			"What to look for: RISC OS 3.11 is best - it runs almost every game. It usually comes as one file of "
			"about 2MB (often ending .rom or .bin), or as four files called something like IC24, IC25, IC26 "
			"and IC27, or zipped up in a .zip or .7z.\n\n"
			"Drag the file - or the zip, or all four files - onto this window, or click \"Choose ROM file...\". "
			"Archimedes' Box checks it, works out which version it is and puts it in the right place.\n\n"
			"The ROM is copyright software, so use one you're entitled to.",
			buttons, [this, &got](const wxArrayString &files) {
				int installed = 0;
				rom_message = AboxImportRomFiles(files, &installed);
				got = installed != 0;
				return true;
			});
		if (pick == -2)
		{
			if (!got)
			{
				wxArrayString ok = one_button("Try again");
				AboxRoMessage(this, wxString::FromUTF8(ABOX_NAME),
					      rom_message.empty() ? wxString("That isn't a RISC OS ROM Archimedes' Box recognises.") : rom_message, ok);
			}
			else
			{
				AboxRo::ReloadFont();
				Refresh();
			}
			continue;
		}
		if (pick == 0)
		{
			ChooseRom();
			continue;
		}
		if (pick == -3) /*a ROM was dropped on the library behind*/
			continue;
		if (pick == 1)
			AboxOpenRomFolder(standard);
		break;
	}
	UpdateStatus();

	if (folder_count)
		return;
	wxArrayString buttons;
	buttons.Add("Choose folder...");
	buttons.Add("Later");
	int added = 0;
	int pick = AboxRoMessage(this, "Add your games",
		"Now add your games.\n\n"
		"Archimedes games come as disc images: files ending .adf (the most common), .apd, .hfe, .scp, .fdi or .jfd (copy-protected originals), "
		"or any of those zipped in a .zip. Keep them in a folder - folders inside it are searched too, and "
		"games you put there later show up by themselves.\n\n"
		"Drag that folder onto this window, or click \"Choose folder...\".\n\n"
		"Each game is listed once by its name. If you have more than one copy or version, pick which to play "
		"next to the Play button. Games on more than one disc start from disc 1; swap discs from the in-game "
		"menu (the Guide button on your controller).",
		buttons, [this, &added](const wxArrayString &files) {
			for (const wxString &f : files)
				if (wxDirExists(f))
					added += AddFolder(f) ? 1 : 0;
				else if (abox_is_launchable_file(f.mb_str()))
					added += AddFolder(wxFileName(f).GetPath()) ? 1 : 0;
			return added > 0;
		});
	if (pick == 0)
	{
		wxCommandEvent e;
		OnAddFolder(e);
		return;
	}
	if (added)
	{
		LoadLibrary();
		ShowGames();
	}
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
		AboxRoMessage(this, wxString::FromUTF8(ABOX_NAME), report, one_button("OK"));
	}
	if (installed)
	{
		AboxRo::ReloadFont();
		Refresh();
	}
	if (folders_added)
		LoadLibrary();
	ShowGames();
	/*Dropped on the library while a first-start guide is asking for this:
	  the guide's job is done, so it closes and the next step follows*/
	if (installed || folders_added)
		AboxRoCloseMessage(-3);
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

/*The library with a controller. In the game list: up/down (held: repeats)
  and LB/RB (a page) choose a game, A plays it, right goes to its settings.
  Anywhere: Y Controls, X favourite, Start Options, LT/RT what's shown. In
  the settings, the controller moves round like any window (wx-padnav.cc)
  and B goes back to the list.*/
bool GameLibraryDialog::OnPad(const AboxPadPress &p)
{
	wxWindow *focus = wxWindow::FindFocus();
	bool in_list = !focus || focus == list || focus == search || focus == show_list;
	if (p.start)
	{
		wxCommandEvent ev(wxEVT_BUTTON, ID_OPTIONS);
		ProcessEvent(ev);
		return true;
	}
	if (p.y)
	{
		wxCommandEvent ev(wxEVT_BUTTON, ID_CONTROLS);
		ProcessEvent(ev);
		return true;
	}
	if (p.x)
	{
		if (favourite_check->IsShown())
		{
			favourite_check->SetValue(!favourite_check->GetValue());
			wxCommandEvent ev(wxEVT_CHECKBOX, favourite_check->GetId());
			ev.SetEventObject(favourite_check);
			favourite_check->GetEventHandler()->ProcessEvent(ev);
		}
		return true;
	}
	if (p.lt || p.rt)
	{
		int s = (ShowMode() + (p.lt ? SHOW_COUNT - 1 : 1)) % SHOW_COUNT;
		show_list->SetSelection(s);
		ShowGames();
		return true;
	}
	if (!in_list)
	{
		if (p.b)
		{
			list->SetFocus();
			return true;
		}
		return false; /*moving round the settings*/
	}
	int move = p.up ? -1 : p.down ? 1 : p.lb ? -10 : p.rb ? 10 : 0;
	if (move && list->GetItemCount() > 0)
	{
		int sel = list->GetSelection(), n = (int)list->GetItemCount();
		sel = sel < 0 ? 0 : sel + move;
		if (sel < 0) sel = 0;
		if (sel >= n) sel = n - 1;
		if (focus != list)
			list->SetFocus();
		if (sel != list->GetSelection())
		{
			list->SetSelection(sel);
			wxCommandEvent ev(wxEVT_LISTBOX, list->GetId());
			ev.SetEventObject(list);
			ev.SetInt(sel);
			list->GetEventHandler()->ProcessEvent(ev);
		}
		return true;
	}
	if (p.right)
	{
		/*into the game's settings: the first one there is to change*/
		wxWindow *first = copy_list->IsShown() && copy_list->GetItemCount() > 1 ? (wxWindow *)copy_list
				  : program_list->IsShown() ? (wxWindow *)program_list : (wxWindow *)profile_choice;
		first->SetFocus();
		return true;
	}
	if (p.a)
	{
		PlaySelected();
		return true;
	}
	return p.left || p.b; /*B in the list doesn't close the library*/
}

/*The information icon: what Archimedes' Box is, and whose work it uses*/
void GameLibraryDialog::ShowAbout()
{
	wxArrayString ok;
	ok.Add("OK");
	AboxRoMessage(this, "About Archimedes' Box",
		      wxString::FromUTF8("Archimedes' Box " ABOX_VERSION "\n"
		      "Acorn Archimedes games, ready to play.\n\n") +
		      wxString::Format("Game database: %d entries, ", abox_gamedb_count()) +
		      "checked against TOSEC, No-Intro, MAME and Redump.\n\n"
		      "Emulation by Arculator (Sarah Walker and contributors). RISC OS desktop look and icons from "
		      "RISC OS (Apache 2.0, RISC OS Developments). Licensed under the GPL v2.\n\n"
		      "The logo is Archimedes' Stomachion, the 14-piece puzzle the Romans called "
		      "\"Archimedes' box\".", ok, nullptr, "info");
}

/*What the buttons do, for the controller when one is connected, else for
  the keyboard and mouse*/
void GameLibraryDialog::UpdateHints()
{
	if (!pad_hint)
		return;
	bool pad = AboxPadNav::Connected();
	pad_hint->SetLabel(wxString("Here: d-pad chooses, A plays, right goes to the game's settings (B back), "
				    "Y controls, X favourite, LT/RT what's shown, Start options. ") +
			   (abox_settings.pad_layouts
				? "In a game: Guide (PS / Xbox button) opens the menu, Back the on-screen keyboard, "
				  "hold Back + Start to stop the game."
				: "In a game: Guide opens the menu. Controller layouts are off (Options): the controller "
				  "is only the game's joystick."));
	key_hint->SetLabel("Here: Return plays, Tab moves to the game's settings. In a game: Ctrl+End opens the "
			   "menu (arrow keys and Return, or the mouse), Escape goes back.");
	hint_parent->Show(pad_hint_row, pad, true);
	hint_parent->Show(key_hint_row, !pad, true);
	Layout();
}
