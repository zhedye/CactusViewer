// Unity-built as C on Linux and as a C-compatible subset of C++ on Windows.
#include "viewer.h"
#include <string.h>

static inline ViewerState viewer_defaults(bool wrap, bool thumbnails)
{
    ViewerState v;
    memset(&v, 0, sizeof v);
    v.wrap_navigation = wrap;
    preferences_defaults(&v.prefs, thumbnails);
    v.dirty = true;
    return v;
}

// JSON uses the original Windows combo indices, not the ViewerFit values.
static inline ViewerFit viewer_open_fit(const ViewerPreferences *p, bool has_saved_zoom)
{
    switch (p->settings_resetzoom)
    {
    case 1:
        if (has_saved_zoom) return CV_RestoreZoom;
        return p->settings_newfilezoom ? CV_Actual : CV_Contain;
    case 2: return CV_Width;
    case 3: return CV_Height;
    case 4: return CV_Actual;
    default: return CV_KeepZoom;
    }
}

static inline double viewer_scale(int mode, int width, int height, int image_w, int image_h)
{
    if (width <= 0 || height <= 0 || image_w <= 0 || image_h <= 0)
        return 1;
    double x = (double)width / image_w;
    double y = (double)height / image_h;
    if (mode == CV_Width) return x;
    if (mode == CV_Height) return y;
    if (mode == CV_Contain) return x < y ? x : y;
    return 1;
}

static void viewer_seek(ViewerState *v, int frame, uint64_t now)
{
    if (frame >= v->anim_frames) frame = v->anim_frames - 1;
    v->anim_index = frame > 0 ? frame : 0;
    v->anim_frame_start = now;
    v->dirty = true;
}

static inline void viewer_begin_image(ViewerState *v, int frames, int *delays, uint64_t now)
{
    v->anim_frames = frames;
    v->anim_frame_delays = delays;
    v->anim_play = frames > 1 && v->prefs.settings_autoplayGIFs;
    viewer_seek(v, 0, now);
}

static void viewer_command(ViewerState *v, const ViewerPlatform *os, ViewerCommand cmd, uint32_t count)
{
    v->dirty = true;
    switch (cmd)
    {
    case CV_Previous:
    case CV_Next:
    case CV_First:
    case CV_Last:
    {
        if (!count || v->current_file_index >= count) return;
        uint32_t index = v->current_file_index;
        if (cmd == CV_First) index = 0;
        if (cmd == CV_Last) index = count - 1;
        if (cmd == CV_Previous)
        {
            if (!index && !v->wrap_navigation) return;
            index = index ? index - 1 : count - 1;
        }
        if (cmd == CV_Next)
        {
            if (index == count - 1 && !v->wrap_navigation) return;
            index = index == count - 1 ? 0 : index + 1;
        }
        // Only the loader commits a selection. A rejected job cannot move it.
        os->load_index(index);
    } break;
    case CV_Reload: if (count) os->reload_folder(); break;
    case CV_Fullscreen: os->toggle_fullscreen(); break;
    case CV_Filter: v->prefs.nearest_filtering = !v->prefs.nearest_filtering; break;
    case CV_Grid: v->prefs.pixel_grid = !v->prefs.pixel_grid; break;
    case CV_Thumbnails: v->prefs.settings_preview_thumbs = !v->prefs.settings_preview_thumbs; break;
    case CV_Metadata: v->exif_data_visible = !v->exif_data_visible; break;
    case CV_PlayPause:
        if (v->anim_frames > 1)
        {
            v->anim_play = !v->anim_play;
            v->anim_frame_start = os->clock_ms();
        }
        break;
    case CV_FrameBack:
    case CV_FrameForward:
        if (v->anim_frames > 1)
        {
            int i = v->anim_index + (cmd == CV_FrameBack ? -1 : 1);
            if (v->pause_on_step) v->anim_play = false;
            if (v->wrap_navigation)
            {
                if (i < 0) i = v->anim_frames - 1;
                if (i == v->anim_frames) i = 0;
            }
            viewer_seek(v, i, os->clock_ms());
        }
        break;
    }
}

static int viewer_wait_ms(const ViewerState *v, uint64_t now)
{
    if (!v->anim_play || v->anim_frames < 2 || !v->anim_frame_delays) return -1;
    int delay = v->anim_frame_delays[v->anim_index];
    if (delay <= 0) delay = 100;
    uint64_t elapsed = now - v->anim_frame_start;
    return elapsed >= (uint64_t)delay ? 0 : delay - (int)elapsed;
}

static inline void viewer_run(ViewerState *v, const ViewerPlatform *os, const ViewerLoop *loop)
{
    while (loop->pump())
    {
        bool ready = loop->prepare();
        uint64_t now = os->clock_ms();
        if (ready && viewer_wait_ms(v, now) == 0)
            viewer_seek(v, v->anim_index + 1 == v->anim_frames ? 0 : v->anim_index + 1, now);
        loop->present();
        if (!loop->finish(ready ? viewer_wait_ms(v, os->clock_ms()) : -1)) break;
    }
}
