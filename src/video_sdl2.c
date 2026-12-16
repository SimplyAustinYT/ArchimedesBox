/*Arculator 2.2 by Sarah Walker
  SDL2 video handling*/
#include <SDL.h>

#if WIN32
#define BITMAP __win_bitmap
#include <windows.h>
#undef BITMAP
#endif

#include <stdio.h>
#include <stdlib.h>
#include "arc.h"
#include "abox.h"
#include "plat_video.h"
#include "vidc.h"
#include "video.h"
#include "video_sdl2.h"
#include "abox_shader.h"
#include "abox_pad.h"
#include "abox_ro_sprites.h"
#include <string.h>

static SDL_Texture *texture = NULL;
static SDL_Renderer *renderer = NULL;
void *sdl_main_window = NULL;
static SDL_Rect texture_rect;

int selected_video_renderer;

static void ov_release(void);

typedef struct sdl_render_driver_t
{
	int id;
	char *sdl_id;
	int available;
} sdl_render_driver_t;

static sdl_render_driver_t sdl_render_drivers[] =
{
	{RENDERER_AUTO, "auto", 1},
	{RENDERER_DIRECT3D, "direct3d", 0},
	{RENDERER_OPENGL, "opengl", 0},
	{RENDERER_SOFTWARE, "software", 0}
};

int video_renderer_available(int id)
{
	return sdl_render_drivers[id].available;
}

char *video_renderer_get_name(int id)
{
	return sdl_render_drivers[id].sdl_id;
}
int video_renderer_get_id(char *name)
{
	int c;

	for (c = 0; c < RENDERER_COUNT; c++)
	{
		if (!strcmp(sdl_render_drivers[c].sdl_id, name))
			return c;
	}

	return 0;
}

static int video_renderer_create(void *main_window)
{
	SDL_Rect screen_rect;

	screen_rect.w = screen_rect.h = 2048;

	SDL_SetHint(SDL_HINT_RENDER_DRIVER, sdl_render_drivers[selected_video_renderer].sdl_id);
	/*Archimedes' Box: shaders run on OpenGL*/
	if (abox_settings.shader[0] && abox_shader_available())
		SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, video_linear_filtering ? "1" : "0");

	rpclog("create SDL renderer\n");
	/*Archimedes' Box: vsync is optional. The emulator keeps its own time
	  (a blocked present just means it catches up), so it only stops tearing*/
	Uint32 flags = SDL_RENDERER_ACCELERATED | (abox_settings.vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
	renderer = SDL_CreateRenderer((SDL_Window *)sdl_main_window, -1, flags);
	if (renderer && abox_settings.shader[0])
	{
		SDL_RendererInfo ri;
		if (!SDL_GetRendererInfo(renderer, &ri))
			rpclog("Archimedes' Box: renderer %s (shader %s)\n", ri.name, abox_settings.shader);
	}
	if (!renderer && abox_settings.shader[0])
	{
		/*No OpenGL: carry on without the shader*/
		SDL_SetHint(SDL_HINT_RENDER_DRIVER, sdl_render_drivers[selected_video_renderer].sdl_id);
		renderer = SDL_CreateRenderer((SDL_Window *)sdl_main_window, -1, flags);
	}

	if (!renderer)
	{
		char message[200];
		sprintf(message,
				"SDL window could not be created! Error: %s\n",
				SDL_GetError());
#if WIN32
		MessageBox(main_window, message, "SDL Error", MB_OK);
#else
		printf("%s", message);
#endif
		return SDL_FALSE;
	}

	rpclog("create texture\n");
	texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
			SDL_TEXTUREACCESS_STREAMING,
			screen_rect.w, screen_rect.h);

	rpclog("video initialized\n");
	return SDL_TRUE;
}

int video_renderer_init(void *main_window)
{
	int c, d;

	rpclog("video_renderer_init()\n");

	for (c = 0; c < SDL_GetNumRenderDrivers(); c++)
	{
		SDL_RendererInfo renderInfo;
		SDL_GetRenderDriverInfo(c, &renderInfo);

		for (d = 0; d < RENDERER_COUNT; d++)
		{
			if (!strcmp(sdl_render_drivers[d].sdl_id, renderInfo.name))
				sdl_render_drivers[d].available = 1;
		}
	}

	rpclog("create SDL window\n");
	if (main_window == NULL)
	{
		sdl_main_window = SDL_CreateWindow(
			ABOX_NAME,
			SDL_WINDOWPOS_CENTERED,
			SDL_WINDOWPOS_CENTERED,
			768,
			576,
			0
		);
	}
	else
	{
		/*Archimedes' Box: the picture goes in a window the program made
		  (Windows). SDL can only put OpenGL - which shaders need - on
		  such a window if told before taking it over; without this the
		  OpenGL renderer fails and Direct3D is used instead. Set whenever
		  shaders are possible, so one can be picked mid-game too.*/
		if (abox_shader_available())
			SDL_SetHint(SDL_HINT_VIDEO_FOREIGN_WINDOW_OPENGL, "1");
		sdl_main_window = SDL_CreateWindowFrom(main_window);
	}

	if (!sdl_main_window)
	{
		char message[200];
		sprintf(message,
				"SDL_CreateWindowFrom could not be created! Error: %s\n",
				SDL_GetError());
#if WIN32
		MessageBox(main_window, message, "SDL Error", MB_OK);
#else
		printf("%s", message);
#endif
		return SDL_FALSE;
	}

	return video_renderer_create(main_window);
}

