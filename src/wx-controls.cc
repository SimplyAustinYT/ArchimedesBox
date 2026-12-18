/*Archimedes' Box - controller layout editor

  Edits user/controls/<game id>.cfg (this game) or user/controls/default.cfg
  (every game without its own layout). The same choices can be made in
  game from the in-game menu (Guide button).

  Licensed under GPL v2.0, see COPYING.*/
#include <wx/wx.h>
#include <wx/spinctrl.h>
#include <wx/scrolwin.h>
#include <wx/busyinfo.h>
#include <wx/filename.h>
#include <thread>
#include <string>
#include "wx-controls.h"
#include "wx-launch.h"
#include "wx-riscos.h"

extern "C"
{
	#include "abox.h"
	#include "abox_gamedb.h"
	#include "abox_net.h"
}

class ControlsDialog : public wxDialog
{
public:
	ControlsDialog(wxWindow *parent, const wxString &game_name, const char *game_id, const wxString &game_path);

private:
	void Fill(const abox_controls_t &c);
	void Read(abox_controls_t &c);
	void OnMode(wxCommandEvent &event);
	void OnSaveGame(wxCommandEvent &event);
	void OnSaveDefault(wxCommandEvent &event);
	void OnRestore(wxCommandEvent &event);
	void OnGameChoice(wxCommandEvent &event);
	void OnUseDatabase(wxCommandEvent &event);
	void OnShare(wxCommandEvent &event);
	void OnSuggest(wxCommandEvent &event);
	char keys_read[16][24];
	int keys_read_n = 0;
	void ShareTitleAndId(wxString &title, std::string &id);
	int ChosenEntry();
	void SaveGameChoice();

	std::string game_id;
	wxString game_name;
	abox_disc_info_t info;
	bool have_info = false;
	int recognised = -1;        /*database entry the game was matched to*/
	std::string base_name;      /*the game file's name, for its layout key*/
	AboxRoChoice *game_choice = NULL;
	AboxRoChoice *mode;
	AboxRoChoice *actions[ABOX_PAD_COUNT];
	AboxRoChoice *mouse_speed;
	AboxRoChoice *mouse_stick;
	AboxRoChoice *mouse_style;
};

enum { ID_SAVE_GAME = wxID_HIGHEST + 300, ID_SAVE_DEFAULT, ID_RESTORE, ID_USE_DB, ID_SHARE, ID_SUGGEST };

/*Every key, mouse button and joystick action, grouped into submenus*/
static wxArrayString ActionChoices()
{
	static const char *const common[] = { "none", "Space", "Return", "Up", "Down", "Left", "Right", NULL };
	static const char *const special[] = { "Left Ctrl", "Left Shift", "Left Alt", "Right Ctrl", "Right Shift",
		"Escape", "Tab", "Backspace", "Delete", "Insert", "Home", "End", "PageUp", "PageDown", NULL };
	static const char *const mouse[] = { "Mouse Select", "Mouse Menu", "Mouse Adjust", "Mouse Select+Adjust", NULL };
	static const char *const joy[] = { "Joy Up", "Joy Down", "Joy Left", "Joy Right", "Joy Fire 1", "Joy Fire 2",
		"Joy Fire 3", "Joy Fire 4", "Joy Fire 5", "Joy Fire 6", "Joy Fire 7", "Joy Fire 8", NULL };
	static const char *const punct[] = { "-", "=", "[", "]", ";", "'", ",", ".", "/", "\\", "`", NULL };
	wxArrayString a;
	for (int c = 0; common[c]; c++)
		a.Add(common[c]);
	for (char ch = 'A'; ch <= 'Z'; ch++)
		a.Add(wxString("Letters\t") + ch);
	for (char ch = '0'; ch <= '9'; ch++)
		a.Add(wxString("Numbers\t") + ch);
	for (int f = 1; f <= 12; f++)
		a.Add(wxString::Format("Function keys\tF%d", f));
	for (int c = 0; punct[c]; c++)
		a.Add(wxString("Symbols\t") + punct[c]);
	for (int c = 0; special[c]; c++)
		a.Add(wxString("Other keys\t") + special[c]);
	for (int n = 0; n <= 9; n++)
		a.Add(wxString::Format("Keypad\tKeypad %d", n));
	for (const char *k : { "Keypad +", "Keypad -", "Keypad *", "Keypad /", "Keypad .", "Keypad Enter" })
		a.Add(wxString("Keypad\t") + k);
	for (int c = 0; mouse[c]; c++)
		a.Add(wxString("Mouse\t") + mouse[c]);
	for (int c = 0; joy[c]; c++)
		a.Add(wxString("Joystick\t") + joy[c]);
	return a;
}

