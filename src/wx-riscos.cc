/*Archimedes' Box - RISC OS 3 look for the program's own windows.
  See wx-riscos.h. Licensed under GPL v2.0, see COPYING.*/
#include "wx-riscos.h"
#include "abox_media_icons.h"
#include <wx/display.h>
#include <wx/dcgraph.h>
#include <wx/dcbuffer.h>
#include <wx/dnd.h>
#include <wx/clipbrd.h>
#include <cstring>
extern "C" void rpclog(const char *format, ...);
#include <map>
#include <wx/evtloop.h>
#include <wx/modalhook.h>
#include <wx/log.h>
#include <wx/filefn.h>
#include <string>
#include <vector>
extern "C"
{
	#include "abox.h"
}

extern "C"
{
	#include "abox.h"
	#include "arc.h"
	#include "abox_font.h"
#include "abox_ro_font.h"
#include "abox_ro_sprites.h"
#include "abox_box_sprites.h"
}

namespace AboxRo
{
	const wxColour white(0xff, 0xff, 0xff), grey1(0xdd, 0xdd, 0xdd), grey2(0xbb, 0xbb, 0xbb),
		grey3(0x99, 0x99, 0x99), grey4(0x77, 0x77, 0x77), grey5(0x55, 0x55, 0x55),
		black(0, 0, 0), cream(0xee, 0xee, 0xbb), green(0x00, 0xcc, 0x00),
		red(0xdd, 0x00, 0x00); /*the desktop's red (Wimp colour 11)*/

	static uint8_t sysfont[96][8];
	static int font_state; /*0 not looked for, 1 from the ROM, -1 built-in*/

	static void FindFont()
	{
		static const char *const sets[] = { "riscos311", "riscos200", "arthur120" };
		if (font_state)
			return;
		/*No ROM yet: RISC OS's own system font (from RISC OS Open's sources),
		  so the windows look the same before and after a ROM is added*/
		memset(sysfont, 0, sizeof(sysfont));
		memcpy(sysfont, abox_ro_font, sizeof(abox_ro_font));
		font_state = 1;
		for (const char *set : sets)
		{
			static uint8_t rom[96][8];
			if (abox_rom_load_system_font(exname, set, rom) == 0)
			{
				memcpy(sysfont, rom, sizeof(sysfont));
				break;
			}
		}
	}

	void ReloadFont() { font_state = 0; FindFont(); }

	int Scale()
	{
		int h = 1080;
		if (abox_settings.ui_scale >= 1 && abox_settings.ui_scale <= 4)
			return abox_settings.ui_scale;
		if (wxDisplay::GetCount() > 0)
			h = wxDisplay(0u).GetGeometry().GetHeight();
		return h >= 2000 ? 2 : 1;
	}

	int CharWidth() { return 8 * Scale(); }
	int LineHeight() { return 18 * Scale(); }
	int TextWidth(const wxString &text) { return (int)text.length() * CharWidth(); }

	/*Characters outside ASCII that the windows use, drawn in the system
	  font's style (8x8, bit 7 leftmost)*/
	static const uint8_t *ExtraGlyph(int ch)
	{
		static const struct { int ch; uint8_t rows[8]; } extras[] = {
			{ 0x00b7, { 0x00, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00, 0x00 } }, /*middle dot*/
			{ 0x2013, { 0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00 } }, /*en dash*/
			{ 0x2014, { 0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00 } }, /*em dash*/
			{ 0x2605, { 0x10, 0x10, 0xfe, 0x7c, 0x38, 0x6c, 0x44, 0x00 } }, /*star*/
			{ 0x25cf, { 0x00, 0x00, 0x3c, 0x7e, 0x7e, 0x3c, 0x00, 0x00 } }, /*black circle*/
			{ 0x25d0, { 0x00, 0x00, 0x3c, 0x72, 0x72, 0x3c, 0x00, 0x00 } }, /*circle, left half black*/
			{ 0x2715, { 0x00, 0x00, 0x66, 0x18, 0x18, 0x66, 0x00, 0x00 } }, /*cross*/
			{ 0x25b6, { 0x40, 0x70, 0x7c, 0x7f, 0x7c, 0x70, 0x40, 0x00 } }, /*right-pointing triangle*/
			{ 0x2026, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xdb, 0x00 } }, /*ellipsis*/
		};
		for (const auto &e : extras)
			if (e.ch == ch)
				return e.rows;
		return NULL;
	}

	void DrawText(wxDC &dc, int x, int y, const wxString &text, const wxColour &colour)
	{
		int p = Scale();
		FindFont();
		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(colour));
		y += p; /*centre the 16-pixel glyphs in the 18-pixel line*/
		for (size_t i = 0; i < text.length(); i++, x += 8 * p)
		{
			int ch = (int)text[i].GetValue();
			if (ch == 0x2019 || ch == 0x2018)
				ch = '\'';
			if (const uint8_t *extra = ch > 126 ? ExtraGlyph(ch) : NULL)
			{
				for (int row = 0; row < 8; row++)
					for (int col = 0; col < 8; col++)
						if (extra[row] & (0x80 >> col))
							dc.DrawRectangle(x + col * p, y + row * 2 * p, p, 2 * p);
				continue;
			}
			if (ch < 32 || ch > 126)
				ch = '?';
			if (font_state == 1)
			{
				for (int row = 0; row < 8; row++)
				{
					int bits = sysfont[ch - 32][row], col = 0;
					while (col < 8)
					{
						if (!(bits & (0x80 >> col)))
						{
							col++;
							continue;
						}
						int run = col;
						while (run < 8 && (bits & (0x80 >> run)))
							run++;
						dc.DrawRectangle(x + col * p, y + row * 2 * p, (run - col) * p, 2 * p);
						col = run;
					}
				}
			}
			else
			{
				for (int row = 0; row < ABOX_FONT_H; row++)
				{
					int bits = abox_font[ch - 32][row];
					for (int col = 0; col < ABOX_FONT_W; col++)
						if (bits & (1 << (ABOX_FONT_W - 1 - col)))
							dc.DrawRectangle(x + col * p, y + (row + 2) * p, p, p);
				}
			}
		}
	}

	wxArrayString Wrap(const wxString &text, int width)
	{
		wxArrayString lines;
		int max_chars = width / CharWidth();
		if (max_chars < 8)
			max_chars = 8;
		wxArrayString paras = wxSplit(text, '\n', 0);
		for (const wxString &para : paras)
		{
			wxString rest = para;
			if (rest.empty())
			{
				lines.Add("");
				continue;
			}
			while ((int)rest.length() > max_chars)
			{
				int cut = rest.Left(max_chars + 1).Find(' ', true);
				if (cut <= 0)
					cut = max_chars;
				lines.Add(rest.Left(cut));
				rest = rest.Mid(cut).Trim(false);
			}
			lines.Add(rest);
		}
		while (!lines.empty() && lines.Last().empty())
			lines.RemoveAt(lines.size() - 1);
		return lines;
	}

	/*The RISC OS desktop's 16 Wimp colours*/
	const unsigned char wimp_rgb[16][3] = {
		{0xff,0xff,0xff},{0xdd,0xdd,0xdd},{0xbb,0xbb,0xbb},{0x99,0x99,0x99},
		{0x77,0x77,0x77},{0x55,0x55,0x55},{0x33,0x33,0x33},{0x00,0x00,0x00},
		{0x00,0x44,0x99},{0xee,0xee,0x00},{0x00,0xcc,0x00},{0xdd,0x00,0x00},
		{0xee,0xee,0xbb},{0x55,0x88,0x00},{0xff,0xbb,0x00},{0x00,0xbb,0xff},
	};

	const abox_ro_sprite *FindSprite(const char *name)
	{
		for (const abox_ro_sprite &sp : abox_ro_sprites)
			if (!strcmp(sp.name, name))
				return &sp;
		for (const abox_ro_sprite &sp : abox_box_sprites)
			if (!strcmp(sp.name, name))
				return &sp;
		return nullptr;
	}

	/*A RISC OS 3.11 sprite as a picture: natural size is its desktop size
	  (mode 12 pixels are twice as tall as wide). height scales it; whole
	  multiples stay crisp, other sizes are smoothed. Cached.*/
	const wxBitmap &SpriteBitmap(const char *name, int height)
	{
		static std::map<std::pair<std::string, int>, wxBitmap> cache;
		static const wxBitmap none;
		const abox_ro_sprite *sp = FindSprite(name);
		if (!sp)
			return none;
		int nw = sp->w * sp->xmul, nh = sp->h * sp->ymul;
		if (height < 4)
			height = 4;
		auto key = std::make_pair(std::string(name), height);
		auto hit = cache.find(key);
		if (hit != cache.end())
			return hit->second;
		wxImage img(nw, nh);
		img.InitAlpha();
		for (int y = 0; y < nh; y++)
			for (int x = 0; x < nw; x++)
			{
				char c = sp->rows[y / sp->ymul][x / sp->xmul];
				int v = c >= 'a' ? c - 'a' + 10 : c - '0';
				if (c == '.')
				{
					img.SetRGB(x, y, 0, 0, 0);
					img.SetAlpha(x, y, 0);
				}
				else if (c >= 'A' && c <= 'Z')
				{
					/*a sprite's own colours (the Archimedes logo)*/
					static const struct { char c; unsigned char r, g, b; } own[] = {
						{ 'B', 0, 155, 222 }, { 'W', 255, 255, 255 }, { 'R', 246, 85, 75 }, { 'Y', 243, 205, 46 },
						{ 'C', 236, 226, 200 }, { 'K', 24, 24, 24 }, { 'O', 214, 52, 36 }, { 'S', 96, 96, 96 },
						{ 'L', 196, 196, 196 }, { 'G', 40, 190, 60 },
						{ 'E', 0, 228, 0 }, { 'M', 0, 153, 0 }, { 'D', 0, 76, 0 } };
					for (const auto &o : own)
						if (o.c == c)
							img.SetRGB(x, y, o.r, o.g, o.b);
					img.SetAlpha(x, y, 255);
				}
				else
				{
					img.SetRGB(x, y, wimp_rgb[v][0], wimp_rgb[v][1], wimp_rgb[v][2]);
					img.SetAlpha(x, y, 255);
				}
			}
		int width = (height * nw + nh / 2) / nh;
		img.Rescale(width, height, (height % nh == 0) ? wxIMAGE_QUALITY_NEAREST : wxIMAGE_QUALITY_HIGH);
		return cache.emplace(key, wxBitmap(img)).first->second;
	}

	int SpriteWidth(const char *name, int height)
	{
		const abox_ro_sprite *sp = FindSprite(name);
		if (!sp)
			return 0;
		int nw = sp->w * sp->xmul, nh = sp->h * sp->ymul;
		return (height * nw + nh / 2) / nh;
	}

	void DrawSprite(wxDC &dc, const char *name, int x, int y, int height)
	{
		const wxBitmap &bm = SpriteBitmap(name, height);
		if (bm.IsOk())
			dc.DrawBitmap(bm, x, y, true);
	}

	/*The icon bar acorn (the Task Manager's sprite)*/
	int AcornWidth(int height) { return SpriteWidth("switcher", height); }
	void DrawAcorn(wxDC &dc, int x, int y, int height) { DrawSprite(dc, "switcher", x, y, height); }

	void DrawBevel(wxDC &dc, const wxRect &r, const wxColour &fill, bool raised)
	{
		int p = Scale(), b = 2 * p;
		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(black));
		dc.DrawRectangle(r);
		wxRect in = wxRect(r).Deflate(p);
		dc.SetBrush(wxBrush(raised ? white : grey4));
		dc.DrawRectangle(in);
		dc.SetBrush(wxBrush(raised ? grey4 : white));
		dc.DrawRectangle(in.x + b, in.y + b, in.width - b, in.height - b);
		dc.SetBrush(wxBrush(fill));
		dc.DrawRectangle(wxRect(in).Deflate(b));
	}
}

