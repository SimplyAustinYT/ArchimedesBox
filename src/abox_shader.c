/*Archimedes' Box: RetroArch-style slang shaders (.slangp presets) for the
  picture, run by librashader (https://github.com/SnowflakePowered/librashader,
  MPL-2.0, loaded at run time from librashader.dll / librashader.so next to
  the program). Needs SDL's OpenGL renderer.

  Each frame: the emulator's picture is copied into a texture of exactly the
  picture's size, librashader draws it through the preset into a texture the
  size of the window, and SDL draws that to the screen (the menus go on top
  as usual). Every bit of OpenGL state librashader might change is put back
  afterwards, so SDL's own drawing isn't disturbed.*/
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>

#define LIBRA_RUNTIME_OPENGL
#ifndef _WIN32
/*librashader.so from the program folder first, then the system's*/
extern char exname[512];
static const char *abox_librashader_so(void)
{
	static char path[600];
	snprintf(path, sizeof(path), "%slibrashader.so", exname);
	FILE *f = fopen(path, "rb");
	if (!f)
		return "librashader.so";
	fclose(f);
	return path;
}
#define LIBRASHADER_SO_PATH abox_librashader_so()
#endif
#include "librashader/librashader_ld.h"

#include "arc.h"
#include "abox.h"
#include "abox_shader.h"

/*OpenGL names this file uses (from the GL headers, kept here so no GL
  headers or libraries are needed to build)*/
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_TEXTURE_RECTANGLE 0x84F5
#define GL_TEXTURE_BINDING_RECTANGLE 0x84F6
#define GL_RGBA8 0x8058
#define GL_VIEWPORT 0x0BA2
#define GL_SCISSOR_BOX 0x0C10
#define GL_SCISSOR_TEST 0x0C11
#define GL_BLEND 0x0BE2
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_STENCIL_TEST 0x0B90
#define GL_FRAMEBUFFER_SRGB 0x8DB9
#define GL_BLEND_SRC_RGB 0x80C9
#define GL_BLEND_DST_RGB 0x80C8
#define GL_BLEND_SRC_ALPHA 0x80CB
#define GL_BLEND_DST_ALPHA 0x80CA
#define GL_BLEND_EQUATION_RGB 0x8009
#define GL_BLEND_EQUATION_ALPHA 0x883D
#define GL_COLOR_WRITEMASK 0x0C23
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_TEXTURE0 0x84C0
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#define GL_ARRAY_BUFFER 0x8892
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_ELEMENT_ARRAY_BUFFER_BINDING 0x8895
#define GL_UNIFORM_BUFFER 0x8A11
#define GL_UNIFORM_BUFFER_BINDING 0x8A28
#define GL_PIXEL_UNPACK_BUFFER 0x88EC
#define GL_PIXEL_UNPACK_BUFFER_BINDING 0x88EF
#define GL_PIXEL_PACK_BUFFER 0x88EB
#define GL_PIXEL_PACK_BUFFER_BINDING 0x88ED
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_SAMPLER_BINDING 0x8919
#define GL_MAJOR_VERSION 0x821B
#define GL_MINOR_VERSION 0x821C
#define GL_VERSION 0x1F02
#define GL_TEXTURE_MAX_LEVEL 0x813D

#ifdef _WIN32
#define GLAPI __stdcall
#else
#define GLAPI
#endif
typedef unsigned int GLenum, GLuint;
typedef int GLint, GLsizei;
typedef unsigned char GLboolean;