static wxArrayString ok_only()
{
	wxArrayString a;
	a.Add("OK");
	return a;
}

/*Selects the item with this text, adding it if a layout names a key the
  list doesn't have*/
static void choose_text(AboxRoChoice *c, const wxString &text)
{
	for (unsigned n = 0; n < c->GetCount(); n++)
		if (c->GetString(n).CmpNoCase(text) == 0)
		{
			c->SetSelection((int)n);
			return;
		}
	c->Append(text);
	c->SetSelection((int)c->GetCount() - 1);
}

/*A one-line label chars characters wide (labels otherwise wrap)*/
static AboxRoLabel *ro_label(wxWindow *parent, const wxString &text, int chars)
{
	AboxRoLabel *l = new AboxRoLabel(parent, text);
	l->SetMinSize(wxSize(chars * AboxRo::CharWidth(), AboxRo::LineHeight()));
	return l;
}

static wxBoxSizer *ro_row(wxWindow *parent, const wxString &label, wxWindow *control)
{
	wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
	row->Add(ro_label(parent, label, (int)label.length() + 1), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	row->Add(control, 1, wxALIGN_CENTER_VERTICAL);
	return row;
}

ControlsDialog::ControlsDialog(wxWindow *parent, const wxString &name, const char *id, const wxString &game_path)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Controls"), wxDefaultPosition,
		   wxDefaultSize, AboxRoStyle()),
	  game_id(id ? id : ""), game_name(name)
{
	wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
	abox_controls_t c;
	abox_match_t how = ABOX_MATCH_NONE;
	bool own = false;

	if (!game_id.empty() && !game_path.empty() && abox_disc_fingerprint(game_path.mb_str(), &info) == 0)
	{
		have_info = true;
		recognised = abox_gamedb_identify(&info, &how);
	}
	if (!game_id.empty())
	{
		/*Layouts are kept per game (every copy and disc of it), not per file*/
		char key[ABOX_GAME_ID_MAX];
		std::string file_id = game_id;
		base_name = (const char *)wxFileName(game_path).GetName().utf8_str();
		abox_layout_key(recognised, base_name.c_str(), key, sizeof(key));
		game_id = key;
		own = abox_controls_load_game(&c, key, file_id.c_str()) == 1;
		if (!own && recognised >= 0)
			abox_gamedb_controls(recognised, &c);
	}
	else
		abox_controls_load(&c, NULL);

	wxString heading = game_id.empty() ? wxString("Controller layout for all games")
		: wxString::Format("Controller layout for %s%s", name,
				   own ? " (your own layout)" : recognised >= 0 ? " (from the game database)" : " (standard layout)");
	SetBackgroundColour(wxColour(0xdd, 0xdd, 0xdd));
	top->Add(new AboxRoLabel(this, heading), 0, wxEXPAND | wxBOTTOM, 8);

	if (have_info)
	{
		wxBoxSizer *game_row = new wxBoxSizer(wxHORIZONTAL);
		game_choice = new AboxRoChoice(this, 24);
		game_choice->Append("Not in the game database");
		for (int g = 0; g < abox_gamedb_count(); g++)
			game_choice->Append(wxString::FromUTF8(abox_gamedb_title(g)));
		game_choice->SetSelection(recognised + 1);
		game_choice->SetToolTip(wxString::Format("How this disc was recognised: %s. "
			"If it's wrong, pick the right game; your choice is remembered for this disc.",
			wxString::FromUTF8(abox_match_label(how))));
		game_row->Add(ro_row(this, "Game:", game_choice), 1, wxRIGHT, 6);
		game_row->Add(new AboxRoButton(this, ID_USE_DB, "Use its database layout"), 0);
		top->Add(game_row, 0, wxEXPAND | wxBOTTOM, 8);
		if (recognised >= 0 && abox_gamedb_notes(recognised)[0])
			top->Add(new AboxRoLabel(this, wxString::FromUTF8(abox_gamedb_notes(recognised)), true), 0, wxEXPAND | wxBOTTOM, 8);
	}

	/*The keys the game checked when it last ran: a starting point for a
	  layout of your own (you try it, then save it)*/
	if (!game_id.empty() && (keys_read_n = abox_keys_load(game_id.c_str(), keys_read, 16)) > 0)
	{
		wxString list;
		for (int k = 0; k < keys_read_n && k < 10; k++)
			list += (k ? ", " : "") + wxString::FromUTF8(keys_read[k]);
		wxBoxSizer *keys_row = new wxBoxSizer(wxHORIZONTAL);
		keys_row->Add(new AboxRoLabel(this, "Keys it checked when you last played: " + list, true), 1,
			      wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
		AboxRoButton *suggest = new AboxRoButton(this, ID_SUGGEST, "Suggest a layout");
		suggest->SetToolTip("Puts those keys on the controller: pairs like Left/Right or Z/X on the d-pad, "
				    "the others on A, B, X, Y and the shoulders. Try it, then save it if it plays well.");
		keys_row->Add(suggest, 0, wxALIGN_CENTER_VERTICAL);
		top->Add(keys_row, 0, wxEXPAND | wxBOTTOM, 8);
	}

	mode = new AboxRoChoice(this, 30);
	for (int m = 0; m < ABOX_CTRL_MODE_COUNT; m++)
		mode->Append(wxString::FromUTF8(abox_controls_mode_label(m)));
	mode->SetToolTip("Most Archimedes games use the keyboard. Pick a joystick interface only for games "
			 "that support it (their instructions say which).");
	top->Add(ro_row(this, "Controller drives:", mode), 0, wxEXPAND);

	wxScrolledWindow *scroll = new wxScrolledWindow(this, wxID_ANY);
	scroll->SetBackgroundColour(wxColour(0xdd, 0xdd, 0xdd));
	wxFlexGridSizer *grid = new wxFlexGridSizer(2, 4, 8);
	grid->SetFlexibleDirection(wxHORIZONTAL);
	grid->AddGrowableCol(1);
	wxArrayString choices = ActionChoices();
	for (int b = 0; b < ABOX_PAD_COUNT; b++)
	{
		actions[b] = NULL;
		if (abox_pad_button_reserved(b))
			continue;
		grid->Add(ro_label(scroll, wxString::FromUTF8(abox_pad_button_label(b)), 30), 0, wxALIGN_CENTER_VERTICAL);
		actions[b] = new AboxRoChoice(scroll, 16);
		for (const wxString &a : choices)
			actions[b]->Append(a);
		actions[b]->SetToolTip("Click to pick a key, mouse button or joystick action.");
		grid->Add(actions[b], 0, wxEXPAND | wxALIGN_CENTER_VERTICAL);
	}
	grid->Add(ro_label(scroll, "Stick that moves the mouse", 30), 0, wxALIGN_CENTER_VERTICAL);
	mouse_stick = new AboxRoChoice(scroll);
	mouse_stick->Append("Right stick (left stick works like the d-pad)");
	mouse_stick->Append("Left stick (right stick works like the d-pad)");
	mouse_stick->Append("Neither");
	grid->Add(mouse_stick, 0, wxEXPAND);
	grid->Add(ro_label(scroll, "How the stick moves the mouse", 30), 0, wxALIGN_CENTER_VERTICAL);
	mouse_style = new AboxRoChoice(scroll);
	mouse_style->Append("Pointer: moves the pointer (desktop, menus, most games)");
	mouse_style->Append("Steering: springs back to the middle (flown or driven with the mouse)");
	grid->Add(mouse_style, 0, wxEXPAND);
	grid->Add(ro_label(scroll, "Mouse speed", 30), 0, wxALIGN_CENTER_VERTICAL);
	mouse_speed = new AboxRoChoice(scroll, 4);
	for (int n = 1; n <= 10; n++)
		mouse_speed->Append(wxString::Format("%d", n));
	grid->Add(mouse_speed, 0);
	wxBoxSizer *scroll_sizer = new wxBoxSizer(wxVERTICAL);
	scroll_sizer->Add(grid, 1, wxEXPAND | wxALL, 8);
	scroll->SetSizer(scroll_sizer);
	scroll->SetScrollRate(0, 10);
	top->Add(scroll, 1, wxEXPAND | wxTOP, 4);

	top->Add(new AboxRoLabel(this,
		"Always available: Guide/PS/Home button = menu, Back (tap) = on-screen keyboard, "
		"Back + X = fullscreen on/off, Back + Y = menu, hold Back + Start = quit. "
		"Archimedes mouse buttons: Select (left), Menu (middle), Adjust (right).", true), 0, wxEXPAND | wxTOP | wxBOTTOM, 8);

	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	if (!game_id.empty())
		buttons->Add(new AboxRoButton(this, ID_SAVE_GAME, "Save for this game", true), 0, wxRIGHT, 6);
	buttons->Add(new AboxRoButton(this, ID_SAVE_DEFAULT, "Save for all games"), 0, wxRIGHT, 6);
	buttons->Add(new AboxRoButton(this, ID_RESTORE, "Standard layout"), 0, wxRIGHT, 6);
	if (!game_id.empty())
		buttons->Add(new AboxRoButton(this, ID_SHARE, "Share..."), 0, wxRIGHT, 6);
	buttons->AddStretchSpacer();
	buttons->Add(new AboxRoButton(this, wxID_CANCEL, "Close"), 0);
	top->Add(buttons, 0, wxEXPAND);
	SetSizer(AboxRoFrame(this, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Controls"), top));
	SetSize(FromDIP(wxSize(700, 760)));

	Fill(c);
	mode->Bind(wxEVT_CHOICE, &ControlsDialog::OnMode, this);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSaveGame, this, ID_SAVE_GAME);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSaveDefault, this, ID_SAVE_DEFAULT);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnRestore, this, ID_RESTORE);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnUseDatabase, this, ID_USE_DB);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnShare, this, ID_SHARE);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSuggest, this, ID_SUGGEST);
	if (game_choice)
		game_choice->Bind(wxEVT_CHOICE, &ControlsDialog::OnGameChoice, this);
	CentreOnParent();
}

