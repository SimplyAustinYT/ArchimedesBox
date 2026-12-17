/*Archimedes' Box: a small PNG reader (for bezel pictures)*/
#ifndef ABOX_PNG_H
#define ABOX_PNG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*RGBA bytes (malloc'd, top row first) of an 8-bit, non-interlaced PNG, or
  NULL if it can't be read*/
uint8_t *abox_png_decode(const uint8_t *data, size_t size, int *w, int *h);
uint8_t *abox_png_load(const char *path, int *w, int *h);
/*The see-through window in the middle of a bezel picture, where the game
  goes. Returns 0, or -1 if its middle isn't see-through.*/
int abox_png_window(const uint8_t *rgba, int w, int h, int *x, int *y, int *ww, int *wh);

#ifdef __cplusplus
}
#endif

#endif
