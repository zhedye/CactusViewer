#pragma once
#include "../viewer/canvas.h"
#ifdef __cplusplus
extern "C" {
#endif
// The host owns the current GL 3.3+ context, font location and buffer swap.
bool cv_gl_init(const char *const *fonts);
void cv_gl_tile(int slot, const void *pixels);
// A null xrgb reuses the last image texture for an overlay-only frame.
CvCanvas cv_gl_begin(int w, int h, int mouse_x, int mouse_y, const void *xrgb, int pitch);
void cv_gl_end(void);
void cv_gl_shutdown(void);
#ifdef __cplusplus
}
#endif