using namespace AboxRo;

/* ------------------------------------------------------------------ logo */

AboxRoLogo::AboxRoLogo(wxWindow *parent, const char *sprite, int height)
	: wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE), sprite(sprite), height(height)
{
	SetBackgroundColour(parent->GetBackgroundColour());
	Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
		wxPaintDC dc(this);
		wxSize sz = GetClientSize();
		int ah = this->height * Scale();
		if (ah > sz.y)
			ah = sz.y;
		DrawSprite(dc, this->sprite, (sz.x - SpriteWidth(this->sprite, ah)) / 2, (sz.y - ah) / 2, ah);
	});
}

wxSize AboxRoLogo::DoGetBestSize() const
{
	int ah = height * Scale();
	return wxSize(SpriteWidth(sprite, ah), ah);
}

/* --------------------------------------------------------------- picture */

/*The Archimedes' Box logo: Archimedes' Stomachion ("Archimedes' box"), the
  14 historical pieces on a 12x12 grid, turned a quarter clockwise, as in
  assets/archimedesbox-icon.svg (made by tools/make_icon.py)*/
static const struct { int n; int pt[5][2]; unsigned colour; } logo_pieces[] = {
	{ 3, { { 12, 0 }, { 10, 2 }, { 12, 12 } }, 0xC8553D },
	{ 3, { { 10, 2 }, { 8, 4 }, { 12, 12 } }, 0xF2A541 },
	{ 3, { { 12, 0 }, { 6, 0 }, { 8, 4 } }, 0x5B8E7D },
	{ 3, { { 6, 0 }, { 6, 6 }, { 8, 4 } }, 0xE8D5B5 },
	{ 4, { { 6, 0 }, { 3, 6 }, { 4, 8 }, { 6, 6 } }, 0x2E5266 },
	{ 4, { { 6, 0 }, { 0, 0 }, { 0, 4 }, { 3, 6 } }, 0xD98E04 },
	{ 3, { { 0, 4 }, { 0, 6 }, { 3, 6 } }, 0x8C4A2F },
	{ 3, { { 3, 6 }, { 0, 6 }, { 0, 12 } }, 0xF4E1C1 },
	{ 3, { { 3, 6 }, { 0, 12 }, { 4, 8 } }, 0x3F7CAC },
	{ 3, { { 4, 8 }, { 0, 12 }, { 6, 12 } }, 0xB5651D },
	{ 3, { { 6, 6 }, { 4, 8 }, { 6, 12 } }, 0xE9C46A },
	{ 5, { { 9, 12 }, { 9, 6 }, { 8, 4 }, { 6, 6 }, { 6, 12 } }, 0x6E9887 },
	{ 3, { { 9, 6 }, { 9, 12 }, { 10, 8 } }, 0xE07A5F },
	{ 3, { { 10, 8 }, { 9, 12 }, { 12, 12 } }, 0x264653 },
};

/*Draws the logo in a size x size square at (x, y)*/
void AboxRoDrawLogo(wxWindowDC &dc, int x, int y, int size)
{
	wxGCDC gc(dc);
	for (const auto &piece : logo_pieces)
	{
		wxPoint pts[5];
		for (int k = 0; k < piece.n; k++)
			pts[k] = wxPoint(x + piece.pt[k][0] * size / 12, y + piece.pt[k][1] * size / 12);
		gc.SetBrush(wxBrush(wxColour((piece.colour >> 16) & 255, (piece.colour >> 8) & 255, piece.colour & 255)));
		gc.SetPen(wxPen(wxColour(0x1B, 0x24, 0x30), size >= 48 ? 2 : 1));
		gc.DrawPolygon(piece.n, pts);
	}
}