void ControlsDialog::Fill(const abox_controls_t &c)
{
	mode->SetSelection(c.mode);
	for (int b = 0; b < ABOX_PAD_COUNT; b++)
		if (actions[b])
			choose_text(actions[b], c.action[b][0] ? wxString::FromUTF8(c.action[b]) : wxString("none"));
	mouse_speed->SetSelection(c.mouse_speed >= 1 && c.mouse_speed <= 10 ? c.mouse_speed - 1 : 4);
	mouse_stick->SetSelection(c.mouse_stick);
	mouse_style->SetSelection(c.mouse_style);
}

void ControlsDialog::Read(abox_controls_t &c)
{
	abox_controls_defaults(&c, mode->GetSelection());
	for (int b = 0; b < ABOX_PAD_COUNT; b++)
	{
		if (!actions[b])
			continue;
		wxString v = actions[b]->GetSelection() >= 0 ? actions[b]->GetString(actions[b]->GetSelection()) : wxString("none");
		if (v.Lower() == "none")
			v.clear();
		snprintf(c.action[b], sizeof(c.action[b]), "%s", (const char *)v.utf8_str());
	}
	c.mouse_speed = mouse_speed->GetSelection() + 1;
	c.mouse_stick = mouse_stick->GetSelection() < 0 ? 0 : mouse_stick->GetSelection();
	c.mouse_style = mouse_style->GetSelection() == 1 ? ABOX_MOUSE_STYLE_STEER : ABOX_MOUSE_STYLE_POINTER;
}

