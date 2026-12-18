/*Archimedes' Box - controllers, hotkeys, in-game menu and on-screen keyboard.
  See abox_pad.c. Licensed under GPL v2.0, see COPYING.*/
#ifndef ABOX_PAD_H
#define ABOX_PAD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stddef.h>

typedef struct abox_osk_key_t
{
	int row, width;      /*width in half key-units*/
	const char *label;
	int scancode;
} abox_osk_key_t;

extern const abox_osk_key_t abox_osk_layout[];
extern const int abox_osk_count;

/*What the overlays should show (read by video_sdl2.c)*/
typedef struct abox_overlay_t
{
	int menu_open, menu_sel, menu_page;
	int kb_open, kb_index, kb_shift, kb_ctrl;
	int kb_assign;       /*choosing a key for pad button kb_assign-1*/
	int quit_progress;   /*0-1000 while Select+Start is held*/
	int pads;            /*controllers connected*/
	char toast[192];
	uint32_t toast_until;
	/*Where the menu was last drawn, in output pixels (video_sdl2.c), so
	  the mouse can use it: the window, its title bar, the first item*/
	int menu_by_desk; /*the menu was last used with keyboard or mouse: its help says so*/
	int menu_x, menu_y, menu_w, menu_h, menu_title_h, menu_items_y, menu_line_h, out_w, out_h;
} abox_overlay_t;

extern abox_overlay_t abox_overlay;

/*Requests handled by the main loops (wx-win32.c / wx-sdl2.c)*/
enum { ABOX_FS_NONE = 0, ABOX_FS_ENTER, ABOX_FS_LEAVE, ABOX_FS_MOVE };
extern volatile int abox_fullscreen_request;
/*Set when the window frame setting changes: the window thread applies it*/
extern volatile int abox_frame_request;
extern volatile int abox_quit_request;
/*Save states: the in-game menu asks, the emulation loop does it*/
enum { ABOX_STATE_NONE, ABOX_STATE_SAVE, ABOX_STATE_LOAD };
extern volatile int abox_state_request;
extern int abox_state_slot; /*1-4*/
extern volatile int abox_reset_request;
/*The in-game menu frees the mouse to click it, and takes it back after*/
enum { ABOX_MOUSE_NONE = 0, ABOX_MOUSE_FREE, ABOX_MOUSE_CAPTURE };
extern volatile int abox_mouse_request;
/*The pointer over the game window: client pixels, the window's client
  size and the left button; 0 if it isn't over the window (wx-win32.c,
  wx-sdl2.c)*/
int abox_window_pointer(int *x, int *y, int *w, int *h, int *left);

void abox_pad_init(void);           /*after SDL_Init*/
void abox_pad_debug_show(void);     /*ABOX_SHOW=menu|keyboard*/
void abox_overlay_reset_font(void); /*video_sdl2.c: re-read the ROM font*/
void abox_pad_apply_controls(void); /*after abox_controls changes*/
void abox_pad_native_joysticks(void); /*after the controller layouts setting changes*/
void abox_pad_poll(void);           /*every emulation slice*/
int abox_pad_paused(void);          /*in-game menu open: don't run the machine*/
void abox_pad_take_mouse(int *dx, int *dy);
int abox_pad_mouse_buttons(void);
void abox_toast(const char *text);
void abox_toast_ms(const char *text, int ms);
/*Shown when the game starts: how its controls were chosen*/
extern char abox_launch_note[192];
int abox_menu_count(void);
/*The page the current one was opened from (-1 on the main page), and the
  opening item's place on it: drawn beside it, as a RISC OS submenu*/
int abox_menu_parent(void);
int abox_menu_parent_sel(void);
void abox_menu_label(int item, char *out, size_t size);
int abox_menu_selectable(int item); /*0 for information lines*/
int abox_menu_dim(int item);        /*notes, drawn in grey*/
/*1 if the item opens a submenu (drawn with an arrow)*/
int abox_menu_submenu(int index);
/*1 if a dotted line separates this item from the next*/
int abox_menu_separator(int index);
const char *abox_menu_title(void);
const char *abox_menu_help(void);
const char *abox_osk_help(int wide);

struct SDL_Window;
void abox_place_on_monitor(struct SDL_Window *window);

#ifdef __cplusplus
}
#endif

#endif