AboxRoPicture::AboxRoPicture(wxWindow *parent)
	: wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
{
	SetBackgroundColour(parent->GetBackgroundColour());
	/*as tall as a 4:3 picture of its width (plus the frame)*/
	Bind(wxEVT_SIZE, [this](wxSizeEvent &e) {
		int want = (e.GetSize().x - 4 * Scale()) * 3 / 4 + 4 * Scale();
		if (keep_shape && want > 0 && GetMinSize().y != want)
		{
			SetMinSize(wxSize(-1, want));
			CallAfter([this]() { if (GetParent()) GetParent()->Layout(); });
		}
		e.Skip();
	});
	Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
		wxPaintDC dc(this);
		wxSize sz = GetClientSize();
		int p = Scale();
		dc.SetBackground(wxBrush(GetBackgroundColour()));
		dc.Clear();
		/*the biggest 4:3 box that fits, in a sunken frame, at the top*/
		int w = sz.x - 4 * p, h = w * 3 / 4;
		if (h > sz.y - 4 * p)
		{
			h = sz.y - 4 * p;
			w = h * 4 / 3;
		}
		if (w < 8 || h < 8)
			return;
		wxRect frame((sz.x - w) / 2 - 2 * p, 0, w + 4 * p, h + 4 * p);
		if (!image.IsOk())
		{
			/*No picture yet: a box like RISC OS 3's start-up one ("RISC OS 3,
			  Initialising..."), with the program's logo and name in it*/
			DrawBevel(dc, frame, grey5, false);
			int bw = frame.width * 62 / 100, bh = frame.height * 62 / 100;
			wxRect box(frame.x + (frame.width - bw) / 2, frame.y + (frame.height - bh) / 2, bw, bh);
			int shadow = 4 * p;
			dc.SetPen(*wxTRANSPARENT_PEN);
			dc.SetBrush(wxBrush(black));
			dc.DrawRectangle(box.x + shadow, box.y + shadow, box.width, box.height);
			dc.SetBrush(wxBrush(grey1));
			dc.SetPen(wxPen(black, p));
			dc.DrawRectangle(box);
			int logo = bh * 30 / 100;
			int y = box.y + bh * 9 / 100;
			AboxRoDrawLogo(dc, box.x + (bw - logo) / 2, y, logo);
			y += logo + bh * 5 / 100;
			auto centred = [&](const wxString &text, int px, bool bold) {
				wxFont f(wxFontInfo(wxSize(0, px)).Family(wxFONTFAMILY_ROMAN).FaceName("Times New Roman").Bold(bold));
				dc.SetFont(f);
				dc.SetTextForeground(black);
				wxSize ts = dc.GetTextExtent(text);
				dc.DrawText(text, box.x + (bw - ts.x) / 2, y);
				y += ts.y;
			};
			centred(wxString::FromUTF8("Archimedes\u2019 Box"), bh * 15 / 100, false);
			centred(empty_line1, bh * 8 / 100, false);
			y += bh * 7 / 100;
			centred(empty_line2, bh * 7 / 100, true);
			return;
		}
		DrawBevel(dc, frame, black, false);
		if (!scaled.IsOk() || scaled_for != wxSize(w, h))
		{
			scaled = wxBitmap(image.Scale(w, h, wxIMAGE_QUALITY_BOX_AVERAGE));
			scaled_for = wxSize(w, h);
		}
		dc.DrawBitmap(scaled, frame.x + 2 * p, frame.y + 2 * p);
	});
}

void AboxRoPicture::SetEmptyText(const wxString &line1, const wxString &line2)
{
	if (line1 == empty_line1 && line2 == empty_line2)
		return;
	empty_line1 = line1;
	empty_line2 = line2;
	Refresh();
}

void AboxRoPicture::SetPicture(const wxString &path)
{
	if (path == shown)
		return;
	shown = path;
	image = wxImage();
	scaled = wxBitmap();
	if (!path.empty() && wxFileExists(path))
	{
		wxLogNull quiet;
		image.LoadFile(path, wxBITMAP_TYPE_BMP);
	}
	Refresh();
}

wxSize AboxRoPicture::DoGetBestSize() const
{
	return wxSize(160 * Scale(), 120 * Scale());
}

/* ------------------------------------------------------------- title bar */

AboxRoTitleBar::AboxRoTitleBar(wxWindow *parent, const wxString &title)
	: wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE), title(title)
{
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	Bind(wxEVT_PAINT, &AboxRoTitleBar::OnPaint, this);
	Bind(wxEVT_LEFT_DOWN, &AboxRoTitleBar::OnDown, this);
	Bind(wxEVT_LEFT_UP, &AboxRoTitleBar::OnUp, this);
	Bind(wxEVT_MOTION, &AboxRoTitleBar::OnMove, this);
	Bind(wxEVT_LEFT_DCLICK, &AboxRoTitleBar::OnDouble, this);
	Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) { dragging = false; });
}

wxSize AboxRoTitleBar::DoGetBestSize() const
{
	return wxSize(200, 32 * Scale() + 2);
}

int AboxRoTitleBar::ToolAt(int x) const
{
	int tool = GetClientSize().y;
	if (x < tool)
		return 1;
	if (x >= GetClientSize().x - tool)
		return 2;
	return -1;
}

void AboxRoTitleBar::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	wxSize sz = GetClientSize();
	int h = sz.y, tool = h, p = Scale(), w = sz.x;

	dc.SetPen(*wxTRANSPARENT_PEN);
	dc.SetBrush(wxBrush(black));
	dc.DrawRectangle(0, 0, w, h);
	/*close on the left, toggle size on the right, the title in cream
	  between (the window with the input focus, as on RISC OS)*/
	auto tool_box = [&](int x) { dc.SetBrush(wxBrush(cream)); dc.DrawRectangle(x + p, p, tool - 2 * p, h - 2 * p); };
	tool_box(0);
	tool_box(w - tool);
	/*close: a cross*/
	dc.SetBrush(wxBrush(black));
	for (int k = 0; k < tool / 3; k += p)
	{
		dc.DrawRectangle(tool / 3 + k, h / 3 + k, p, p);
		dc.DrawRectangle(tool / 3 + tool / 3 - k - p, h / 3 + k, p, p);
	}
	/*toggle size: a small box over a bigger one, as on RISC OS*/
	{
		int bx = w - tool + tool / 4, by = h / 4, bs = tool / 2;
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.SetPen(wxPen(black, p));
		dc.DrawRectangle(bx + p / 2, by + p / 2, bs, bs);
		dc.SetBrush(wxBrush(cream));
		dc.DrawRectangle(bx + p / 2, by + p / 2, bs / 2 + p, bs / 2 + p);
		dc.SetPen(*wxTRANSPARENT_PEN);
	}
	/*title, with the acorn*/
	dc.SetBrush(wxBrush(cream));
	dc.DrawRectangle(tool + p, p, w - 2 * tool - 2 * p, h - 2 * p);
	int ah = h - 10 * p, aw = AcornWidth(ah);
	int tw = TextWidth(title) + aw + 2 * p;
	int x = tool + (w - 2 * tool - tw) / 2;
	DrawAcorn(dc, x, (h - ah) / 2, ah);
	DrawText(dc, x + aw + 2 * p, (h - LineHeight()) / 2, title, black);
	DrawText(dc, x + aw + 3 * p, (h - LineHeight()) / 2, title, black);
}

void AboxRoTitleBar::OnDown(wxMouseEvent &event)
{
	if (ToolAt(event.GetX()) >= 0)
		return;
	dragging = true;
	drag_from = ClientToScreen(event.GetPosition()) - wxGetTopLevelParent(this)->GetPosition();
	CaptureMouse();
}

void AboxRoTitleBar::OnUp(wxMouseEvent &event)
{
	wxTopLevelWindow *top = wxDynamicCast(wxGetTopLevelParent(this), wxTopLevelWindow);
	if (dragging)
	{
		dragging = false;
		if (HasCapture())
			ReleaseMouse();
		return;
	}
	if (!top)
		return;
	switch (ToolAt(event.GetX()))
	{
		case 0: top->Iconize(true); break;
		case 1: top->Close(); break;
		case 2: top->Maximize(!top->IsMaximized()); break;
		default: break;
	}
}

void AboxRoTitleBar::OnMove(wxMouseEvent &event)
{
	if (dragging && event.LeftIsDown())
		wxGetTopLevelParent(this)->Move(ClientToScreen(event.GetPosition()) - drag_from);
}

void AboxRoTitleBar::OnDouble(wxMouseEvent &event)
{
	wxTopLevelWindow *top = wxDynamicCast(wxGetTopLevelParent(this), wxTopLevelWindow);
	if (top && ToolAt(event.GetX()) < 0)
		top->Maximize(!top->IsMaximized());
}

/* ----------------------------------------------------------- adjust size */

AboxRoSizeIcon::AboxRoSizeIcon(wxWindow *parent) : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE)
{
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	SetCursor(wxCursor(wxCURSOR_SIZENWSE));
	Bind(wxEVT_PAINT, &AboxRoSizeIcon::OnPaint, this);
	Bind(wxEVT_LEFT_DOWN, &AboxRoSizeIcon::OnDown, this);
	Bind(wxEVT_LEFT_UP, &AboxRoSizeIcon::OnUp, this);
	Bind(wxEVT_MOTION, &AboxRoSizeIcon::OnMove, this);
	Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) { dragging = false; });
}

wxSize AboxRoSizeIcon::DoGetBestSize() const
{
	return wxSize(22 * Scale(), 22 * Scale());
}