void ControlsDialog::OnMode(wxCommandEvent &event)
{
	abox_controls_t c;
	abox_controls_defaults(&c, mode->GetSelection());
	c.mouse_speed = mouse_speed->GetSelection() + 1;
	c.mouse_stick = mouse_stick->GetSelection() < 0 ? 0 : mouse_stick->GetSelection();
	c.mouse_style = mouse_style->GetSelection() == 1 ? ABOX_MOUSE_STYLE_STEER : ABOX_MOUSE_STYLE_POINTER;
	Fill(c);
}

void ControlsDialog::OnRestore(wxCommandEvent &event)
{
	abox_controls_t c;
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	Fill(c);
}

int ControlsDialog::ChosenEntry()
{
	return game_choice ? game_choice->GetSelection() - 1 : -1;
}

/*Remember the player's answer to "which game is this?" if it differs from
  what was recognised.*/
void ControlsDialog::SaveGameChoice()
{
	if (!game_choice || !have_info || ChosenEntry() == recognised)
		return;
	abox_gamedb_choice_set(info.sha1, ChosenEntry() >= 0 ? abox_gamedb_id(ChosenEntry()) : "none");
	recognised = ChosenEntry();
}

void ControlsDialog::OnGameChoice(wxCommandEvent &event)
{
	SaveGameChoice();
	if (ChosenEntry() >= 0)
	{
		abox_controls_t c;
		if (abox_gamedb_controls(ChosenEntry(), &c) == 0)
			Fill(c);
	}
}