int video_renderer_reinit(void *main_window)
{
	abox_shader_release();
	ov_release();
	if (texture)
	{
		SDL_DestroyTexture(texture);
		texture = NULL;
	}
	if (renderer)
	{
		SDL_DestroyRenderer(renderer);
		renderer = NULL;
	}
	return video_renderer_create(main_window);
}

void video_renderer_close()
{
	abox_shader_release();
	ov_release();
	if (texture)
	{
		SDL_DestroyTexture(texture);
		texture = NULL;
	}
	if (renderer)
	{
		SDL_DestroyRenderer(renderer);
		renderer = NULL;
	}
}

/*Update display texture from memory bitmap src.*/
/*Library picture. How interesting a frame is: frames that are mostly one
  colour (black loading screens, the plain desktop) score 0; otherwise more
  colours, spread over more of the screen, score higher.*/

static int picture_best = -1;
static char picture_best_for[ABOX_PATH_MAX];

static int picture_score(const uint32_t *px, int stride, int w, int h, int step)
{
	enum { SLOTS = 256 };
	uint32_t colour[SLOTS];
	int count[SLOTS], used = 0, samples = 0, x, y, k, top = 0;
	for (y = 0; y < h; y += 4 * step)
		for (x = 0; x < w; x += 4)
		{
			uint32_t c = px[(size_t)y * stride + x] & 0xffffff;
			samples++;
			for (k = 0; k < used && colour[k] != c; k++)
				;
			if (k == used)
			{
				if (used == SLOTS)
					continue;
				colour[used] = c;
				count[used++] = 0;
			}
			count[k]++;
		}
	for (k = 0; k < used; k++)
		if (count[k] > top)
			top = count[k];
	if (!samples || top * 100 > samples * 80 || used < 4)
		return 0; /*mostly one colour*/
	return used * (samples - top) / samples * 100 + (samples - top) * 100 / samples;
}

/*Saves this frame (at the game's own resolution, doubled lines taken once)
  as the library picture: always when asked from the menu, else only if it
  beats the best frame seen so far in this game*/
static void save_picture(const uint32_t *px, int stride, int w, int h)
{
	int step = vidc_lines_doubled ? 2 : 1, y, score;
	int force = abox_picture_request == 2;
	char dir[ABOX_PATH_MAX], *sep;
	SDL_Surface *surf, *rgb;

	abox_picture_request = 0;
	if (w < 64 || h < 64)
		return;
	if (strcmp(picture_best_for, abox_picture_path))
	{
		snprintf(picture_best_for, sizeof(picture_best_for), "%s", abox_picture_path);
		picture_best = -1;
	}
	if (!force)
	{
		if (!abox_picture_auto)
			return;
		score = picture_score(px, stride, w, h, step);
		if (score <= 0 || score <= picture_best)
			return;
		picture_best = score;
	}
	else
		abox_picture_auto = 0; /*the player's choice stays*/
	snprintf(dir, sizeof(dir), "%s", abox_picture_path);
	sep = strrchr(dir, ABOX_SEP);
	if (sep)
	{
		*sep = 0;
		abox_mkdir_p(dir);
	}
	surf = SDL_CreateRGBSurfaceWithFormat(0, w, h / step, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!surf)
		return;
	for (y = 0; y < h / step; y++)
		memcpy((uint8_t *)surf->pixels + y * surf->pitch, px + (size_t)y * step * stride, (size_t)w * 4);
	rgb = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGB24, 0);
	if (rgb && SDL_SaveBMP(rgb, abox_picture_path) == 0 && force)
		abox_toast("Saved as this game's picture in the library");
	if (rgb)
		SDL_FreeSurface(rgb);
	SDL_FreeSurface(surf);
}