void AboxRoSizeIcon::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	wxSize sz = GetClientSize();
	int p = Scale();
	dc.SetPen(*wxTRANSPARENT_PEN);
	dc.SetBrush(wxBrush(black));
	dc.DrawRectangle(0, 0, sz.x, sz.y);
	dc.SetBrush(wxBrush(grey2));
	dc.DrawRectangle(p, p, sz.x - 2 * p, sz.y - 2 * p);
	/*two overlapping boxes, the RISC OS adjust-size icon*/
	dc.SetBrush(wxBrush(black)); dc.DrawRectangle(sz.x / 4, sz.y / 4, sz.x / 2, sz.y / 2);
	dc.SetBrush(wxBrush(white)); dc.DrawRectangle(sz.x / 4 + p, sz.y / 4 + p, sz.x / 2 - 2 * p, sz.y / 2 - 2 * p);
	dc.SetBrush(wxBrush(black)); dc.DrawRectangle(sz.x / 4 + p, sz.y / 4 + p, sz.x / 4, sz.y / 4);
}

void AboxRoSizeIcon::OnDown(wxMouseEvent &event)
{
	wxWindow *top = wxGetTopLevelParent(this);
	dragging = true;
	drag_from = ClientToScreen(event.GetPosition());
	size_from = top->GetSize();
	CaptureMouse();
}

void AboxRoSizeIcon::OnUp(wxMouseEvent &)
{
	dragging = false;
	if (HasCapture())
		ReleaseMouse();
}

void AboxRoSizeIcon::OnMove(wxMouseEvent &event)
{
	if (!dragging || !event.LeftIsDown())
		return;
	wxWindow *top = wxGetTopLevelParent(this);
	wxPoint d = ClientToScreen(event.GetPosition()) - drag_from;
	wxSize min = top->GetMinSize();
	wxSize s(size_from.x + d.x, size_from.y + d.y);
	if (s.x < min.x) s.x = min.x;
	if (s.y < min.y) s.y = min.y;
	top->SetSize(s);
}

/* --------------------------------------------------------------- buttons */

AboxRoButton::AboxRoButton(wxWindow *parent, wxWindowID id, const wxString &label, bool is_default)
	: wxControl(parent, id, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE), is_default(is_default)
{
	wxString clean = label;
	clean.Replace("&", "");
	SetLabel(clean);
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	Bind(wxEVT_PAINT, &AboxRoButton::OnPaint, this);
	Bind(wxEVT_LEFT_DOWN, &AboxRoButton::OnDown, this);
	Bind(wxEVT_LEFT_DCLICK, &AboxRoButton::OnDown, this);
	Bind(wxEVT_LEFT_UP, &AboxRoButton::OnUp, this);
	Bind(wxEVT_KEY_DOWN, &AboxRoButton::OnKey, this);
	Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
	Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
	Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) { pressed = false; Refresh(); });
}

/*Icons are drawn at whole-pixel sizes: small sprites (18 desktop pixels
  tall) at their own size, full-size ones (34) at half*/
static int IconHeight(const char *name)
{
	const abox_ro_sprite *sp = FindSprite(name);
	if (!sp)
		return 0;
	int nh = sp->h * sp->ymul;
	return (nh > 24 ? nh / 2 : nh) * Scale();
}

wxSize AboxRoButton::DoGetBestSize() const
{
	int h = sprite && IconHeight(sprite) > LineHeight() ? IconHeight(sprite) : LineHeight();
	return wxSize(TextWidth(GetLabel()) + 28 * Scale() + SpriteSpace(), h + 14 * Scale());
}

/*the icon's width plus a gap after it*/
int AboxRoButton::SpriteSpace() const
{
	return sprite ? SpriteWidth(sprite, IconHeight(sprite)) + 6 * Scale() : 0;
}

void AboxRoButton::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	wxSize sz = GetClientSize();
	int p = Scale();
	dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
	dc.Clear();
	wxRect r(0, 0, sz.x, sz.y);
	if (is_default)
	{
		/*default action: a black outline round the button*/
		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(black));
		dc.DrawRectangle(r);
		dc.SetBrush(wxBrush(GetParent()->GetBackgroundColour()));
		dc.DrawRectangle(r.Deflate(2 * p));
		r.Deflate(2 * p);
	}
	DrawBevel(dc, r, pressed ? grey3 : grey1, !pressed);
	wxString label = GetLabel();
	int space = SpriteSpace();
	int tx = (sz.x - TextWidth(label) - space) / 2 + (pressed ? p : 0) + space, ty = (sz.y - LineHeight()) / 2 + (pressed ? p : 0);
	if (sprite)
	{
		int ih = IconHeight(sprite);
		DrawSprite(dc, sprite, tx - space, (sz.y - ih) / 2 + (pressed ? p : 0), ih);
	}
	DrawText(dc, tx, ty, label, IsEnabled() ? black : grey4);
	if (HasFocus())
	{
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.SetPen(wxPen(black, 1, wxPENSTYLE_DOT));
		dc.DrawRectangle(tx - 3 * p, ty, TextWidth(label) + 6 * p, LineHeight());
	}
}

void AboxRoButton::OnDown(wxMouseEvent &)
{
	if (!IsEnabled())
		return;
	pressed = true;
	SetFocus();
	CaptureMouse();
	Refresh();
}

void AboxRoButton::OnUp(wxMouseEvent &event)
{
	bool was = pressed;
	pressed = false;
	if (HasCapture())
		ReleaseMouse();
	Refresh();
	if (was && GetClientRect().Contains(event.GetPosition()))
		Click();
}

void AboxRoButton::OnKey(wxKeyEvent &event)
{
	if (event.GetKeyCode() == WXK_SPACE || event.GetKeyCode() == WXK_RETURN || event.GetKeyCode() == WXK_NUMPAD_ENTER)
		Click();
	else
		event.Skip();
}

void AboxRoButton::Click()
{
	wxCommandEvent e(wxEVT_BUTTON, GetId());
	e.SetEventObject(this);
	ProcessWindowEvent(e);
}

/* --------------------------------------------------------- option icons */

AboxRoCheck::AboxRoCheck(wxWindow *parent, const wxString &label)
	: wxControl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE)
{
	SetLabel(label);
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	Bind(wxEVT_PAINT, &AboxRoCheck::OnPaint, this);
	Bind(wxEVT_LEFT_DOWN, &AboxRoCheck::OnDown, this);
	Bind(wxEVT_LEFT_DCLICK, &AboxRoCheck::OnDown, this);
	Bind(wxEVT_KEY_DOWN, &AboxRoCheck::OnKey, this);
	Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
	Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
}

wxSize AboxRoCheck::DoGetBestSize() const
{
	return wxSize(LineHeight() + 8 * Scale() + TextWidth(GetLabel()), LineHeight() + 6 * Scale());
}

void AboxRoCheck::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	wxSize sz = GetClientSize();
	int p = Scale(), box = LineHeight();
	dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
	dc.Clear();
	int by = (sz.y - box) / 2;
	DrawBevel(dc, wxRect(0, by, box, box), white, false);
	if (value)
	{
		/*a tick*/
		dc.SetBrush(wxBrush(black));
		dc.SetPen(*wxTRANSPARENT_PEN);
		int s = box / 9 > 0 ? box / 9 : 1;
		for (int k = 0; k < 2; k++)
			dc.DrawRectangle(box / 4 + k * s, by + box / 2 + k * s, 2 * s, 2 * s);
		for (int k = 0; k < 4; k++)
			dc.DrawRectangle(box / 4 + (2 + k) * s, by + box / 2 + (1 - k) * s, 2 * s, 2 * s);
	}
	DrawText(dc, box + 8 * p, (sz.y - LineHeight()) / 2, GetLabel(), IsEnabled() ? black : grey4);
	if (HasFocus())
	{
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.SetPen(wxPen(black, 1, wxPENSTYLE_DOT));
		dc.DrawRectangle(box + 5 * p, (sz.y - LineHeight()) / 2, TextWidth(GetLabel()) + 6 * p, LineHeight());
	}
}

void AboxRoCheck::OnDown(wxMouseEvent &)
{
	SetFocus();
	Toggle();
}

void AboxRoCheck::OnKey(wxKeyEvent &event)
{
	if (event.GetKeyCode() == WXK_SPACE)
		Toggle();
	else
		event.Skip();
}

