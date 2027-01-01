#pragma once
#include <stdint.h>
#include <stdbool.h>

// Top-left pixel coordinates. Color is 0xRRGGBBAA. Strings are consumed immediately.
typedef struct CvRect { int x, y, w, h; } CvRect;
typedef struct CvCanvas CvCanvas;
struct CvCanvas
{
    void *context, *font;
    void (*box)(CvCanvas *, CvRect, uint32_t rgba, int radius);
    void (*text)(CvCanvas *, CvRect, uint32_t rgba, int size, int align, const char *);
};

static inline CvRect cv_rect(int x, int y, int w, int h)
{
    CvRect result = {x, y, w, h};
    return result;
}