static struct
{
	void (GLAPI *GetIntegerv)(GLenum, GLint *);
	GLboolean (GLAPI *IsEnabled)(GLenum);
	void (GLAPI *Enable)(GLenum);
	void (GLAPI *Disable)(GLenum);
	void (GLAPI *Viewport)(GLint, GLint, GLsizei, GLsizei);
	void (GLAPI *Scissor)(GLint, GLint, GLsizei, GLsizei);
	void (GLAPI *BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
	void (GLAPI *BlendEquationSeparate)(GLenum, GLenum);
	void (GLAPI *ColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
	void (GLAPI *UseProgram)(GLuint);
	void (GLAPI *ActiveTexture)(GLenum);
	void (GLAPI *BindTexture)(GLenum, GLuint);
	void (GLAPI *BindFramebuffer)(GLenum, GLuint);
	void (GLAPI *BindVertexArray)(GLuint);
	void (GLAPI *BindBuffer)(GLenum, GLuint);
	void (GLAPI *BindSampler)(GLuint, GLuint);
	void (GLAPI *PixelStorei)(GLenum, GLint);
	const unsigned char *(GLAPI *GetString)(GLenum);
	GLenum (GLAPI *GetError)(void);
	void (GLAPI *TexParameteri)(GLenum, GLenum, GLint);
} gl;

#define STATE_UNITS 8

typedef struct
{
	GLint viewport[4], scissor_box[4], blend_src_rgb, blend_dst_rgb, blend_src_a, blend_dst_a, blend_eq_rgb, blend_eq_a;
	GLint program, active, tex2d[STATE_UNITS], texrect[STATE_UNITS], sampler[STATE_UNITS];
	GLint draw_fb, read_fb, vao, array_buf, element_buf, uniform_buf, unpack_buf, pack_buf;
	GLint unpack_align, unpack_row, pack_align, mask[4];
	GLboolean scissor, blend, depth, cull, stencil, srgb;
} gl_state_t;

static libra_instance_t libra;
static int libra_state; /*0 not tried, 1 loaded, -1 not available*/
static int gl_ready;
static libra_gl_filter_chain_t chain;
static char chain_path[ABOX_PATH_MAX];
static int chain_failed; /*the preset in chain_path couldn't be loaded*/
static SDL_Texture *src_tex, *out_tex;
static int src_w, src_h, out_w, out_h;
static size_t frame_count;
static char last_error[256];

static const void *gl_loader(const char *name)
{
	return SDL_GL_GetProcAddress(name);
}

#define LOAD(field, name) (*(void **)&gl.field = SDL_GL_GetProcAddress(name))

static int load_gl(void)
{
	if (gl_ready)
		return gl_ready > 0;
	LOAD(GetIntegerv, "glGetIntegerv"); LOAD(IsEnabled, "glIsEnabled"); LOAD(Enable, "glEnable");
	LOAD(Disable, "glDisable"); LOAD(Viewport, "glViewport"); LOAD(Scissor, "glScissor");
	LOAD(BlendFuncSeparate, "glBlendFuncSeparate"); LOAD(BlendEquationSeparate, "glBlendEquationSeparate");
	LOAD(ColorMask, "glColorMask"); LOAD(UseProgram, "glUseProgram"); LOAD(ActiveTexture, "glActiveTexture");
	LOAD(BindTexture, "glBindTexture"); LOAD(BindFramebuffer, "glBindFramebuffer");
	LOAD(BindVertexArray, "glBindVertexArray"); LOAD(BindBuffer, "glBindBuffer");
	LOAD(BindSampler, "glBindSampler"); LOAD(PixelStorei, "glPixelStorei"); LOAD(GetString, "glGetString"); LOAD(GetError, "glGetError"); LOAD(TexParameteri, "glTexParameteri");
	gl_ready = (gl.GetIntegerv && gl.IsEnabled && gl.Enable && gl.Disable && gl.Viewport && gl.Scissor &&
		    gl.BlendFuncSeparate && gl.BlendEquationSeparate && gl.ColorMask && gl.UseProgram &&
		    gl.ActiveTexture && gl.BindTexture && gl.BindFramebuffer && gl.BindVertexArray &&
		    gl.BindBuffer && gl.BindSampler && gl.PixelStorei && gl.GetString && gl.TexParameteri) ? 1 : -1;
	if (gl_ready < 0)
		snprintf(last_error, sizeof(last_error), "This graphics driver lacks OpenGL 3.3, which shaders need");
	return gl_ready > 0;
}

static void save_state(gl_state_t *s)
{
	int u;
	gl.GetIntegerv(GL_VIEWPORT, s->viewport);
	gl.GetIntegerv(GL_SCISSOR_BOX, s->scissor_box);
	gl.GetIntegerv(GL_BLEND_SRC_RGB, &s->blend_src_rgb); gl.GetIntegerv(GL_BLEND_DST_RGB, &s->blend_dst_rgb);
	gl.GetIntegerv(GL_BLEND_SRC_ALPHA, &s->blend_src_a); gl.GetIntegerv(GL_BLEND_DST_ALPHA, &s->blend_dst_a);
	gl.GetIntegerv(GL_BLEND_EQUATION_RGB, &s->blend_eq_rgb); gl.GetIntegerv(GL_BLEND_EQUATION_ALPHA, &s->blend_eq_a);
	gl.GetIntegerv(GL_COLOR_WRITEMASK, s->mask);
	gl.GetIntegerv(GL_CURRENT_PROGRAM, &s->program);
	gl.GetIntegerv(GL_ACTIVE_TEXTURE, &s->active);
	for (u = 0; u < STATE_UNITS; u++)
	{
		gl.ActiveTexture(GL_TEXTURE0 + u);
		gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &s->tex2d[u]);
		gl.GetIntegerv(GL_TEXTURE_BINDING_RECTANGLE, &s->texrect[u]);
		gl.GetIntegerv(GL_SAMPLER_BINDING, &s->sampler[u]);
	}
	gl.ActiveTexture(s->active);
	gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s->draw_fb); gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s->read_fb);
	gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &s->vao);
	gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &s->array_buf); gl.GetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &s->element_buf);
	gl.GetIntegerv(GL_UNIFORM_BUFFER_BINDING, &s->uniform_buf);
	gl.GetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &s->unpack_buf); gl.GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &s->pack_buf);
	gl.GetIntegerv(GL_UNPACK_ALIGNMENT, &s->unpack_align); gl.GetIntegerv(GL_UNPACK_ROW_LENGTH, &s->unpack_row);
	gl.GetIntegerv(GL_PACK_ALIGNMENT, &s->pack_align);
	s->scissor = gl.IsEnabled(GL_SCISSOR_TEST); s->blend = gl.IsEnabled(GL_BLEND);
	s->depth = gl.IsEnabled(GL_DEPTH_TEST); s->cull = gl.IsEnabled(GL_CULL_FACE);
	s->stencil = gl.IsEnabled(GL_STENCIL_TEST); s->srgb = gl.IsEnabled(GL_FRAMEBUFFER_SRGB);
}

