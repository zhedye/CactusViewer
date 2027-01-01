// Shared by both unity builds. The OS adapter supplies only file access.
#include "preferences.h"
#include "../cJSON.h"
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct PreferencesIO
{
    FILE *(*open_read)(void); // NULL with errno == ENOENT on first launch
    bool (*replace)(const char *data, size_t size);
} PreferencesIO;

typedef struct PreferencesSession
{
    ViewerPreferences initial;
    bool writable, missing;
} PreferencesSession;

typedef enum PrefType { PrefBool, PrefInt, PrefFloat, PrefColor } PrefType;
typedef struct PrefField
{
    const char *name;
    size_t offset, size;
    PrefType type;
    double low, high;
} PrefField;

#define PREF(k,t,a,b) {#k, offsetof(ViewerPreferences,k), sizeof(((ViewerPreferences *)0)->k), t, a, b}
#define PREF_BOOL(k) PREF(k,PrefBool,0,1)
static const PrefField pref_fields[] = {
    PREF(bg_color, PrefColor, 0, 1),
    PREF(checkerboard_color_1, PrefColor, 0, 1),
    PREF(checkerboard_color_2, PrefColor, 0, 1),
    PREF(settings_movementmag, PrefFloat, 0.1, 20),
    PREF(settings_shiftslowmag, PrefFloat, 0.1, 20),
    PREF(zoom_factor, PrefFloat, 1.01f, 4),
    PREF(settings_resetpos, PrefInt, 0, 2),
    PREF(settings_resetzoom, PrefInt, 0, 4),
    PREF(settings_newfilezoom, PrefInt, 0, 1),
    PREF(settings_copy_color_format, PrefInt, 0, 2),
    PREF(settings_copy_color_enclose_type, PrefInt, 0, 3),
    PREF(settings_selected_theme, PrefInt, 0, CV_THEME_COUNT - 1),
    PREF_BOOL(settings_copy_color_include_alpha), PREF_BOOL(settings_copy_color_normalize_rgb),
    PREF_BOOL(settings_autoplayGIFs), PREF_BOOL(settings_preview_thumbs), PREF_BOOL(settings_exif),
    PREF_BOOL(settings_calculate_histograms), PREF_BOOL(settings_movementinvert),
    PREF_BOOL(settings_sort), PREF_BOOL(settings_sort_filepilot), PREF_BOOL(settings_esc_to_quit),
    PREF_BOOL(settings_hide_status_fullscreen), PREF_BOOL(settings_hide_status_with_gui),
    PREF_BOOL(settings_start_in_fullscreen), PREF_BOOL(settings_always_show_gui),
    PREF_BOOL(settings_dont_resize), PREF_BOOL(nearest_filtering), PREF_BOOL(pixel_grid),
    PREF_BOOL(checkerboard), PREF_BOOL(show_metadata)
};
#undef PREF_BOOL
#undef PREF

static void preferences_decode(ViewerPreferences *p, const cJSON *root)
{
    for (size_t i = 0; i < sizeof pref_fields / sizeof *pref_fields; ++i)
    {
        const PrefField *f = &pref_fields[i];
        void *dst = (unsigned char *)p + f->offset;
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, f->name);
        if (!item) continue;
        if (f->type == PrefColor)
        {
            int n = (int)(f->size / sizeof(float));
            if (!cJSON_IsArray(item) || cJSON_GetArraySize(item) != n) continue;
            float color[4];
            int j = 0;
            for (; j < n; ++j)
            {
                const cJSON *c = cJSON_GetArrayItem(item, j);
                if (!cJSON_IsNumber(c) || !(c->valuedouble >= 0 && c->valuedouble <= 1)) break;
                color[j] = (float)c->valuedouble;
            }
            if (j == n) memcpy(dst, color, f->size);
        }
        else if (f->type == PrefBool && cJSON_IsBool(item))
            *(bool *)dst = cJSON_IsTrue(item) != 0;
        else if (cJSON_IsNumber(item))
        {
            double x = item->valuedouble;
            if (!(x >= f->low && x <= f->high)) continue;
            if (f->type == PrefFloat) *(float *)dst = (float)x;
            if (f->type == PrefInt && x == (int32_t)x) *(int32_t *)dst = (int32_t)x;
            if (f->type == PrefBool && (x == 0 || x == 1)) *(bool *)dst = x != 0;
        }
    }
}

