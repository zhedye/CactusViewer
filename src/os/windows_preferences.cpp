static_assert((int)UI_Theme_Count == CV_THEME_COUNT, "Update the shared theme range");
static PreferencesSession config_session;

static FILE *win_config_read()
{
    return _wfopen((APPDATA_FOLDER + L"\\config.json").c_str(), L"rb");
}

static bool win_config_replace(const char *data, size_t size)
{
    wchar_t tmp[MAX_PATH];
    const std::wstring path = APPDATA_FOLDER + L"\\config.json";
    if (!GetTempFileNameW(APPDATA_FOLDER.c_str(), L"cvt", 0, tmp)) return false;
    HANDLE file = CreateFileW(tmp, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = false;
    if (file != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        ok = WriteFile(file, data, (DWORD)size, &written, nullptr) &&
             written == size && FlushFileBuffers(file);
        if (!CloseHandle(file)) ok = false;
    }
    if (ok) ok = MoveFileExW(tmp, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(tmp);
    return ok;
}

static const PreferencesIO win_config_io = {win_config_read, win_config_replace};

static void load_settings()
{
    if (APPDATA_FOLDER.empty() || !preferences_load(&G->viewer.prefs, &config_session, win_config_io))
        DLOG_ERROR("Cannot load config.json; preferences will not be overwritten");
}

static void save_settings()
{
    if (config_session.writable && !preferences_save(&G->viewer.prefs, &config_session, win_config_io))
        DLOG_ERROR("Failed to save config.json");
}
