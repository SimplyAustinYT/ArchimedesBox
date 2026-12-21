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
#include "abox_png.h"
#include "abox_media_icons.h"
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
	/*Archimedes' Box: shaders run on OpenGL. Where they can run at all,
	  OpenGL is used from the start, shader or not, so choosing or turning
	  off a shader never has to make a new renderer (in fullscreen that
	  blanks the screen for seconds while the driver switches modes)*/
	if (abox_shader_available())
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
	if (!renderer && abox_shader_available())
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


/* ------------------------------------------------------------- bezels */

/*Archimedes' Box: the bezel picture, loaded on the video thread the first
  time it's drawn (and again when another is chosen)*/
static SDL_Texture *bezel_tex;
static char bezel_loaded[96];
static int bezel_failed;
static int bezel_w, bezel_h, bezel_hole_x, bezel_hole_y, bezel_hole_w, bezel_hole_h, bezel_has_hole;

/*Lights on the bezel, from the picture's own settings file (the PNG's name
  with .cfg, e.g. "Acorn A3010.cfg"), in the picture's pixels:
    disk_light = x y radius r g b     a glow while the disc drive runs (as
                                      the drive sound does, and the real
                                      light did)
    disk_light_image = x y            the lit light, from <name>.disk.png,
                                      placed at x,y (the bezel shows it off)
    caps_light = x y radius r g b     the same for the Caps Lock light, lit
    caps_light_image = x y            while Caps Lock is on (<name>.caps.png)
    power_light = x y radius r g b    a power light's glow, always on (the
                                      bezel draws the light itself lit), so
                                      every light shines alike
  Bezels without the file have no lights.*/
enum { LIGHT_DISK, LIGHT_CAPS, LIGHT_POWER, LIGHT_COUNT };
static const char *const light_names[LIGHT_COUNT] = { "disk", "caps", "power" };
static struct bezel_light
{
	int has, x, y, r, rgb[3];
	SDL_Texture *lit; /*its lit picture, or NULL*/
	int lit_x, lit_y, lit_w, lit_h;
	float level;      /*0 off .. 1 fully lit*/
} lights[LIGHT_COUNT];
static SDL_Texture *glow_tex;
static Uint32 lights_ticks;

static void bezel_lights_release(void)
{
	for (int k = 0; k < LIGHT_COUNT; k++)
	{
		if (lights[k].lit)
			SDL_DestroyTexture(lights[k].lit);
		memset(&lights[k], 0, sizeof(lights[k]));
	}
}