void ControlsDialog::OnUseDatabase(wxCommandEvent &event)
{
	abox_controls_t c;
	if (ChosenEntry() < 0 || abox_gamedb_controls(ChosenEntry(), &c))
	{
		wxBell();
		return;
	}
	Fill(c);
	/*Using the database layout means dropping this game's own file*/
	abox_controls_delete(game_id.c_str());
}

/* ------------------------------------------------------------------ sharing */

/*What is shared is exactly abox_layout_payload(): the game's name, its
  database id (if recognised) and the controller layout. Nothing else.*/

static std::string url_encode(const char *in)
{
	static const char hex[] = "0123456789ABCDEF";
	std::string out;
	for (; *in; in++)
	{
		unsigned char ch = (unsigned char)*in;
		if (isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~')
			out += (char)ch;
		else
		{
			out += '%';
			out += hex[ch >> 4];
			out += hex[ch & 15];
		}
	}
	return out;
}

static void share_in_background(const char *payload)
{
	std::string url = abox_settings.share_url, body = payload;
	if (url.empty())
		return;
	std::thread([url, body]() { abox_http_post_json(url.c_str(), body.c_str()); }).detach();
}

class ShareDialog : public wxDialog
{
public:
	ShareDialog(wxWindow *parent, const wxString &title, const char *pretty, const char *compact, const char *file_id);
private:
	void OnShare(wxCommandEvent &event);
	void OnSave(wxCommandEvent &event);
	void OnUnderstood(wxCommandEvent &event);
	AboxRoCheck *understood, *auto_share = NULL;
	AboxRoButton *share;
	wxString title;
	std::string pretty, compact, file_id;
};

enum { ID_SHARE_SEND = wxID_HIGHEST + 350, ID_SHARE_SAVE };

ShareDialog::ShareDialog(wxWindow *parent, const wxString &title_, const char *pretty_, const char *compact_,
			 const char *file_id_)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Share a controller layout"), wxDefaultPosition,
		   wxDefaultSize, AboxRoStyle()),
	  title(title_), pretty(pretty_), compact(compact_), file_id(file_id_)
{
	bool relay = abox_settings.share_url[0] && abox_net_available();
	wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
	SetBackgroundColour(wxColour(0xdd, 0xdd, 0xdd));
	top->Add(new AboxRoLabel(this, "Controls settings only"), 0, wxBOTTOM, 6);

	AboxRoLabel *info = new AboxRoLabel(this,
		"This shares ONLY the game's name and which controller buttons press which keys, exactly as shown "
		"below. Nothing about you, your PC, your location or your copy of the game is sent. "
		"Shared layouts are checked and reviewed, then published openly in the Archimedes game database "
		"(public domain, CC0). They are provided as is, without warranty: sharing and using them is at your "
		"own risk.");
	info->SetMinSize(wxSize(FromDIP(460), -1));
	top->Add(info, 0, wxEXPAND | wxBOTTOM, 10);

	wxTextCtrl *preview = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(pretty.c_str()), wxDefaultPosition,
					     FromDIP(wxSize(460, 220)), wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP | wxBORDER_SIMPLE);
	preview->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
	top->Add(preview, 1, wxEXPAND | wxBOTTOM, 10);

	understood = new AboxRoCheck(this,
		"I understand: only these controls settings are shared, publicly, at everyone's own risk.");
	top->Add(understood, 0, wxBOTTOM, 10);
	if (relay)
	{
		auto_share = new AboxRoCheck(this, "Share automatically whenever I save a game's layout");
		auto_share->SetValue(abox_settings.share_auto != 0);
		top->Add(auto_share, 0, wxBOTTOM, 10);
	}
	else
		top->Add(new AboxRoLabel(this,
			"Sharing opens the form on GitHub in your browser with this layout filled in. "
			"Posting it needs a free GitHub account, and shows your GitHub name.", true), 0, wxEXPAND | wxBOTTOM, 10);

	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	buttons->AddStretchSpacer();
	share = new AboxRoButton(this, ID_SHARE_SEND, relay ? "Share" : "Open the GitHub form", true);
	share->Disable();
	buttons->Add(share, 0, wxRIGHT, 6);
	buttons->Add(new AboxRoButton(this, ID_SHARE_SAVE, "Save to a file..."), 0, wxRIGHT, 6);
	buttons->Add(new AboxRoButton(this, wxID_CANCEL, "Cancel"), 0);
	top->Add(buttons, 0, wxEXPAND);
	SetSizer(AboxRoFrame(this, wxString::FromUTF8(ABOX_NAME " \xe2\x80\x93 Share a controller layout"), top, false));
	Layout();
	Fit();
	CentreOnParent();

	understood->Bind(wxEVT_CHECKBOX, &ShareDialog::OnUnderstood, this);
	Bind(wxEVT_BUTTON, &ShareDialog::OnShare, this, ID_SHARE_SEND);
	Bind(wxEVT_BUTTON, &ShareDialog::OnSave, this, ID_SHARE_SAVE);
}

