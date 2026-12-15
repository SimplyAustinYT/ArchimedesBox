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
	void ShareTitleAndId(wxString &title, std::string &id);
	int ChosenEntry();
	void SaveGameChoice();

	std::string game_id;
	wxString game_name;
	abox_disc_info_t info;
	bool have_info = false;
	int recognised = -1;        /*database entry the game was matched to*/
	std::string base_name;      /*the game file's name, for its layout key*/
	wxChoice *game_choice = NULL;
	wxChoice *mode;
	wxComboBox *actions[ABOX_PAD_COUNT];
	wxSpinCtrl *mouse_speed;
	wxChoice *mouse_stick;
	wxChoice *mouse_style;
};

enum { ID_SAVE_GAME = wxID_HIGHEST + 300, ID_SAVE_DEFAULT, ID_RESTORE, ID_USE_DB, ID_SHARE };

static wxArrayString ActionChoices()
{
	static const char *const fixed[] = {
		"none", "Space", "Return", "Up", "Down", "Left", "Right", "Left Ctrl", "Left Shift", "Left Alt",
		"Right Ctrl", "Right Shift", "Escape", "Tab", "Backspace", "Delete", "Insert", "Home", "End",
		"PageUp", "PageDown",
		"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
		"Joy Up", "Joy Down", "Joy Left", "Joy Right", "Joy Fire 1", "Joy Fire 2", "Joy Fire 3",
		"Joy Fire 4", "Joy Fire 5", "Joy Fire 6", "Joy Fire 7", "Joy Fire 8",
		"Mouse Select", "Mouse Menu", "Mouse Adjust", "Mouse Select+Adjust", NULL
	};
	wxArrayString a;
	for (int c = 0; fixed[c]; c++)
		a.Add(fixed[c]);
	for (char ch = 'A'; ch <= 'Z'; ch++)
		a.Add(wxString(ch));
	for (char ch = '0'; ch <= '9'; ch++)
		a.Add(wxString(ch));
	const char *punct[] = { "-", "=", "[", "]", ";", "'", ",", ".", "/", "\\", "`", NULL };
	for (int c = 0; punct[c]; c++)
		a.Add(punct[c]);
	return a;
}