static void bezel_lights_load(const char *png_path)
{
	char path[ABOX_PATH_MAX], line[160];
	size_t n = strlen(png_path);
	FILE *f;
	bezel_lights_release();
	if (n < 4 || n + 1 > sizeof(path))
		return;
	memcpy(path, png_path, n - 4);
	strcpy(path + n - 4, ".cfg");
	if (!(f = fopen(path, "rt")))
		return;
	while (fgets(line, sizeof(line), f))
	{
		for (int k = 0; k < LIGHT_COUNT; k++)
		{
			struct bezel_light *l = &lights[k];
			char key[40];
			int x, y, r, c[3];
			snprintf(key, sizeof(key), " %s_light_image = %%d %%d", light_names[k]);
			if (sscanf(line, key, &x, &y) == 2 && x >= 0 && y >= 0 && renderer)
			{
				char lit[ABOX_PATH_MAX];
				uint8_t *rgba;
				int w, h;
				if (n + 8 > sizeof(lit))
					continue;
				memcpy(lit, png_path, n - 4);
				snprintf(lit + n - 4, sizeof(lit) - (n - 4), ".%s.png", light_names[k]);
				if ((rgba = abox_png_load(lit, &w, &h)) != NULL)
				{
					if (l->lit)
						SDL_DestroyTexture(l->lit);
					l->lit = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
					if (l->lit)
					{
						SDL_UpdateTexture(l->lit, NULL, rgba, w * 4);
						SDL_SetTextureBlendMode(l->lit, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
						SDL_SetTextureScaleMode(l->lit, SDL_ScaleModeLinear);
#endif
						l->lit_x = x, l->lit_y = y, l->lit_w = w, l->lit_h = h;
					}
					free(rgba);
				}
				continue;
			}
			snprintf(key, sizeof(key), " %s_light = %%d %%d %%d %%d %%d %%d", light_names[k]);
			if (sscanf(line, key, &x, &y, &r, &c[0], &c[1], &c[2]) == 6 && x >= 0 && y >= 0 && r > 0 && r < 500)
			{
				l->x = x, l->y = y, l->r = r;
				memcpy(l->rgb, c, sizeof(c));
				l->has = 1;
			}
		}
	}
	fclose(f);
}

/*A soft round glow (white, see-through at the edge), tinted when drawn*/
static SDL_Texture *glow_texture(void)
{
	enum { G = 64 };
	static uint32_t px[G * G];
	int x, y;
	if (glow_tex || !renderer)
		return glow_tex;
	for (y = 0; y < G; y++)
		for (x = 0; x < G; x++)
		{
			float dx = (x + 0.5f - G / 2.0f) / (G / 2.0f), dy = (y + 0.5f - G / 2.0f) / (G / 2.0f);
			float d = dx * dx + dy * dy, a = d >= 1.0f ? 0.0f : (1.0f - d) * (1.0f - d);
			px[y * G + x] = ((uint32_t)(a * 255.0f) << 24) | 0xffffff;
		}
	glow_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, G, G);
	if (glow_tex)
	{
		SDL_UpdateTexture(glow_tex, NULL, px, G * 4);
		SDL_SetTextureBlendMode(glow_tex, SDL_BLENDMODE_ADD);
#if SDL_VERSION_ATLEAST(2, 0, 12)
		SDL_SetTextureScaleMode(glow_tex, SDL_ScaleModeLinear);
#endif
	}
	return glow_tex;
}

/*The bezel's lights, drawn over it (scaled with it): full brightness at
  once when lit, as an LED is; a tenth of a second to go out*/
static void bezel_draw_lights(const SDL_Rect *whole)
{
	extern int motoron, ledcaps;
	Uint32 now = SDL_GetTicks();
	float dt = lights_ticks ? (now - lights_ticks) / 1000.0f : 0.0f;
	const int on[LIGHT_COUNT] = { motoron != 0, ledcaps != 0, 1 };
	lights_ticks = now;
	if (bezel_w <= 0 || bezel_h <= 0)
		return;
	if (dt > 0.2f)
		dt = 0.2f;
	for (int k = 0; k < LIGHT_COUNT; k++)
	{
		struct bezel_light *l = &lights[k];
		SDL_Texture *g;
		if (!l->has)
			continue;
		if (on[k])
			l->level = 1.0f;
		else
			l->level += (0.0f - l->level) * (dt * 12.0f > 1.0f ? 1.0f : dt * 12.0f);
		if (l->level < 0.02f || !(g = glow_texture()))
			continue;
		{
			float sx = (float)whole->w / bezel_w, sy = (float)whole->h / bezel_h;
			int cx = (int)(l->x * sx), cy = (int)(l->y * sy);
			int core = (int)(l->r * 1.3f * sx), halo = (int)(l->r * 4.0f * sx);
			SDL_Rect r;
			if (core < 2)
				core = 2;
			if (halo < 6)
				halo = 6;
			/*the lit light's own picture, if the bezel has one*/
			if (l->lit)
			{
				SDL_Rect p = { (int)(l->lit_x * sx), (int)(l->lit_y * sy), (int)(l->lit_w * sx + 0.999f), (int)(l->lit_h * sy + 0.999f) };
				SDL_SetTextureAlphaMod(l->lit, (Uint8)(255 * l->level));
				SDL_RenderCopy(renderer, l->lit, NULL, &p);
			}
			/*the halo round it, then the bright lens*/
			SDL_SetTextureColorMod(g, l->rgb[0], l->rgb[1], l->rgb[2]);
			SDL_SetTextureAlphaMod(g, (Uint8)(110 * l->level));
			r.x = cx - halo; r.y = cy - halo; r.w = r.h = 2 * halo;
			SDL_RenderCopy(renderer, g, NULL, &r);
			SDL_SetTextureAlphaMod(g, (Uint8)(255 * l->level));
			r.x = cx - core; r.y = cy - core; r.w = r.h = 2 * core;
			SDL_RenderCopy(renderer, g, NULL, &r);
			SDL_RenderCopy(renderer, g, NULL, &r);
		}
	}
}

