#pragma once
#include "viewer.h"

// Native services stay outside the original immediate-mode widget code.
typedef enum UiAction {
    UiNone, UiOpen, UiSave, UiCopy, UiDelete, UiShuffle, UiReload, UiSelect,
    UiFit, UiZoom, UiRotate, UiClear, UiCopyColor
} UiAction;

typedef struct UiEdits {
    float hue, saturation, contrast, brightness, gamma, blur_scale;
    int blur_samples;
    bool srgb, blur;
} UiEdits;

typedef struct UiHost {
    ViewerState *viewer;
    const ViewerPlatform *os;
    int (*thumbnail)(int);
    int count, w, h, turn, channels, x, y, wheel;
    int press, release, held;
    bool inside, dragging, fullscreen, loading, ctrl, shift, inspect, modal;
    bool config, edit, crop, paint, brush_aa, new_image, repaint;
    int crop_x, crop_y, crop_w, crop_h;
    double zoom, pixel_x, pixel_y;
    const unsigned char *pixels;
    unsigned char rgba[4];
    float brush[4], radius;
    UiEdits edits;
    const char *make, *model, *date;
    void *exif;
    uint64_t alert_until;
    char alert[192], color[64];
    UiAction action;
    int value;
    double scale;
} UiHost;

#ifdef __cplusplus
extern "C" {
#endif
void cv_ui_frame(UiHost *host);
bool cv_ui_hit(int x, int y);
void *cv_read_exif(const unsigned char *data, unsigned bytes);
void cv_free_exif(void *info);
#ifdef __cplusplus
}
#endif