ControlsDialog::ControlsDialog(wxWindow *parent, const wxString &name, const char *id, const wxString &game_path)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " - Controls"), wxDefaultPosition,
		   wxSize(640, 700), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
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
	top->Add(new wxStaticText(this, wxID_ANY, heading), 0, wxALL, 8);

	if (have_info)
	{
		wxBoxSizer *game_row = new wxBoxSizer(wxHORIZONTAL);
		game_row->Add(new wxStaticText(this, wxID_ANY, "Game:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
		game_choice = new wxChoice(this, wxID_ANY);
		game_choice->Append("Not in the game database");
		for (int g = 0; g < abox_gamedb_count(); g++)
			game_choice->Append(wxString::FromUTF8(abox_gamedb_title(g)));
		game_choice->SetSelection(recognised + 1);
		game_choice->SetToolTip(wxString::Format("How this disc was recognised: %s. "
			"If it's wrong, pick the right game; your choice is remembered for this disc.",
			wxString::FromUTF8(abox_match_label(how))));
		game_row->Add(game_choice, 1, wxRIGHT, 6);
		game_row->Add(new wxButton(this, ID_USE_DB, "Use its database layout"), 0);
		top->Add(game_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
		if (recognised >= 0 && abox_gamedb_notes(recognised)[0])
		{
			wxStaticText *notes = new wxStaticText(this, wxID_ANY, wxString::FromUTF8(abox_gamedb_notes(recognised)));
			notes->Wrap(600);
			top->Add(notes, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
		}
	}

	wxBoxSizer *mode_row = new wxBoxSizer(wxHORIZONTAL);
	mode_row->Add(new wxStaticText(this, wxID_ANY, "Controller drives:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
	mode = new wxChoice(this, wxID_ANY);
	for (int m = 0; m < ABOX_CTRL_MODE_COUNT; m++)
		mode->Append(wxString::FromUTF8(abox_controls_mode_label(m)));
	mode->SetToolTip("Most Archimedes games use the keyboard. Pick a joystick interface only for games "
			 "that support it (their instructions say which).");
	mode_row->Add(mode, 1);
	top->Add(mode_row, 0, wxEXPAND | wxLEFT | wxRIGHT, 8);

	wxScrolledWindow *scroll = new wxScrolledWindow(this, wxID_ANY);
	wxFlexGridSizer *grid = new wxFlexGridSizer(2, 4, 8);
	grid->AddGrowableCol(1);
	wxArrayString choices = ActionChoices();
	for (int b = 0; b < ABOX_PAD_COUNT; b++)
	{
		actions[b] = NULL;
		if (abox_pad_button_reserved(b))
			continue;
		grid->Add(new wxStaticText(scroll, wxID_ANY, wxString::FromUTF8(abox_pad_button_label(b))), 0, wxALIGN_CENTER_VERTICAL);
		actions[b] = new wxComboBox(scroll, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, choices, wxCB_DROPDOWN);
		actions[b]->SetToolTip("Pick from the list or type any key name (e.g. Q, F5, Space).");
		grid->Add(actions[b], 1, wxEXPAND);
	}
	grid->Add(new wxStaticText(scroll, wxID_ANY, "Stick that moves the mouse"), 0, wxALIGN_CENTER_VERTICAL);
	mouse_stick = new wxChoice(scroll, wxID_ANY);
	mouse_stick->Append("Right stick (left stick works like the d-pad)");
	mouse_stick->Append("Left stick (right stick works like the d-pad)");
	mouse_stick->Append("Neither");
	grid->Add(mouse_stick, 0, wxEXPAND);
	grid->Add(new wxStaticText(scroll, wxID_ANY, "How the stick moves the mouse"), 0, wxALIGN_CENTER_VERTICAL);
	mouse_style = new wxChoice(scroll, wxID_ANY);
	mouse_style->Append("Pointer: moves the pointer (desktop, menus, most games)");
	mouse_style->Append("Steering: springs back to the middle (games flown or driven with the mouse)");
	grid->Add(mouse_style, 0, wxEXPAND);
	grid->Add(new wxStaticText(scroll, wxID_ANY, "Mouse speed (1-10)"), 0, wxALIGN_CENTER_VERTICAL);
	mouse_speed = new wxSpinCtrl(scroll, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 10, 5);
	grid->Add(mouse_speed, 0);
	wxBoxSizer *scroll_sizer = new wxBoxSizer(wxVERTICAL);
	scroll_sizer->Add(grid, 1, wxEXPAND | wxALL, 8);
	scroll->SetSizer(scroll_sizer);
	scroll->SetScrollRate(0, 10);
	top->Add(scroll, 1, wxEXPAND | wxTOP, 4);

	top->Add(new wxStaticText(this, wxID_ANY,
		"Always available: Guide/PS/Home button = menu, Select (tap) = on-screen keyboard,\n"
		"Select + X = fullscreen on/off, Select + Y = menu, hold Select + Start = quit.\n"
		"Archimedes mouse buttons: Select (left), Menu (middle), Adjust (right)."), 0, wxALL, 8);

	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	if (!game_id.empty())
		buttons->Add(new wxButton(this, ID_SAVE_GAME, "Save for this game"), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_SAVE_DEFAULT, "Save as default for all games"), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_RESTORE, "Standard layout"), 0, wxRIGHT, 6);
	if (!game_id.empty())
		buttons->Add(new wxButton(this, ID_SHARE, "Share this layout..."), 0, wxRIGHT, 6);
	buttons->AddStretchSpacer();
	buttons->Add(new wxButton(this, wxID_CANCEL, "Close"), 0);
	top->Add(buttons, 0, wxEXPAND | wxALL, 8);
	SetSizer(top);

	Fill(c);
	mode->Bind(wxEVT_CHOICE, &ControlsDialog::OnMode, this);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSaveGame, this, ID_SAVE_GAME);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSaveDefault, this, ID_SAVE_DEFAULT);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnRestore, this, ID_RESTORE);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnUseDatabase, this, ID_USE_DB);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnShare, this, ID_SHARE);
	if (game_choice)
		game_choice->Bind(wxEVT_CHOICE, &ControlsDialog::OnGameChoice, this);
	CentreOnParent();
}

void ControlsDialog::Fill(const abox_controls_t &c)
{
	mode->SetSelection(c.mode);
	for (int b = 0; b < ABOX_PAD_COUNT; b++)
		if (actions[b])
			actions[b]->SetValue(c.action[b][0] ? wxString::FromUTF8(c.action[b]) : wxString("none"));
	mouse_speed->SetValue(c.mouse_speed);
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
		wxString v = actions[b]->GetValue().Trim().Trim(false);
		if (v.Lower() == "none")
			v.clear();
		snprintf(c.action[b], sizeof(c.action[b]), "%s", (const char *)v.utf8_str());
	}
	c.mouse_speed = mouse_speed->GetValue();
	c.mouse_stick = mouse_stick->GetSelection() < 0 ? 0 : mouse_stick->GetSelection();
	c.mouse_style = mouse_style->GetSelection() == 1 ? ABOX_MOUSE_STYLE_STEER : ABOX_MOUSE_STYLE_POINTER;
}

void ControlsDialog::OnMode(wxCommandEvent &event)
{
	abox_controls_t c;
	abox_controls_defaults(&c, mode->GetSelection());
	c.mouse_speed = mouse_speed->GetValue();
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
	wxCheckBox *understood, *auto_share = NULL;
	wxButton *share;
	wxString title;
	std::string pretty, compact, file_id;
};

enum { ID_SHARE_SEND = wxID_HIGHEST + 350, ID_SHARE_SAVE };

