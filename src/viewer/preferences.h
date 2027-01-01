#pragma once
#include <stdbool.h>
#include <stdint.h>

// Keep the Windows config.json names on both platforms. Only user choices
// belong here, never the active image, playback clock or worker state.
typedef struct ViewerPreferences
{
    float bg_color[4], checkerboard_color_1[3], checkerboard_color_2[3];
    float settings_movementmag, settings_shiftslowmag, zoom_factor;
    int32_t settings_resetpos, settings_resetzoom, settings_newfilezoom;
    int32_t settings_copy_color_format, settings_copy_color_enclose_type;
    int32_t settings_selected_theme;
    bool settings_copy_color_include_alpha, settings_copy_color_normalize_rgb;
    bool settings_autoplayGIFs, settings_preview_thumbs, settings_exif;
    bool settings_calculate_histograms, settings_movementinvert;
    bool settings_sort, settings_sort_filepilot, settings_esc_to_quit;
    bool settings_hide_status_fullscreen, settings_hide_status_with_gui;
    bool settings_start_in_fullscreen, settings_always_show_gui, settings_dont_resize;
    bool nearest_filtering, pixel_grid, checkerboard, show_metadata;
} ViewerPreferences;

enum { CV_THEME_COUNT = 5, CV_CONFIG_VERSION = 1 };

static void preferences_defaults(ViewerPreferences *p, bool thumbnails)
{
    // The caller zero-initializes ViewerState first.
    p->settings_preview_thumbs = thumbnails;
    p->settings_autoplayGIFs = p->settings_exif = true;
    p->settings_sort = p->settings_sort_filepilot = true;
    p->settings_esc_to_quit = p->checkerboard = true;
    p->settings_movementmag = 2;
    p->settings_shiftslowmag = 9;
    p->zoom_factor = 1.25f;
    for (int i = 0; i < 3; ++i)
    {
        p->bg_color[i] = 0.15f;
        p->checkerboard_color_1[i] = 0.16f;
        p->checkerboard_color_2[i] = 0.10f;
    }
}