void video_renderer_update(BITMAP *src, int src_x, int src_y, int dest_x, int dest_y, int w, int h)
{
	LOG_VIDEO_FRAMES("video_renderer_update: src=%i,%i dest=%i,%i size=%i,%i\n", src_x,src_y, dest_x,dest_y, w,h);
	texture_rect.x = dest_x;
	texture_rect.y = dest_y;
	texture_rect.w = w;
	texture_rect.h = h;

	if (src_x < 0)
	{
		texture_rect.w += src_x;
		src_x = 0;
	}
	if (src_x > 2047)
		return;
	if ((src_x + texture_rect.w) > 2047)
		texture_rect.w = 2048 - src_x;

	if (src_y < 0)
	{
		texture_rect.h += src_y;
		src_y = 0;
	}
	if (src_y > 2047)
		return;
	if ((src_y + texture_rect.h) > 2047)
		texture_rect.h = 2048 - src_y;

	if (texture_rect.x < 0)
	{
		texture_rect.w += texture_rect.x;
		texture_rect.x = 0;
	}
	if (texture_rect.x > 2047)
		return;
	if ((texture_rect.x + texture_rect.w) > 2047)
		texture_rect.w = 2048 - texture_rect.x;

	if (texture_rect.y < 0)
	{
		texture_rect.h += texture_rect.y;
		texture_rect.y = 0;
	}
	if (texture_rect.y > 2047)
		return;
	if ((texture_rect.y + texture_rect.h) > 2047)
		texture_rect.h = 2048 - texture_rect.y;

	if (texture_rect.w <= 0 || texture_rect.h <= 0)
		return;

	LOG_VIDEO_FRAMES("SDL_UpdateTexture (%d, %d)+(%d, %d) from src (%d, %d) w %d\n",
		texture_rect.x, texture_rect.y,
		texture_rect.w, texture_rect.h,
		src_x, src_y, src->w);
	SDL_UpdateTexture(texture, &texture_rect, &((uint32_t *)src->dat)[src_y * src->w + src_x], src->w * 4);
	if (abox_picture_request && abox_picture_path[0])
		save_picture(&((uint32_t *)src->dat)[src_y * src->w + src_x], src->w, texture_rect.w, texture_rect.h);
}

static void sdl_scale(int scale, SDL_Rect src, SDL_Rect *dst, int w, int h)
{
	double t, b, l, r;
	int ratio_w, ratio_h;
	switch (scale)
	{
		case FULLSCR_SCALE_43:
		t = 0;
		b = src.h;
		l = (src.w / 2) - ((src.h * 4) / (3 * 2));
		r = (src.w / 2) + ((src.h * 4) / (3 * 2));
		if (l < 0)
		{
			l = 0;
			r = src.w;
			t = (src.h / 2) - ((src.w * 3) / (4 * 2));
			b = (src.h / 2) + ((src.w * 3) / (4 * 2));
		}
		break;
		case FULLSCR_SCALE_SQ:
		t = 0;
		b = src.h;
		l = (src.w / 2) - ((src.h * w) / (h * 2));
		r = (src.w / 2) + ((src.h * w) / (h * 2));
		if (l < 0)
		{
			l = 0;
			r = src.w;
			t = (src.h / 2) - ((src.w * h) / (w * 2));
			b = (src.h / 2) + ((src.w * h) / (w * 2));
		}
		break;
		case FULLSCR_SCALE_INT:
		ratio_w = src.w / w;
		ratio_h = src.h / h;
		if (ratio_h < ratio_w)
			ratio_w = ratio_h;
		l = (src.w / 2) - ((w * ratio_w) / 2);
		r = (src.w / 2) + ((w * ratio_w) / 2);
		t = (src.h / 2) - ((h * ratio_w) / 2);
		b = (src.h / 2) + ((h * ratio_w) / 2);
		break;
		case FULLSCR_SCALE_FULL:
		default:
		l = 0;
		t = 0;
		r = src.w;
		b = src.h;
		break;
	}

	dst->x = l;
	dst->y = t;
	dst->w = r - l;
	dst->h = b - t;
}

/* Archimedes' Box overlays, drawn over the picture: the start-up/fast
   loading bar, controller messages, the Select+Start quit bar, the in-game
   menu and the on-screen keyboard.

   They are styled like the RISC OS 3 desktop: its standard Wimp colours
   (greys, cream, green) with black borders, and text in the machine's own
   system font, read from the ROM that is running (so no Acorn font is
   shipped with Archimedes' Box). Like the 640x256 desktop modes, each font
   pixel is drawn twice as tall as it is wide. If the font can't be found,
   a built-in look-alike (abox_font.h, from DejaVu Sans Mono) is used. */
#include "abox_font.h"
#include "abox_pad.h"

/*RISC OS Wimp colours*/
#define RO_WHITE  0xff, 0xff, 0xff
#define RO_GREY1  0xdd, 0xdd, 0xdd /*work areas, icon bar*/
#define RO_GREY2  0xbb, 0xbb, 0xbb /*title bars*/
#define RO_GREY3  0x99, 0x99, 0x99
#define RO_GREY4  0x77, 0x77, 0x77
#define RO_GREY5  0x55, 0x55, 0x55 /*desktop background*/
#define RO_BLACK  0x00, 0x00, 0x00
#define RO_CREAM  0xee, 0xee, 0xbb /*title of the window with the input focus*/
#define RO_GREEN  0x00, 0xcc, 0x00

static int ov_w, ov_h, ov_px; /*output size and font pixel size*/
static uint8_t sysfont[96][8];
static int sysfont_state; /*0 not looked for, 1 found, -1 not found*/

static void ov_fill(int x, int y, int w, int h, int r, int g, int b, int a)
{
	SDL_Rect rect = { x, y, w, h };
	SDL_SetRenderDrawColor(renderer, r, g, b, a);
	SDL_RenderFillRect(renderer, &rect);
}