static void set_enabled(GLenum cap, GLboolean on)
{
	if (on)
		gl.Enable(cap);
	else
		gl.Disable(cap);
}

static void restore_state(const gl_state_t *s)
{
	int u;
	gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, s->draw_fb); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, s->read_fb);
	gl.UseProgram(s->program);
	gl.BindVertexArray(s->vao);
	gl.BindBuffer(GL_ARRAY_BUFFER, s->array_buf); gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, s->element_buf);
	gl.BindBuffer(GL_UNIFORM_BUFFER, s->uniform_buf);
	gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, s->unpack_buf); gl.BindBuffer(GL_PIXEL_PACK_BUFFER, s->pack_buf);
	for (u = 0; u < STATE_UNITS; u++)
	{
		gl.ActiveTexture(GL_TEXTURE0 + u);
		gl.BindTexture(GL_TEXTURE_2D, s->tex2d[u]);
		gl.BindTexture(GL_TEXTURE_RECTANGLE, s->texrect[u]);
		gl.BindSampler(u, s->sampler[u]);
	}
	gl.ActiveTexture(s->active);
	gl.Viewport(s->viewport[0], s->viewport[1], s->viewport[2], s->viewport[3]);
	gl.Scissor(s->scissor_box[0], s->scissor_box[1], s->scissor_box[2], s->scissor_box[3]);
	gl.BlendFuncSeparate(s->blend_src_rgb, s->blend_dst_rgb, s->blend_src_a, s->blend_dst_a);
	gl.BlendEquationSeparate(s->blend_eq_rgb, s->blend_eq_a);
	gl.ColorMask(s->mask[0], s->mask[1], s->mask[2], s->mask[3]);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, s->unpack_align); gl.PixelStorei(GL_UNPACK_ROW_LENGTH, s->unpack_row);
	gl.PixelStorei(GL_PACK_ALIGNMENT, s->pack_align);
	set_enabled(GL_SCISSOR_TEST, s->scissor); set_enabled(GL_BLEND, s->blend);
	set_enabled(GL_DEPTH_TEST, s->depth); set_enabled(GL_CULL_FACE, s->cull);
	set_enabled(GL_STENCIL_TEST, s->stencil); set_enabled(GL_FRAMEBUFFER_SRGB, s->srgb);
}

