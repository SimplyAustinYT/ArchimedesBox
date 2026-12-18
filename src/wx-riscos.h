/*Archimedes' Box - RISC OS 3 look for the program's own windows.

  Windows have no system frame: a RISC OS title bar (back, close, cream
  title, toggle size) moves them, and an adjust-size icon in the corner
  resizes them. Text is drawn with the RISC OS system font, read from the
  player's installed ROM (a built-in pixel font until a ROM is added).

  Licensed under GPL v2.0, see COPYING.*/
#ifndef WX_RISCOS_H
#define WX_RISCOS_H

#include <wx/wx.h>
#include <wx/vlbox.h>
#include <functional>
#include <vector>

namespace AboxRo
{
	extern const wxColour white, grey1, grey2, grey3, grey4, grey5, black, cream, green, red;

	/*The pixel size of the font and icons (1, or 2 on very high resolution screens)*/
	int Scale();
	/*Reloads the system font (after a ROM is added)*/
	void ReloadFont();
	int CharWidth();
	int LineHeight();
	int TextWidth(const wxString &text);
	void DrawText(wxDC &dc, int x, int y, const wxString &text, const wxColour &colour);
	/*Lines of text no wider than width (breaks at spaces and newlines)*/
	wxArrayString Wrap(const wxString &text, int width);
	void DrawAcorn(wxDC &dc, int x, int y, int pixel);
	/*A desktop sprite by name, height in screen pixels*/
	int SpriteWidth(const char *name, int height);
	void DrawSprite(wxDC &dc, const char *name, int x, int y, int height);
	/*RISC OS 3 bevelled box: raised (buttons) or sunk (fields)*/
	void DrawBevel(wxDC &dc, const wxRect &r, const wxColour &fill, bool raised);
}

/*Title bar: drag to move, double-click or toggle icon to maximise, back to
  minimise, close to close the window*/
/*A RISC OS 3.11 desktop sprite (the icon bar acorn is "switcher"),
  height in desktop pixels before scaling*/
class AboxRoLogo : public wxWindow
{
public:
	AboxRoLogo(wxWindow *parent, const char *sprite, int height);
protected:
	wxSize DoGetBestSize() const override;
private:
	const char *sprite;
	int height;
};

/*A game's picture (any image file) in a sunken frame, kept 4:3; the icon
  bar acorn when there's none*/
class AboxRoPicture : public wxWindow
{
public:
	AboxRoPicture(wxWindow *parent);
	void SetPicture(const wxString &path); /*"" or a missing file: the start-up box*/
	/*The two lines under the name in the start-up box shown when there's
	  no picture ("No picture of this game yet", "Play it to take one...")*/
	void SetEmptyText(const wxString &line1, const wxString &line2);
	/*false: takes the height it's given (the picture stays 4:3 inside it)
	  rather than asking to be as tall as 4:3 of its width*/
	void SetKeepShape(bool keep) { keep_shape = keep; }
protected:
	wxSize DoGetBestSize() const override;
private:
	wxImage image;
	bool keep_shape = true;
	wxString shown, empty_line1 = "No picture of this game yet", empty_line2 = "Play it to take one . . .";
	wxBitmap scaled;
	wxSize scaled_for;
};

class AboxRoTitleBar : public wxWindow
{
public:
	AboxRoTitleBar(wxWindow *parent, const wxString &title);
	void SetTitle(const wxString &title) { this->title = title; Refresh(); }
private:
	void OnPaint(wxPaintEvent &event);
	void OnDown(wxMouseEvent &event);
	void OnUp(wxMouseEvent &event);
	void OnMove(wxMouseEvent &event);
	void OnDouble(wxMouseEvent &event);
	int ToolAt(int x) const; /*0 back, 1 close, 2 toggle, -1 title*/
	wxSize DoGetBestSize() const override;
	wxString title;
	bool dragging = false;
	wxPoint drag_from;
};

/*Adjust-size icon for the bottom right corner*/
class AboxRoSizeIcon : public wxWindow
{
public:
	AboxRoSizeIcon(wxWindow *parent);
private:
	void OnPaint(wxPaintEvent &event);
	void OnDown(wxMouseEvent &event);
	void OnUp(wxMouseEvent &event);
	void OnMove(wxMouseEvent &event);
	wxSize DoGetBestSize() const override;
	bool dragging = false;
	wxPoint drag_from;
	wxSize size_from;
};

/*Action button (cream when it's the default)*/
class AboxRoButton : public wxControl
{
public:
	AboxRoButton(wxWindow *parent, wxWindowID id, const wxString &label, bool is_default = false);
	bool AcceptsFocus() const override { return true; }
	/*a RISC OS sprite drawn before the label ("small_dir", "!configure"...)*/
	AboxRoButton *SetSprite(const char *name) { sprite = name; InvalidateBestSize(); Refresh(); return this; }
private:
	void OnPaint(wxPaintEvent &event);
	void OnDown(wxMouseEvent &event);
	void OnUp(wxMouseEvent &event);
	void OnKey(wxKeyEvent &event);
	void Click();
	wxSize DoGetBestSize() const override;
	bool is_default, pressed = false;
	const char *sprite = nullptr;
	int SpriteSpace() const;
};