/*A RISC OS style box: black border round a filled area.*/
static void ov_box(int x, int y, int w, int h, int r, int g, int b)
{
	int t = ov_px > 1 ? ov_px : 1;
	ov_fill(x - t, y - t, w + 2 * t, h + 2 * t, RO_BLACK, 255);
	ov_fill(x, y, w, h, r, g, b, 255);
}

static void ov_find_font(void)
{
	long off;
	if (sysfont_state)
		return;
	sysfont_state = -1;
	if (rom && (off = abox_rom_find_system_font((const uint8_t *)rom, 0x200000)) >= 0)
	{
		memcpy(sysfont, (const uint8_t *)rom + off, sizeof(sysfont));
		sysfont_state = 1;
	}
}

static int ov_char_w(void) { return 8 * ov_px; }
static int ov_char_h(void) { return sysfont_state == 1 ? 16 * ov_px : (ABOX_FONT_H + 2) * ov_px; }

static int ov_text_w(const char *t)
{
	return (int)strlen(t) * ov_char_w();
}

/*The font as one texture, white on clear: each letter is one tinted copy,
  not a rectangle per dot. Built once per renderer and font.*/
static SDL_Texture *font_tex;
static int font_tex_state; /*the sysfont_state it was built from*/
static SDL_Texture *acorn_tex;

static void ov_release(void)
{
	if (font_tex)
		SDL_DestroyTexture(font_tex);
	if (acorn_tex)
		SDL_DestroyTexture(acorn_tex);
	font_tex = acorn_tex = NULL;
}

/*a letter's cell in the texture: 8 x 16 for the RISC OS font (rows drawn
  twice, as on the desktop), ABOX_FONT_W x (ABOX_FONT_H + 2) for the
  built-in one*/
static int font_cell_w(void) { return sysfont_state == 1 ? 8 : ABOX_FONT_W; }
static int font_cell_h(void) { return sysfont_state == 1 ? 16 : ABOX_FONT_H + 2; }

static SDL_Texture *ov_font_texture(void)
{
	int cw = font_cell_w(), chh = font_cell_h(), w = cw * 95, x, y, ch;
	uint32_t *px;
	if (font_tex && font_tex_state == sysfont_state)
		return font_tex;
	if (font_tex)
		SDL_DestroyTexture(font_tex);
	font_tex = NULL;
	px = calloc((size_t)w * chh, 4);
	if (!px)
		return NULL;
	for (ch = 0; ch < 95; ch++)
		for (y = 0; y < chh; y++)
			for (x = 0; x < cw; x++)
			{
				int on;
				if (sysfont_state == 1)
					on = (sysfont[ch][y / 2] & (0x80 >> x)) != 0;
				else
					on = y >= 1 && y <= ABOX_FONT_H && (abox_font[ch][y - 1] & (1 << (ABOX_FONT_W - 1 - x)));
				px[y * w + ch * cw + x] = on ? 0xffffffffu : 0;
			}
	font_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, chh);
	if (font_tex)
	{
		SDL_UpdateTexture(font_tex, NULL, px, w * 4);
		SDL_SetTextureBlendMode(font_tex, SDL_BLENDMODE_BLEND);
		SDL_SetTextureScaleMode(font_tex, SDL_ScaleModeNearest);
		font_tex_state = sysfont_state;
	}
	free(px);
	return font_tex;
}

static void ov_text(int x, int y, const char *t, int r, int g, int b)
{
	SDL_Texture *ft = ov_font_texture();
	int cw = font_cell_w(), chh = font_cell_h();
	if (!ft)
		return;
	SDL_SetTextureColorMod(ft, (Uint8)r, (Uint8)g, (Uint8)b);
	for (; *t; t++, x += ov_char_w())
	{
		int ch = (unsigned char)*t;
		SDL_Rect src, dst;
		if (ch < 32 || ch > 126)
			ch = '?';
		if (ch == ' ')
			continue;
		src.x = (ch - 32) * cw; src.y = 0; src.w = cw; src.h = chh;
		dst.x = x; dst.y = y; dst.w = cw * ov_px; dst.h = chh * ov_px;
		SDL_RenderCopy(renderer, ft, &src, &dst);
	}
}

/*Progress box near the bottom: black text on light grey, green progress.*/
static void ov_bar(const char *label, int progress, int animate)
{
	int ch = ov_char_h(), tw = ov_text_w(label), pad = 6 * ov_px;
	int bw = tw + 2 * pad, bh = ch + 3 * pad, bx, by, x0, w, ty;

	if (bw < ov_w / 3)
		bw = ov_w / 3;
	bx = (ov_w - bw) / 2;
	by = ov_h - bh - 10 * ov_px;
	ov_box(bx, by, bw, bh, RO_GREY1);
	ov_text(bx + (bw - tw) / 2, by + pad / 2, label, RO_BLACK);
	x0 = bx + pad;
	w = bw - 2 * pad;
	ty = by + ch + pad;
	ov_box(x0, ty, w, pad, RO_GREY3);
	if (animate)
	{
		int seg = w / 4, pos = (int)((SDL_GetTicks() / 4) % (Uint32)(w + seg)) - seg;
		int sx = pos < 0 ? 0 : pos, ex = pos + seg > w ? w : pos + seg;
		if (ex > sx)
			ov_fill(x0 + sx, ty, ex - sx, pad, RO_GREEN, 255);
	}
	else if (progress > 0)
		ov_fill(x0, ty, w * progress / 1000, pad, RO_GREEN, 255);
}

