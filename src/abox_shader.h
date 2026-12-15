/*Archimedes' Box: slang shaders (.slangp presets in the shaders folder),
  run by librashader through SDL's OpenGL renderer. See abox_shader.c.*/
#ifndef ABOX_SHADER_H
#define ABOX_SHADER_H

#include <SDL.h>

#define ABOX_SHADER_NAME_MAX 96
#define ABOX_MAX_SHADERS 32

/*1 if librashader.dll / librashader.so could be loaded*/
int abox_shader_available(void);
/*Draws the frame (frame_rect of frame, frame_h tall once double-scanned)
  through the preset into dest of a window_w x window_h window. 0 if it was
  drawn; otherwise the caller draws the picture plainly (see
  abox_shader_error for why).*/
int abox_shader_draw(SDL_Renderer *r, SDL_Texture *frame, const SDL_Rect *frame_rect, int frame_h,
		     const SDL_Rect *dest, int window_w, int window_h, const char *preset_path);
/*Frees everything tied to the renderer (call before destroying it)*/
void abox_shader_release(void);
const char *abox_shader_error(void);
/*The shaders folder (in the program folder) and the presets in it, sorted*/
void abox_shader_folder(char *out, size_t size);
int abox_shader_list(const char *folder, char names[][ABOX_SHADER_NAME_MAX], int max);

#endif
