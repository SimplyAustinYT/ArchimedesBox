/*Archimedes' Box - game library window

  Lists every disc image found in the user's game folders. Folders are
  scanned once when the program starts (so new games appear automatically),
  when a folder is added or removed, and when Refresh is clicked. Coming back
  from a game reuses the list already in memory. Zips that haven't changed
  come from user/library-cache.txt, so scans are quick. A progress window appears if a scan takes a while. Double-click (or
  Enter) plays a game.

  Licensed under GPL v2.0, see COPYING.*/
#include <wx/display.h>
#include <wx/dcbuffer.h>
#include <wx/dirdlg.h>
#include <wx/filename.h>
#include <wx/progdlg.h>
#include <wx/dnd.h>
#include <wx/dcgraph.h>
#include <wx/filedlg.h>
#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <wx/filefn.h>
#include <wx/ffile.h>
#include <wx/log.h>
#include <SDL.h>
#include <vector>
#include <thread>
#include <atomic>
#include <memory>
#include <map>
#include <set>
#include <string>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <cstdio>
#include "wx-library.h"
#include <wx/ffile.h>
#include "abox_archive.h"
#include "wx-launch.h"
#include "wx-controls.h"
#include "wx-riscos.h"
#include "wx-padnav.h"
#include "abox_gamedb.h"
#include "abox_net.h"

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
	int missing = 0;        /*discs of its set you don't have (by the database)*/
	int set_size = 0;       /*how many discs the set has*/
	std::string path;       /*the file*/
};

/*What the "Your copy" column says: a missing disc comes first, as it
  stops the game part-way*/
static wxString CopyShort(const CopyInfo &c)
{
	if (c.missing == 1)
		return "Disc missing";
	if (c.missing > 1)
		return "Discs missing";
	return c.verdict;
}


struct GameGroup
{
	wxString title;
	std::vector<int> versions; /*indexes into games*/
	wxArrayString labels;      /*one per version*/
	std::vector<CopyInfo> copies; /*one per version*/
	std::vector<int> discs;    /*how many discs each version has (1 if one)*/
	bool all_bad = false;      /*every copy is a bad dump*/
	int entry = -1;            /*game database entry*/
	int show = 0;              /*SHOW_GAMES... (what kind of disc)*/
	int machine = 0;           /*MACHINE_ARCHIMEDES... (which machine's games)*/
};

/*The machines whose games the library lists, one at a time (the square
  buttons at the top left): the game database says which a game is for*/
enum { MACHINE_ARCHIMEDES, MACHINE_BBC, MACHINE_RISCPC, MACHINE_COUNT };

/*The library's Status column: how the game runs (from testing), with a
  copy that can't work shown first: a missing disc or a bad dump. Which
  file it is and whether it's in a published list is under Copy to play.*/
static void GroupStatus(const GameGroup &g, wxString *text, int *mark)
{
	if (!g.copies.empty() && g.copies[0].missing)
	{
		*text = CopyShort(g.copies[0]);
		*mark = AboxRoMarkBad;
		return;
	}
	if (!g.copies.empty() && g.copies[0].mark == AboxRoMarkBad)
	{
		*text = "Bad copy";
		*mark = AboxRoMarkBad;
		return;
	}
	/*something it needs isn't installed yet (a ROM, !System modules,
	  fonts...): said first, until it's added*/
	{
		wxString needs;
		if (AboxGameNeeds(g.entry, g.copies.empty() ? "" : g.copies[0].path.c_str(), &needs, NULL))
		{
			*text = needs;
			*mark = AboxRoMarkPartly;
			return;
		}
	}
	const char *w = g.entry >= 0 ? abox_gamedb_works(g.entry) : "";
	if (!strcmp(w, "plays"))
		*text = "Plays", *mark = AboxRoMarkGood;
	else if (!strcmp(w, "starts"))
		*text = "Starts", *mark = AboxRoMarkPartly;
	else if (!strcmp(w, "problems"))
		*text = "Problems", *mark = AboxRoMarkBad;
	else
		*text = "Not tested", *mark = AboxRoMarkUnknown;
}

/*The kinds of disc the library can show (the left-hand list)*/
enum
{
	SHOW_GAMES, SHOW_PLAYABLE_DEMOS, SHOW_DEMOS, SHOW_APPS, SHOW_EDUCATIONAL, SHOW_MAGAZINES, SHOW_OTHER,
	SHOW_UNKNOWN, /*discs the database doesn't know yet (not lumped in with the games)*/
	SHOW_FAVOURITES, SHOW_RECENT, SHOW_UNLISTED, SHOW_BAD, SHOW_COUNT
};
static const char *const show_names[SHOW_COUNT] = {
	"Games", "Playable demos", "Demos", "Applications", "Educational", "Magazine discs", "Other discs", "Unknown discs",
	"\xe2\x98\x85 Favourites", "Recently played", "Not tested yet", "Bad dumps only"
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
static int playing_entry = -1;  /*its game database entry*/
static long long last_session_secs; /*how long the game just played ran*/
static int last_session_entry = -1;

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
	last_session_secs = secs;
	last_session_entry = playing_entry;
	playing_title.clear();
	history_save();
}



/*The colour of a copy's mark and its words*/
static wxColour mark_colour(int m)
{
	return m == AboxRoMarkGood ? wxColour(0x16, 0x70, 0x1a) : m == AboxRoMarkBad ? AboxRo::red
	       : m == AboxRoMarkPartly ? wxColour(0x9a, 0x5b, 0x00) : AboxRo::grey5;
}

/*The mark as a character, for text ("● Good dump")*/
static wxString mark_char(int m)
{
	return m == AboxRoMarkGood ? wxString(wxUniChar(0x25cf)) : m == AboxRoMarkPartly ? wxString(wxUniChar(0x25d0))
	       : m == AboxRoMarkBad ? wxString(wxUniChar(0x2715)) : wxString("?");
}

static const wxUniChar DOT(0xb7);   /*the middle dot between details*/

/*How good a copy is, in words: "Good dump \u00b7 TOSEC, No-Intro"*/
static wxString CopyWords(const CopyInfo &c)
{
	if (c.missing > 0)
		return (c.missing == 1 ? wxString("DISC MISSING") : wxString::Format("%d DISCS MISSING", c.missing)) +
		       wxString::Format(": you have %d of %d", c.set_size - c.missing, c.set_size);
	if (c.verdict == "Bad dump")
		return "Bad dump: it may not load";
	if (!c.known)
		return "In no published list";
	if (c.dump.flags & ABOX_DUMP_UNLISTED)
		return c.dump.flags & ABOX_DUMP_MAINTAINER ? "In no published list: a checked copy" : "In no published list";
	char lists[64] = "";
	abox_dump_lists_text(c.dump.lists, lists, sizeof(lists));
	wxString w = c.verdict == "Good" ? wxString("Good dump") : c.verdict;
	if (lists[0])
		w += wxString(" ") + DOT + " " + wxString::FromUTF8(lists);
	return w;
}

/*"Copy to play": each copy on two lines (its name, then how good a dump
  it is), with a radio button; the chosen one on pale green*/
class CopyChoiceList : public wxVListBox
{
public:
	CopyChoiceList(wxWindow *parent, std::function<wxString(size_t)> line1, std::function<wxString(size_t)> line2,
		       std::function<int(size_t)> mark, std::function<int(size_t)> media = nullptr)
		: wxVListBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE),
		  line1(line1), line2(line2), mark(mark), media(media)
	{
		SetBackgroundColour(AboxRo::white);
		Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &e) {
			if (e.GetKeyCode() == WXK_RETURN || e.GetKeyCode() == WXK_NUMPAD_ENTER)
			{
				wxCommandEvent ev(wxEVT_LISTBOX_DCLICK, GetId());
				ev.SetEventObject(this);
				ev.SetInt(GetSelection());
				ProcessWindowEvent(ev);
			}
			else
				e.Skip();
		});
	}
	void SetRows(size_t n) { SetItemCount(n); RefreshAll(); }
	int RowHeight() const { return 2 * AboxRo::LineHeight() + 10 * AboxRo::Scale(); }
private:
	std::function<wxString(size_t)> line1, line2;
	std::function<int(size_t)> mark;
	std::function<int(size_t)> media; /*what each copy is kept on (its picture)*/
	wxCoord OnMeasureItem(size_t) const override { return RowHeight(); }
	void OnDrawBackground(wxDC &dc, const wxRect &rect, size_t n) const override
	{
		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(IsSelected(n) ? wxColour(0xe4, 0xf2, 0xe4) : AboxRo::white));
		dc.DrawRectangle(rect);
	}
	void OnDrawItem(wxDC &dc, const wxRect &rect, size_t n) const override
	{
		int p = AboxRo::Scale(), lh = AboxRo::LineHeight();
		int y = rect.y + (rect.height - 2 * lh) / 2;
		/*the radio button*/
		int d = 12 * p, rx = rect.x + 10 * p, ry = rect.y + (rect.height - d) / 2;
		dc.SetPen(wxPen(AboxRo::grey5, p));
		dc.SetBrush(wxBrush(AboxRo::white));
		dc.DrawEllipse(rx, ry, d, d);
		if (IsSelected(n))
		{
			dc.SetPen(*wxTRANSPARENT_PEN);
			dc.SetBrush(wxBrush(wxColour(0x00, 0x66, 0xcc)));
			dc.DrawEllipse(rx + 3 * p, ry + 3 * p, d - 6 * p, d - 6 * p);
		}
		int x = rx + d + 10 * p;
		if (media)
		{
			/*the copy's media picture, level with its name*/
			AboxRoList::DrawMedia(dc, x, y + (lh - 16 * p) / 2, media(n));
			x += AboxRoList::MediaWidth();
		}
		int room = (rect.GetRight() - x - 4 * p) / AboxRo::CharWidth();
		auto fit = [room](wxString s) { return room > 3 && (int)s.length() > room ? s.Left(room - 3) + "..." : s; };
		dc.SetPen(*wxTRANSPARENT_PEN);
		AboxRo::DrawText(dc, x, y, fit(line1(n)), AboxRo::black);
		AboxRo::DrawText(dc, x, y + lh, fit(mark_char(mark(n)) + " " + line2(n)), mark_colour(mark(n)));
	}
};

/*The strip that says what the controller's (or keyboard's) buttons do:
  each button in a little box, then its job; on the right, how to reach the
  menu in a game*/
class KeyGuide : public wxWindow
{
public:
	KeyGuide(wxWindow *parent) : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
	{
		SetBackgroundStyle(wxBG_STYLE_PAINT);
		Bind(wxEVT_PAINT, &KeyGuide::OnPaint, this);
	}
	void Set(const char *icon, const std::vector<std::pair<wxString, wxString>> &keys, const wxString &right)
	{
		this->icon = icon;
		this->keys = keys;
		this->right = right;
		InvalidateBestSize();
		Refresh();
	}
private:
	const char *icon = "pad";
	std::vector<std::pair<wxString, wxString>> keys;
	wxString right;
	wxSize DoGetBestSize() const override { return wxSize(200, AboxRo::LineHeight() + 12 * AboxRo::Scale()); }
	void OnPaint(wxPaintEvent &)
	{
		wxAutoBufferedPaintDC dc(this);
		wxSize sz = GetClientSize();
		int p = AboxRo::Scale(), lh = AboxRo::LineHeight(), cw = AboxRo::CharWidth();
		dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
		dc.Clear();
		int ty = (sz.y - lh) / 2;
		/*the right-hand note first, so the keys can stop short of it*/
		int right_x = sz.x - AboxRo::TextWidth(right);
		/*the controller or keyboard icon*/
		int x = 0;
		{
			int ih = sz.y - 2 * p;
			AboxRo::DrawSprite(dc, icon, x, p, ih);
			x += AboxRo::SpriteWidth(icon, ih) + 12 * p;
		}
		for (const auto &k : keys)
		{
			int kw = AboxRo::TextWidth(k.first) + 8 * p;
			int need = kw + 6 * p + AboxRo::TextWidth(k.second) + 3 * cw;
			if (x + need > right_x - cw)
				break;
			dc.SetPen(wxPen(AboxRo::black, p));
			dc.SetBrush(wxBrush(AboxRo::white));
			dc.DrawRectangle(x, ty - 2 * p, kw, lh + 4 * p);
			dc.SetPen(*wxTRANSPARENT_PEN);
			AboxRo::DrawText(dc, x + 4 * p, ty, k.first, AboxRo::black);
			AboxRo::DrawText(dc, x + AboxRo::TextWidth(k.first) + 8 * p + 6 * p, ty, k.second, AboxRo::black);
			x += need;
		}
		dc.SetPen(*wxTRANSPARENT_PEN);
		AboxRo::DrawText(dc, right_x, ty, right, AboxRo::grey4);
	}
};