/*The RISC OS 3.11 icon bar acorn (abox_ro_sprites.h) as a texture, 34 x 40
  (its mode 12 rows drawn twice)*/
static const unsigned char wimp_rgb[16][3] = {
	{0xff,0xff,0xff},{0xdd,0xdd,0xdd},{0xbb,0xbb,0xbb},{0x99,0x99,0x99},
	{0x77,0x77,0x77},{0x55,0x55,0x55},{0x33,0x33,0x33},{0x00,0x00,0x00},
	{0x00,0x44,0x99},{0xee,0xee,0x00},{0x00,0xcc,0x00},{0xdd,0x00,0x00},
	{0xee,0xee,0xbb},{0x55,0x88,0x00},{0xff,0xbb,0x00},{0x00,0xbb,0xff},
};

static SDL_Texture *ov_acorn_texture(int *w, int *h)
{
	const struct abox_ro_sprite *sp = NULL;
	size_t k;
	for (k = 0; k < sizeof(abox_ro_sprites) / sizeof(abox_ro_sprites[0]); k++)
		if (!strcmp(abox_ro_sprites[k].name, "switcher"))
			sp = &abox_ro_sprites[k];
	if (!sp)
		return NULL;
	*w = sp->w * sp->xmul;
	*h = sp->h * sp->ymul;
	if (!acorn_tex)
	{
		uint32_t *px = calloc((size_t)*w * *h, 4);
		int x, y;
		if (!px)
			return NULL;
		for (y = 0; y < *h; y++)
			for (x = 0; x < *w; x++)
			{
				char c = sp->rows[y / sp->ymul][x / sp->xmul];
				int v = c >= 'a' ? c - 'a' + 10 : c - '0';
				px[y * *w + x] = c == '.' ? 0 : 0xff000000u | ((uint32_t)wimp_rgb[v][0] << 16) |
					((uint32_t)wimp_rgb[v][1] << 8) | wimp_rgb[v][2];
			}
		acorn_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, *w, *h);
		if (acorn_tex)
		{
			SDL_UpdateTexture(acorn_tex, NULL, px, *w * 4);
			SDL_SetTextureBlendMode(acorn_tex, SDL_BLENDMODE_BLEND);
			SDL_SetTextureScaleMode(acorn_tex, SDL_ScaleModeLinear);
		}
		free(px);
	}
	return acorn_tex;
}

/*Draws the acorn height pixels tall at (x, y); returns its width*/
static int ov_acorn(int x, int y, int height)
{
	int w, h;
	SDL_Texture *t = ov_acorn_texture(&w, &h);
	SDL_Rect dst;
	if (!t)
		return 0;
	dst.x = x; dst.y = y; dst.h = height; dst.w = (height * w + h / 2) / h;
	SDL_RenderCopy(renderer, t, NULL, &dst);
	return dst.w;
}

/*A RISC OS 3 window's title bar with the input focus: back and close
  icons on the left, toggle-size on the right, cream title in between,
  all outlined in black.*/
static void ov_title_bar(int x, int y, int w, int h, const char *title)
{
	int t = ov_px > 1 ? ov_px : 1, tool = h, cx, tw, p = h / 18 > 0 ? h / 18 : 1, ax;

	/*tools*/
	ov_fill(x, y, tool, h, RO_GREY2, 255);
	ov_fill(x + tool, y, tool, h, RO_GREY2, 255);
	ov_fill(x + w - tool, y, tool, h, RO_GREY2, 255);
	/*back: two overlapping squares*/
	ov_fill(x + tool / 4, y + h / 4, tool / 2, h / 2, RO_BLACK, 255);
	ov_fill(x + tool / 4 + t, y + h / 4 + t, tool / 2 - 2 * t, h / 2 - 2 * t, RO_GREY2, 255);
	ov_fill(x + tool / 3, y + h / 3, tool / 2, h / 2, RO_BLACK, 255);
	ov_fill(x + tool / 3 + t, y + h / 3 + t, tool / 2 - 2 * t, h / 2 - 2 * t, RO_WHITE, 255);
	/*close: a cross*/
	cx = x + tool;
	{
		int k, n = tool / 2;
		for (k = 0; k < n; k += t)
		{
			ov_fill(cx + tool / 4 + k, y + h / 4 + k, 2 * t, 2 * t, RO_BLACK, 255);
			ov_fill(cx + tool / 4 + n - k - t, y + h / 4 + k, 2 * t, 2 * t, RO_BLACK, 255);
		}
	}
	/*toggle size: a square in a square*/
	ov_fill(x + w - tool + tool / 4, y + h / 4, tool / 2, h / 2, RO_BLACK, 255);
	ov_fill(x + w - tool + tool / 4 + t, y + h / 4 + t, tool / 2 - 2 * t, h / 2 - 2 * t, RO_WHITE, 255);
	ov_fill(x + w - tool + tool / 4 + t, y + h / 4 + t, tool / 4, h / 4, RO_BLACK, 255);
	/*title*/
	ov_fill(x + 2 * tool, y, w - 3 * tool, h, RO_CREAM, 255);
	{
		int ah = h - 4 * p, aw = (ah * 34 + 20) / 40;
		tw = ov_text_w(title) + aw + 2 * p;
		ax = x + 2 * tool + (w - 3 * tool - tw) / 2;
		if (ax < x + 2 * tool + p)
			ax = x + 2 * tool + p;
		aw = ov_acorn(ax, y + (h - ah) / 2, ah);
		ov_text(ax + aw + 2 * p, y + (h - ov_char_h()) / 2, title, RO_BLACK);
	}
	/*black lines between the parts and under the bar*/
	ov_fill(x + tool - t / 2, y, t, h, RO_BLACK, 255);
	ov_fill(x + 2 * tool - t / 2, y, t, h, RO_BLACK, 255);
	ov_fill(x + w - tool - t / 2, y, t, h, RO_BLACK, 255);
	ov_fill(x, y + h, w, t, RO_BLACK, 255);
}

