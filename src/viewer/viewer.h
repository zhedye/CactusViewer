#pragma once
#include "../os/platform.h"
#include "preferences.h"

typedef enum ViewerCommand
{
    CV_Previous, CV_Next, CV_First, CV_Last, CV_Reload, CV_Fullscreen,
    CV_Filter, CV_Grid, CV_Thumbnails, CV_Metadata, CV_PlayPause,
    CV_FrameBack, CV_FrameForward
} ViewerCommand;

typedef enum ViewerFit
{
    CV_Actual, CV_Contain, CV_Width, CV_Height, CV_KeepZoom, CV_RestoreZoom
} ViewerFit;

typedef struct ViewerState
{
    uint32_t current_file_index;
    bool wrap_navigation, pause_on_step;
    ViewerPreferences prefs;
    bool exif_data_visible;
    bool anim_play, dirty;
    int anim_index, anim_frames;
    uint64_t anim_frame_start;
    int *anim_frame_delays; // Borrowed until the host replaces the image.
} ViewerState;

static ViewerState viewer_defaults(bool wrap, bool thumbnails);
static ViewerFit viewer_open_fit(const ViewerPreferences *p, bool has_saved_zoom);
static double viewer_scale(int mode, int width, int height, int image_w, int image_h);
static void viewer_begin_image(ViewerState *v, int frames, int *delays, uint64_t now);
static void viewer_seek(ViewerState *v, int frame, uint64_t now);
static void viewer_command(ViewerState *v, const ViewerPlatform *os, ViewerCommand cmd, uint32_t count);
static void viewer_run(ViewerState *v, const ViewerPlatform *os, const ViewerLoop *loop);
