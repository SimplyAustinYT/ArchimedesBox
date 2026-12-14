/*Archimedes' Box - controller layout editor

  Edits user/controls/<game id>.cfg (this game) or user/controls/default.cfg
  (every game without its own layout). The same choices can be made in
  game from the in-game menu (Guide button).

  Licensed under GPL v2.0, see COPYING.*/
#include <wx/wx.h>
#include <wx/spinctrl.h>
#include <wx/scrolwin.h>
#include "wx-controls.h"
#include "wx-launch.h"

extern "C"
{
	#include "abox.h"
}

class ControlsDialog : public wxDialog
{
public:
	ControlsDialog(wxWindow *parent, const wxString &game_name, const char *game_id);

private:
	void Fill(const abox_controls_t &c);
	void Read(abox_controls_t &c);
	void OnMode(wxCommandEvent &event);
	void OnSaveGame(wxCommandEvent &event);
	void OnSaveDefault(wxCommandEvent &event);
	void OnRestore(wxCommandEvent &event);

	std::string game_id;
	wxChoice *mode;
	wxComboBox *actions[ABOX_PAD_COUNT];
	wxSpinCtrl *mouse_speed;
};

enum { ID_SAVE_GAME = wxID_HIGHEST + 300, ID_SAVE_DEFAULT, ID_RESTORE };

static wxArrayString ActionChoices()
{
	static const char *const fixed[] = {
		"none", "Space", "Return", "Up", "Down", "Left", "Right", "Left Ctrl", "Left Shift", "Left Alt",
		"Right Ctrl", "Right Shift", "Escape", "Tab", "Backspace", "Delete", "Insert", "Home", "End",
		"PageUp", "PageDown",
		"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
		"Joy Up", "Joy Down", "Joy Left", "Joy Right", "Joy Fire 1", "Joy Fire 2", "Joy Fire 3",
		"Joy Fire 4", "Joy Fire 5", "Joy Fire 6", "Joy Fire 7", "Joy Fire 8",
		"Mouse Select", "Mouse Menu", "Mouse Adjust", NULL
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

ControlsDialog::ControlsDialog(wxWindow *parent, const wxString &game_name, const char *id)
	: wxDialog(parent, wxID_ANY, wxString::FromUTF8(ABOX_NAME " - Controls"), wxDefaultPosition,
		   wxSize(620, 640), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
	  game_id(id ? id : "")
{
	wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
	abox_controls_t c;
	bool own = abox_controls_load(&c, game_id.empty() ? NULL : game_id.c_str()) == 1;

	wxString heading = game_id.empty() ? wxString("Controller layout for all games")
		: wxString::Format("Controller layout for %s%s", game_name,
				   own ? " (its own layout)" : " (using the default layout)");
	top->Add(new wxStaticText(this, wxID_ANY, heading), 0, wxALL, 8);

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
	grid->Add(new wxStaticText(scroll, wxID_ANY, "Right stick"), 0, wxALIGN_CENTER_VERTICAL);
	grid->Add(new wxStaticText(scroll, wxID_ANY, "Moves the mouse"), 0, wxALIGN_CENTER_VERTICAL);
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
	buttons->Add(new wxButton(this, ID_RESTORE, "Restore defaults"), 0, wxRIGHT, 6);
	buttons->AddStretchSpacer();
	buttons->Add(new wxButton(this, wxID_CANCEL, "Close"), 0);
	top->Add(buttons, 0, wxEXPAND | wxALL, 8);
	SetSizer(top);

	Fill(c);
	mode->Bind(wxEVT_CHOICE, &ControlsDialog::OnMode, this);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSaveGame, this, ID_SAVE_GAME);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnSaveDefault, this, ID_SAVE_DEFAULT);
	Bind(wxEVT_BUTTON, &ControlsDialog::OnRestore, this, ID_RESTORE);
	CentreOnParent();
}

void ControlsDialog::Fill(const abox_controls_t &c)
{
	mode->SetSelection(c.mode);
	for (int b = 0; b < ABOX_PAD_COUNT; b++)
		if (actions[b])
			actions[b]->SetValue(c.action[b][0] ? wxString::FromUTF8(c.action[b]) : wxString("none"));
	mouse_speed->SetValue(c.mouse_speed);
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
}

void ControlsDialog::OnMode(wxCommandEvent &event)
{
	abox_controls_t c;
	abox_controls_defaults(&c, mode->GetSelection());
	c.mouse_speed = mouse_speed->GetValue();
	Fill(c);
}

void ControlsDialog::OnRestore(wxCommandEvent &event)
{
	abox_controls_t c;
	abox_controls_defaults(&c, ABOX_CTRL_KEYS);
	Fill(c);
}

void ControlsDialog::OnSaveGame(wxCommandEvent &event)
{
	abox_controls_t c;
	Read(c);
	if (abox_controls_save(&c, game_id.c_str()))
		AboxShowError("Couldn't save the controller layout. Check the user folder isn't read-only.", this);
	else
		EndModal(wxID_OK);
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

void ShowControlsDialog(wxWindow *parent, const wxString &game_name, const char *game_id)
{
	ControlsDialog dlg(parent, game_name, game_id);
	dlg.ShowModal();
}