/*In-game menu, like a RISC OS window: dark grey title bar with white text,
  light grey work area with black text, the chosen item in green.*/
static void ov_menu(void)
{
	int n = abox_menu_count(), i, ch = ov_char_h(), line_h = ch + 4 * ov_px;
	int bw = 0, bh, bx, by, title_h = ch + 6 * ov_px, pad = 8 * ov_px;
	char label[160];
	const char *title = abox_menu_title(), *help = abox_menu_help();

	for (i = 0; i < n; i++)
	{
		abox_menu_label(i, label, sizeof(label));
		if (ov_text_w(label) + (abox_menu_submenu(i) ? 3 * ch : 0) > bw)
			bw = ov_text_w(label) + (abox_menu_submenu(i) ? 3 * ch : 0);
	}
	if (ov_text_w(title) + 3 * (ch + 6 * ov_px) + 16 * ov_px > bw)
		bw = ov_text_w(title) + 3 * (ch + 6 * ov_px) + 16 * ov_px;
	if (ov_text_w(help) > bw)
		bw = ov_text_w(help);
	bw += 2 * pad;
	bh = title_h + line_h * n + ch + 3 * pad;
	bx = (ov_w - bw) / 2;
	by = (ov_h - bh) / 2;
	abox_overlay.menu_x = bx;
	abox_overlay.menu_y = by;
	abox_overlay.menu_w = bw;
	abox_overlay.menu_h = bh;
	abox_overlay.menu_title_h = title_h;
	abox_overlay.menu_items_y = by + title_h + pad / 2;
	abox_overlay.menu_line_h = line_h;
	abox_overlay.out_w = ov_w;
	abox_overlay.out_h = ov_h;
	ov_fill(0, 0, ov_w, ov_h, RO_BLACK, 110); /*dim the paused game*/
	ov_box(bx, by, bw, bh, RO_GREY1);
	ov_title_bar(bx, by, bw, title_h, title);
	for (i = 0; i < n; i++)
	{
		int y = by + title_h + pad / 2 + line_h * i;
		abox_menu_label(i, label, sizeof(label));
		if (i == abox_overlay.menu_sel)
			ov_fill(bx + 2 * ov_px, y, bw - 4 * ov_px, line_h, RO_GREEN, 255);
		/*(not "dim ? RO_GREY5 : RO_BLACK": the colours are three arguments
		  each, and that made dim lines dark red)*/
		if (abox_menu_dim(i))
			ov_text(bx + pad, y + 2 * ov_px, label, RO_GREY5);
		else
			ov_text(bx + pad, y + 2 * ov_px, label, RO_BLACK);
		if (abox_menu_submenu(i))
		{
			/*the RISC OS submenu arrow: a small right-pointing triangle*/
			int k, ah = ch / 2, ax = bx + bw - pad - ah, ay = y + (line_h - ah) / 2;
			for (k = 0; k < ah; k++)
			{
				int len = k < ah / 2 ? k + 1 : ah - k;
				ov_fill(ax, ay + k, len, 1, RO_BLACK, 255);
			}
		}
		if (abox_menu_separator(i))
		{
			/*dotted line between groups*/
			int k, sy = y + line_h - ov_px / 2;
			for (k = bx + pad / 2; k < bx + bw - pad / 2; k += 4 * ov_px)
				ov_fill(k, sy, 2 * ov_px, ov_px, RO_GREY4, 255);
		}
	}
	ov_text(bx + pad, by + bh - ch - pad, help, RO_GREY5);
}

/*On-screen keyboard: light grey keys with black borders on a dark grey
  panel; the chosen key green, Shift/Ctrl in cream while latched.*/
