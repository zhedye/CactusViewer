// Run against the bundled cJSON in C and in the Windows unity-build language.
#include "../src/cJSON.c"
#include "../src/viewer/preferences.c"
#include <assert.h>

static const char *input;
static char output[8192];
static int writes;
static bool fail_write;

static FILE *open_config(void)
{
    if (!input) { errno = ENOENT; return NULL; }
    FILE *f = tmpfile();
    assert(f && fputs(input, f) >= 0);
    return f;
}

static bool replace_config(const char *data, size_t n)
{
    if (fail_write) return false;
    assert(n < sizeof output);
    memcpy(output, data, n);
    output[n] = 0;
    input = output;
    ++writes;
    return true;
}

int main(void)
{
    const PreferencesIO io = {open_config, replace_config};
    PreferencesSession s;
    ViewerPreferences defaults;
    memset(&defaults, 0, sizeof defaults);
    preferences_defaults(&defaults, true);
    ViewerPreferences p = defaults;
    assert(preferences_load(&p, &s, io) && s.missing);
    assert(preferences_save(&p, &s, io) && writes == 1);
    assert(preferences_save(&p, &s, io) && writes == 1);
    cJSON *root = cJSON_Parse(output);
    assert(root && cJSON_GetArraySize(root) == 1 + (int)(sizeof pref_fields / sizeof *pref_fields));
    cJSON_Delete(root);

    input = "{\"bg_color\":[0.25,0,0.5,1],\"settings_autoplayGIFs\":false,"
            "\"nearest_filtering\":1,\"settings_selected_theme\":4,\"settings_resetzoom\":3,"
            "\"settings_copy_color_enclose_type\":3,\"settings_shiftslowmag\":0.1,"
            "\"checkerboard_color_2\":[0,0,2],\"settings_resetpos\":1.5,"
            "\"settings_newfilezoom\":2,\"settings_copy_color_format\":-1,"
            "\"settings_movementmag\":99,\"pixel_grid\":\"true\",\"zoom_factor\":0,"
            "\"extension\":{\"value\":123}}";
    assert(preferences_load(&p, &s, io) && !s.missing);
    assert(p.bg_color[0] == .25f && p.bg_color[3] == 1 && !p.settings_autoplayGIFs);
    assert(p.nearest_filtering && p.settings_selected_theme == 4 && p.settings_resetzoom == 3);
    assert(p.settings_copy_color_enclose_type == 3 && p.settings_shiftslowmag == .1f);
    assert(p.checkerboard_color_2[0] == .1f && !p.settings_resetpos && !p.settings_newfilezoom);
    assert(!p.settings_copy_color_format && p.settings_movementmag == 2 && !p.pixel_grid);
    assert(p.zoom_factor == 1.25f);
    p.pixel_grid = true;
    p.zoom_factor = 1.01f;
    fail_write = true;
    assert(!preferences_save(&p, &s, io) && writes == 1);
    fail_write = false;
    assert(preferences_save(&p, &s, io) && writes == 2);
    ViewerPreferences q = defaults;
    assert(preferences_load(&q, &s, io) && q.pixel_grid && q.zoom_factor == 1.01f);
    assert(!q.settings_autoplayGIFs && q.settings_selected_theme == 4 && strstr(output, "extension"));

    // A second instance saved an unrelated change between our load and save.
    input = "{\"settings_selected_theme\":2,\"extension\":123}";
    q.show_metadata = true;
    assert(preferences_save(&q, &s, io));
    p = defaults;
    assert(preferences_load(&p, &s, io) && p.settings_selected_theme == 2 && p.show_metadata);
    input = "{";
    p.pixel_grid = !p.pixel_grid;
    assert(!preferences_save(&p, &s, io));
    const char *broken[] = {"", "{", "[]", "{} trailing", "{\"version\":2}", "{\"version\":false}"};
    for (size_t i = 0; i < sizeof broken / sizeof *broken; ++i)
    {
        input = broken[i];
        assert(!preferences_load(&p, &s, io));
        assert(!preferences_save(&p, &s, io) && writes == 3);
    }
    puts("Shared preferences: defaults, legacy JSON, validation, merge and failed writes OK");
    return 0;
}