static void bezel_release(void)
{
	if (bezel_tex)
		SDL_DestroyTexture(bezel_tex);
	bezel_tex = NULL;
	if (glow_tex)
		SDL_DestroyTexture(glow_tex);
	glow_tex = NULL;
	bezel_lights_release();
	bezel_loaded[0] = 0;
	bezel_failed = 0;
}

/*The bezel to draw now, or NULL*/
static SDL_Texture *bezel_current(void)
{
	char folder[ABOX_PATH_MAX], path[ABOX_PATH_MAX];
	uint8_t *rgba;
	const char *name = abox_bezel_for_game[0] ? abox_bezel_for_game : abox_settings.bezel;
	if (!abox_settings.bezel_on || !name[0] || !renderer)
		return NULL;
	if (!strcmp(bezel_loaded, name))
		return bezel_failed ? NULL : bezel_tex;
	if (bezel_tex)
		SDL_DestroyTexture(bezel_tex);
	bezel_tex = NULL;
	snprintf(bezel_loaded, sizeof(bezel_loaded), "%s", name);
	bezel_failed = 1;
	abox_bezel_folder(folder, sizeof(folder));
	{
		size_t fl = strlen(folder), bl = strlen(name);
		if (fl + bl + 2 > sizeof(path))
			return NULL;
		memcpy(path, folder, fl);
		path[fl] = ABOX_SEP;
		memcpy(path + fl + 1, name, bl + 1);
	}
	rgba = abox_png_load(path, &bezel_w, &bezel_h);
	if (!rgba)
	{
		char msg[200];
		snprintf(msg, sizeof(msg), "Couldn't read the bezel %s (an 8-bit PNG is needed)", name);
		abox_toast_ms(msg, 5000);
		rpclog("Archimedes' Box: %s\n", msg);
		return NULL;
	}
	bezel_has_hole = !abox_png_window(rgba, bezel_w, bezel_h, &bezel_hole_x, &bezel_hole_y, &bezel_hole_w, &bezel_hole_h);
	bezel_lights_load(path);
	bezel_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, bezel_w, bezel_h);
	if (bezel_tex)
	{
		SDL_UpdateTexture(bezel_tex, NULL, rgba, bezel_w * 4);
		SDL_SetTextureBlendMode(bezel_tex, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
		SDL_SetTextureScaleMode(bezel_tex, SDL_ScaleModeLinear);
#endif
		bezel_failed = 0;
		rpclog("Archimedes' Box: bezel %s, %dx%d, game window %d,%d %dx%d\n", name, bezel_w, bezel_h,
		       bezel_hole_x, bezel_hole_y, bezel_hole_w, bezel_hole_h);
	}
	free(rgba);
	return bezel_tex;
}