static void ov_keyboard(void)
{
	int units = 0, row_units = 0, last_row = abox_osk_layout[abox_osk_count - 1].row;
	int i, unit, key_h, kb_w, kb_h, kx, ky, row = -1, x = 0, ch = ov_char_h(), gap;
	const char *help = abox_osk_help(ov_w >= 900);

	for (i = 0; i < abox_osk_count; i++)
	{
		if (abox_osk_layout[i].row != row)
		{
			row = abox_osk_layout[i].row;
			row_units = 0;
		}
		row_units += abox_osk_layout[i].width;
		if (row_units > units)
			units = row_units;
	}
	unit = (ov_w * 9 / 10) / units;
	key_h = ch + 6 * ov_px;
	gap = ov_px > 1 ? ov_px : 1;
	kb_w = unit * units;
	kb_h = key_h * (last_row + 1) + ch + 4 * ov_px;
	kx = (ov_w - kb_w) / 2;
	ky = ov_h - kb_h - 6 * ov_px;
	ov_box(kx - 4 * ov_px, ky - 4 * ov_px, kb_w + 8 * ov_px, kb_h + 8 * ov_px, RO_GREY4);
	row = -1;
	for (i = 0; i < abox_osk_count; i++)
	{
		const abox_osk_key_t *k = &abox_osk_layout[i];
		int kw, tw, sel = i == abox_overlay.kb_index;
		int latched = (k->scancode == SDL_SCANCODE_LSHIFT && abox_overlay.kb_shift) ||
			      (k->scancode == SDL_SCANCODE_LCTRL && abox_overlay.kb_ctrl);
		if (k->row != row)
		{
			row = k->row;
			x = 0;
		}
		kw = k->width * unit;
		ov_fill(kx + x + gap, ky + row * key_h + gap, kw - 2 * gap, key_h - 2 * gap, RO_BLACK, 255);
		if (sel)
			ov_fill(kx + x + 2 * gap, ky + row * key_h + 2 * gap, kw - 4 * gap, key_h - 4 * gap, RO_GREEN, 255);
		else if (latched)
			ov_fill(kx + x + 2 * gap, ky + row * key_h + 2 * gap, kw - 4 * gap, key_h - 4 * gap, RO_CREAM, 255);
		else
			ov_fill(kx + x + 2 * gap, ky + row * key_h + 2 * gap, kw - 4 * gap, key_h - 4 * gap, RO_GREY1, 255);
		tw = ov_text_w(k->label);
		ov_text(kx + x + (kw - tw) / 2, ky + row * key_h + (key_h - ch) / 2, k->label, RO_BLACK);
		x += kw;
	}
	ov_text(kx, ky + key_h * (last_row + 1) + 2 * ov_px, help, RO_WHITE);
}

static void abox_draw_overlays(void)
{
	abox_turbo_state_t turbo = abox_turbo_state();

	SDL_GetRendererOutputSize(renderer, &ov_w, &ov_h);
	/*Same size as the desktop's own text: one font pixel per emulated
	  640x512 pixel*/
	ov_px = ov_h / 512;
	if (ov_px < 1)
		ov_px = 1;
	ov_find_font();
	SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

	if (turbo == ABOX_TURBO_STARTING)
		ov_bar("Starting game...", abox_turbo_progress(), 0);
	else if (turbo == ABOX_TURBO_LOADING)
		ov_bar("Fast loading...", 0, 1);
	if (abox_overlay.quit_progress > 0)
		ov_bar("Keep holding Select + Start to quit", abox_overlay.quit_progress, 0);
	if (abox_overlay.kb_open)
		ov_keyboard();
	if (abox_overlay.menu_open)
		ov_menu();
	if (abox_overlay.toast[0] && !SDL_TICKS_PASSED(SDL_GetTicks(), abox_overlay.toast_until))
	{
		int tw = ov_text_w(abox_overlay.toast), ch = ov_char_h();
		ov_box(10 * ov_px, 10 * ov_px, tw + 12 * ov_px, ch + 6 * ov_px, RO_CREAM);
		ov_text(16 * ov_px, 13 * ov_px, abox_overlay.toast, RO_BLACK);
	}
	SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
	/*Arculator clears the screen with the current draw colour: put black back*/
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
}

/*A new game may run a different ROM: look for its font again.*/
void abox_overlay_reset_font(void)
{
	sysfont_state = 0;
}

static int abox_overlay_visible(void)
{
	return abox_turbo_state() != ABOX_TURBO_OFF || abox_overlay.quit_progress > 0 || abox_overlay.kb_open ||
	       abox_overlay.menu_open || (abox_overlay.toast[0] && !SDL_TICKS_PASSED(SDL_GetTicks(), abox_overlay.toast_until));
}

/*Archimedes' Box: draw the picture through the chosen shader. Returns 0 if
  it did, so the plain picture isn't drawn too. A shader that can't run is
  explained once and then left alone until another one is chosen.*/