void ShareDialog::OnUnderstood(wxCommandEvent &event)
{
	share->Enable(understood->GetValue());
	share->Refresh();
}

void ShareDialog::OnShare(wxCommandEvent &event)
{
	if (!understood->GetValue())
		return;
	if (auto_share && (auto_share->GetValue() ? 1 : 0) != abox_settings.share_auto)
	{
		abox_settings.share_auto = auto_share->GetValue() ? 1 : 0;
		abox_settings_save(&abox_settings);
	}
	if (abox_settings.share_url[0] && abox_net_available())
	{
		int status;
		{
			wxBusyInfo busy("Sharing the layout...", this);
			status = abox_http_post_json(abox_settings.share_url, compact.c_str());
		}
		if (status >= 200 && status < 300)
		{
			AboxRoMessage(this, wxString::FromUTF8(ABOX_NAME), "Thanks! The layout has been sent for review. Once "
				      "it's approved, everyone gets it with the next database update.", ok_only());
			AboxEndModal(this, wxID_OK);
			return;
		}
		if (status != 429 && status >= 400)
		{
			AboxShowError("The layout wasn't accepted. Opening the GitHub form instead.", this);
		}
		else if (status == 429)
		{
			AboxShowError("Lots of layouts have been shared recently. Please try again later.", this);
			return;
		}
		else if (!AboxRoAsk(this, "Couldn't reach the sharing service. Open the GitHub form in your browser instead?"))
			return;
	}
	std::string url = std::string(ABOX_SHARE_FORM_URL) + "&title=" +
			  url_encode((std::string("Layout: ") + (const char *)title.utf8_str()).c_str()) +
			  "&layout=" + url_encode(pretty.c_str());
	if (!wxLaunchDefaultBrowser(wxString::FromUTF8(url.c_str())))
		AboxShowError("Couldn't open your web browser.", this);
	else
		AboxEndModal(this, wxID_OK);
}