int video_renderer_reinit(void *main_window)
{
	bezel_release();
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
	bezel_release();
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

static void ov_release(void)
{
	if (font_tex)
		SDL_DestroyTexture(font_tex);
	font_tex = NULL;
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
		if (ch == 0xb7)
		{
			/*a middle dot between parts of a help line*/
			SDL_Rect d;
			d.w = d.h = 2 * ov_px;
			d.x = x + (ov_char_w() - d.w) / 2;
			d.y = y + (ov_char_h() - d.h) / 2;
			SDL_SetRenderDrawColor(renderer, (Uint8)r, (Uint8)g, (Uint8)b, 255);
			SDL_RenderFillRect(renderer, &d);
			continue;
		}
		if (ch < 32 || ch > 126)
			ch = '?';
		if (ch == ' ')
			continue;
		src.x = (ch - 32) * cw; src.y = 0; src.w = cw; src.h = chh;
		dst.x = x; dst.y = y; dst.w = cw * ov_px; dst.h = chh * ov_px;
		SDL_RenderCopy(renderer, ft, &src, &dst);
	}
}

/*A sunk (slabbed-in) RISC OS well: dark edge top-left, white bottom-right*/
static void ov_well(int x, int y, int w, int h)
{
	int t = ov_px;
	ov_fill(x - t, y - t, w + 2 * t, t, RO_GREY4, 255);
	ov_fill(x - t, y - t, t, h + 2 * t, RO_GREY4, 255);
	ov_fill(x - t, y + h, w + 2 * t, t, RO_WHITE, 255);
	ov_fill(x + w, y - t, t, h + 2 * t, RO_WHITE, 255);
	ov_fill(x, y, w, h, RO_GREY3, 255);
}

/*A media picture (floppy, hard disc, CD, folder), one picture pixel per
  font pixel, so it matches the desktop's own text*/
static void ov_media_icon(int x, int y, int which)
{
	int px, py;
	if (which < 0 || which >= ABOX_MEDIA_COUNT)
		return;
	for (py = 0; py < 16; py++)
		for (px = 0; px < 16; px++)
		{
			long c = abox_media_rgb(abox_media_icon[which][py][px]);
			if (c >= 0)
				ov_fill(x + px * ov_px, y + py * ov_px, ov_px, ov_px, (int)(c >> 16), (int)(c >> 8) & 0xff, (int)c & 0xff, 255);
		}
}

/*A small RISC OS window near the bottom: the game's name in the cream
  title band, what's happening in black on light grey, and a sunk green
  progress bar (sweeping while the length isn't known). A drop shadow
  lifts it off the game. media: a picture of the drive being read
  (ABOX_MEDIA_...), or -1 for none.*/
static void ov_bar(const char *title, const char *label, int progress, int animate, int media)
{
	int ch = ov_char_h(), cw = ov_char_w(), pad = 8 * ov_px, t = ov_px;
	int title_h = ch + 8 * ov_px, bar_h = 7 * ov_px, led = media >= 0 ? 16 * ov_px + cw : 0;
	int tw = ov_text_w(label) + led, nw = ov_text_w(title) + 4 * cw;
	int bw = (tw > nw ? tw : nw) + 2 * pad, bh, bx, by, x0, w, ty, ly;

	if (bw < ov_w / 3)
		bw = ov_w / 3;
	if (bw > ov_w - 8 * ov_px)
		bw = ov_w - 8 * ov_px;
	bh = title_h + t + pad + ch + pad + bar_h + pad;
	bx = (ov_w - bw) / 2;
	by = ov_h - bh - 14 * ov_px;
	/*shadow, window, title band*/
	ov_fill(bx + 4 * ov_px, by + 4 * ov_px, bw + 2 * t, bh + 2 * t, 0, 0, 0, 110);
	ov_box(bx, by, bw, bh, RO_GREY1);
	ov_fill(bx, by, bw, title_h, RO_CREAM, 255);
	ov_text(bx + (bw - ov_text_w(title)) / 2, by + (title_h - ch) / 2, title, RO_BLACK);
	ov_fill(bx, by + title_h, bw, t, RO_BLACK, 255);
	/*what's happening, with the disc light in front*/
	ly = by + title_h + t + pad;
	if (media >= 0)
		ov_media_icon(bx + (bw - tw) / 2, ly + (ch - 16 * ov_px) / 2, media);
	ov_text(bx + (bw - tw) / 2 + led, ly, label, RO_BLACK);
	/*the bar*/
	x0 = bx + pad;
	w = bw - 2 * pad;
	ty = ly + ch + pad;
	ov_well(x0, ty, w, bar_h);
	if (animate)
	{
		int seg = w / 4, pos = (int)((SDL_GetTicks() / 4) % (Uint32)(w + seg)) - seg;
		int sx = pos < 0 ? 0 : pos, ex = pos + seg > w ? w : pos + seg;
		if (ex > sx)
			ov_fill(x0 + sx, ty, ex - sx, bar_h, RO_GREEN, 255);
	}
	else if (progress > 0)
		ov_fill(x0, ty, w * (progress > 1000 ? 1000 : progress) / 1000, bar_h, RO_GREEN, 255);
}