void AboxRoCheck::Toggle()
{
	if (!IsEnabled())
		return;
	value = !value;
	Refresh();
	wxCommandEvent e(wxEVT_CHECKBOX, GetId());
	e.SetEventObject(this);
	e.SetInt(value);
	ProcessWindowEvent(e);
}

/* ------------------------------------------------------ pop-up menu field */

AboxRoChoice::AboxRoChoice(wxWindow *parent, int min_chars)
	: wxControl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE), min_chars(min_chars)
{
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	Bind(wxEVT_PAINT, &AboxRoChoice::OnPaint, this);
	Bind(wxEVT_LEFT_DOWN, &AboxRoChoice::OnDown, this);
	Bind(wxEVT_LEFT_DCLICK, &AboxRoChoice::OnDown, this);
	Bind(wxEVT_KEY_DOWN, &AboxRoChoice::OnKey, this);
	Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
	Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
}

wxSize AboxRoChoice::DoGetBestSize() const
{
	int longest = min_chars;
	for (const wxString &s : items)
		if ((int)s.length() > longest)
			longest = (int)s.length();
	if (longest > 48)
		longest = 48;
	return wxSize(longest * CharWidth() + LineHeight() + 22 * Scale(), LineHeight() + 10 * Scale());
}

void AboxRoChoice::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	wxSize sz = GetClientSize();
	int p = Scale(), arrow = sz.y;
	dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
	dc.Clear();
	/*display field*/
	DrawBevel(dc, wxRect(0, 0, sz.x - arrow - 2 * p, sz.y), HasFocus() ? cream : white, false);
	wxString text = sel >= 0 && sel < (int)items.size() ? GetString((unsigned)sel) : wxString();
	int max_chars = (sz.x - arrow - 14 * p) / CharWidth();
	if (max_chars > 3 && (int)text.length() > max_chars)
		text = text.Left(max_chars - 3) + "...";
	DrawText(dc, 6 * p, (sz.y - LineHeight()) / 2, text, IsEnabled() ? black : grey4);
	/*menu icon*/
	DrawBevel(dc, wxRect(sz.x - arrow, 0, arrow, sz.y), grey1, true);
	dc.SetBrush(wxBrush(IsEnabled() ? black : grey4));
	int cx = sz.x - arrow / 2, cy = sz.y / 2;
	for (int k = 0; k < 4; k++)
		dc.DrawRectangle(cx - (4 - k) * p * 2 / 2 - p, cy - 2 * p + k * p, (4 - k) * 2 * p, p);
}

void AboxRoChoice::OnDown(wxMouseEvent &)
{
	if (!IsEnabled())
		return;
	SetFocus();
	ShowMenu();
}

void AboxRoChoice::OnKey(wxKeyEvent &event)
{
	switch (event.GetKeyCode())
	{
		case WXK_SPACE: case WXK_RETURN: case WXK_NUMPAD_ENTER: ShowMenu(); break;
		case WXK_UP: case WXK_LEFT: if (sel > 0) Pick(sel - 1); break;
		case WXK_DOWN: case WXK_RIGHT: if (sel + 1 < (int)items.size()) Pick(sel + 1); break;
		default: event.Skip(); break;
	}
}

void AboxRoChoice::Step(int dir, bool wrap)
{
	int n = (int)items.size(), next = sel + dir;
	if (n <= 0 || !IsEnabled())
		return;
	if (next < 0)
		next = wrap ? n - 1 : 0;
	if (next >= n)
		next = wrap ? 0 : n - 1;
	Pick(next);
}

void AboxRoChoice::Pick(int n)
{
	if (n == sel)
		return;
	sel = n;
	Refresh();
	wxCommandEvent e(wxEVT_CHOICE, GetId());
	e.SetEventObject(this);
	e.SetInt(n);
	ProcessWindowEvent(e);
}

void AboxRoChoice::ShowMenu()
{
	wxMenu menu;
	std::map<wxString, wxMenu *> groups;
	for (size_t c = 0; c < items.size(); c++)
	{
		wxMenu *into = &menu;
		if (items[c].Contains("\t"))
		{
			wxString g = items[c].BeforeFirst('\t');
			auto it = groups.find(g);
			if (it == groups.end())
			{
				wxMenu *sub = new wxMenu;
				menu.AppendSubMenu(sub, g);
				it = groups.emplace(g, sub).first;
			}
			into = it->second;
		}
		into->AppendCheckItem(wxID_HIGHEST + 5000 + (int)c, GetString((unsigned)c));
		if ((int)c == sel)
			into->Check(wxID_HIGHEST + 5000 + (int)c, true);
	}
	int got = GetPopupMenuSelectionFromUser(menu, wxPoint(0, GetClientSize().y));
	if (got != wxID_NONE)
		Pick(got - (wxID_HIGHEST + 5000));
}

/* ------------------------------------------------------------------ text */

AboxRoLabel::AboxRoLabel(wxWindow *parent, const wxString &text, bool grey)
	: wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE), text(text), grey(grey)
{
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	Bind(wxEVT_PAINT, &AboxRoLabel::OnPaint, this);
	Bind(wxEVT_SIZE, &AboxRoLabel::OnSize, this);
}

void AboxRoLabel::SetLabel(const wxString &t)
{
	if (t == text)
		return;
	text = t;
	InvalidateBestSize();
	Refresh();
	if (GetParent())
		GetParent()->Layout();
}

wxSize AboxRoLabel::DoGetBestSize() const
{
	int w = GetClientSize().x;
	if (w < 50)
	{
		/*not laid out yet: as wide as its longest line*/
		int longest = 0;
		for (const wxString &l : wxSplit(text, '\n', 0))
			longest = (int)l.length() > longest ? (int)l.length() : longest;
		return wxSize(longest * CharWidth(), (int)wxSplit(text, '\n', 0).size() * LineHeight());
	}
	return wxSize(CharWidth() * 8, (int)AboxRo::Wrap(text, w).size() * LineHeight());
}

void AboxRoLabel::OnSize(wxSizeEvent &event)
{
	if (event.GetSize().x != last_width)
	{
		last_width = event.GetSize().x;
		InvalidateBestSize();
		CallAfter([this]() { if (GetParent()) GetParent()->Layout(); });
	}
	Refresh();
	event.Skip();
}

void AboxRoLabel::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
	dc.Clear();
	int y = 0;
	wxColour c = has_colour ? colour : grey ? grey4 : black;
	for (const wxString &line : AboxRo::Wrap(text, GetClientSize().x - (bold ? Scale() : 0)))
	{
		DrawText(dc, 0, y, line, c);
		if (bold)
			DrawText(dc, Scale(), y, line, c);
		y += LineHeight();
	}
}

/* ------------------------------------------------------------ text field */

AboxRoTextField::AboxRoTextField(wxWindow *parent, int min_chars)
	: wxControl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE),
	  min_chars(min_chars)
{
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	SetCursor(wxCursor(wxCURSOR_IBEAM));
	Bind(wxEVT_PAINT, &AboxRoTextField::OnPaint, this);
	Bind(wxEVT_KEY_DOWN, &AboxRoTextField::OnKey, this);
	Bind(wxEVT_CHAR, &AboxRoTextField::OnChar, this);
	Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &e) {
		/*click: the caret goes to the nearest letter*/
		SetFocus();
		int first = 0, room = (GetClientSize().x - 12 * Scale()) / CharWidth();
		if (room > 0 && (int)text.length() > room)
			first = (int)text.length() - room;
		int at = first + (e.GetX() - 6 * Scale() + CharWidth() / 2) / CharWidth();
		caret = at < 0 ? 0 : at > (int)text.length() ? text.length() : (size_t)at;
		Refresh();
	});
	Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
	Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &e) { Refresh(); e.Skip(); });
}

wxSize AboxRoTextField::DoGetBestSize() const
{
	return wxSize(min_chars * CharWidth() + 12 * Scale(), LineHeight() + 10 * Scale());
}

void AboxRoTextField::SetValue(const wxString &t)
{
	text = t;
	caret = text.length();
	Changed();
}

void AboxRoTextField::Changed()
{
	Refresh();
	wxCommandEvent e(wxEVT_TEXT, GetId());
	e.SetEventObject(this);
	e.SetString(text);
	ProcessWindowEvent(e);
}