static void HideStartupBox();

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
	KeyGuide *key_guide = nullptr;
	void ToggleFavourite();
	void OnGameSettings(wxCommandEvent &event);
	void OnActivate(wxCommandEvent &event) { PlaySelected(); }
	void OnAddFolder(wxCommandEvent &event);
	void OnRemoveFolder(wxCommandEvent &event);
	void OnRefresh(wxCommandEvent &event) { LoadLibrary(); ShowGames(); }
	void OnSearch(wxCommandEvent &event) { ShowGames(); }
	void OnAdvanced(wxCommandEvent &event) { SaveOptions(); AboxEndModal(this, LIBRARY_ADVANCED); }
	void OnOptions(wxCommandEvent &event);
	void OnRomFolder(wxCommandEvent &event) { AboxOpenRomFolder(ChosenProfile()); ShowGames(); }
	void OnGameSelected(wxCommandEvent &event)
	{
		/*held controller up/down: the details wait until it stops (each
		  one reads the game's picture and copies)*/
		if (pad_moving)
		{
			details_due = wxGetLocalTimeMillis() + 150;
			details_pending = true;
			return;
		}
		ShowGameDetails();
	}
	bool pad_moving = false, details_pending = false;
	wxLongLong details_due = 0;
	void OnIdleDetails(wxIdleEvent &event)
	{
		if (!details_pending)
			return;
		if (wxGetLocalTimeMillis() < details_due)
		{
			event.RequestMore();
			wxMilliSleep(5);
			return;
		}
		details_pending = false;
		ShowGameDetails();
	}
	void OnVersion(wxCommandEvent &event);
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
	void OnQuit(wxCommandEvent &event) { SaveOptions(); AboxEndModal(this, LIBRARY_QUIT); }
	void OnClose(wxCloseEvent &event) { SaveOptions(); AboxEndModal(this, LIBRARY_QUIT); }

	char folders[ABOX_MAX_LIBRARY_FOLDERS][ABOX_PATH_MAX];
	int folder_count;
	abox_game_list_t games;
	std::vector<GameGroup> groups;
	std::vector<int> shown;              /*list row -> index into groups*/
	std::map<wxString, int> version_pick; /*title -> chosen version, this session*/
	/*What each copy is kept on (floppy, hard disc, CD, folder), worked out
	  from its file the first time its row is drawn (a zip is looked
	  inside), then remembered*/
	std::map<wxString, int> media_known;
	int CopyMedia(int group, int version)
	{
		const GameGroup &gr = groups[group];
		const char *path = games.games[gr.versions[version]].path;
		auto it = media_known.find(path);
		if (it != media_known.end())
			return it->second;
		/*from what the scan found: no file is opened while drawing*/
		int m = abox_game_media_quick(path, games.games[gr.versions[version]].media,
					      gr.entry >= 0 ? abox_gamedb_install(gr.entry) : 0);
		media_known[path] = m;
		return m;
	}
	/*the copy that Play would start: the one picked this session, else the best*/
	int RowMedia(size_t row)
	{
		if (row >= shown.size() || groups[shown[row]].versions.empty())
			return -1;
		const GameGroup &gr = groups[shown[row]];
		auto p = version_pick.find(gr.title);
		int v = p != version_pick.end() && p->second >= 0 && p->second < (int)gr.versions.size() ? p->second : 0;
		int media = CopyMedia(shown[row], v), pad = 0;
		/*how sure its controls are (a quick look in the database, no files)*/
		if (gr.entry >= 0 && (gr.show == SHOW_GAMES || gr.show == SHOW_PLAYABLE_DEMOS))
		{
			const char *st = abox_gamedb_status(gr.entry);
			pad = 1 + (!strcmp(st, "tested") ? ABOX_PADSTATE_CONFIRMED
				   : (!strcmp(st, "from-manual") || !strcmp(st, "from-reference")) ? ABOX_PADSTATE_WORKED_OUT
				   : ABOX_PADSTATE_UNCHECKED);
		}
		return (media < 0 ? 0xff : media) | (pad << 8);
	}
	bool scan_cancelled = false;
	wxString rom_message; /*ROMs just installed, or problems found*/

	AboxRoTextField *search;
	AboxRoList *show_list;     /*what kind of disc is shown (SHOW_*)*/
	int show_counts[SHOW_COUNT] = {};
	int platform = MACHINE_ARCHIMEDES;         /*whose games are listed*/
	wxWindow *machine_button[MACHINE_COUNT] = {};
	void SetMachine(int m);
	int unknown_discs = 0; /*disc files in Unknown discs*/
	CopyChoiceList *copy_list; /*the copies of the chosen game*/
	AboxRoLabel *copy_heading, *copy_note, *meta_label, *programs_heading;
	AboxRoLabel *controls_label; /*whose controller layout it has*/
	AboxRoLabel *works_label;    /*compatibility: how it ran when tested*/
	AboxRoLabel *dump_label;     /*one copy: how good a dump it is*/
	AboxRoLabel *protect_label;  /*what the copy check asks for*/
	AboxRoLabel *disc_note;      /*magazine discs: how they open*/
	wxPanel *disc_note_well;
	AboxRoList *program_list;  /*magazine discs: the programs on the disc*/
	wxArrayString programs;
	AboxRoButton *play_button, *controls_button, *settings_button;
	void ShowCopy();
	void ShowAbout();
	void AskHowItRan();
	int ShowMode() { int s = show_list->GetSelection(); return s < 0 ? SHOW_GAMES : s; }
	AboxRoPicture *picture;
	AboxRoList *list;
	AboxRoLabel *status;
	AboxRoLabel *game_title;
};

enum
{
	ID_ADD_FOLDER = wxID_HIGHEST + 100,
	ID_REMOVE_FOLDER,
	ID_ADVANCED,
	ID_ROM_FOLDER,
	ID_ADD_ROM,
	ID_CONTROLS,
	ID_OPTIONS,
	ID_GAME_SETTINGS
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
	AboxRoLabel *l = new AboxRoLabel(parent, text, true);
	l->SetBold(true);
	return l;
}