static int abox_shader_present(const SDL_Rect *dest, int dblscan)
{
	static char failed[sizeof(abox_settings.shader)];
	char path[ABOX_PATH_MAX + 128], folder[ABOX_PATH_MAX];
	SDL_ScaleMode mode = SDL_ScaleModeNearest;
	int ww, wh, r;

	if (!strcmp(failed, abox_settings.shader) || texture_rect.w <= 0 || texture_rect.h <= 0)
		return -1;
	SDL_GetRendererOutputSize(renderer, &ww, &wh);
	abox_shader_folder(folder, sizeof(folder));
	snprintf(path, sizeof(path), "%s%c%s", folder, ABOX_SEP, abox_settings.shader);
	SDL_GetTextureScaleMode(texture, &mode);
	SDL_SetTextureScaleMode(texture, SDL_ScaleModeNearest);
	/*Give the shader the picture's real lines. A 256-line game mode reaches
	  here either as 256 lines to be stretched (dblscan) or with every line
	  drawn twice in software (vidc_lines_doubled). Handing a CRT shader the
	  doubled 512 makes it treat the picture as high resolution or
	  interlaced, and it switches its scanlines off (crt-guest-advanced does
	  above 375 lines). Taking every other row undoes the doubling.*/
	(void)dblscan;
	if (getenv("ABOX_SHADER_DEBUG"))
	{
		static int lw, lh, ld;
		if (lw != texture_rect.w || lh != texture_rect.h || ld != vidc_lines_doubled)
			fprintf(stderr, "shader input: %dx%d doubled=%d dblscan=%d\n", texture_rect.w, texture_rect.h, vidc_lines_doubled, dblscan);
		lw = texture_rect.w; lh = texture_rect.h; ld = vidc_lines_doubled;
	}
	r = abox_shader_draw(renderer, texture, &texture_rect,
			     vidc_lines_doubled ? texture_rect.h / 2 : texture_rect.h,
			     dest, ww, wh, path);
	SDL_SetTextureScaleMode(texture, mode);
	if (r)
	{
		char msg[300];
		snprintf(failed, sizeof(failed), "%s", abox_settings.shader);
		snprintf(msg, sizeof(msg), "Shader off: %s", abox_shader_error());
		fprintf(stderr, "Archimedes' Box: %s\n", msg);
		abox_toast_ms(msg, 6000);
	}
	return r;
}

/*Last frame's source area, for video_renderer_redraw()*/
static int last_src_x, last_src_y, last_src_w, last_src_h, last_dblscan, have_last_frame;

/*Render display texture to video window.*/
void video_renderer_present(int src_x, int src_y, int src_w, int src_h, int dblscan)
{
	LOG_VIDEO_FRAMES("video_renderer_present: %d,%d + %d,%d\n", src_x, src_y, src_w, src_h);

	abox_turbo_state_t turbo = abox_turbo_state();
	last_src_x = src_x; last_src_y = src_y; last_src_w = src_w; last_src_h = src_h;
	last_dblscan = dblscan; have_last_frame = 1;
	if (turbo != ABOX_TURBO_OFF) /*Archimedes' Box: ~10 frames a second while fast-forwarding*/
	{
		static Uint32 last_turbo_present;
		Uint32 now = SDL_GetTicks();
		if (now - last_turbo_present < 100)
			return;
		last_turbo_present = now;
	}

	SDL_Rect window_rect;

	SDL_GetWindowSize(sdl_main_window, &window_rect.w, &window_rect.h);
	window_rect.x = 0;
	window_rect.y = 0;

	texture_rect.x = src_x;
	texture_rect.y = src_y;
	texture_rect.w = src_w;
	texture_rect.h = src_h;

	if (fullscreen)
	{
		if (dblscan)
			sdl_scale(video_fullscreen_scale, window_rect, &window_rect, texture_rect.w, texture_rect.h*2);
		else
			sdl_scale(video_fullscreen_scale, window_rect, &window_rect, texture_rect.w, texture_rect.h);
	}

	/*Clear the renderer backbuffer*/
	SDL_RenderClear(renderer);
/*rpclog("Present %i,%i %i,%i -> %i,%i %i,%i\n", texture_rect.x, texture_rect.y, texture_rect.w, texture_rect.h,
						window_rect.x, window_rect.y, window_rect.w, window_rect.h);*/
	/*Copy texture to backbuffer (through the shader, if one is chosen)*/
	if (!abox_settings.shader[0] || abox_shader_present(&window_rect, dblscan))
		SDL_RenderCopy(renderer, texture, &texture_rect, &window_rect);
	if (abox_overlay_visible())
		abox_draw_overlays();
	/*Present backbuffer to window*/
	SDL_RenderPresent(renderer);
}

/*Archimedes' Box: present the last frame again (with overlays) about 30
  times a second, e.g. while the in-game menu has the machine paused.*/
void video_renderer_redraw(void)
{
	static Uint32 last;
	Uint32 now = SDL_GetTicks();

	if (now - last < 33)
		return;
	last = now;
	if (have_last_frame)
		video_renderer_present(last_src_x, last_src_y, last_src_w, last_src_h, last_dblscan);
	else if (renderer)
	{
		/*Nothing drawn yet (paused straight away): overlays on black*/
		SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
		SDL_RenderClear(renderer);
		abox_draw_overlays();
		SDL_RenderPresent(renderer);
	}
}