void AboxRoTextField::OnKey(wxKeyEvent &event)
{
	int k = event.GetKeyCode();
	bool ctrl = event.ControlDown();
	if (k == WXK_BACK && caret > 0)
	{
		text.erase(caret - 1, 1);
		caret--;
		Changed();
	}
	else if (k == WXK_DELETE && caret < text.length())
	{
		text.erase(caret, 1);
		Changed();
	}
	else if (k == WXK_LEFT && caret > 0)
		caret--, Refresh();
	else if (k == WXK_RIGHT && caret < text.length())
		caret++, Refresh();
	else if (k == WXK_HOME)
		caret = 0, Refresh();
	else if (k == WXK_END)
		caret = text.length(), Refresh();
	else if (ctrl && k == 'U')
		SetValue(""); /*RISC OS: Ctrl+U clears a writable icon*/
	else if (ctrl && k == 'V')
	{
		/*paste the first line of the clipboard*/
		wxString pasted;
		if (wxTheClipboard->Open())
		{
			if (wxTheClipboard->IsSupported(wxDF_TEXT))
			{
				wxTextDataObject data;
				wxTheClipboard->GetData(data);
				pasted = data.GetText().BeforeFirst('\n').BeforeFirst('\r');
			}
			wxTheClipboard->Close();
		}
		if (!pasted.empty())
		{
			text.insert(caret, pasted);
			caret += pasted.length();
			Changed();
		}
	}
	else
		event.Skip(); /*letters arrive as characters; Return, Up, Down... go on*/
}

void AboxRoTextField::OnChar(wxKeyEvent &event)
{
	wxChar ch = event.GetUnicodeKey();
	if (ch >= 32 && ch != 127 && !event.ControlDown() && !event.AltDown())
	{
		text.insert(caret, 1, ch);
		caret++;
		Changed();
	}
	else
		event.Skip();
}

void AboxRoTextField::OnPaint(wxPaintEvent &)
{
	wxAutoBufferedPaintDC dc(this);
	wxSize sz = GetClientSize();
	int p = Scale();
	dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
	dc.Clear();
	DrawBevel(dc, wxRect(0, 0, sz.x, sz.y), white, false);
	int x = 6 * p, y = (sz.y - LineHeight()) / 2;
	int room = (sz.x - 12 * p) / CharWidth();
	wxString shown = text;
	size_t first = 0;
	if (room > 0 && (int)shown.length() > room)
	{
		first = shown.length() - room;
		shown = shown.Mid(first);
	}
	dc.SetClippingRegion(3 * p, 3 * p, sz.x - 6 * p, sz.y - 6 * p);
	if (text.empty())
		DrawText(dc, x, y, hint, grey3);
	else
		DrawText(dc, x, y, shown, black);
	if (HasFocus())
	{
		/*RISC OS's caret: a red upright with little serifs*/
		int cx = x + (int)(caret - first) * CharWidth() - p;
		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(wxColour(0xdd, 0x00, 0x00)));
		dc.DrawRectangle(cx, y, 2 * p, LineHeight());
		dc.DrawRectangle(cx - 2 * p, y, 6 * p, p);
		dc.DrawRectangle(cx - 2 * p, y + LineHeight() - p, 6 * p, p);
	}
	dc.DestroyClippingRegion();
}

/* ------------------------------------------------------------------ list */

AboxRoList::AboxRoList(wxWindow *parent, std::function<wxString(size_t)> row_text)
	: wxVListBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE), row_text(row_text)
{
	SetBackgroundColour(white);
	Bind(wxEVT_KEY_DOWN, &AboxRoList::OnKey, this);
}

void AboxRoList::SetFlat(bool f)
{
	flat = f;
	SetWindowStyleFlag((GetWindowStyleFlag() & ~wxBORDER_MASK) | (f ? wxBORDER_NONE : wxBORDER_SIMPLE));
	SetBackgroundColour(f ? grey1 : white);
	RefreshAll();
}

/*the room a separator takes below its row*/
static int SeparatorSpace() { return 14 * Scale(); }

wxCoord AboxRoList::OnMeasureItem(size_t n) const
{
	return LineHeight() + (flat ? 12 : 6) * Scale() + ((int)n == separator ? SeparatorSpace() : 0);
}

void AboxRoList::OnDrawBackground(wxDC &dc, const wxRect &rect, size_t n) const
{
	wxRect r = rect;
	dc.SetPen(*wxTRANSPARENT_PEN);
	dc.SetBrush(wxBrush(flat ? grey1 : white));
	dc.DrawRectangle(r);
	if ((int)n == separator)
	{
		r.height -= SeparatorSpace();
		/*the dotted line, in the gap under the row*/
		int p = Scale(), ly = r.GetBottom() + SeparatorSpace() / 2;
		dc.SetBrush(wxBrush(grey4));
		for (int x = r.x; x + p <= r.GetRight(); x += 3 * p)
			dc.DrawRectangle(x, ly, p, p);
	}
	if (IsSelected(n))
	{
		dc.SetBrush(wxBrush(green));
		dc.DrawRectangle(r);
	}
}

void AboxRoList::OnDrawItem(wxDC &dc, const wxRect &rect, size_t n) const
{
	wxRect r = rect;
	if ((int)n == separator)
		r.height -= SeparatorSpace();
	DrawColumns(dc, r, row_text(n), columns, [this, n](int col) { return colour ? colour(n, col) : black; },
		    mark ? mark(n) : AboxRoMarkNone, media ? media(n) : -1);
}

/*The media pictures, made once per size: each picture pixel a square of
  screen pixels, see-through where the picture has none*/
static void draw_icon16(wxDC &dc, int x, int y, const char *const *rows, int key)
{
	static std::map<int, wxBitmap> made;
	int p = AboxRo::Scale();
	auto it = made.find(key * 64 + p);
	if (it == made.end())
	{
		wxImage img(16, 16);
		img.InitAlpha();
		for (int py = 0; py < 16; py++)
			for (int px = 0; px < 16; px++)
			{
				long c = abox_media_rgb(rows[py][px]);
				img.SetRGB(px, py, c < 0 ? 0 : (c >> 16) & 0xff, c < 0 ? 0 : (c >> 8) & 0xff, c < 0 ? 0 : c & 0xff);
				img.SetAlpha(px, py, c < 0 ? 0 : 255);
			}
		img.Rescale(16 * p, 16 * p, wxIMAGE_QUALITY_NEAREST);
		it = made.emplace(key * 64 + p, wxBitmap(img)).first;
	}
	dc.DrawBitmap(it->second, x, y, true);
}

void AboxRoList::DrawMedia(wxDC &dc, int x, int y, int which)
{
	if (which >= 0 && which < ABOX_MEDIA_COUNT)
		draw_icon16(dc, x, y, abox_media_icon[which], which);
}

void AboxRoList::DrawPadState(wxDC &dc, int x, int y, int which)
{
	if (which >= 0 && which < ABOX_PADSTATE_COUNT)
		draw_icon16(dc, x, y, abox_padstate_icon[which], 32 + which);
}

int AboxRoList::MediaWidth()
{
	return 16 * Scale() + CharWidth() / 2 + 2 * Scale();
}

/*A row's columns: the first takes what the others leave; each of the rest
  is so many characters wide. In the last column a mark (a coloured dot,
  half dot, cross or question mark) can come before the text.*/