GameLibraryDialog::GameLibraryDialog(wxWindow *parent)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Library"),
		   wxDefaultPosition, wxDefaultSize, AboxRoStyle())
{
	memset(&games, 0, sizeof(games));
	folder_count = 0;
	Bind(wxEVT_IDLE, &GameLibraryDialog::OnIdleDetails, this);
	SetBackgroundColour(AboxRo::grey1);
	int gap = 8 * AboxRo::Scale();

	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);
	wxBoxSizer *columns = new wxBoxSizer(wxHORIZONTAL);

	/*Left: what kind of disc to show, under the information icon*/
	wxBoxSizer *side = new wxBoxSizer(wxVERTICAL);
	search = new AboxRoTextField(this, 20);
	search->SetHint("Name, publisher or year");
	{
		/*Square buttons, one per machine, pixelated like the desktop icons:
		  the Archimedes logo, the BBC owl and the Risc PC's cog, each with
		  its name under it. Each lists
		  that machine's games; the chosen one is framed. Adjust (right
		  click) on the Archimedes logo shows About.*/
		static const char *const sprites[MACHINE_COUNT] = { "arclogo", "bbclogo", "rpclogo" };
		wxBoxSizer *machines = new wxBoxSizer(wxHORIZONTAL);
		for (int m = 0; m < MACHINE_COUNT; m++)
		{
			wxWindow *b = new wxWindow(this, wxID_ANY, wxDefaultPosition,
						   wxSize(64 * AboxRo::Scale(), 64 * AboxRo::Scale()), wxFULL_REPAINT_ON_RESIZE);
			b->SetBackgroundColour(GetBackgroundColour());
			b->SetCursor(wxCursor(wxCURSOR_HAND));
			const char *sprite = sprites[m];
			b->Bind(wxEVT_PAINT, [this, b, m, sprite](wxPaintEvent &) {
				wxPaintDC dc(b);
				wxSize sz = b->GetClientSize();
				int edge = 4 * AboxRo::Scale(), ah = sz.y - 2 * edge;
				AboxRo::DrawSprite(dc, sprite, (sz.x - AboxRo::SpriteWidth(sprite, ah)) / 2, edge, ah);
				if (m == platform)
				{
					/*chosen: a black frame round it, as RISC OS marks a selected icon*/
					dc.SetBrush(*wxTRANSPARENT_BRUSH);
					dc.SetPen(wxPen(*wxBLACK, 2 * AboxRo::Scale()));
					dc.DrawRectangle(AboxRo::Scale(), AboxRo::Scale(), sz.x - 2 * AboxRo::Scale(), sz.y - 2 * AboxRo::Scale());
				}
				else
				{
					/*the others greyed a little, like an unselected icon*/
					dc.SetBrush(wxBrush(wxColour(221, 221, 221, 110)));
					dc.SetPen(*wxTRANSPARENT_PEN);
					wxGCDC gdc(dc);
					gdc.SetBrush(wxBrush(wxColour(221, 221, 221, 110)));
					gdc.SetPen(*wxTRANSPARENT_PEN);
					gdc.DrawRectangle(edge, edge, sz.x - 2 * edge, ah);
				}
			});
			b->Bind(wxEVT_LEFT_UP, [this, m](wxMouseEvent &) { CallAfter([this, m]() { SetMachine(m); }); });
			if (m == MACHINE_ARCHIMEDES)
				b->Bind(wxEVT_RIGHT_UP, [this](wxMouseEvent &) { CallAfter([this]() { ShowAbout(); }); });
			machine_button[m] = b;
			machines->Add(b, 0, wxRIGHT, m + 1 < MACHINE_COUNT ? gap / 2 : 0);
		}
		side->Add(machines, 0, wxALIGN_LEFT | wxBOTTOM, gap);
	}
	{
		AboxRoLabel *show_heading = new AboxRoLabel(this, "Show");
		show_heading->SetBold(true);
		side->Add(show_heading, 0, wxBOTTOM | wxTOP, gap / 2);
	}
	show_list = new AboxRoList(this, [this](size_t row) -> wxString {
		if (row >= SHOW_COUNT)
			return wxString();
		/*Unknown discs counts the discs themselves, not titles*/
		return wxString::FromUTF8(show_names[row]) + wxString::Format("\t%d", row == SHOW_UNKNOWN ? unknown_discs : show_counts[row]);
	});
	show_list->SetFlat(true);
	show_list->SetSeparatorAfter(SHOW_UNKNOWN);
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
		wxBoxSizer *find_row = new wxBoxSizer(wxHORIZONTAL);
		AboxRoLabel *find_label = new AboxRoLabel(this, "Find:");
		find_label->SetBold(true);
		find_label->SetMinSize(wxSize(6 * AboxRo::CharWidth(), -1));
		find_row->Add(find_label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
		find_row->Add(search, 1, wxALIGN_CENTER_VERTICAL);
		left->Add(find_row, 0, wxEXPAND | wxBOTTOM, gap);
	}
	list = new AboxRoList(this, [this](size_t row) -> wxString {
		if (row >= shown.size())
			return wxString();
		const GameGroup &g = groups[shown[row]];
		auto h = history.find(g.title.Lower());
		bool fav = h != history.end() && h->second.favourite;
		wxString name = (fav ? wxString(wxUniChar(0x2605)) + " " : wxString()) + g.title;
		/*"Zool · 2 copies, 2 discs"*/
		wxString more;
		if (g.versions.size() > 1)
			more = wxString::Format("%d copies", (int)g.versions.size());
		if (!g.discs.empty() && g.discs[0] > 1)
			more += (more.empty() ? "" : ", ") + wxString::Format("%d discs", g.discs[0]);
		if (!more.empty())
			name += wxString(" ") + DOT + " " + more;
		int year = g.entry >= 0 ? abox_gamedb_year(g.entry) : 0;
		wxString status;
		int mark;
		GroupStatus(g, &status, &mark);
		return name + "\t" + (year ? wxString::Format("%d", year) : wxString()) + "\t" + status;
	});
	list->SetColumns({ 5, 15 });
	list->SetRowMedia([this](size_t row) { return RowMedia(row); });
	list->SetRowStyle([this](size_t row, int col) -> wxColour {
		if (col != 2 || row >= shown.size() || list->IsSelected(row))
			return AboxRo::black;
		wxString status;
		int mark;
		GroupStatus(groups[shown[row]], &status, &mark);
		return mark_colour(mark);
	}, [this](size_t row) -> int {
		if (row >= shown.size())
			return AboxRoMarkNone;
		wxString status;
		int mark;
		GroupStatus(groups[shown[row]], &status, &mark);
		return mark;
	});
	{
		AboxRoListHeader *header = new AboxRoListHeader(this, list, "Name\tYear\tStatus");
		header->SetToolTip("Status: how the game runs here, from testing. Plays: tested and playable. "
				   "Starts: it starts by itself but hasn't been played here yet, so it may well play fine. Problems: something stops it (see its notes). "
				   "Not tested: not tried yet. Needs ...: a part it needs isn't installed yet (a ROM, !System modules, fonts...); its details say what, and it changes back once you add it. "
				   "A bad copy or a missing disc is shown first, in red. "
				   "Which file you have (and whether it matches a published list) is under Copy to play.");
		left->Add(header, 0, wxEXPAND);
	}
	left->Add(list, 1, wxEXPAND);
	/*what the marks mean*/
	left->Add(new AboxRoLabel(this, mark_char(AboxRoMarkGood) + " plays " + DOT + " " +
				  mark_char(AboxRoMarkPartly) + " starts, not played through " + DOT + " " +
				  mark_char(AboxRoMarkBad) + " problems, bad copy or disc missing " + DOT + " ? not tested yet", true),
		  0, wxEXPAND | wxTOP, gap / 2);
	columns->Add(left, 1, wxEXPAND | wxRIGHT, 2 * gap);

	/*Right: everything about the chosen game, and only that. Settings for
	  every game are in Options; this game's machine and card in Game
	  settings.*/
	wxBoxSizer *right = new wxBoxSizer(wxVERTICAL);
	picture = new AboxRoPicture(this);
	picture->SetToolTip("A picture of the game, taken 20 seconds in the first time you play it. "
			    "To use another screen, choose Picture > Take library picture in the in-game menu.");
	/*the picture takes the room the rest leaves (it stays 4:3 inside)*/
	picture->SetKeepShape(false);
	picture->SetMinSize(wxSize(-1, 140 * AboxRo::Scale()));
	/*4:3 at most: room left over goes above the buttons*/
	picture->Bind(wxEVT_SIZE, [this](wxSizeEvent &e) {
		int h = e.GetSize().x * 3 / 4;
		if (picture->GetMaxSize().y != h)
		{
			picture->SetMaxSize(wxSize(-1, h));
			CallAfter([this]() { Layout(); });
		}
		e.Skip();
	});
	right->Add(picture, 100, wxEXPAND | wxBOTTOM, 2 * gap);
	game_title = new AboxRoLabel(this, "");
	game_title->SetBold(true);
	right->Add(game_title, 0, wxEXPAND);
	meta_label = new AboxRoLabel(this, "", true);
	meta_label->SetColour(AboxRo::grey5);
	right->Add(meta_label, 0, wxEXPAND);
	dump_label = new AboxRoLabel(this, "");
	right->Add(dump_label, 0, wxEXPAND);
	controls_label = new AboxRoLabel(this, "", true);
	controls_label->SetColour(AboxRo::grey5);
	right->Add(controls_label, 0, wxEXPAND);
	works_label = new AboxRoLabel(this, "", true);
	right->Add(works_label, 0, wxEXPAND);
	protect_label = new AboxRoLabel(this, "", true);
	protect_label->SetColour(AboxRo::red); /*something you need before you can play: it must stand out*/
	right->Add(protect_label, 0, wxEXPAND);
	right->AddSpacer(gap);
	/*The copies of this game, best first: the first is picked for you*/
	copy_heading = new AboxRoLabel(this, "Copy to play");
	copy_heading->SetBold(true);
	right->Add(copy_heading, 0, wxEXPAND | wxBOTTOM, gap / 2);
	copy_list = new CopyChoiceList(this, [this](size_t row) -> wxString {
		int g = SelectedGroup();
		if (g < 0 || row >= groups[g].labels.size())
			return wxString();
		wxString l = groups[g].labels[row];
		if (l.empty() || l == "Standard")
			l = "Your copy";
		if (row < groups[g].discs.size() && groups[g].discs[row] > 1)
			l += wxString(" ") + DOT + wxString::Format(" %d discs", groups[g].discs[row]);
		return l;
	}, [this](size_t row) -> wxString {
		int g = SelectedGroup();
		if (g < 0 || row >= groups[g].copies.size())
			return wxString();
		return CopyWords(groups[g].copies[row]);
	}, [this](size_t row) -> int {
		int g = SelectedGroup();
		return g < 0 || row >= groups[g].copies.size() ? AboxRoMarkNone : groups[g].copies[row].mark;
	}, [this](size_t row) -> int {
		int g = SelectedGroup();
		return g < 0 || row >= groups[g].versions.size() ? -1 : CopyMedia(g, (int)row);
	});
	copy_list->SetToolTip("Each copy of this game you have, best first. Pick one to play it; the choice is remembered while the program runs.");
	right->Add(copy_list, 0, wxEXPAND);
	copy_note = new AboxRoLabel(this, "The best copy is picked for you; pick another and it's remembered.", true);
	copy_note->SetColour(AboxRo::grey5);
	right->Add(copy_note, 0, wxEXPAND | wxTOP | wxBOTTOM, gap / 2);
	/*Magazine discs and collections: how they open, and the programs on
	  the disc*/
	disc_note_well = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE);
	disc_note_well->SetBackgroundColour(AboxRo::white);
	{
		wxBoxSizer *in = new wxBoxSizer(wxVERTICAL);
		disc_note = new AboxRoLabel(disc_note_well, "A disc of several programs: it opens on the desktop with the disc's "
					    "window open, so you choose what to run. The mouse is on the left stick.");
		in->Add(disc_note, 0, wxEXPAND | wxALL, gap);
		disc_note_well->SetSizer(in);
	}
	right->Add(disc_note_well, 0, wxEXPAND | wxBOTTOM, gap);
	programs_heading = new AboxRoLabel(this, "Programs on this disc");
	programs_heading->SetBold(true);
	right->Add(programs_heading, 0, wxEXPAND | wxBOTTOM, gap / 2);
	program_list = new AboxRoList(this, [this](size_t row) -> wxString {
		return row < programs.size() ? programs[row] : wxString();
	});
	program_list->SetMinSize(wxSize(-1, 4 * (AboxRo::LineHeight() + 6 * AboxRo::Scale()) + 2));
	right->Add(program_list, 0, wxEXPAND | wxBOTTOM, gap);
	right->AddStretchSpacer(1);
	{
		wxBoxSizer *play_row = new wxBoxSizer(wxHORIZONTAL);
		play_button = new AboxRoButton(this, wxID_OK, "Play", true);
		controls_button = new AboxRoButton(this, ID_CONTROLS, "Controls...");
		settings_button = new AboxRoButton(this, ID_GAME_SETTINGS, "Game settings...");
		settings_button->SetToolTip("This game's machine and expansion card.");
		play_row->Add(play_button, 1, wxRIGHT | wxEXPAND, gap);
		play_row->Add(controls_button, 1, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
		play_row->Add(settings_button, 1, wxALIGN_CENTER_VERTICAL);
		right->Add(play_row, 0, wxEXPAND);
	}
	/*the right side keeps the design's width (420 desktop pixels); the
	  game list takes what's left*/
	right->SetMinSize(wxSize(420 * AboxRo::Scale(), -1));
	columns->Add(right, 0, wxEXPAND);
	content->Add(columns, 1, wxEXPAND | wxBOTTOM, gap);

	/*What the controller's (or keyboard's) buttons do*/
	key_guide = new KeyGuide(this);
	content->Add(key_guide, 0, wxEXPAND | wxBOTTOM, gap);

	/*Bottom: the game folders on the left, how many discs, the program on
	  the right*/
	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	buttons->Add(new AboxRoButton(this, ID_ADD_FOLDER, "Add folder..."), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, ID_REMOVE_FOLDER, "Remove folder..."), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, wxID_REFRESH, "Refresh"), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	status = new AboxRoLabel(this, "");
	buttons->Add(status, 1, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, ID_OPTIONS, "Options..."), 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
	buttons->Add(new AboxRoButton(this, wxID_EXIT, "Quit"), 0, wxALIGN_CENTER_VERTICAL);
	content->Add(buttons, 0, wxEXPAND);

	SetSizer(AboxRoFrame(this, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Library"), content));
#ifdef _WIN32
	SetIcon(wxICON(ICON_ACORN));
#endif
	/*Big enough for everything: most of the screen, up to 1280x860*/
	{
		wxRect area = wxDisplay(wxDisplay::GetFromWindow(parent) >= 0 ? (unsigned)wxDisplay::GetFromWindow(parent) : 0u).GetClientArea();
		/*the design's 1280 x 800 (wider than tall, so the three columns
		  have room), smaller only on a smaller screen*/
		int w = area.width * 95 / 100, h = area.height * 90 / 100;
		if (w > 1280 * AboxRo::Scale()) w = 1280 * AboxRo::Scale();
		if (h > 800 * AboxRo::Scale()) h = 800 * AboxRo::Scale();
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
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnGameSettings, this, ID_GAME_SETTINGS);
	Bind(wxEVT_BUTTON, &GameLibraryDialog::OnQuit, this, wxID_EXIT);
	SetDropTarget(new LibraryDropTarget(this));
	list->SetDropTarget(new LibraryDropTarget(this));
	/*tests: files dropped on the library as it opens (ABOX_TEST_DROP,
	  paths separated by |)*/
	if (getenv("ABOX_TEST_DROP"))
	{
		wxArrayString drop = wxSplit(wxString::FromUTF8(getenv("ABOX_TEST_DROP")), '|', 0);
		CallAfter([this, drop]() { DropFiles(drop); });
	}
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
	search->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &e) {
		/*Down from the search box goes to the list; Return plays*/
		if (e.GetKeyCode() == WXK_DOWN) list->SetFocus();
		else if (e.GetKeyCode() == WXK_RETURN) PlaySelected();
		else e.Skip();
	});
	Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &e) {
		if (e.GetKeyCode() == WXK_ESCAPE) { SaveOptions(); AboxEndModal(this, LIBRARY_QUIT); }
		/*F marks the game a favourite (not while typing in Find)*/
		else if ((e.GetKeyCode() == 'F') && !e.HasAnyModifiers() && wxWindow::FindFocus() != search) ToggleFavourite();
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
	CallAfter(&GameLibraryDialog::AskHowItRan);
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
	AboxRoProgress *dlg;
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
		p->dlg = new AboxRoProgress(p->parent, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Looking for games"), msg, true);
	}
	return p->dlg->Update(-1, msg) ? 0 : 1;
}

/*The last scan's results, kept for the rest of this run of the program*/
static std::vector<abox_game_t> session_games;
static wxString session_folders;
static bool session_valid = false;
/*Files whose size and date were checked earlier in this run. Back from a
  game the folders aren't scanned again, so they aren't re-checked either:
  on a network share asking for 2000+ files' dates took 15-20 seconds*/
static std::set<std::string> stamped_this_run;
static bool trust_stamps = false;

