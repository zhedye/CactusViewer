// No window, file system, codecs, or native handles. Build as C and C++.
#include "../src/viewer/viewer.c"
#include <assert.h>
#include <stdio.h>

static ViewerState v;
static unsigned loads, fullscreen, reloads, ticks, presents;
static uint64_t time_ms;
static uint64_t clock_ms(void) { return time_ms; }
static void toggle(void) { ++fullscreen; }
static void refresh(void) { ++reloads; }
static void load(uint32_t i) { ++loads; v.current_file_index = i; }
static bool pump(void) { return ticks < 4; }
static bool prepare(void) { return ticks != 1; }
static void present(void) { ++presents; }
static bool finish(int wait)
{
    const int expected[] = {120, -1, 240, 120};
    const int frame[] = {0, 0, 1, 0};
    assert(wait == expected[ticks]);
    assert(v.anim_index == frame[ticks]);
    if (wait > 0) time_ms += (unsigned)wait;
    ++ticks;
    return true;
}

int main(void)
{
    const ViewerPlatform os = {clock_ms, toggle, refresh, load};
    const ViewerLoop loop = {pump, prepare, present, finish};
    v = viewer_defaults(false, true);
    assert(v.prefs.settings_preview_thumbs && !v.prefs.pixel_grid);
    assert(viewer_open_fit(&v.prefs, true) == CV_KeepZoom);
    v.prefs.settings_resetzoom = 1;
    assert(viewer_open_fit(&v.prefs, true) == CV_RestoreZoom);
    assert(viewer_open_fit(&v.prefs, false) == CV_Contain);
    v.prefs.settings_newfilezoom = 1;
    assert(viewer_open_fit(&v.prefs, false) == CV_Actual);
    v.prefs.settings_resetzoom = 2;
    assert(viewer_open_fit(&v.prefs, true) == CV_Width);
    v.prefs.settings_resetzoom = 3;
    assert(viewer_open_fit(&v.prefs, false) == CV_Height);
    v.prefs.settings_resetzoom = 4;
    assert(viewer_open_fit(&v.prefs, true) == CV_Actual);
    viewer_command(&v, &os, CV_Next, 0);
    viewer_command(&v, &os, CV_Previous, 3);
    assert(!loads);
    viewer_command(&v, &os, CV_Next, 3);
    assert(loads == 1 && v.current_file_index == 1);
    viewer_command(&v, &os, CV_Last, 3);
    viewer_command(&v, &os, CV_Next, 3);
    assert(loads == 2 && v.current_file_index == 2);
    v.wrap_navigation = true;
    viewer_command(&v, &os, CV_Next, 3);
    assert(v.current_file_index == 0);
    viewer_command(&v, &os, CV_Previous, 3);
    assert(v.current_file_index == 2);
    viewer_command(&v, &os, CV_Filter, 3);
    viewer_command(&v, &os, CV_Grid, 3);
    viewer_command(&v, &os, CV_Fullscreen, 3);
    viewer_command(&v, &os, CV_Reload, 3);
    assert(v.prefs.nearest_filtering && v.prefs.pixel_grid && fullscreen == 1 && reloads == 1);
    assert(viewer_scale(CV_Contain, 800, 600, 400, 400) == 1.5);
    assert(viewer_scale(CV_Width, 800, 600, 400, 400) == 2);
    assert(viewer_scale(CV_Height, 800, 600, 400, 0) == 1);
    int delays[] = {120, 240};
    time_ms = UINT32_MAX - 10u;
    viewer_begin_image(&v, 2, delays, time_ms);
    viewer_run(&v, &os, &loop);
    assert(presents == 4);
    viewer_command(&v, &os, CV_PlayPause, 3);
    assert(viewer_wait_ms(&v, time_ms) == -1);
    viewer_command(&v, &os, CV_FrameBack, 3);
    assert(v.anim_index == 1);
    viewer_begin_image(&v, 0, NULL, time_ms);
    assert(!v.anim_play && !v.anim_index && !v.anim_frame_delays);
    puts("Shared viewer state, commands, playback and host loop OK");
    return 0;
}