/*The game's name for a popup's title band*/
static const char *ov_game_name(void)
{
	static char name[64];
	snprintf(name, sizeof(name), "%.60s", abox_layout_choice.game_title[0] ? abox_layout_choice.game_title : "Archimedes' Box");
	return name;
}

/*A message at the top: a cream RISC OS box, its text wrapped at spaces to
  fit the screen rather than running off the edge*/
static void ov_toast(const char *msg)
{
	int cw = ov_char_w(), ch = ov_char_h(), m = 10 * ov_px, pad = 6 * ov_px;
	int max_chars = (ov_w - 2 * m - 2 * pad) / cw, lines = 0, widest = 0, i;
	const char *starts[8];
	int lens[8];
	const char *p = msg;

	if (max_chars < 8)
		max_chars = 8;
	while (*p && lines < 8)
	{
		int n = (int)strlen(p), cut = n;
		if (n > max_chars)
		{
			cut = max_chars;
			while (cut > 0 && p[cut] != ' ')
				cut--;
			if (cut == 0)
				cut = max_chars;
		}
		starts[lines] = p;
		lens[lines] = cut;
		if (cut > widest)
			widest = cut;
		lines++;
		p += cut;
		while (*p == ' ')
			p++;
	}
	ov_fill(m + 3 * ov_px, m + 3 * ov_px, widest * cw + 2 * pad + 2 * ov_px, lines * ch + pad + 2 * ov_px, 0, 0, 0, 110);
	ov_box(m, m, widest * cw + 2 * pad, lines * ch + pad, RO_CREAM);
	for (i = 0; i < lines; i++)
	{
		char line[256];
		int n = lens[i] < (int)sizeof(line) - 1 ? lens[i] : (int)sizeof(line) - 1;
		memcpy(line, starts[i], n);
		line[n] = 0;
		ov_text(m + pad, m + pad / 2 + i * ch, line, RO_BLACK);
	}
}

/*In-game menu, like a RISC OS menu: the game's name in a cream title
  band, light grey items with black text, the chosen item in green, dotted
  lines between groups, and a strip at the bottom saying what the buttons
  do. An item "Label\tValue" has its value on the right.*/
/*The size of the current menu page's box*/
static void ov_menu_size(int *w, int *h)
{
	int n = abox_menu_count(), i, ch = ov_char_h(), cw = ov_char_w(), line_h = ch + 6 * ov_px;
	int bw = 0, title_h = ch + 10 * ov_px, pad = 8 * ov_px, foot_h = ch + 10 * ov_px, t = ov_px;
	char label[160];
	const char *title = abox_menu_title(), *help = abox_menu_help();
	for (i = 0; i < n; i++)
	{
		int lw;
		char *tab;
		abox_menu_label(i, label, sizeof(label));
		tab = strchr(label, '\t');
		lw = tab ? (int)(tab - label) * cw + 4 * cw + ov_text_w(tab + 1) : ov_text_w(label);
		lw += abox_menu_submenu(i) ? 3 * cw : 0;
		if (lw > bw)
			bw = lw;
	}
	if (ov_text_w(title) + 4 * cw > bw)
		bw = ov_text_w(title) + 4 * cw;
	if (ov_text_w(help) > bw)
		bw = ov_text_w(help);
	*w = bw + 2 * pad;
	*h = title_h + t + pad / 2 + line_h * n + pad / 2 + foot_h;
}