static bool cd_check_after_scan = false; /*set when a folder is added*/
static std::vector<wxString> rom_check_folders; /*folders just added, to look in for ROMs*/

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
		wxLongLong t0 = wxGetLocalTimeMillis();
		abox_game_list_sort(&games);
		trust_stamps = true;
		BuildGroups();
		trust_stamps = false;
		rpclog("Archimedes' Box: library: %d files grouped in %d ms (no rescan)\n", games.count,
		       (int)(wxGetLocalTimeMillis() - t0).GetValue());
		return;
	}
	stamped_this_run.clear(); /*a scan looks at every file's date again*/
	progress.parent = IsShown() ? (wxWindow *)this : NULL;
	progress.dlg = NULL;
	progress.last_update = 0;
	wxLongLong scan_t0 = wxGetLocalTimeMillis();
	{
		wxBusyCursor busy;
		scan_cancelled = abox_scan_folders(folders, folder_count, &games, scan_progress, &progress) != 0;
	}
	wxLongLong scan_t1 = wxGetLocalTimeMillis();
	if (progress.dlg)
	{
		progress.dlg->Hide();
		progress.dlg->Destroy();
	}
	abox_game_list_sort(&games);
	BuildGroups();
	rpclog("Archimedes' Box: library: %d files found in %d ms, grouped in %d ms\n", games.count,
	       (int)(scan_t1 - scan_t0).GetValue(), (int)(wxGetLocalTimeMillis() - scan_t1).GetValue());
	session_games.assign(games.games, games.games + games.count);
	session_folders = folder_signature(folders, folder_count);
	session_valid = !scan_cancelled;
	/*Games just added include a CD-ROM, but no CD-ROM card ROM works yet:
	  say so now rather than when Play is pressed*/
	/*ROMs in the folders just added (RISC OS, CD-ROM cards) are installed
	  first, so a CD-ROM in the same folder as its card's ROM just works*/
	if (!rom_check_folders.empty())
	{
		wxString added;
		{
			wxBusyCursor busy;
			for (const wxString &f : rom_check_folders)
			{
				wxString r = AboxImportRomsFromFolder(f);
				if (!r.empty())
					added += r + "\n";
			}
		}
		rom_check_folders.clear();
		added.Trim();
		if (!added.empty())
		{
			AboxRo::ReloadFont();
			Refresh();
			UpdateStatus();
			CallAfter([this, added]() {
				wxArrayString ok;
				ok.Add("OK");
				AboxRoMessage(this, "ROMs found in your folder",
					      "ROMS FOUND IN YOUR GAMES FOLDER, AND INSTALLED.\n\n" + added, ok);
			});
		}
	}
	/*A zipped !System in a games folder: installed once (again if the file
	  changes), so games needing newer RISC OS modules just work*/
	if (abox_system_pack_found[0])
	{
		char marker[ABOX_PATH_MAX];
		wxString pack = wxString::FromUTF8(abox_system_pack_found);
		wxString stamp = pack + wxString::Format(" %lld %lld", (long long)wxFileName(pack).GetSize().GetValue(),
							   (long long)wxFileName(pack).GetModificationTime().GetTicks());
		abox_user_path(marker, sizeof(marker), "system-pack.txt");
		wxString had;
		if (wxFileExists(wxString::FromUTF8(marker))) /*not there before the first install*/
		{
			wxLogNull quiet;
			wxFFile mf(wxString::FromUTF8(marker), "r");
			if (mf.IsOpened())
				mf.ReadAll(&had);
		}
		had.Trim();
		if (had != stamp)
		{
			int n;
			{
				wxBusyCursor busy;
				n = AboxInstallSystemPack(pack);
			}
			if (n > 0)
			{
				wxFFile mf(wxString::FromUTF8(marker), "w");
				if (mf.IsOpened())
					mf.Write(stamp);
				CallAfter([this, pack]() {
					wxArrayString ok;
					ok.Add("OK");
					AboxRoMessage(this, "System resources installed",
						      "RISC OS SYSTEM RESOURCES FOUND IN YOUR GAMES FOLDER, AND INSTALLED.\n\n" +
						      wxFileName(pack).GetFullName() + "\n\nGames that need newer RISC OS modules "
						      "(ABCLib, CLib, FilterMgr and others) can now find them.", ok);
				});
			}
		}
	}
	if (cd_check_after_scan)
	{
		cd_check_after_scan = false;
		if (!abox_cd_card(exname, "")[0])
			for (int c = 0; c < games.count; c++)
				if (abox_is_cd_image(games.games[c].path) ||
				    (abox_is_zip_file(games.games[c].path) && abox_zip_game_is_cd(games.games[c].path)))
				{
					CallAfter([this]() { AboxCdRomNeeded(this); });
					break;
				}
	}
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
	/*written beside it, then put in its place, so a crash or a closed
	  window part-way never leaves a broken cache*/
	abox_user_path(path, sizeof(path), "library-ids.txt");
	wxString tmp = wxString::FromUTF8(path) + ".new";
	FILE *f = fopen(tmp.utf8_str(), "wt");
	if (!f)
		return;
	for (const auto &e : disc_ids)
		if (e.first.find('\n') == std::string::npos)
			fprintf(f, "%lld %lld %s %s %s\n", e.second.size, e.second.mtime, e.second.id.c_str(),
				e.second.sha1.empty() ? "-" : e.second.sha1.c_str(), e.first.c_str());
	if (fclose(f) || !wxRenameFile(tmp, wxString::FromUTF8(path), true))
		return;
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

/*Which game a file is, from what was read from it (on the main thread:
  the database lookups aren't shared between threads)*/
static int identify_from_info(const abox_game_t &g, bool read_ok, const abox_disc_info_t &info, std::string *sha1)
{
	long long size, mtime;
	file_stamp(g.path, &size, &mtime);
	int ambiguous = 0, idx = abox_gamedb_identify_name(g.name, &ambiguous);
	sha1->clear();
	if (read_ok)
	{
		*sha1 = info.sha1;
		int by_sum = abox_gamedb_dump_info(-1, info.sha1, NULL);
		if (by_sum >= 0)
			idx = by_sum;
		else if (idx < 0)
		{
			abox_match_t how;
			abox_disc_info_t copy = info;
			idx = abox_gamedb_identify(&copy, &how);
			if (ambiguous && how == ABOX_MATCH_TITLE)
				idx = -1; /*the name alone can't tell these apart*/
		}
	}
	if (size >= 0)
	{
		disc_ids[g.path] = DiscId{size, mtime, idx >= 0 ? std::string(abox_gamedb_id(idx)) : std::string("-"), *sha1};
		stamped_this_run.insert(g.path);
		disc_ids_dirty = true;
	}
	return idx;
}

/*A file already checked (same size and date): its game from the cache.
  Returns false if it needs reading.*/
static bool cached_game_id(const abox_game_t &g, std::string *sha1, int *idx)
{
	if (!disc_ids_loaded)
		disc_ids_load();
	auto hit = disc_ids.find(g.path);
	if (hit == disc_ids.end())
		return false;
	if (!(trust_stamps && stamped_this_run.count(g.path)))
	{
		long long size, mtime;
		file_stamp(g.path, &size, &mtime);
		if (hit->second.size != size || hit->second.mtime != mtime)
			return false;
		stamped_this_run.insert(g.path);
	}
	*sha1 = hit->second.sha1;
	/*a known checksum wins (the database may have learnt it since)*/
	int by_sum = sha1->empty() ? -1 : abox_gamedb_dump_info(-1, sha1->c_str(), NULL);
	*idx = by_sum >= 0 ? by_sum : hit->second.id == "-" ? -1 : abox_gamedb_find(hit->second.id.c_str());
	if (*idx < 0 && hit->second.id == "-")
	{
		/*not known when it was last looked at: the database may know its
		  name now (a CD image too big to read is only known by its name)*/
		int ambiguous = 0, by_name = abox_gamedb_identify_name(g.name, &ambiguous);
		if (by_name >= 0)
		{
			*idx = by_name;
			hit->second.id = abox_gamedb_id(by_name);
			disc_ids_dirty = true;
		}
	}
	return true;
}