void AboxRoList::DrawColumns(wxDC &dc, const wxRect &rect, const wxString &text, const std::vector<int> &widths,
			     std::function<wxColour(int)> colour, int mark, int media)
{
	int p = Scale(), x = rect.x + 8 * p, y = rect.y + (rect.height - LineHeight()) / 2;
	wxArrayString cols = wxSplit(text, '\t', 0);
	int rest = 0;
	for (int w : widths)
		rest += (w + 1) * CharWidth();
	int first = rect.width - 16 * p - rest;
	for (size_t c = 0; c < cols.size(); c++)
	{
		int w = c == 0 ? first : (c - 1 < widths.size() ? widths[c - 1] * CharWidth() : rect.width);
		wxString s = cols[c];
		int room = w / CharWidth();
		if (c == 0 && media >= 0)
		{
			/*the media picture, then the controls one, before the name*/
			int mw = MediaWidth(), iy = rect.y + (rect.height - 16 * p) / 2;
			if ((media & 0xff) != 0xff)
			{
				DrawMedia(dc, x, iy, media & 0xff);
				x += mw;
				w -= mw;
			}
			if (media >> 8)
			{
				DrawPadState(dc, x, iy, (media >> 8) - 1);
				x += mw;
				w -= mw;
			}
			room = w / CharWidth();
		}
		if (c == cols.size() - 1 && c > 0 && mark != AboxRoMarkNone)
		{
			/*the mark, 2 characters wide*/
			int ms = LineHeight() * 2 / 3, mx = x + p, my = y + (LineHeight() - ms) / 2;
			wxColour mc = mark == AboxRoMarkGood ? wxColour(0x16, 0x70, 0x1a) : mark == AboxRoMarkPartly ? wxColour(0x9a, 0x5b, 0x00)
				     : mark == AboxRoMarkBad ? wxColour(0xb0, 0x20, 0x2a) : grey5;
			dc.SetPen(wxPen(mc, p));
			dc.SetBrush(mark == AboxRoMarkGood ? wxBrush(mc) : *wxTRANSPARENT_BRUSH);
			if (mark == AboxRoMarkGood || mark == AboxRoMarkPartly)
				dc.DrawEllipse(mx, my, ms, ms);
			if (mark == AboxRoMarkPartly)
			{
				dc.SetBrush(wxBrush(mc));
				dc.DrawEllipticArc(mx, my, ms, ms, 90, 270);
			}
			if (mark == AboxRoMarkBad)
			{
				dc.SetPen(wxPen(mc, 2 * p));
				dc.DrawLine(mx, my, mx + ms, my + ms);
				dc.DrawLine(mx + ms, my, mx, my + ms);
			}
			if (mark == AboxRoMarkUnknown)
				DrawText(dc, mx, y, "?", mc);
			x += 2 * CharWidth();
			room -= 2;
		}
		if (room > 0 && (int)s.length() > room)
			s = s.Left(room > 3 ? room - 3 : room) + (room > 3 ? "..." : "");
		DrawText(dc, x, y, s, colour(c));
		x += (c == cols.size() - 1 && c > 0 && mark != AboxRoMarkNone ? w - 2 * CharWidth() : w) + CharWidth();
	}
}

/* ------------------------------------------------------------ list header */

AboxRoListHeader::AboxRoListHeader(wxWindow *parent, AboxRoList *list, const wxString &text)
	: wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE), list(list), text(text)
{
	SetBackgroundColour(white);
	SetMinSize(wxSize(-1, LineHeight() + 8 * Scale()));
	Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
		wxPaintDC dc(this);
		wxSize sz = GetClientSize();
		int p = Scale();
		dc.SetBackground(wxBrush(white));
		dc.Clear();
		/*the same columns as the list's rows (it has a 1-pixel border)*/
		wxRect r(p, 0, this->list->GetClientSize().x, sz.y - p);
		AboxRoList::DrawColumns(dc, r, this->text, this->list->Columns(), [](int) { return black; }, AboxRoMarkNone);
		dc.SetPen(wxPen(grey3, p));
		dc.DrawLine(0, sz.y - p, sz.x, sz.y - p);
	});
	list->Bind(wxEVT_SIZE, [this](wxSizeEvent &e) { Refresh(); e.Skip(); });
}

void AboxRoList::OnKey(wxKeyEvent &event)
{
	if (event.GetKeyCode() == WXK_RETURN || event.GetKeyCode() == WXK_NUMPAD_ENTER)
	{
		wxCommandEvent e(wxEVT_LISTBOX_DCLICK, GetId());
		e.SetEventObject(this);
		e.SetInt(GetSelection());
		ProcessWindowEvent(e);
	}
	else
		event.Skip();
}

/* -------------------------------------------------------------- progress */

AboxRoProgress::AboxRoProgress(wxWindow *parent, const wxString &title, const wxString &text, bool can_cancel)
	: wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, AboxRoStyle())
{
	int p = Scale(), gap = 8 * p;
	SetBackgroundColour(grey1);
	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);
	label = new AboxRoLabel(this, text);
	label->SetMinSize(wxSize(56 * CharWidth(), 3 * LineHeight()));
	content->Add(label, 0, wxEXPAND | wxBOTTOM, gap);
	bar = new wxWindow(this, wxID_ANY, wxDefaultPosition, wxSize(-1, LineHeight() + 6 * p), wxFULL_REPAINT_ON_RESIZE);
	bar->SetBackgroundStyle(wxBG_STYLE_PAINT);
	bar->Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
		wxAutoBufferedPaintDC dc(bar);
		wxSize sz = bar->GetClientSize();
		int px = Scale();
		dc.SetBackground(wxBrush(grey1));
		dc.Clear();
		DrawBevel(dc, wxRect(0, 0, sz.x, sz.y), white, false);
		wxRect in(4 * px, 4 * px, sz.x - 8 * px, sz.y - 8 * px);
		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(green));
		if (done >= 0)
			dc.DrawRectangle(in.x, in.y, (int)(in.width * (done > 1 ? 1 : done)), in.height);
		else
		{
			/*how far isn't known: a block that goes back and forth*/
			int w = in.width / 5, span = in.width - w, pos = phase % (2 * span > 0 ? 2 * span : 1);
			if (pos > span)
				pos = 2 * span - pos;
			dc.DrawRectangle(in.x + pos, in.y, w, in.height);
		}
	});
	content->Add(bar, 0, wxEXPAND | wxBOTTOM, gap);
	if (can_cancel)
	{
		wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
		row->AddStretchSpacer();
		AboxRoButton *cancel = new AboxRoButton(this, wxID_CANCEL, "Cancel", true);
		row->Add(cancel, 0);
		content->Add(row, 0, wxEXPAND);
		Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { cancelled = true; }, wxID_CANCEL);
	}
	Bind(wxEVT_CLOSE_WINDOW, [this, can_cancel](wxCloseEvent &e) {
		if (can_cancel)
			cancelled = true;
		e.Veto();
	});
	SetSizer(AboxRoFrame(this, title, content, false));
	Fit();
	CentreOnParent();
	Show();
	if (parent)
		parent->Disable(); /*like a modal window while it works*/
	Bind(wxEVT_DESTROY, [parent](wxWindowDestroyEvent &e) { if (parent) parent->Enable(); e.Skip(); });
	wxYield();
}

bool AboxRoProgress::Update(double fraction, const wxString &text)
{
	if (fraction < 0)
	{
		done = -1;
		phase += 8 * Scale();
	}
	else
		done = fraction;
	if (!text.empty())
		label->SetLabel(text);
	bar->Refresh();
	wxYieldIfNeeded();
	return !cancelled;
}

void AboxRoProgress::Spin()
{
	done = -1;
	phase += 8 * Scale();
	bar->Refresh();
	wxWindow::Update(); /*paint now*/
	bar->Update();
}

/* ------------------------------------------------------------ the window */

long AboxRoStyle()
{
	return wxBORDER_NONE | wxCLIP_CHILDREN | wxFULL_REPAINT_ON_RESIZE;
}

wxSizer *AboxRoFrame(wxWindow *dlg, const wxString &title, wxSizer *content, bool resizable)
{
	int p = Scale();
	dlg->SetBackgroundColour(grey1);
	dlg->SetForegroundColour(black);
	wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
	outer->Add(new AboxRoTitleBar(dlg, title), 0, wxEXPAND);
	outer->Add(content, 1, wxEXPAND | wxALL, 10 * p);
	if (resizable)
	{
		wxBoxSizer *corner = new wxBoxSizer(wxHORIZONTAL);
		corner->AddStretchSpacer();
		corner->Add(new AboxRoSizeIcon(dlg), 0);
		outer->Add(corner, 0, wxEXPAND);
	}
	/*Windows only repaints the newly uncovered strip when a window grows
	  (maximised, or dragged bigger), which leaves the old title bar and
	  buttons drawn beside the new ones: redraw everything after a resize*/
	dlg->Bind(wxEVT_SIZE, [dlg](wxSizeEvent &event) {
		event.Skip();
		dlg->CallAfter([dlg] { dlg->Refresh(true); });
	});
	/*the black outline RISC OS windows have*/
	dlg->Bind(wxEVT_PAINT, [dlg](wxPaintEvent &) {
		wxPaintDC dc(dlg);
		wxSize s = dlg->GetClientSize();
		dc.SetPen(wxPen(black, Scale()));
		dc.SetBrush(*wxTRANSPARENT_BRUSH);
		dc.DrawRectangle(0, 0, s.x, s.y);
	});
	return outer;
}

/* --------------------------------------------------------- message boxes */

namespace
{
	class DropAll : public wxFileDropTarget
	{
	public:
		DropAll(std::function<void(const wxArrayString &)> fn) : fn(fn) {}
		bool OnDropFiles(wxCoord, wxCoord, const wxArrayString &files) override { fn(files); return true; }
	private:
		std::function<void(const wxArrayString &)> fn;
	};
}