int abox_shader_available(void)
{
	if (!libra_state)
	{
		libra = librashader_load_instance();
		libra_state = libra.instance_loaded ? 1 : -1;
		if (libra_state < 0)
			snprintf(last_error, sizeof(last_error), "librashader isn't installed next to the program");
		fprintf(stderr, "Archimedes' Box: librashader %s\n", libra_state > 0 ? "loaded" : "not found");
	}
	return libra_state > 0;
}

const char *abox_shader_error(void)
{
	return last_error;
}

static void error_text(libra_error_t e, const char *what)
{
	char *msg = NULL;
	if (e && libra.error_write(e, &msg) == 0 && msg)
	{
		snprintf(last_error, sizeof(last_error), "%s: %s", what, msg);
		libra.error_free_string(&msg);
	}
	else
		snprintf(last_error, sizeof(last_error), "%s", what);
	if (e)
		libra.error_free(&e);
	rpclog("Archimedes' Box shader: %s\n", last_error);
	fprintf(stderr, "Archimedes' Box shader: %s\n", last_error);
}

static void free_chain(void)
{
	if (chain)
		libra.gl_filter_chain_free(&chain);
	chain = NULL;
	chain_path[0] = 0;
	chain_failed = 0;
}

void abox_shader_release(void)
{
	free_chain();
	if (src_tex)
		SDL_DestroyTexture(src_tex);
	if (out_tex)
		SDL_DestroyTexture(out_tex);
	src_tex = out_tex = NULL;
	src_w = src_h = out_w = out_h = 0;
}

static int load_chain(const char *path)
{
	libra_shader_preset_t preset = NULL;
	filter_chain_gl_opt_t opt;
	libra_error_t e;
	GLint major = 3, minor = 3;

	free_chain();
	snprintf(chain_path, sizeof(chain_path), "%s", path);
	e = libra.preset_create(path, &preset);
	if (e)
	{
		error_text(e, "Can't read the shader preset");
		chain_failed = 1;
		return -1;
	}
	gl.GetIntegerv(GL_MAJOR_VERSION, &major);
	gl.GetIntegerv(GL_MINOR_VERSION, &minor);
	memset(&opt, 0, sizeof(opt));
	opt.version = LIBRASHADER_CURRENT_VERSION;
	opt.glsl_version = (major > 4 || (major == 4 && minor >= 6)) ? 460 : major == 4 ? 400 + minor * 10 : 330;
	opt.use_dsa = major > 4 || (major == 4 && minor >= 5);
	{
		gl_state_t s;
		save_state(&s);
		e = libra.gl_filter_chain_create(&preset, gl_loader, &opt, &chain);
		restore_state(&s);
	}
	if (preset)
		libra.preset_free(&preset);
	if (e)
	{
		chain = NULL;
		error_text(e, "Can't set up the shader");
		chain_failed = 1;
		return -1;
	}
	frame_count = 0;
	last_error[0] = 0;
	fprintf(stderr, "Archimedes' Box: shader loaded: %s (OpenGL %d.%d)\n", path, major, minor);
	return 0;
}

/*The OpenGL name of an SDL texture (SDL's OpenGL renderer)*/
static GLuint gl_name(SDL_Texture *t, int *rect)
{
	GLint name2d = 0, namerect = 0;
	float w, h;
	if (SDL_GL_BindTexture(t, &w, &h))
		return 0;
	gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &name2d);
	gl.GetIntegerv(GL_TEXTURE_BINDING_RECTANGLE, &namerect);
	SDL_GL_UnbindTexture(t);
	*rect = name2d == 0 && namerect != 0;
	return name2d ? (GLuint)name2d : (GLuint)namerect;
}

static int make_target(SDL_Renderer *r, SDL_Texture **t, int *tw, int *th, int w, int h)
{
	if (*t && *tw == w && *th == h)
		return 0;
	if (*t)
		SDL_DestroyTexture(*t);
	*t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
	*tw = w; *th = h;
	if (*t)
		SDL_SetTextureBlendMode(*t, SDL_BLENDMODE_NONE);
	return *t ? 0 : -1;
}