static int library_game_id(const abox_game_t &g, std::string *sha1)
{
	int idx;
	if (cached_game_id(g, sha1, &idx))
		return idx;
	abox_disc_info_t info;
	bool ok = abox_disc_fingerprint(g.path, &info) == 0;
	return identify_from_info(g, ok, info, sha1);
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
	/*source code or an editor filed beside the game: never the one played*/
	if (lower.Contains("source code") || lower.Contains("editor)") || lower.Contains(" editor "))
		rank += 80;
	/*a Risc PC version (No-Intro's "(RPC Version)") can't run on the
	  Archimedes machines here: the Archimedes copy is played if there is one*/
	if (lower.Contains("rpc version") || lower.Contains("risc pc version"))
		rank += 60;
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
	std::map<std::string, int> set_discs;  /*disc set -> how many of its discs you have*/
	std::map<wxString, size_t> by_title;
	char key[ABOX_PATH_MAX], title[128], version[128];

	groups.clear();
	for (int c = 0; c < games.count; c++)
	{
		const char *base = strrchr(games.games[c].path, ABOX_SEP);
		int n = abox_game_disc_key(base ? base + 1 : games.games[c].path, key, sizeof(key));
		if (n && (!first_disc.count(key) || first_disc[key] > n))
			first_disc[key] = n;
		if (n)
			set_discs[key]++;
	}
	/*Each file's checksum (read once, then kept). Files not seen before are
	  read on background threads, several at once, while this window keeps
	  answering and shows each one done; what's found is saved every few
	  seconds, so closing part-way loses nothing (the next start carries on
	  from there).*/
	std::vector<int> ids(games.count, -1);
	std::vector<std::string> sums(games.count);
	{
		std::vector<int> fresh;
		for (int c = 0; c < games.count; c++)
			if (!cached_game_id(games.games[c], &sums[c], &ids[c]))
				fresh.push_back(c);
		if (!fresh.empty())
		{
			AboxRoProgress *checking = NULL;
			if (fresh.size() > 25 && IsShownOnScreen())
				checking = new AboxRoProgress(this, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Checking your discs"),
							      "Checking your discs against the game database...", false);
			/*the library's buttons wait until this is done (Refresh or Play
			  part-way would start over underneath it)*/
			wxWindowDisabler disabler(checking);
			const size_t n = fresh.size();
			std::vector<abox_disc_info_t> infos(n);
			std::unique_ptr<std::atomic<int>[]> state(new std::atomic<int>[n]); /*0 waiting, 1 read, 2 couldn't read*/
			for (size_t k = 0; k < n; k++)
				state[k] = 0;
			std::atomic<size_t> next(0);
			unsigned threads = std::thread::hardware_concurrency();
			threads = threads < 2 ? 2 : threads > 4 ? 4 : threads;
			if (threads > n)
				threads = (unsigned)n;
			std::vector<std::thread> pool;
			abox_game_t *list = games.games;
			for (unsigned t = 0; t < threads; t++)
				pool.emplace_back([&, list]() {
					for (size_t k; (k = next.fetch_add(1)) < n;)
					{
						memset(&infos[k], 0, sizeof(infos[k]));
						state[k] = abox_disc_fingerprint(list[fresh[k]].path, &infos[k]) == 0 ? 1 : 2;
					}
				});
			size_t done = 0;
			wxLongLong last_save = wxGetLocalTimeMillis();
			while (done < n)
			{
				/*identify, in order, whatever has been read*/
				bool moved = false;
				while (done < n && state[done] != 0)
				{
					int c = fresh[done];
					ids[c] = identify_from_info(games.games[c], state[done] == 1, infos[done], &sums[c]);
					done++;
					moved = true;
				}
				if (wxGetLocalTimeMillis() - last_save > 3000)
				{
					disc_ids_save();
					last_save = wxGetLocalTimeMillis();
				}
				if (checking && moved)
					checking->Update((double)done / n,
							 wxString::Format("Checking your discs against the game database: %d of %d",
									  (int)done, (int)n));
				if (done < n)
				{
					wxTheApp->Yield(true); /*keep the window answering*/
					wxMilliSleep(15);
				}
			}
			for (auto &t : pool)
				t.join();
			disc_ids_save();
			if (checking)
			{
				checking->Hide();
				checking->Destroy();
			}
		}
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
			/*a disc the database doesn't know goes where its folder or
			  name says (a magazine's cover CD under Magazine discs);
			  Unknown discs only when nothing says*/
			{
				const char *kind = idx >= 0 ? abox_gamedb_category(idx) : abox_guess_kind_from_path(games.games[c].path);
				g.show = kind[0] ? show_for_category(kind) : SHOW_UNKNOWN;
				/*...but never Games (or playable demos) unless the database
				  knows it: an unrecognised disc in a Games folder waits in
				  Unknown discs, so Games holds only known games*/
				if (idx < 0 && (g.show == SHOW_GAMES || g.show == SHOW_PLAYABLE_DEMOS))
					g.show = SHOW_UNKNOWN;
			}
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
		{
			int n = abox_game_disc_key(base ? base + 1 : games.games[c].path, key, sizeof(key));
			g.discs.push_back(n && set_discs.count(key) ? set_discs[key] : 1);
		}
		g.copies.push_back(copy_info(idx, sums[c], games.games[c].name));
		g.copies.back().path = games.games[c].path;
	}
	/*Sets the database numbers: how many of their discs you have. A disc
	  counts if it's in the same folder (or a sibling "Disk 2" folder, which
	  the name check above already counted) and the database knows it as
	  another disc of the same game.*/
	{
		std::map<std::string, std::set<int>> have; /*entry + folder -> disc numbers*/
		auto folder_of = [](const char *path) {
			const char *sep = strrchr(path, ABOX_SEP);
			return std::string(path, sep ? (size_t)(sep - path) : 0);
		};
		for (int c = 0; c < games.count; c++)
			if (disc_no[c] > 0)
				have[wxString::Format("%d|", ids[c]).ToStdString() + folder_of(games.games[c].path)].insert(disc_no[c]);
		for (GameGroup &g : groups)
			for (size_t v = 0; v < g.versions.size(); v++)
			{
				int c = g.versions[v];
				if (ids[c] < 0 || disc_no[c] < 1)
					continue;
				int size = abox_gamedb_set_size(ids[c], sums[c].c_str());
				int found = (int)have[wxString::Format("%d|", ids[c]).ToStdString() + folder_of(games.games[c].path)].size();
				if (g.discs[v] > found)
					found = g.discs[v];
				if (found > g.discs[v])
					g.discs[v] = found;
				CopyInfo &ci = g.copies[v];
				ci.set_size = size;
				ci.missing = size > found ? size - found : 0;
				if (ci.missing)
				{
					ci.mark = AboxRoMarkBad;
					ci.rank += 50; /*a whole set is played first*/
				}
			}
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
				into.discs.push_back(from.discs[c]);
			}
			gone[kv.second] = true;
		}
		std::vector<GameGroup> kept;
		for (size_t c = 0; c < groups.size(); c++)
			if (!gone[c])
				kept.push_back(groups[c]);
		groups.swap(kept);
	}
	/*Add-on discs (extra tracks, missions...) go with their game: they're
	  in its in-game disc menu, so they aren't listed as games of their own
	  when you have the game*/
	{
		std::set<int> have;
		for (const GameGroup &g : groups)
			if (g.entry >= 0)
				have.insert(g.entry);
		std::vector<GameGroup> kept;
		for (GameGroup &g : groups)
		{
			const char *of = g.entry >= 0 ? abox_gamedb_addon_of(g.entry) : "";
			if (of[0] && have.count(abox_gamedb_find(of)))
				continue;
			kept.push_back(g);
		}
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
			/*a whole multi-disc set before a one-file version of the game
			  (unless the set is a bad dump): it's the release as sold*/
			bool set_a = g.discs[a] > 1 && !g.copies[a].missing && g.copies[a].verdict != "Bad dump";
			bool set_b = g.discs[b] > 1 && !g.copies[b].missing && g.copies[b].verdict != "Bad dump";
			if (set_a != set_b && (set_a ? g.discs[b] : g.discs[a]) == 1 && !(set_a ? g.copies[b] : g.copies[a]).missing)
				return set_a;
			if (g.copies[a].rank != g.copies[b].rank)
				return g.copies[a].rank < g.copies[b].rank;
			return copy_rank(games.games[g.versions[a]].name) < copy_rank(games.games[g.versions[b]].name);
		});
		std::vector<int> v;
		wxArrayString l;
		std::vector<CopyInfo> ci;
		std::vector<int> dn;
		g.all_bad = true;
		for (size_t c : order)
		{
			v.push_back(g.versions[c]);
			l.Add(g.labels[c]);
			ci.push_back(g.copies[c]);
			dn.push_back(g.discs[c]);
			g.all_bad = g.all_bad && g.copies[c].verdict == "Bad dump";
		}
		g.versions = v;
		g.labels = l;
		g.copies = ci;
		g.discs = dn;
	}
	/*Which machine it's for: BBC Micro discs and tapes, and games run
	  through Acorn's BBC Micro emulator (requires.resources "!65Host"), are
	  the BBC's; games the database says need a Risc PC are the Risc PC's*/
	for (GameGroup &g : groups)
	{
		wxString low = g.copies.empty() ? wxString() : wxString::FromUTF8(g.copies[0].path.c_str()).Lower();
		char mods[16][40];
		int n = g.entry >= 0 ? abox_gamedb_system_modules(g.entry, mods, 16) : 0;
		bool host65 = false;
		for (int k = 0; k < n; k++)
			host65 = host65 || !strcasecmp(mods[k], "!65Host");
		if (low.EndsWith(".ssd") || low.EndsWith(".dsd") || low.EndsWith(".uef") || low.EndsWith(".csw") || host65)
			g.machine = MACHINE_BBC;
		else if (g.entry >= 0 && abox_gamedb_cpu(g.entry)[0])
			g.machine = MACHINE_RISCPC;
		else
			g.machine = MACHINE_ARCHIMEDES;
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
			/*"Not tested yet": games and playable demos nobody has tried*/
			return (g.show == SHOW_GAMES || g.show == SHOW_PLAYABLE_DEMOS) &&
			       (g.entry < 0 || !abox_gamedb_works(g.entry)[0]);
		case SHOW_BAD: return g.all_bad;
		default: return g.show == mode;
	}
}

static const char *const machine_tips[MACHINE_COUNT] = {
	"Archimedes games. Adjust-click (right-click) for About Archimedes' Box.",
	"BBC Micro games: BBC discs and tapes, played through B-em or Acorn's !65Host.",
	"Risc PC games: games the game database says need a Risc PC.",
};

void GameLibraryDialog::SetMachine(int m)
{
	if (m < 0 || m >= MACHINE_COUNT || m == platform)
		return;
	platform = m;
	for (wxWindow *b : machine_button)
		if (b)
			b->Refresh();
	ShowGames();
}

void GameLibraryDialog::ShowGames()
{
	wxString filter = search->GetValue().Lower();
	int select = -1;

	int mode = ShowMode();
	for (int m = 0; m < SHOW_COUNT; m++)
		show_counts[m] = 0;
	unknown_discs = 0;
	for (int m = 0; m < MACHINE_COUNT; m++)
		if (machine_button[m] && machine_button[m]->GetToolTipText().empty())
			machine_button[m]->SetToolTip(machine_tips[m]);
	for (const GameGroup &g : groups)
	{
		if (g.machine != platform)
			continue;
		for (int m = 0; m < SHOW_COUNT; m++)
			show_counts[m] += in_show(g, m);
		if (g.show == SHOW_UNKNOWN)
			unknown_discs += (int)g.versions.size();
	}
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
		if (!in_show(g, mode) || g.machine != platform)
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
		status->SetLabel(rom_note + wxString::Format("No games found in your %d folder(s). Supported files: .adf, .adl, .apd, .hfe, .scp, .fdi, .jfd, a .zip holding one, or a CD-ROM image (.iso, or .cue with its .bin).", folder_count));
	else
	{
		/*"1,018 discs in 2 folders \u00b7 612 games"*/
		auto count = [](int n, const char *one, const char *many) {
			wxString s = wxString::Format("%d", n);
			for (int at = (int)s.length() - 3; at > 0; at -= 3)
				s.insert(at, ",");
			return s + " " + (n == 1 ? one : many);
		};
		wxString sep = wxString(" ") + DOT + " ";
		wxString label = count(games.count, "disc", "discs") + " in " + count(folder_count, "folder", "folders") + sep +
				 count(show_counts[SHOW_GAMES], "game", "games");
		if (!filter.empty())
			label += sep + wxString::Format("%d shown", (int)shown.size());
		if (scan_cancelled)
			label += " (scan stopped early: Refresh finishes it)";
		status->SetLabel(rom_note + label);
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
		/*the copy played last time, unless it's a one-file version and a
		  whole disc set is there (sets are what's offered first)*/
		const GameGroup &gr = groups[g];
		if (v > 0 && gr.discs[0] > 1 && !gr.copies[0].missing && gr.discs[v] == 1)
			v = 0;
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
		for (AboxRoLabel *l : { meta_label, dump_label, controls_label, works_label, protect_label })
			l->SetLabel("");
		picture->SetPicture("");
		picture->SetEmptyText("No game chosen", "Add a folder of games to start . . .");
		copy_list->SetRows(0);
		for (wxWindow *w : { (wxWindow *)copy_heading, (wxWindow *)copy_list, (wxWindow *)copy_note,
				     (wxWindow *)disc_note_well, (wxWindow *)programs_heading, (wxWindow *)program_list })
			w->Show(false);
		LoadGameMachine();
		Layout();
		return;
	}
	const GameGroup &gr = groups[g];
	bool disc = opens_as_disc(gr);
	game_title->SetLabel(gr.title);
	auto h = history.find(gr.title.Lower());
	GameHistory none;
	const GameHistory &gh = h != history.end() ? h->second : none;
	{
		/*"1993 · Gremlin Graphics · Game · played 2h 05m"*/
		wxString meta, sep = wxString(" ") + DOT + " ";
		if (gr.entry >= 0)
		{
			int year = abox_gamedb_year(gr.entry);
			wxString pub = wxString::FromUTF8(abox_gamedb_publisher(gr.entry));
			if (year)
				meta = wxString::Format("%d", year);
			if (!pub.empty())
				meta += (meta.empty() ? "" : sep) + pub;
			meta += (meta.empty() ? "" : sep) + wxString(category_label(abox_gamedb_category(gr.entry)));
		}
		else
			meta = "Not in the game database";
		if (gh.last_played && gh.seconds >= 60)
		{
			long long m = gh.seconds / 60;
			meta += sep + "played " + (m >= 60 ? wxString::Format("%lldh %02lldm", m / 60, m % 60) : wxString::Format("%lld min", m));
		}
		meta_label->SetLabel(meta);
	}
	{
		/*whose controller layout it has*/
		wxString how;
		const char *st = gr.entry >= 0 ? abox_gamedb_status(gr.entry) : "";
		if (disc)
			how = "";
		else if (!abox_settings.pad_layouts)
			how = "Controls: keyboard and mouse (controller layouts are off)";
		else if (!strcmp(st, "tested"))
			how = "Controls: own layout, tested";
		else if (!strcmp(st, "from-manual"))
			how = "Controls: own layout, from the manual";
		else if (!strcmp(st, "from-reference"))
			how = "Controls: own layout, from published sources";
		else
			how = "Controls: the standard layout (not checked yet)";
		controls_label->SetLabel(how);
		controls_label->Show(!how.empty());
	}
	{
		/*Compatibility badge: how it ran when tested here, and what it needs*/
		wxString text;
		int mark = AboxRoMarkUnknown;
		const char *works = gr.entry >= 0 ? abox_gamedb_works(gr.entry) : "";
		char missing[256] = "";
		wxString needs_detail;
		(void)missing;
		if (AboxGameNeeds(gr.entry, gr.copies.empty() ? "" : gr.copies[0].path.c_str(), NULL, &needs_detail))
			mark = gr.entry >= 0 && abox_gamedb_cpu(gr.entry)[0] ? AboxRoMarkBad : AboxRoMarkPartly, text = needs_detail;
		else if (!strcmp(works, "plays"))
			mark = AboxRoMarkGood, text = "Works: played and checked here";
		else if (!strcmp(works, "starts"))
			mark = AboxRoMarkGood, text = "Starts: reaches its title screen, not played yet";
		else if (!strcmp(works, "problems"))
			mark = AboxRoMarkBad, text = "Known problem when tested: it may not run";
		else if (!disc)
			text = "Not tested here yet";
		if (!text.empty() && gr.entry >= 0 && !strcmp(abox_gamedb_machine(gr.entry), "a5000-8mb") && mark != AboxRoMarkBad)
			text += wxString(" ") + DOT + " 8MB A5000";
		works_label->SetLabel(text.empty() ? wxString() : mark_char(mark) + " " + text);
		works_label->SetColour(mark_colour(mark));
		works_label->Show(!text.empty());
	}
	{
		char pic[ABOX_PATH_MAX];
		abox_picture_file(gr.title.utf8_str(), pic, sizeof(pic));
		picture->SetPicture(wxString(pic));
		if (disc)
			picture->SetEmptyText("No cover for this disc yet", "Open the disc to take a picture . . .");
		else
			picture->SetEmptyText("No picture of this game yet", "Play it to take one . . .");
	}
	int game = SelectedGame();
	size_t rows = gr.versions.size();
	copy_list->SetRows(rows);
	for (size_t c = 0; c < rows; c++)
		if (gr.versions[c] == game)
			copy_list->SetSelection((int)c);
	copy_list->SetMinSize(wxSize(-1, (int)(rows < 3 ? rows : 3) * copy_list->RowHeight() + 2));
	/*one copy: how good it is goes under the name; several: a choice*/
	copy_heading->Show(rows > 1);
	copy_list->Show(rows > 1);
	copy_note->Show(rows > 1);
	if (rows == 1)
	{
		wxString w = mark_char(gr.copies[0].mark) + " " + CopyWords(gr.copies[0]);
		if (!gr.discs.empty() && gr.discs[0] > 1 && !gr.copies[0].missing)
			w += wxString(" ") + DOT + wxString::Format(" %d discs", gr.discs[0]);
		dump_label->SetLabel(w);
		dump_label->SetColour(mark_colour(gr.copies[0].mark));
	}
	else
		dump_label->SetLabel("");
	dump_label->Show(rows == 1);
	/*Magazine discs and collections: what's on the disc, to run one*/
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
	disc_note_well->Show(disc);
	programs_heading->Show(disc && !programs.empty());
	program_list->Show(disc && !programs.empty());
	ShowCopy();
	LoadGameMachine();
	Layout();
}

