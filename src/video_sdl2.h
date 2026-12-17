extern void *sdl_main_window;

/*Archimedes' Box: change vsync (0/1) or smoothing (0/1) on the renderer as
  it is; -1 leaves one alone. Returns -1 if a new renderer is needed.*/
int video_renderer_live_change(int vsync, int smooth);
int video_renderer_is_opengl(void);