/* ---------------------------------------------------------- closing safely */

/*Which modal windows are open, innermost last, each with its own event loop
  (noted once that loop is running). Kept by a wxModalDialogHook, so it covers
  every modal window, ours and wxWidgets' own.*/
namespace {
	struct ModalWindow { wxDialog *dlg; wxEventLoopBase *loop; };
	std::vector<ModalWindow> modal_stack;

	class ModalTracker : public wxModalDialogHook
	{
	protected:
		int Enter(wxDialog *dlg) wxOVERRIDE
		{
			/*its loop is the next one to start (AboxNoteLoopEnter)*/
			if (dlg)
				modal_stack.push_back({dlg, nullptr});
			return wxID_NONE;
		}
		void Exit(wxDialog *dlg) wxOVERRIDE
		{
			for (size_t i = modal_stack.size(); i-- > 0;)
				if (modal_stack[i].dlg == dlg)
				{
					modal_stack.erase(modal_stack.begin() + i);
					break;
				}
		}
	};
	ModalTracker *modal_tracker;
}

/*Every event loop as it starts (App::OnEventLoopEnter): the first loop to
  start after a modal window opens is that window's own*/
void AboxNoteLoopEnter(wxEventLoopBase *loop)
{
	if (!modal_stack.empty() && !modal_stack.back().loop)
		modal_stack.back().loop = loop;
}

static void end_modal_when_ready(wxDialog *dlg, int code, int tries)
{
	size_t i;
	for (i = 0; i < modal_stack.size(); i++)
		if (modal_stack[i].dlg == dlg)
			break;
	if (i == modal_stack.size())
	{
		/*not one we saw open (or already closed): end it only if modal*/
		if (tries == 0 && dlg->IsModal())
			dlg->EndModal(code);
		return;
	}
	wxEventLoopBase *active = wxEventLoopBase::GetActive();
	if (i == modal_stack.size() - 1 && dlg->IsModal() &&
	    (!modal_stack[i].loop || (active == modal_stack[i].loop && active->IsRunning())))
	{
		dlg->EndModal(code);
		return;
	}
	if (tries < 100000)
		wxTheApp->CallAfter([dlg, code, tries]() {
			/*it may have closed meanwhile*/
			for (auto &m : modal_stack)
				if (m.dlg == dlg)
				{
					end_modal_when_ready(dlg, code, tries + 1);
					return;
				}
		});
}

void AboxEndModal(wxDialog *dlg, int code)
{
	if (!modal_tracker)
	{
		modal_tracker = new ModalTracker;
		modal_tracker->Register();
	}
	if (dlg)
		end_modal_when_ready(dlg, code, 0);
}

/*Started early (from AboxEnsureGui), so every modal window is seen opening*/
void AboxStartModalTracking()
{
	if (!modal_tracker)
	{
		modal_tracker = new ModalTracker;
		modal_tracker->Register();
	}
}

/*The message windows open now, innermost last*/
static std::vector<wxDialog *> open_messages;
/*each open message's own event loop, noted once it is running*/
static std::map<wxDialog *, wxEventLoopBase *> message_loops;

/*Close the innermost open message (a file dropped on the library behind it
  did what it asked). Only when that message's own loop is the one running:
  ending it while another window's loop is active (another message opened
  on top, or Windows' drag-and-drop loop) trips wxWidgets' "Exit() on not
  running loop" check. So it waits and tries again, and it does nothing if
  the message has already been closed (it may be gone by then).*/
static void close_message_when_ready(wxDialog *target, int code, int tries)
{
	wxTheApp->CallAfter([target, code, tries]() {
		bool still_open = false;
		for (wxDialog *d : open_messages)
			if (d == target)
				still_open = true;
		if (!still_open)
			return;
		if (open_messages.back() == target && target->IsModal())
		{
			auto loop = message_loops.find(target);
			wxEventLoopBase *active = wxEventLoopBase::GetActive();
			if (loop != message_loops.end() && loop->second && active == loop->second && active->IsRunning())
			{
				AboxEndModal(target, code);
				return;
			}
		}
		if (tries < 200)
			wxTheApp->CallAfter([target, code, tries]() { close_message_when_ready(target, code, tries + 1); });
	});
}

void AboxRoCloseMessage(int code)
{
	if (!open_messages.empty())
		close_message_when_ready(open_messages.back(), code, 0);
}

int AboxRoMessage(wxWindow *parent, const wxString &title, const wxString &text,
		  const wxArrayString &buttons, std::function<bool(const wxArrayString &)> on_drop, const char *sprite)
{
	wxDialog dlg(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, AboxRoStyle());
	int p = Scale();
	wxBoxSizer *content = new wxBoxSizer(wxVERTICAL);
	dlg.SetBackgroundColour(grey1);
	wxBoxSizer *body = new wxBoxSizer(wxHORIZONTAL);
	/*the desktop's icon on the left, as RISC OS error boxes have*/
	if (sprite && sprite[0])
		body->Add(new AboxRoLogo(&dlg, sprite, 34), 0, wxALIGN_TOP | wxRIGHT, 10 * p);
	AboxRoLabel *label = new AboxRoLabel(&dlg, text);
	label->SetMinSize(wxSize(60 * CharWidth(), -1));
	body->Add(label, 1, wxEXPAND);
	content->Add(body, 1, wxEXPAND | wxBOTTOM, 12 * p);
	wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
	row->AddStretchSpacer();
	for (size_t c = 0; c < buttons.size(); c++)
	{
		AboxRoButton *b = new AboxRoButton(&dlg, wxID_HIGHEST + 6000 + (int)c, buttons[c], c == 0);
		row->Add(b, 0, wxLEFT, 8 * p);
		b->Bind(wxEVT_BUTTON, [&dlg, c](wxCommandEvent &) { AboxEndModal(&dlg, (int)c); });
		if (c == 0)
			b->SetFocus();
	}
	content->Add(row, 0, wxEXPAND);
	dlg.SetSizer(AboxRoFrame(&dlg, title, content, false));
	if (on_drop)
	{
		auto got = [&dlg, on_drop](const wxArrayString &files) {
			if (on_drop(files))
				dlg.CallAfter([&dlg]() { AboxEndModal(&dlg, -2); });
		};
		dlg.SetDropTarget(new DropAll(got));
		label->SetDropTarget(new DropAll(got)); /*the text fills most of the window*/
	}
	dlg.Bind(wxEVT_CHAR_HOOK, [&dlg](wxKeyEvent &e) {
		if (e.GetKeyCode() == WXK_ESCAPE)
		{
			AboxEndModal(&dlg, -1);
		}
		else
			e.Skip();
	});
	dlg.Bind(wxEVT_CLOSE_WINDOW, [&dlg](wxCloseEvent &) { AboxEndModal(&dlg, -1); });
	/*wrap the text at its minimum width, then fit*/
	dlg.Layout();
	dlg.Fit();
	dlg.Layout();
	dlg.Fit();
	dlg.CentreOnParent();
#ifdef _WIN32
	dlg.SetIcon(wxICON(ICON_ACORN));
#endif
	rpclog("Archimedes' Box: message \"%s\": %s\n", (const char *)title.utf8_str(),
	       (const char *)text.BeforeFirst('\n').Left(200).utf8_str());
	open_messages.push_back(&dlg);
	message_loops[&dlg] = nullptr;
	/*runs first thing inside the dialog's own loop: note which loop it is*/
	dlg.CallAfter([&dlg]() { message_loops[&dlg] = wxEventLoopBase::GetActive(); });
	int r = dlg.ShowModal();
	message_loops.erase(&dlg);
	open_messages.pop_back();
	return r;
}

void AboxRoError(wxWindow *parent, const wxString &text)
{
	wxArrayString ok;
	ok.Add("OK");
	AboxRoMessage(parent, wxString::FromUTF8("Error from Archimedes' Box"), text, ok, nullptr, "error");
}

bool AboxRoAsk(wxWindow *parent, const wxString &text, const wxString &yes, const wxString &no)
{
	wxArrayString b;
	b.Add(yes);
	b.Add(no);
	return AboxRoMessage(parent, wxString::FromUTF8("Archimedes' Box"), text, b, nullptr, "!help") == 0;
}int AboxModalDepth(void)
{
	return (int)modal_stack.size();
}