/*The chosen copy's details, and what the buttons do*/
void GameLibraryDialog::ShowCopy()
{
	int g = SelectedGroup(), row = copy_list->GetSelection();
	if (g < 0)
		return;
	const GameGroup &gr = groups[g];
	if (row < 0 || row >= (int)gr.copies.size())
		row = 0;
	{
		/*the copy check: what it asks for, unless this copy has had it taken out*/
		const char *words = gr.entry >= 0 ? abox_protection_words(abox_gamedb_protection(gr.entry)) : NULL;
		bool removed = row < (int)gr.copies.size() && gr.copies[row].known &&
			       (gr.copies[row].dump.flags & (ABOX_DUMP_CRACKED | ABOX_DUMP_FIXED));
		wxString text = words && !removed ? mark_char(AboxRoMarkBad) + " Needs " + wxString::FromUTF8(words) + " to start" : wxString();
		protect_label->SetLabel(text);
		protect_label->Show(!text.empty());
	}
	copy_list->RefreshAll();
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
	list->Refresh(); /*its picture follows the copy picked*/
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
	if (g >= 0 && row < 0 && !groups[g].copies.empty())
		row = 0;
	if (g >= 0 && row >= 0 && row < (int)groups[g].copies.size() && groups[g].copies[row].missing > 0)
	{
		/*Part of a set: offer a copy that has every disc*/
		const CopyInfo &me = groups[g].copies[row];
		int whole = -1;
		for (size_t c = 0; c < groups[g].copies.size() && whole < 0; c++)
			if (!groups[g].copies[c].missing && groups[g].copies[c].verdict != "Bad dump")
				whole = (int)c;
		wxArrayString buttons;
		if (whole >= 0)
			buttons.Add("Play the complete copy");
		buttons.Add("Play this one");
		buttons.Add("Cancel");
		wxString head = me.missing == 1 ? wxString("THIS COPY HAS A DISC MISSING.")
						: wxString::Format("THIS COPY HAS %d DISCS MISSING.", me.missing);
		int pick = AboxRoMessage(this, groups[g].title,
					 head + wxString::Format("\n\nYou have %d of its %d discs, so the game will stop when it asks "
							       "for %s. ", me.set_size - me.missing, me.set_size,
							       me.missing == 1 ? "the missing disc" : "a missing disc") +
					 (whole >= 0 ? wxString("You have a complete copy of this game too.")
						     : wxString("To fix it: put the other discs in the same folder as this one, then Refresh.")),
					 buttons, nullptr, "error");
		if (pick < 0 || buttons[pick] == "Cancel")
			return;
		if (whole >= 0 && pick == 0)
		{
			copy_list->SetSelection(whole);
			version_pick[groups[g].title] = whole;
			index = groups[g].versions[whole];
			row = whole;
		}
	}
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
			playing_entry = groups[g].entry;
			history[playing_title.Lower()].last_played = (long long)playing_since;
			history_save();
		}
	}
	if (AboxPrepareLaunch(last_game, NULL, ABOX_LAUNCH_LIBRARY, this))
	{
		abox_start_fullscreen = abox_settings.fullscreen;
		AboxEndModal(this, LIBRARY_PLAY);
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
	wxDialog dlg(this, wxID_ANY, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Options"), wxDefaultPosition, wxDefaultSize, AboxRoStyle());
	dlg.SetBackgroundColour(AboxRo::grey1);
	int gap = 8 * AboxRo::Scale();
	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);

	content->Add(heading(&dlg, "Picture"), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoChoice *screen_choice = new AboxRoChoice(&dlg, 40);
	for (int c = 0; c < ABOX_SCREEN_COUNT; c++)
		screen_choice->Append(wxString::FromUTF8(abox_screen_mode_label(c)));
	screen_choice->SetSelection(abox_settings.screen);
	screen_choice->SetToolTip("Shape of the picture in fullscreen. 4:3 matches the monitors of the time.");
	content->Add(labelled(&dlg, "Screen:", screen_choice, 13), 0, wxEXPAND | wxBOTTOM, gap);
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
	content->Add(labelled(&dlg, "Shader:", shader_choice, 13), 0, wxEXPAND | wxBOTTOM, gap);
	/*Bezels: the pictures in the bezels folder*/
	AboxRoCheck *bezel_check = new AboxRoCheck(&dlg, "Show a bezel round the game");
	bezel_check->SetValue(abox_settings.bezel_on != 0);
	bezel_check->SetToolTip("A picture filling the screen with the game in its see-through middle "
				"(PNG pictures in the bezels folder, stretched to fit). Can also be changed in the in-game menu.");
	content->Add(bezel_check, 0, wxEXPAND | wxBOTTOM, gap / 2);
	AboxRoChoice *bezel_choice = new AboxRoChoice(&dlg, 40);
	wxArrayString bezel_files;
	{
		static char names[ABOX_MAX_BEZELS][96];
		int count = abox_bezel_list(names, ABOX_MAX_BEZELS);
		for (int c = 0; c < count; c++)
		{
			wxString label = wxString::FromUTF8(names[c]);
			bezel_choice->Append(label.Left(label.length() - 4)); /*without .png*/
			bezel_files.Add(label);
		}
		if (!count)
		{
			bezel_choice->Append("(none in the bezels folder)");
			bezel_check->SetValue(false);
			bezel_check->Enable(false);
		}
	}
	bezel_choice->SetSelection(0);
	for (size_t c = 0; c < bezel_files.size(); c++)
		if (bezel_files[c] == wxString::FromUTF8(abox_settings.bezel))
			bezel_choice->SetSelection((int)c);
	bezel_choice->SetToolTip("Which bezel picture. Put your own PNGs in the bezels folder.");
	content->Add(labelled(&dlg, "Bezel:", bezel_choice, 13), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoChoice *monitor_choice = new AboxRoChoice(&dlg, 40);
	monitor_choice->Append("Automatic");
	for (int c = 0; c < SDL_GetNumVideoDisplays(); c++)
	{
		const char *name = SDL_GetDisplayName(c);
		monitor_choice->Append(wxString::Format("%d: %s", c + 1, name ? wxString::FromUTF8(name) : wxString("Monitor")));
	}
	monitor_choice->SetSelection(abox_settings.monitor + 1 < (int)monitor_choice->GetCount() ? abox_settings.monitor + 1 : 0);
	monitor_choice->SetToolTip("Which monitor fullscreen games use.");
	content->Add(labelled(&dlg, "Monitor:", monitor_choice, 13), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoCheck *fullscreen_check = new AboxRoCheck(&dlg, "Play fullscreen");
	fullscreen_check->SetValue(abox_settings.fullscreen != 0);
	content->Add(fullscreen_check, 0, wxBOTTOM, gap);
	AboxRoCheck *frame_check = new AboxRoCheck(&dlg, "Window frame and title bar (when not fullscreen)");
	frame_check->SetValue(abox_settings.borderless == 0);
	frame_check->SetToolTip("Untick for a plain game window with no border, title bar or menu. "
				"Can also be changed in the in-game menu (Picture).");
	content->Add(frame_check, 0, wxBOTTOM, gap);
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
	content->Add(labelled(&dlg, "Window size:", size_choice, 13), 0, wxEXPAND | wxBOTTOM, 3 * gap);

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

	content->Add(heading(&dlg, "Game database"), 0, wxEXPAND | wxBOTTOM, gap);
	AboxRoCheck *reports_check = new AboxRoCheck(&dlg, "Ask how a game ran after playing it");
	reports_check->SetValue(abox_settings.ask_reports != 0);
	reports_check->SetToolTip("After 3 minutes of a game the database hasn't seen played, asks once how it ran "
				  "and sends the game, your answer and the emulated machine. Nothing about you or your PC.");
	content->Add(reports_check, 0, wxBOTTOM, 3 * gap);

	content->Add(heading(&dlg, "RISC OS ROMs"), 0, wxEXPAND | wxBOTTOM, gap);
	{
		wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
		row->Add(new AboxRoButton(&dlg, ID_O_ADD_ROM, "Add ROM..."), 0, wxRIGHT, gap);
		row->Add(new AboxRoButton(&dlg, ID_O_ROM_FOLDER, "Open ROM folder"), 0);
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
	dlg.Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { advanced = true; AboxEndModal(&dlg, wxID_OK); }, ID_O_ADVANCED);
	/*how to use the window with a controller (or the keyboard)*/
	{
		wxWindow *rule = new wxWindow(&dlg, wxID_ANY, wxDefaultPosition, wxSize(-1, AboxRo::Scale()));
		rule->SetBackgroundColour(AboxRo::grey3);
		content->Add(rule, 0, wxEXPAND | wxTOP | wxBOTTOM, gap);
		wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
		bool pad = AboxPadNav::Connected();
		wxString sep = wxString(" ") + DOT + " ";
		row->Add(new AboxRoLogo(&dlg, pad ? "pad" : "keyboard", 34), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
		row->Add(new AboxRoLabel(&dlg, pad ? "Up/Down move" + sep + "Left/Right change" + sep + "A tick or press" + sep + "B close"
					     : "Tab move" + sep + "Space tick or press" + sep + "Escape close"), 1, wxALIGN_CENTER_VERTICAL);
		content->Add(row, 0, wxEXPAND);
	}
	dlg.SetSizer(AboxRoFrame(&dlg, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Options"), content));
	dlg.Fit();
	dlg.CentreOnParent();
	dlg.SetEscapeId(wxID_OK);
	dlg.ShowModal();

	abox_settings.fullscreen = fullscreen_check->GetValue() ? 1 : 0;
	abox_settings.borderless = frame_check->GetValue() ? 0 : 1;
	abox_settings.autoboot = autoboot_check->GetValue() ? 1 : 0;
	abox_settings.fast_load = fastload_check->GetValue() ? 1 : 0;
	abox_settings.pad_layouts = layouts_check->GetValue() ? 1 : 0;
	abox_settings.ask_reports = reports_check->GetValue() ? 1 : 0;
	abox_settings.screen = screen_choice->GetSelection();
	abox_settings.bezel_on = bezel_check->GetValue() && !bezel_files.empty();
	if (bezel_choice->GetSelection() >= 0 && bezel_choice->GetSelection() < (int)bezel_files.size())
		snprintf(abox_settings.bezel, sizeof(abox_settings.bezel), "%s",
			 (const char *)bezel_files[bezel_choice->GetSelection()].utf8_str());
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
		AboxEndModal(this, LIBRARY_ADVANCED);
}

/*The selected game's machine and card settings (changed in Game settings)*/
void GameLibraryDialog::LoadGameMachine()
{
	int index = SelectedGame();
	machine_known = index >= 0 && AboxGetGameMachine(wxString(games.games[index].path), &machine);
	settings_button->Enable(machine_known);
}

const abox_profile_t *GameLibraryDialog::ChosenProfile()
{
	if (machine_known)
		for (int c = 0; c < abox_profile_count(); c++)
			if (!strcmp(abox_profile_get(c)->id, machine.choice))
				return abox_profile_get(c);
	return machine_known ? machine.automatic : abox_profile_default();
}

/*Game settings: the chosen game's machine and expansion card, saved for
  that game*/
void GameLibraryDialog::OnGameSettings(wxCommandEvent &)
{
	int g = SelectedGroup();
	LoadGameMachine();
	if (g < 0 || !machine_known)
		return;
	wxDialog dlg(this, wxID_ANY, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Game settings"), wxDefaultPosition, wxDefaultSize, AboxRoStyle());
	dlg.SetBackgroundColour(AboxRo::grey1);
	int gap = 8 * AboxRo::Scale();
	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);
	{
		AboxRoLabel *t = new AboxRoLabel(&dlg, groups[g].title);
		t->SetBold(true);
		content->Add(t, 0, wxEXPAND | wxBOTTOM, 2 * gap);
	}

	/*Machine: Automatic, then each machine*/
	AboxRoChoice *profile_choice = new AboxRoChoice(&dlg, 36);
	{
		const char *why = machine.why == ABOX_MACHINE_WHY_DATABASE ? ", from the game database"
				: machine.why == ABOX_MACHINE_WHY_JOYSTICK ? ", for its joystick port" : "";
		profile_choice->Append(wxString::Format("Automatic (%s%s)", wxString::FromUTF8(machine.automatic->id).Upper(), why));
		int sel = 0;
		for (int c = 0; c < abox_profile_count(); c++)
		{
			profile_choice->Append(wxString::FromUTF8(abox_profile_get(c)->label));
			if (!strcmp(abox_profile_get(c)->id, machine.choice))
				sel = c + 1;
		}
		profile_choice->SetSelection(sel);
	}
	profile_choice->SetToolTip("Automatic uses the game database's choice, else the A3010 "
				   "(the standard machine, with joystick ports).");
	content->Add(labelled(&dlg, "Machine:", profile_choice, 9), 0, wxEXPAND | wxBOTTOM, gap);

	/*Expansion card: Automatic, None, then each card*/
	AboxRoChoice *card_choice = new AboxRoChoice(&dlg, 36);
	{
		int db = abox_card_find(machine.db_card);
		card_choice->Append(db >= 0 ? wxString::Format("Automatic (%s)", wxString::FromUTF8(abox_card_label(db)))
					    : wxString("Automatic (none)"));
		card_choice->Append("None");
		for (int c = 0; c < abox_card_count(); c++)
		{
			wxString label = wxString::FromUTF8(abox_card_label(c));
			if (!abox_card_installed(exname, c))
				label += abox_card_rom(c)[0] ? wxString::Format(" - needs %s", abox_card_rom(c)) : wxString(" - not installed");
			card_choice->Append(label);
		}
		int sel = 0;
		if (!strcmp(machine.card, "none"))
			sel = 1;
		else if (abox_card_find(machine.card) >= 0)
			sel = 2 + abox_card_find(machine.card);
		card_choice->SetSelection(sel);
	}
	card_choice->SetToolTip("An expansion card fitted inside the machine. Automatic fits the one the "
				"game database asks for (almost every game needs none). Cards that need their own ROM say so: copy the ROM "
				"into that card's folder in the podules folder.");
	content->Add(labelled(&dlg, "Card:", card_choice, 9), 0, wxEXPAND | wxBOTTOM, gap);
	content->Add(new AboxRoLabel(&dlg, "Saved for this game. Almost every game is happy with Automatic.", true),
		     0, wxEXPAND | wxBOTTOM, 2 * gap);

	wxBoxSizer *close_row = new wxBoxSizer(wxHORIZONTAL);
	close_row->AddStretchSpacer();
	close_row->Add(new AboxRoButton(&dlg, wxID_OK, "Close", true), 0);
	content->Add(close_row, 0, wxEXPAND);

	profile_choice->Bind(wxEVT_CHOICE, [&](wxCommandEvent &) {
		const abox_profile_t *p = abox_profile_get(profile_choice->GetSelection() - 1);
		if (abox_game_setting_set(machine.key, "machine", p ? p->id : NULL))
			AboxShowError("Could not save this game's settings. Check that the user folder is not read-only.", &dlg);
		snprintf(machine.choice, sizeof(machine.choice), "%s", p ? p->id : "");
	});
	card_choice->Bind(wxEVT_CHOICE, [&](wxCommandEvent &) {
		static const wxString ok_word("OK");
		int sel = card_choice->GetSelection();
		const char *value = sel == 1 ? "none" : sel >= 2 ? abox_card_id(sel - 2) : NULL;
		if (sel >= 2 && !abox_card_installed(exname, sel - 2))
			AboxRoMessage(&dlg, "Expansion card", wxString::Format("%s isn't installed. %s", wxString::FromUTF8(abox_card_label(sel - 2)),
				abox_card_rom(sel - 2)[0] ? wxString::Format("It needs its ROM: copy %s into podules\\%s in the program folder.",
								abox_card_rom(sel - 2), abox_card_dir(sel - 2))
							 : wxString("It's missing from the podules folder.")),
				wxArrayString(1, &ok_word));
		if (abox_game_setting_set(machine.key, "card", value))
			AboxShowError("Could not save this game's settings. Check that the user folder is not read-only.", &dlg);
		snprintf(machine.card, sizeof(machine.card), "%s", value ? value : "");
	});
	dlg.SetSizer(AboxRoFrame(&dlg, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Game settings"), content, false));
	dlg.Fit();
	dlg.CentreOnParent();
	dlg.SetEscapeId(wxID_OK);
	profile_choice->SetFocus();
	dlg.ShowModal();
	UpdateStatus(); /*the machine's ROM may be missing*/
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
			static const wxString ok_word("OK");
			AboxRoMessage(this, "Add folder", wxString::Format("That folder is already in your library%s:\n%s",
				     abox_folder_contains(path.mb_str(), folders[c]) ? "" : " (it's inside this one, which is searched with all its folders)",
				     wxString(folders[c])), wxArrayString(1, &ok_word));
			return false;
		}
	}
	strcpy(folders[folder_count++], path.mb_str());
	{
		/*Folders inside the new one are now covered by it*/
		int before = folder_count;
		folder_count = abox_library_tidy_folders(folders, folder_count);
		if (folder_count < before)
		{
			static const wxString ok_word("OK");
			AboxRoMessage(this, "Add folder", wxString::Format("%d folder(s) already in your library are inside this one, so they've "
				     "been merged into it (every game is still listed, once).", before - folder_count),
				     wxArrayString(1, &ok_word));
		}
	}
	if (abox_library_save_folders(folders, folder_count))
		AboxShowError("Could not save the library settings. Check that the user folder is not read-only.", this);
	cd_check_after_scan = true; /*the scan that follows checks for CD-ROMs*/
	rom_check_folders.push_back(path); /*...and installs any ROMs in the folder*/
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
	HideStartupBox();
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
		"next to the Play button. Games on more than one disc start from disc 1, and the next disc goes in "
		"by itself when the game asks for it. You can also change discs in the in-game menu (the Guide "
		"button on your controller).",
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

	wxString support; /*RISC OS parts installed (!System, fonts, B-em...)*/
	wxChar sep = wxFileName::GetPathSeparator();
	for (size_t c = 0; c < files.size(); c++)
	{
		wxString leaf = wxFileName(files[c]).GetFullName().Lower();
		if (wxDirExists(files[c]))
		{
			/*the parts themselves, a !Boot or a whole hard disc (HardDisc4),
			  or B-em's folder: installed, not added as a games folder*/
			bool part = leaf == "!system" || leaf == "!boot" || leaf == "!fonts" || leaf == "!playit" ||
				    leaf == "!65host" || wxDirExists(files[c] + sep + "!Boot") ||
				    wxFileExists(files[c] + sep + "b-em.exe") || wxFileExists(files[c] + sep + "b-em");
			if (part)
			{
				wxBusyCursor busy;
				wxString got = AboxInstallSupportFiles(files[c]);
				if (!got.empty())
				{
					support += got + "\n";
					continue;
				}
			}
			folders_added += AddFolder(files[c]) ? 1 : 0;
		}
		else
		{
			/*an archive or floppy of them (HardDisc4's zip, B-em's zip, a
			  zipped !System or !Fonts), when it isn't a game*/
			bool game_zip = abox_is_zip_file(files[c].mb_str()) && abox_zip_contains_game(files[c].mb_str());
			/*(a game's archive only for B-em, whose zip carries a few
			  BBC games: !System folders that come with games stay theirs)*/
			if (abox_archive_kind(files[c].mb_str()) != ABOX_ARCHIVE_NONE || leaf.EndsWith(".rom") ||
			    (!game_zip && (leaf.EndsWith(".adf") || leaf.EndsWith(".adl"))))
			{
				wxString got;
				{
					wxBusyCursor busy;
					got = AboxInstallSupportFiles(files[c], game_zip);
				}
				if (!got.empty())
				{
					support += got + "\n";
					/*(a floppy is still added: it may be a game's own disc)*/
					if (abox_archive_kind(files[c].mb_str()) != ABOX_ARCHIVE_NONE || leaf.EndsWith(".rom"))
						continue;
				}
			}
			others.Add(files[c]);
		}
	}
	if (!support.empty())
	{
		support.Trim();
		AboxRoMessage(this, "RISC OS parts installed",
			      "RISC OS PARTS FOUND IN WHAT YOU DROPPED, AND INSTALLED. Games that need them can now find them.\n\n" +
			      support, one_button("OK"));
		Refresh(); /*games that needed them change back to their status*/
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

/*While Archimedes' Box starts and reads a big library for the first time,
  a box like the one RISC OS 3 shows as it starts ("RISC OS 3, (c) Acorn
  Computers Ltd, 1992, Initialising..."), drawn as the library draws a game
  with no picture: the logo, the program's name, its year and version, and
  "Initialising . . .". It goes when the library appears. Only when the
  library opens: a game started from a front end never shows it.*/
static wxFrame *startup_box;
/*The start-up box goes out of sight before the library opens anything on
  top of it (the welcome message, how the last run went).*/
static void HideStartupBox()
{
	if (startup_box && startup_box->IsShown())
		startup_box->Hide();
}

class StartupBox : public wxFrame
{
public:
	StartupBox() : wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(ABOX_NAME), wxDefaultPosition, wxDefaultSize,
			       wxBORDER_NONE | wxSTAY_ON_TOP | wxFRAME_NO_TASKBAR)
	{
		int p = AboxRo::Scale();
		SetClientSize(wxSize(300 * p, 186 * p));
		SetBackgroundStyle(wxBG_STYLE_PAINT);
		CentreOnScreen();
		Bind(wxEVT_PAINT, [this, p](wxPaintEvent &) {
			wxPaintDC dc(this);
			wxSize sz = GetClientSize();
			int shadow = 4 * p;
			wxRect box(0, 0, sz.x - shadow, sz.y - shadow);
			dc.SetBackground(wxBrush(AboxRo::black));
			dc.Clear();
			dc.SetBrush(wxBrush(AboxRo::grey1));
			dc.SetPen(wxPen(AboxRo::black, p));
			dc.DrawRectangle(box);
			int bh = box.height, logo = bh * 30 / 100, y = bh * 8 / 100;
			AboxRoDrawLogo(dc, box.x + (box.width - logo) / 2, y, logo);
			y += logo + bh * 4 / 100;
			auto centred = [&](const wxString &text, int px, bool bold) {
				wxFont f(wxFontInfo(wxSize(0, px)).Family(wxFONTFAMILY_ROMAN).FaceName("Times New Roman").Bold(bold));
				dc.SetFont(f);
				dc.SetTextForeground(AboxRo::black);
				wxSize ts = dc.GetTextExtent(text);
				dc.DrawText(text, box.x + (box.width - ts.x) / 2, y);
				y += ts.y;
			};
			centred(wxString::FromUTF8("Archimedes\u2019 Box"), bh * 15 / 100, false);
			centred(wxString::FromUTF8("\u00a9 Simply Austin, ") + wxString(__DATE__).Right(4) +
				wxString::FromUTF8(" \u00b7 version " ABOX_VERSION), bh * 9 / 100, false);
			y += bh * 8 / 100;
			centred("Initialising . . .", bh * 9 / 100, true);
		});
	}
};

int ShowGameLibrary(wxWindow *parent)
{
	static bool first = true;
	StartupBox *box = NULL;
	if (first)
	{
		first = false;
		box = new StartupBox();
		box->Show();
		box->Update();
		wxYield();
		if (getenv("ABOX_TEST_STARTUP_BOX")) /*tests: keep it up to look at*/
		{
			wxMilliSleep(2500);
			box->Update();
		}
	}
	startup_box = box;
	GameLibraryDialog dlg(parent);
	if (box)
	{
		/*gone once the library is on screen: hidden straight away (before
		  any message can open over the library), and only deleted once the
		  library has closed. Deleting it while a message's own loop was
		  running (the welcome message on a first start) closed the whole
		  program on Windows.*/
		dlg.Bind(wxEVT_SHOW, [](wxShowEvent &e) {
			e.Skip();
			if (e.IsShown())
				HideStartupBox();
		});
	}
#ifdef __WXMSW__
	/*Back from a game the game window has just closed, so Windows has given
	  the foreground to the shell: take it back once the library shows*/
	dlg.Bind(wxEVT_SHOW, [&dlg](wxShowEvent &e) {
		e.Skip();
		if (e.IsShown())
			dlg.CallAfter([&dlg]() { dlg.Raise(); abox_force_foreground(dlg.GetHWND()); });
	});
#endif
	int r = dlg.ShowModal();
	HideStartupBox();
	if (box)
	{
		startup_box = NULL;
		box->Destroy();
	}
	return r;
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
		ToggleFavourite();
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
			pad_moving = true;
			list->GetEventHandler()->ProcessEvent(ev);
			pad_moving = false;
		}
		return true;
	}
	if (p.right)
	{
		/*into the game's settings: the first one there is to change*/
		wxWindow *first = copy_list->IsShown() && copy_list->GetItemCount() > 1 ? (wxWindow *)copy_list
				  : program_list->IsShown() ? (wxWindow *)program_list : (wxWindow *)play_button;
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

/*The information icon: what Archimedes' Box is, with a Credits page for
  everyone whose work it uses (the same list as the README)*/
void GameLibraryDialog::ShowAbout()
{
	wxArrayString about_buttons, credit_buttons;
	about_buttons.Add("Credits");
	about_buttons.Add("OK");
	credit_buttons.Add("Back");
	credit_buttons.Add("YouTube");
	credit_buttons.Add("OK");
	bool credits_again = false;
	for (;;)
	{
		int r = 0;
		if (!credits_again)
			r = AboxRoMessage(this, "About Archimedes' Box",
		      wxString::FromUTF8("Archimedes' Box " ABOX_VERSION "\n"
		      "Acorn Archimedes games, ready to play.\n\n") +
		      wxString::Format("Game database: %d entries, ", abox_gamedb_count()) +
		      "checked against TOSEC, No-Intro, MAME and Redump.\n\n"
		      "Free software under the GNU GPL v2, built on Arculator. "
		      "Choose Credits to see everyone whose work it uses.\n\n"
		      "The logo is Archimedes' Stomachion, the 14-piece puzzle the Romans called "
		      "\"Archimedes' box\".", about_buttons, nullptr, "info");
		credits_again = false;
		if (r != 0)
			return;
		r = AboxRoMessage(this, "Credits",
		      wxString::FromUTF8(
		      "ARCHIMEDES' BOX\n"
		      "Made by Simply Austin (youtube.com/@SimplyAustins). Choose YouTube to visit the channel.\n\n"
		      "EMULATION\n"
		      "Arculator by Sarah Walker and contributors: the Archimedes emulation at the heart of it all "
		      "(github.com/sarah-walker-pcem/arculator).\n"
		      "Starting games by themselves follows Archimedes Live by Paul Stone (archi.medes.live) "
		      "and arculator-libretro by Kieran Connell.\n"
		      "Copy protection and disc research: ADFFS and JASPP by Jon Abbott (jaspp.org.uk).\n\n"
		      "THE RISC OS LOOK\n"
		      "RISC OS by Acorn Computers. Its system font and desktop icons are released under the Apache 2.0 "
		      "licence by RISC OS Open (riscosopen.org) and RISC OS Developments.\n\n"
		      "SHADERS\n"
		      "crt-guest-advanced by guest(r), crt-geom by cgwg, Themaister and DOLLS, and the CRT beam "
		      "simulator by Mark Rejhon (Blur Busters) and Timothy Lottes, from libretro's slang-shaders. "
		      "Run by librashader by SnowflakePowered.\n\n"
		      "LIBRARIES\n"
		      "SDL2, wxWidgets, zlib by Jean-loup Gailly and Mark Adler, libarchive, cJSON by Dave Gamble, "
		      "Monocypher by Loup Vaillant.\n\n"
		      "THE GAME DATABASE\n"
		      "The Archimedes Archive (arcarc.nl), TOSEC, No-Intro, Redump, MAME, JASPP, "
		      "and the games' own manuals and instructions.\n\n"
		      "And thanks to everyone who made these games, and the people who keep them safe."),
		      credit_buttons, nullptr, "info");
		if (r == 1)
		{
			/*sub_confirmation asks people who aren't subscribed yet
			  whether to subscribe; it never unsubscribes anyone*/
			wxLaunchDefaultBrowser("https://www.youtube.com/@SimplyAustins?sub_confirmation=1");
			credits_again = true;
			continue;
		}
		if (r != 0)
			return;
	}
}

/*Opt-in reports: after a game has run for three minutes, ask how it ran
  (once per game) and send the game, the answer and the emulated machine to
  the game database: through the relay when there is one, else on the
  GitHub form. Only for games the database hasn't seen played yet.*/
void GameLibraryDialog::AskHowItRan()
{
	HideStartupBox();
	int e = last_session_entry;
	long long secs = last_session_secs;
	last_session_entry = -1;
	last_session_secs = 0;
	long long need = getenv("ABOX_REPORT_AFTER") ? atoll(getenv("ABOX_REPORT_AFTER")) : 180; /*(test scripts)*/
	if (!abox_settings.ask_reports || e < 0 || secs < need || !strcmp(abox_gamedb_works(e), "plays"))
		return;
	char asked_path[ABOX_PATH_MAX], line[128];
	const char *id = abox_gamedb_id(e);
	abox_user_path(asked_path, sizeof(asked_path), "reports-asked.txt");
	if (FILE *f = fopen(asked_path, "rt"))
	{
		bool seen = false;
		while (!seen && fgets(line, sizeof(line), f))
			seen = !strcmp(wxString::FromUTF8(line).Trim().utf8_str(), id);
		fclose(f);
		if (seen)
			return;
	}
	wxArrayString buttons;
	buttons.Add("It played well");
	buttons.Add("It started, then had problems");
	buttons.Add("It didn't start");
	buttons.Add("Not this game");
	wxString title = wxString::FromUTF8(abox_gamedb_title(e));
	int r = AboxRoMessage(this, "How did it run?",
		"HOW DID " + title.Upper() + " RUN? Your answer helps the game database say which games work.\n\n"
		"Only the game's name, your answer and the emulated machine are sent: nothing about you, your PC or "
		"your files. (Switch these questions off in Options.)", buttons, nullptr, "info");
	if (FILE *f = fopen(asked_path, "at"))
	{
		fprintf(f, "%s\n", id);
		fclose(f);
	}
	if (r < 0 || r > 2)
		return;
	static const char *const works[] = { "plays", "problems", "problems" };
	char json[512];
	char safe_title[96];
	snprintf(safe_title, sizeof(safe_title), "%.80s", abox_gamedb_title(e));
	for (char *q = safe_title; *q; q++)
		if (*q == '"' || *q == '\\' || (unsigned char)*q < 32)
			*q = '\'';
	snprintf(json, sizeof(json), "{\"format\":\"archimedes-report\",\"version\":1,\"title\":\"%s\",\"game_id\":\"%.64s\","
		 "\"works\":\"%s\"%s%s%s}", safe_title, id, works[r],
		 abox_machine_running[0] ? ",\"machine\":\"" : "", abox_machine_running, abox_machine_running[0] ? "\"" : "");
	/*the relay's report address sits beside its layout address*/
	std::string relay = abox_settings.share_url;
	size_t at = relay.rfind("/v1/layouts");
	if (at != std::string::npos && abox_net_available())
	{
		relay.replace(at, 11, "/v1/reports");
		int status = abox_http_post_json(relay.c_str(), json);
		if (status >= 200 && status < 300)
		{
			AboxRoMessage(this, "Thanks", "Thanks! Your report has been sent.", wxArrayString(1, &buttons[0]), nullptr, "info");
			return;
		}
	}
	auto enc = [](const std::string &in) {
		std::string out;
		char hex[4];
		for (unsigned char c : in)
			if (isalnum(c) || strchr("-_.~", c))
				out += (char)c;
			else
				snprintf(hex, sizeof(hex), "%%%02X", c), out += hex;
		return out;
	};
	wxString encoded = wxString::FromUTF8((std::string("https://github.com/SimplyAustinYT/archimedes-gamedb/issues/new?template=report.yml&title=") +
		enc((const char *)wxString("Report: " + title).utf8_str()) + "&report=" + enc(json)).c_str());
	wxLaunchDefaultBrowser(encoded);
}

/*Marks or unmarks the chosen game as a favourite (X on a controller, F on
  the keyboard): favourites have a star in the list*/
void GameLibraryDialog::ToggleFavourite()
{
	int g = SelectedGroup();
	if (g < 0)
		return;
	GameHistory &h = history[groups[g].title.Lower()];
	h.favourite = !h.favourite;
	history_save();
	if (ShowMode() == SHOW_FAVOURITES)
		ShowGames();
	else
		list->Refresh();
}

/*What the buttons do, for the controller when one is connected, else for
  the keyboard and mouse*/
void GameLibraryDialog::UpdateHints()
{
	if (!key_guide)
		return;
	wxString tri(wxUniChar(0x25b6));
	if (AboxPadNav::Connected())
		key_guide->Set("pad", { { "A", "Play" }, { tri, "Game settings" }, { "B", "Back" }, { "Y", "Controls" },
					{ "X", "Favourite" }, { "LT RT", "Show" }, { "Start", "Options" } },
			       abox_settings.pad_layouts ? "In a game: Guide or Ctrl+End = menu" : "Controller layouts off (Options)");
	else
		key_guide->Set("keyboard", { { "Return", "Play" }, { "Tab", "Game settings" }, { "F", "Favourite" },
					     { "Escape", "Quit" } },
			       "In a game: Ctrl+End = menu");
	Layout();
}