/*Option icon with a label*/
class AboxRoCheck : public wxControl
{
public:
	AboxRoCheck(wxWindow *parent, const wxString &label);
	bool GetValue() const { return value; }
	void SetValue(bool on) { value = on; Refresh(); }
	bool AcceptsFocus() const override { return true; }
private:
	void OnPaint(wxPaintEvent &event);
	void OnDown(wxMouseEvent &event);
	void OnKey(wxKeyEvent &event);
	void Toggle();
	wxSize DoGetBestSize() const override;
	bool value = false;
};

/*Display field with a pop-up menu of choices (like a RISC OS menu icon)*/
class AboxRoChoice : public wxControl
{
public:
	AboxRoChoice(wxWindow *parent, int min_chars = 16);
	void Append(const wxString &item) { items.Add(item); InvalidateBestSize(); Refresh(); }
	void Clear() { items.Clear(); sel = -1; Refresh(); }
	unsigned GetCount() const { return (unsigned)items.size(); }
	void SetString(unsigned n, const wxString &s) { if (n < items.size()) { items[n] = s; InvalidateBestSize(); Refresh(); } }
	/*An item may be "Group\tText": it is shown as Text, in a submenu
	  called Group*/
	wxString GetString(unsigned n) const
	{
		if (n >= items.size())
			return wxString();
		return items[n].Contains("\t") ? items[n].AfterFirst('\t') : items[n];
	}
	int GetSelection() const { return sel; }
	void SetSelection(int n) { sel = n; Refresh(); }
	bool AcceptsFocus() const override { return true; }
	/*The next (dir 1) or previous (-1) choice, as if picked from the menu;
	  wrap goes round from the last to the first (a controller's A)*/
	void Step(int dir, bool wrap);
private:
	void OnPaint(wxPaintEvent &event);
	void OnDown(wxMouseEvent &event);
	void OnKey(wxKeyEvent &event);
	void Pick(int n);
	void ShowMenu();
	wxSize DoGetBestSize() const override;
	wxArrayString items;
	int sel = -1, min_chars;
};

/*A writable field (RISC OS's writable icon) in the system font: white,
  sunk, with RISC OS's red caret; the hint in grey while it's empty.
  Sends wxEVT_TEXT when the text changes. Keys it doesn't use (Return,
  Up, Down...) go on to the window's own handlers.*/
class AboxRoTextField : public wxControl
{
public:
	AboxRoTextField(wxWindow *parent, int min_chars = 16);
	wxString GetValue() const { return text; }
	void SetValue(const wxString &t);
	void SetHint(const wxString &h) { hint = h; Refresh(); }
	bool AcceptsFocus() const override { return true; }
private:
	void OnPaint(wxPaintEvent &event);
	void OnKey(wxKeyEvent &event);
	void OnChar(wxKeyEvent &event);
	void Changed();
	wxSize DoGetBestSize() const override;
	wxString text, hint;
	size_t caret = 0;
	int min_chars;
};

/*Text in the system font, wrapped to the width it's given*/
class AboxRoLabel : public wxWindow
{
public:
	AboxRoLabel(wxWindow *parent, const wxString &text, bool grey = false);
	void SetLabel(const wxString &text) override;
	wxString GetLabel() const override { return text; }
	void Wrap(int) {} /*wraps itself*/
	/*text colour (instead of black or grey), and bold (drawn twice, a
	  pixel apart, as RISC OS does for the system font)*/
	void SetColour(const wxColour &c) { colour = c; has_colour = true; Refresh(); }
	void SetBold(bool b) { bold = b; Refresh(); }
private:
	void OnPaint(wxPaintEvent &event);
	void OnSize(wxSizeEvent &event);
	wxSize DoGetBestSize() const override;
	wxString text;
	bool grey;
	bool bold = false, has_colour = false;
	wxColour colour;
	int last_width = 0;
};

/*List of rows (text given by a function), green highlight on the selected
  row. Sends wxEVT_LISTBOX when the selection changes and
  wxEVT_LISTBOX_DCLICK on double-click or Return.*/
enum { AboxRoMarkNone = 0, AboxRoMarkGood, AboxRoMarkPartly, AboxRoMarkBad, AboxRoMarkUnknown };