ShareDialog::ShareDialog(wxWindow *parent, const wxString &title_, const char *pretty_, const char *compact_,
			 const char *file_id_)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " - Share a controller layout"), wxDefaultPosition,
		   wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
	  title(title_), pretty(pretty_), compact(compact_), file_id(file_id_)
{
	bool relay = abox_settings.share_url[0] && abox_net_available();
	wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
	wxStaticText *head = new wxStaticText(this, wxID_ANY, "Controls settings only");
	wxFont f = head->GetFont();
	f.MakeBold();
	f.SetPointSize(f.GetPointSize() + 2);
	head->SetFont(f);
	top->Add(head, 0, wxLEFT | wxRIGHT | wxTOP, 10);

	wxStaticText *info = new wxStaticText(this, wxID_ANY,
		"This shares ONLY the game's name and which controller buttons press which keys, exactly as shown "
		"below. Nothing about you, your PC, your location or your copy of the game is sent.\n\n"
		"Shared layouts are checked and reviewed, then published openly in the Archimedes game database "
		"(public domain, CC0). They are provided as is, without warranty: sharing and using them is at your "
		"own risk.");
	info->Wrap(FromDIP(460));
	top->Add(info, 0, wxALL, 10);

	wxTextCtrl *preview = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(pretty.c_str()), wxDefaultPosition,
					     FromDIP(wxSize(460, 220)), wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
	preview->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
	top->Add(preview, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);

	understood = new wxCheckBox(this, wxID_ANY,
		"I understand: only these controls settings are shared, publicly, and they're used at everyone's own risk.");
	top->Add(understood, 0, wxALL, 10);
	if (relay)
	{
		auto_share = new wxCheckBox(this, wxID_ANY,
			"Share automatically whenever I save a game's layout (only these settings)");
		auto_share->SetValue(abox_settings.share_auto != 0);
		top->Add(auto_share, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
	}
	else
	{
		wxStaticText *how = new wxStaticText(this, wxID_ANY,
			"Sharing opens the form on GitHub in your browser with this layout filled in. "
			"Posting it needs a free GitHub account, and shows your GitHub name.");
		how->Wrap(FromDIP(460));
		top->Add(how, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
	}

	wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
	share = new wxButton(this, ID_SHARE_SEND, relay ? "Share" : "Open the GitHub form");
	share->Disable();
	buttons->Add(share, 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, ID_SHARE_SAVE, "Save to a file..."), 0, wxRIGHT, 6);
	buttons->Add(new wxButton(this, wxID_CANCEL, "Cancel"), 0);
	top->Add(buttons, 0, wxALIGN_RIGHT | wxALL, 10);
	SetSizerAndFit(top);
	CentreOnParent();

	understood->Bind(wxEVT_CHECKBOX, &ShareDialog::OnUnderstood, this);
	Bind(wxEVT_BUTTON, &ShareDialog::OnShare, this, ID_SHARE_SEND);
	Bind(wxEVT_BUTTON, &ShareDialog::OnSave, this, ID_SHARE_SAVE);
}

void ShareDialog::OnUnderstood(wxCommandEvent &event)
{
	share->Enable(understood->GetValue());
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
			wxMessageBox("Thanks! The layout has been sent for review. Once it's approved, everyone gets it "
				     "with the next database update.", wxString::FromUTF8(ABOX_NAME), wxOK | wxICON_INFORMATION, this);
			EndModal(wxID_OK);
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
		else if (wxMessageBox("Couldn't reach the sharing service. Open the GitHub form in your browser instead?",
				      wxString::FromUTF8(ABOX_NAME), wxYES_NO | wxICON_QUESTION, this) != wxYES)
			return;
	}
	std::string url = std::string(ABOX_SHARE_FORM_URL) + "&title=" +
			  url_encode((std::string("Layout: ") + (const char *)title.utf8_str()).c_str()) +
			  "&layout=" + url_encode(pretty.c_str());
	if (!wxLaunchDefaultBrowser(wxString::FromUTF8(url.c_str())))
		AboxShowError("Couldn't open your web browser.", this);
	else
		EndModal(wxID_OK);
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
		wxMessageBox(wxString::Format("Saved to:\n%s\n\nIt contains only the game's name and its controls.",
			     wxString(path)), wxString::FromUTF8(ABOX_NAME), wxOK | wxICON_INFORMATION, this);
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
		EndModal(wxID_OK);
	}
}

void ControlsDialog::OnSaveDefault(wxCommandEvent &event)
{
	abox_controls_t c;
	Read(c);
	if (abox_controls_save(&c, NULL))
		AboxShowError("Couldn't save the controller layout. Check the user folder isn't read-only.", this);
	else
		EndModal(wxID_OK);
}

void ShowControlsDialog(wxWindow *parent, const wxString &game_name, const char *game_id, const wxString &game_path)
{
	ControlsDialog dlg(parent, game_name, game_id, game_path);
	dlg.ShowModal();
}