void ShareDialog::OnSave(wxCommandEvent &event)
{
	char dir[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	abox_user_path(dir, sizeof(dir), "shared-layouts");
	abox_mkdir_p(dir);
	snprintf(path, sizeof(path), "%s%c%s.json", dir, ABOX_SEP, file_id.c_str());
	if (abox_layout_save(pretty.c_str(), path))
		AboxShowError("Couldn't write the file. Check the user folder isn't read-only.", this);
	else
		AboxRoMessage(this, wxString::FromUTF8(ABOX_NAME), wxString::Format("Saved to:\n%s\n\nIt contains only "
			      "the game's name and its controls.", wxString(path)), ok_only());
}

void ControlsDialog::ShareTitleAndId(wxString &title, std::string &id)
{
	title = ChosenEntry() >= 0 ? wxString::FromUTF8(abox_gamedb_title(ChosenEntry())) : game_name;
	id = ChosenEntry() >= 0 ? abox_gamedb_id(ChosenEntry()) : "";
}

void ControlsDialog::OnShare(wxCommandEvent &event)
{
	abox_controls_t c;
	wxString title;
	std::string id;
	char *pretty, *compact;

	Read(c);
	ShareTitleAndId(title, id);
	pretty = abox_layout_payload(title.utf8_str(), id.c_str(), &c, 1);
	compact = abox_layout_payload(title.utf8_str(), id.c_str(), &c, 0);
	if (pretty && compact)
	{
		ShareDialog dlg(this, title, pretty, compact, game_id.c_str());
		dlg.ShowModal();
	}
	abox_layout_free(pretty);
	abox_layout_free(compact);
}

void ControlsDialog::OnSuggest(wxCommandEvent &event)
{
	abox_controls_t c;
	Read(c);
	c.mode = ABOX_CTRL_KEYS; /*the keys it reads, not a joystick interface*/
	if (abox_keys_suggest(keys_read, keys_read_n, &c) > 0)
		Fill(c);
}

void ControlsDialog::OnSaveGame(wxCommandEvent &event)
{
	abox_controls_t c;
	SaveGameChoice();
	Read(c);
	if (game_choice)
	{
		/*The game picked above decides which game the layout belongs to*/
		char key[ABOX_GAME_ID_MAX];
		abox_layout_key(ChosenEntry(), base_name.c_str(), key, sizeof(key));
		game_id = key;
	}
	if (abox_controls_save(&c, game_id.c_str()))
		AboxShowError("Couldn't save the controller layout. Check the user folder isn't read-only.", this);
	else
	{
		/*Opt-in only (set in the Share window): send the same controls-only payload*/
		if (abox_settings.share_auto && abox_settings.share_url[0] && abox_net_available())
		{
			wxString title;
			std::string id;
			ShareTitleAndId(title, id);
			char *compact = abox_layout_payload(title.utf8_str(), id.c_str(), &c, 0);
			if (compact)
				share_in_background(compact);
			abox_layout_free(compact);
		}
		AboxEndModal(this, wxID_OK);
	}
}

void ControlsDialog::OnSaveDefault(wxCommandEvent &event)
{
	abox_controls_t c;
	Read(c);
	if (abox_controls_save(&c, NULL))
		AboxShowError("Couldn't save the controller layout. Check the user folder isn't read-only.", this);
	else
		AboxEndModal(this, wxID_OK);
}

void ShowControlsDialog(wxWindow *parent, const wxString &game_name, const char *game_id, const wxString &game_path)
{
	ControlsDialog dlg(parent, game_name, game_id, game_path);
	dlg.ShowModal();
}