class AboxRoList : public wxVListBox
{
public:
	AboxRoList(wxWindow *parent, std::function<wxString(size_t)> row_text);
	void SetRows(size_t count) { SetItemCount(count); Refresh(); }
	/*Rows with tab-separated columns: the first takes the room the others
	  (so many characters each) leave. colour gives each column's colour,
	  mark the mark before the last column's text (AboxRoMark*).*/
	void SetColumns(const std::vector<int> &widths) { columns = widths; Refresh(); }
	const std::vector<int> &Columns() const { return columns; }
	void SetRowStyle(std::function<wxColour(size_t, int)> row_colour, std::function<int(size_t)> row_mark)
	{
		colour = row_colour;
		mark = row_mark;
	}
	static void DrawColumns(wxDC &dc, const wxRect &rect, const wxString &text, const std::vector<int> &widths,
				std::function<wxColour(int)> colour, int mark, int media = -1);
	/*Little pictures before each row's name: what the game is kept on
	  (ABOX_MEDIA_... in the low byte, 255 for none) and how sure its
	  controls are (ABOX_PADSTATE_... + 1 in the next byte, 0 for none);
	  -1 for neither*/
	void SetRowMedia(std::function<int(size_t)> row_media) { media = row_media; Refresh(); }
	/*Draws a media picture (16x16 RISC OS pixels, so many screen pixels
	  each) with its top-left at x, y*/
	static void DrawMedia(wxDC &dc, int x, int y, int which);
	static void DrawPadState(wxDC &dc, int x, int y, int which);
	static int MediaWidth(); /*the picture and the gap after it*/
	/*Flat: rows on the window's grey with no border (a menu-like list,
	  such as the library's Show list). separator: a dotted line after
	  that row.*/
	void SetFlat(bool f);
	void SetSeparatorAfter(int row) { separator = row; RefreshAll(); }
private:
	bool flat = false;
	int separator = -1;
	std::vector<int> columns;
	std::function<wxColour(size_t, int)> colour;
	std::function<int(size_t)> mark;
	std::function<int(size_t)> media;
	void OnDrawItem(wxDC &dc, const wxRect &rect, size_t n) const override;
	void OnDrawBackground(wxDC &dc, const wxRect &rect, size_t n) const override;
	wxCoord OnMeasureItem(size_t n) const override;
	void OnKey(wxKeyEvent &event);
	std::function<wxString(size_t)> row_text;
};

/*Column headings for an AboxRoList, lined up with its columns*/
class AboxRoListHeader : public wxWindow
{
public:
	AboxRoListHeader(wxWindow *parent, AboxRoList *list, const wxString &text);
private:
	AboxRoList *list;
	wxString text;
};

/*The Archimedes' Box logo (the Stomachion), size x size*/
void AboxRoDrawLogo(wxWindowDC &dc, int x, int y, int size);

/*Puts content in a RISC OS window: the dialog gets no system frame, a
  title bar on top and the adjust-size icon in the corner. Returns the
  sizer to give the dialog.*/
wxSizer *AboxRoFrame(wxWindow *dlg, const wxString &title, wxSizer *content, bool resizable = true);
/*Window style for dialogs shown with AboxRoFrame*/
long AboxRoStyle();

/*A progress window in the RISC OS style: a line of text, a green bar
  (or a moving block when how far isn't known) and, if allowed, Cancel.
  Update returns false once Cancel has been pressed. It lets the window
  system run while it's shown, like wxProgressDialog.*/
class AboxRoProgress : public wxDialog
{
public:
	AboxRoProgress(wxWindow *parent, const wxString &title, const wxString &text, bool can_cancel);
	/*fraction 0-1, or -1 for "still working" (a moving block)*/
	bool Update(double fraction, const wxString &text = wxString());
	/*moves the "still working" block on and repaints, without running
	  other events (safe while the program is shutting something down)*/
	void Spin();
private:
	class AboxRoLabel *label;
	wxWindow *bar;
	double done = 0;
	int phase = 0;
	bool cancelled = false;
};

/*A RISC OS message box: text, then buttons (the first is the default).
  Returns the index of the button pressed, or -1 if closed. on_drop, if
  given, receives files dropped on the window; returning true closes it
  with result -2.*/
/*Closes the message window that's open (with this result), as when a guide
  asking for files gets them dropped on the window behind it instead*/
void AboxRoCloseMessage(int code);
/*End a modal window safely: right away when its own loop is the one
  running, else once the windows opened on top of it have closed (ending it
  from another loop trips wxWidgets' "Exit() on not running loop" check).
  Every EndModal in Archimedes' Box goes through this.*/
void AboxEndModal(wxDialog *dlg, int code);
void AboxStartModalTracking(void); /*called once the GUI is up*/
int AboxModalDepth(void); /*how many modal windows are open now*/
class wxEventLoopBase;
void AboxNoteLoopEnter(wxEventLoopBase *loop); /*from App::OnEventLoopEnter*/
int AboxRoMessage(wxWindow *parent, const wxString &title, const wxString &text,
		  const wxArrayString &buttons, std::function<bool(const wxArrayString &)> on_drop = nullptr,
		  const char *sprite = "!help");
/*A RISC OS error box ("error" sprite, one OK button)*/
void AboxRoError(wxWindow *parent, const wxString &text);
/*A question with Yes/No (or the given words): true for the first*/
bool AboxRoAsk(wxWindow *parent, const wxString &text, const wxString &yes = "Yes", const wxString &no = "No");

#endif
