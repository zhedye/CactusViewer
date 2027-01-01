// No directory creation during a read or a headless --check.
static char *config_path;
static PreferencesSession config_session;

static char *linux_config_path(void)
{
    const char *root = getenv("XDG_CONFIG_HOME");
    const char *subdir = "";
    if (!root || root[0] != '/')
    {
        root = getenv("HOME");
        if (!root || root[0] != '/') return NULL;
        subdir = "/.config";
    }
    char *path = NULL;
    if (asprintf(&path, "%s%s/cactusviewer/config.json", root, subdir) < 0) return NULL;
    return path;
}

static FILE *linux_config_read(void) { return fopen(config_path, "rb"); }

static bool linux_config_replace(const char *data, size_t size)
{
    char *tmp = NULL;
    if (asprintf(&tmp, "%s.XXXXXX", config_path) < 0) return false;
    for (char *s = tmp + 1; *s; ++s)
    {
        if (*s != '/') continue;
        *s = 0;
        int result = mkdir(tmp, 0700);
        *s = '/';
        if (result && errno != EEXIST) { free(tmp); return false; }
    }
    int fd = mkstemp(tmp);
    if (fd < 0) { free(tmp); return false; }
    FILE *file = fdopen(fd, "wb");
    bool ok = file && fwrite(data, 1, size, file) == size && !fflush(file) && !fsync(fd);
    if (file)
    {
        if (fclose(file)) ok = false;
    }
    else close(fd);
    if (ok) ok = rename(tmp, config_path) == 0;
    if (!ok) unlink(tmp);
    free(tmp);
    return ok;
}

static const PreferencesIO linux_config_io = {linux_config_read, linux_config_replace};

static void load_settings(void)
{
    config_path = linux_config_path();
    if (!config_path || !preferences_load(&app.prefs, &config_session, linux_config_io))
        fprintf(stderr, "CactusViewer: cannot load preferences; leaving %s untouched.\n",
                config_path ? config_path : "configuration");
    app.exif_data_visible = app.prefs.show_metadata;
}

static void save_settings(void)
{
    app.prefs.show_metadata = app.exif_data_visible;
    if (config_path && config_session.writable &&
        !preferences_save(&app.prefs, &config_session, linux_config_io))
        fprintf(stderr, "CactusViewer: could not save %s\n", config_path);
    free(config_path);
    config_path = NULL;
}