static void ov_menu_box(int at_x, int at_y, int is_current);

/*The in-game menu. A page opened from another (Controls, Picture, the disc
  drive...) is drawn beside the menu it came from, as RISC OS shows a
  submenu, when there's room; only the page in use takes the controller and
  mouse.*/
static void ov_menu(void)
{
	int parent = abox_menu_parent(), pw = 0, ph = 0, w, h, pad = 8 * ov_px;
	ov_fill(0, 0, ov_w, ov_h, RO_BLACK, 110); /*dim the paused game*/
	ov_menu_size(&w, &h);
	if (parent >= 0)
	{
		int page = abox_overlay.menu_page, sel = abox_overlay.menu_sel;
		abox_overlay.menu_page = parent;
		abox_overlay.menu_sel = abox_menu_parent_sel();
		ov_menu_size(&pw, &ph);
		/*side by side; in a narrow window the submenu covers the right
		  of the menu it came from (as RISC OS does near a screen edge),
		  as long as most of that menu still shows*/
		{
			int room = ov_w - 2 * pad, overlap = pw + w > room ? pw + w - room : 0;
			if (overlap <= pw / 2 && (ph > h ? ph : h) <= ov_h)
			{
				int x = (ov_w - pw - w + overlap) / 2, y = (ov_h - (ph > h ? ph : h)) / 2;
				ov_menu_box(x, y, 0);
				abox_overlay.menu_page = page;
				abox_overlay.menu_sel = sel;
				ov_menu_box(x + pw - overlap, y, 1);
				return;
			}
		}
		abox_overlay.menu_page = page;
		abox_overlay.menu_sel = sel;
	}
	ov_menu_box((ov_w - w) / 2, (ov_h - h) / 2, 1);
}