enum { CV_CONFIG_LIMIT = 1024 * 1024 };

// Reject broken or newer documents as a whole; never replace one on exit.
static cJSON *preferences_read(PreferencesIO io, bool *missing)
{
    *missing = false;
    errno = 0;
    FILE *file = io.open_read();
    if (!file)
    {
        *missing = errno == ENOENT;
        return *missing ? cJSON_CreateObject() : NULL;
    }
    long len = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    char *text = len > 0 && len <= CV_CONFIG_LIMIT ? (char *)malloc((size_t)len + 1) : NULL;
    cJSON *root = NULL;
    if (text && !fseek(file, 0, SEEK_SET) && fread(text, 1, len, file) == (size_t)len &&
        !memchr(text, 0, len))
    {
        text[len] = 0;
        root = cJSON_ParseWithLengthOpts(text, (size_t)len + 1, NULL, true);
    }
    free(text);
    fclose(file);
    if (cJSON_IsObject(root))
    {
        const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
        if (!version || (cJSON_IsNumber(version) && version->valuedouble == CV_CONFIG_VERSION))
            return root;
    }
    cJSON_Delete(root);
    return NULL;
}

static bool preferences_load(ViewerPreferences *p, PreferencesSession *session, PreferencesIO io)
{
    cJSON *root = preferences_read(io, &session->missing);
    session->writable = root != NULL;
    if (!root) return false;
    preferences_decode(p, root);
    memcpy(&session->initial, p, sizeof *p);
    cJSON_Delete(root);
    return true;
}

static bool preferences_put(cJSON *root, const char *name, cJSON *value)
{
    if (!value) return false;
    cJSON_DeleteItemFromObjectCaseSensitive(root, name);
    if (cJSON_AddItemToObject(root, name, value)) return true;
    cJSON_Delete(value);
    return false;
}

static bool preferences_save(const ViewerPreferences *p, PreferencesSession *session, PreferencesIO io)
{
    if (!session->writable) return false;
    if (!session->missing && !memcmp(p, &session->initial, sizeof *p)) return true;
    // Preserve unknown fields and unrelated edits from another viewer instance.
    bool missing;
    cJSON *root = preferences_read(io, &missing);
    if (!root) return false;
    bool ok = preferences_put(root, "version", cJSON_CreateNumber(CV_CONFIG_VERSION));
    for (size_t i = 0; ok && i < sizeof pref_fields / sizeof *pref_fields; ++i)
    {
        const PrefField *f = &pref_fields[i];
        const void *src = (const unsigned char *)p + f->offset;
        const void *old = (const unsigned char *)&session->initial + f->offset;
        if (!missing && !memcmp(src, old, f->size) && cJSON_GetObjectItemCaseSensitive(root, f->name)) continue;
        cJSON *item = NULL;
        switch (f->type)
        {
        case PrefBool: item = cJSON_CreateBool(*(const bool *)src); break;
        case PrefInt: item = cJSON_CreateNumber(*(const int32_t *)src); break;
        case PrefFloat: item = cJSON_CreateNumber(*(const float *)src); break;
        case PrefColor: item = cJSON_CreateFloatArray((const float *)src, (int)(f->size / sizeof(float))); break;
        }
        ok = preferences_put(root, f->name, item);
    }
    char *json = ok ? cJSON_Print(root) : NULL;
    cJSON_Delete(root);
    if (!json) return false;
    size_t len = strlen(json);
    ok = len <= CV_CONFIG_LIMIT && io.replace(json, len);
    cJSON_free(json);
    if (ok)
    {
        memcpy(&session->initial, p, sizeof *p);
        session->missing = false;
    }
    return ok;
}