int abox_shader_draw(SDL_Renderer *r, SDL_Texture *frame, const SDL_Rect *frame_rect, int frame_h,
		     const SDL_Rect *dest, int window_w, int window_h, const char *preset_path)
{
	SDL_RendererInfo info;
	libra_image_gl_t in, out;
	libra_viewport_t vp;
	frame_gl_opt_t fo;
	libra_error_t e;
	gl_state_t s;
	int rect_in, rect_out;
	SDL_Rect whole;

	if (!preset_path || !*preset_path || !abox_shader_available())
		return -1;
	if (SDL_GetRendererInfo(r, &info) || strcmp(info.name, "opengl"))
	{
		snprintf(last_error, sizeof(last_error), "Shaders need OpenGL, which the graphics driver did not provide");
		return -1;
	}
	if (!load_gl())
		return -1;
	if (strcmp(chain_path, preset_path))
		load_chain(preset_path);
	if (!chain || chain_failed)
	{
		if (!last_error[0])
			snprintf(last_error, sizeof(last_error), "The shader couldn't be set up");
		return -1;
	}
	if (make_target(r, &src_tex, &src_w, &src_h, frame_rect->w, frame_h) ||
	    make_target(r, &out_tex, &out_w, &out_h, window_w, window_h))
	{
		snprintf(last_error, sizeof(last_error), "Can't make the shader's pictures (%dx%d, %dx%d): %s",
			 frame_rect->w, frame_h, window_w, window_h, SDL_GetError());
		return -1;
	}

	/*1. The picture, exactly its own size (double-scanned modes doubled)*/
	SDL_SetRenderTarget(r, src_tex);
	SDL_RenderCopy(r, frame, frame_rect, NULL);
	SDL_SetRenderTarget(r, out_tex);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
	SDL_RenderClear(r);
	SDL_SetRenderTarget(r, NULL);
	SDL_RenderFlush(r);

	/*2. Through the shader into the window-sized picture*/
	in.handle = gl_name(src_tex, &rect_in);
	out.handle = gl_name(out_tex, &rect_out);
	if (!in.handle || !out.handle || rect_in || rect_out)
	{
		snprintf(last_error, sizeof(last_error), "The graphics driver's textures can't be used for shaders");
		return -1;
	}
	/*SDL's textures leave the mipmap limit at its default, which makes
	  OpenGL treat them as incomplete (they read as black) under the
	  samplers librashader uses: they only have the one level*/
	save_state(&s);
	gl.ActiveTexture(GL_TEXTURE0);
	gl.BindTexture(GL_TEXTURE_2D, in.handle);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	gl.BindTexture(GL_TEXTURE_2D, out.handle);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	restore_state(&s);
	in.format = out.format = GL_RGBA8;
	in.width = src_w; in.height = src_h;
	out.width = out_w; out.height = out_h;
	/*OpenGL counts up from the bottom*/
	vp.x = (float)dest->x;
	vp.y = (float)(window_h - dest->y - dest->h);
	vp.width = dest->w;
	vp.height = dest->h;
	memset(&fo, 0, sizeof(fo));
	fo.version = LIBRASHADER_CURRENT_VERSION;
	fo.frame_direction = 1;
	fo.total_subframes = 1;
	fo.current_subframe = 1;
	save_state(&s);
	e = libra.gl_filter_chain_frame(&chain, frame_count++, in, out, &vp, NULL, &fo);
	restore_state(&s);
	if (e)
	{
		error_text(e, "The shader failed");
		chain_failed = 1;
		return -1;
	}

	/*3. On to the screen*/
	whole.x = whole.y = 0; whole.w = out_w; whole.h = out_h;
	SDL_RenderCopy(r, out_tex, NULL, &whole);
	return 0;
}

static int name_cmp(const void *a, const void *b)
{
	return SDL_strcasecmp((const char *)a, (const char *)b);
}

int abox_shader_list(const char *folder, char names[][ABOX_SHADER_NAME_MAX], int max)
{
	DIR *d = opendir(folder);
	struct dirent *ent;
	int n = 0;
	if (!d)
		return 0;
	while (n < max && (ent = readdir(d)))
	{
		size_t l = strlen(ent->d_name);
		if (l > 7 && l < ABOX_SHADER_NAME_MAX && !SDL_strcasecmp(ent->d_name + l - 7, ".slangp"))
			snprintf(names[n++], ABOX_SHADER_NAME_MAX, "%s", ent->d_name);
	}
	closedir(d);
	qsort(names, n, ABOX_SHADER_NAME_MAX, name_cmp);
	return n;
}

void abox_shader_folder(char *out, size_t size)
{
	snprintf(out, size, "%sshaders", exname);
}