static void ov_menu_box(int at_x, int at_y, int is_current)
{
	int n = abox_menu_count(), i, ch = ov_char_h(), cw = ov_char_w(), line_h = ch + 6 * ov_px;
	int bw = 0, bh, bx, by, title_h = ch + 10 * ov_px, pad = 8 * ov_px, foot_h = ch + 10 * ov_px, t = ov_px;
	char label[160];
	const char *title = abox_menu_title(), *help = abox_menu_help();

	for (i = 0; i < n; i++)
	{
		int w;
		char *tab;
		abox_menu_label(i, label, sizeof(label));
		tab = strchr(label, '\t');
		w = tab ? (int)(tab - label) * cw + 4 * cw + ov_text_w(tab + 1) : ov_text_w(label);
		w += abox_menu_submenu(i) ? 3 * cw : 0;
		if (w > bw)
			bw = w;
	}
	if (ov_text_w(title) + 4 * cw > bw)
		bw = ov_text_w(title) + 4 * cw;
	if (ov_text_w(help) > bw)
		bw = ov_text_w(help);
	bw += 2 * pad;
	bh = title_h + t + pad / 2 + line_h * n + pad / 2 + foot_h;
	bx = at_x;
	by = at_y;
	if (is_current)
	{
		abox_overlay.menu_x = bx;
		abox_overlay.menu_y = by;
		abox_overlay.menu_w = bw;
		abox_overlay.menu_h = bh;
		abox_overlay.menu_title_h = title_h;
		abox_overlay.menu_items_y = by + title_h + t + pad / 2;
		abox_overlay.menu_line_h = line_h;
		abox_overlay.out_w = ov_w;
		abox_overlay.out_h = ov_h;
	}
	ov_box(bx, by, bw, bh, RO_GREY1);
	/*title band*/
	ov_fill(bx + t, by + t, bw - 2 * t, title_h - t, RO_CREAM, 255);
	ov_text(bx + (bw - ov_text_w(title)) / 2, by + (title_h - ch) / 2, title, RO_BLACK);
	ov_text(bx + (bw - ov_text_w(title)) / 2 + ov_px, by + (title_h - ch) / 2, title, RO_BLACK);
	ov_fill(bx, by + title_h, bw, t, RO_BLACK, 255);
	for (i = 0; i < n; i++)
	{
		int y = by + title_h + t + pad / 2 + line_h * i, ty = y + (line_h - ch) / 2;
		char *tab;
		abox_menu_label(i, label, sizeof(label));
		tab = strchr(label, '\t');
		if (tab)
			*tab++ = 0;
		if (i == abox_overlay.menu_sel)
			ov_fill(bx + t, y, bw - 2 * t, line_h, RO_GREEN, 255);
		/*(not "dim ? RO_GREY5 : RO_BLACK": the colours are three arguments
		  each, and that made dim lines dark red)*/
		if (abox_menu_dim(i))
			ov_text(bx + pad, ty, label, RO_GREY5);
		else
			ov_text(bx + pad, ty, label, RO_BLACK);
		if (tab)
			ov_text(bx + bw - pad - ov_text_w(tab), ty, tab, RO_BLACK);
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
	/*what the buttons do, under a line*/
	ov_fill(bx, by + bh - foot_h, bw, t, RO_BLACK, 255);
	ov_text(bx + pad, by + bh - foot_h + (foot_h - ch) / 2, help, RO_GREY5);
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
		ov_bar(ov_game_name(), "Starting the machine...", abox_turbo_progress(), 0, -1);
	else if (turbo == ABOX_TURBO_LOADING)
	{
		int d = abox_load_drive();
		ov_bar(ov_game_name(), d == ABOX_DRIVE_CD ? "Loading from CD, sped up" :
		       d == ABOX_DRIVE_HARD_DISC ? "Loading from hard disc, sped up" : "Loading from floppy disc, sped up", 0, 1,
		       d == ABOX_DRIVE_CD ? ABOX_MEDIA_CD : d == ABOX_DRIVE_HARD_DISC ? ABOX_MEDIA_HARD_DISC : ABOX_MEDIA_FLOPPY);
	}
	if (abox_overlay.quit_progress > 0)
		ov_bar("Quit", "Keep holding Select + Start to quit", abox_overlay.quit_progress, 0, -1);
	if (abox_overlay.kb_open)
		ov_keyboard();
	if (abox_overlay.menu_open)
		ov_menu();
	if (abox_overlay.toast[0] && !SDL_TICKS_PASSED(SDL_GetTicks(), abox_overlay.toast_until))
		ov_toast(abox_overlay.toast);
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

/*Archimedes' Box: settings changed from the in-game menu, applied to the
  renderer as it is (no new renderer: see video_renderer_create)*/
volatile int video_pending_vsync = -1, video_pending_smooth = -1;

int video_renderer_is_opengl(void)
{
	SDL_RendererInfo ri;
	return renderer && !SDL_GetRendererInfo(renderer, &ri) && !strcmp(ri.name, "opengl");
}

/*0 if done, -1 if a new renderer is needed for it*/
int video_renderer_live_change(int vsync, int smooth)
{
	if (!renderer)
		return -1;
#if SDL_VERSION_ATLEAST(2, 0, 18)
	if (vsync >= 0)
		video_pending_vsync = vsync;
#else
	if (vsync >= 0)
		return -1;
#endif
#if SDL_VERSION_ATLEAST(2, 0, 12)
	if (smooth >= 0)
		video_pending_smooth = smooth;
#else
	if (smooth >= 0)
		return -1;
#endif
	return 0;
}

static void apply_pending(void)
{
#if SDL_VERSION_ATLEAST(2, 0, 18)
	if (video_pending_vsync >= 0)
	{
		SDL_RenderSetVSync(renderer, video_pending_vsync);
		video_pending_vsync = -1;
	}
#endif
#if SDL_VERSION_ATLEAST(2, 0, 12)
	if (video_pending_smooth >= 0)
	{
		if (texture)
			SDL_SetTextureScaleMode(texture, video_pending_smooth ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
		video_pending_smooth = -1;
	}
#endif
}

/*Last frame's source area, for video_renderer_redraw()*/
static int last_src_x, last_src_y, last_src_w, last_src_h, last_dblscan, have_last_frame;

/*Render display texture to video window.*/
void video_renderer_present(int src_x, int src_y, int src_w, int src_h, int dblscan)
{
	LOG_VIDEO_FRAMES("video_renderer_present: %d,%d + %d,%d\n", src_x, src_y, src_w, src_h);

	abox_turbo_state_t turbo = abox_turbo_state();
	apply_pending();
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

	/*A bezel: stretched over the whole window, with the game in its
	  see-through middle (stretched to fill it)*/
	SDL_Texture *bezel = bezel_current();
	SDL_Rect whole = { 0, 0, 0, 0 };
	SDL_GetWindowSize(sdl_main_window, &whole.w, &whole.h);
	/*Only on a screen of the bezel's own shape (a 16:9 bezel on a 16:9
	  screen): on a 4:3 or 16:10 monitor it would be squashed or stretched,
	  so the game is shown without it. (The window is made the bezel's shape.)*/
	if (bezel && fullscreen && bezel_h > 0 && whole.h > 0)
	{
		double screen = (double)whole.w / whole.h, picture = (double)bezel_w / bezel_h;
		if (screen < picture * 0.97 || screen > picture * 1.03)
			bezel = NULL;
	}
	if (bezel && bezel_has_hole && bezel_w > 0 && bezel_h > 0)
	{
		window_rect.x = (int)((long long)bezel_hole_x * whole.w / bezel_w);
		window_rect.y = (int)((long long)bezel_hole_y * whole.h / bezel_h);
		window_rect.w = (int)((long long)(bezel_hole_x + bezel_hole_w) * whole.w / bezel_w) - window_rect.x;
		window_rect.h = (int)((long long)(bezel_hole_y + bezel_hole_h) * whole.h / bezel_h) - window_rect.y;
	}

	/*With a CRT shader, the picture is a whole number of screen pixels per
	  game pixel across: the shader's fine shadow mask (a few screen pixels
	  per repeat) otherwise beats against the game's pixel columns at, say,
	  3.03 pixels each, and shows as faint vertical stripes every hundred or
	  so pixels. Narrowed (centred) only by a little; not inside a bezel,
	  whose window is fixed.*/
	if (abox_settings.shader[0] && !(bezel && bezel_has_hole) && texture_rect.w > 0)
	{
		int k = window_rect.w / texture_rect.w, nw = k * texture_rect.w;
		if (k >= 1 && nw != window_rect.w && (window_rect.w - nw) * 100 <= window_rect.w * 12)
		{
			window_rect.x += (window_rect.w - nw) / 2;
			window_rect.w = nw;
		}
	}

	/*Clear the renderer backbuffer*/
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
/*rpclog("Present %i,%i %i,%i -> %i,%i %i,%i\n", texture_rect.x, texture_rect.y, texture_rect.w, texture_rect.h,
						window_rect.x, window_rect.y, window_rect.w, window_rect.h);*/
	/*Copy texture to backbuffer (through the shader, if one is chosen)*/
	if (!abox_settings.shader[0] || abox_shader_present(&window_rect, dblscan))
		SDL_RenderCopy(renderer, texture, &texture_rect, &window_rect);
	if (bezel)
	{
		SDL_RenderCopy(renderer, bezel, NULL, &whole);
		bezel_draw_lights(&whole);
	}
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
