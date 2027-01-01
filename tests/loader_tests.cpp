// Run from an x64 Visual Studio developer prompt with tests\run.cmd.
#include "../src/source.cpp"
#include <webp/webp/encode.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void fixture(const wchar_t *name, const void *data, size_t length) {
    FILE *f = _wfopen(name, L"wb");
    CHECK(f && fwrite(data, 1, length, f) == length);
    CHECK(!fclose(f));
}

static void drop(const wchar_t *path) {
    size_t bytes = (wcslen(path) + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GHND, sizeof(DROPFILES) + bytes + sizeof(wchar_t));
    CHECK(h);
    DROPFILES *info = (DROPFILES*)GlobalLock(h);
    CHECK(info);
    info->pFiles = sizeof(*info);
    info->fWide = TRUE;
    memcpy(info + 1, path, bytes);
    GlobalUnlock(h);
    WndProc(nullptr, WM_DROPFILES, (WPARAM)h, 0);
    CHECK(pending_drop_path == path);
}

static void webp_fixtures() {
    // Wrap the two independently encoded lossless frames in a 1x1 animation.
    std::vector<u8> bytes = {
        'R','I','F','F',0,0,0,0,'W','E','B','P',
        'V','P','8','X',10,0,0,0,2,0,0,0,0,0,0,0,0,0,
        'A','N','I','M',6,0,0,0,0,0,0,0,0,0
    };
    for (int i = 0; i < 2; ++i) {
        u8 rgba[4] = {0,0,0,255};
        rgba[i] = 255;
        u8 *encoded = nullptr;
        size_t size = WebPEncodeLosslessRGBA(rgba, 1, 1, 4, &encoded);
        CHECK(encoded && size > 12 && size < 240);
        if (!i) fixture(L"static.webp", encoded, size);
        u8 header[] = {'A','N','M','F',u8(size + 4),0,0,0,
            0,0,0,0,0,0,0,0,0,0,0,0,u8(50 + i * 10),0,0,2};
        bytes.insert(bytes.end(), header, header + sizeof(header));
        bytes.insert(bytes.end(), encoded + 12, encoded + size);
        WebPFree(encoded);
    }
    DWORD length = DWORD(bytes.size() - 8);
    memcpy(bytes.data() + 4, &length, sizeof(length));
    fixture(L"animated.webp", bytes.data(), bytes.size());
}

static void drain() {
    for (int i = 0; i < 32; ++i) {
        process_file_requests();
        if (G->signals.init_step_2) {
            G->signals.init_step_2 = false;
            CHECK(load_image_post());
            G->loaded = true;
            continue;
        }
        HANDLE h = G->image_worker ? G->image_worker :
                   G->scan_worker ? G->scan_worker : G->thumb_worker;
        if (h) {
            CHECK(WaitForSingleObject(h, 15000) == WAIT_OBJECT_0);
            continue;
        }
        if (!G->pending_folder_scan && pending_drop_path.empty()) return;
    }
    CHECK(false);
}

static void cycle() {
    drop(L"images\\file2.png");
    drain();
    CHECK(G->files.Count == 2 && G->pending_thumb_uploads.Count == 2);
    process_pending_thumb_uploads();
    CHECK(G->files[0].thumb_loaded && G->files[1].thumb_loaded);
    CHECK(G->graphics.paint_canvas_uav && G->graphics.paint_canvas_preview_srv);
    CHECK(start_image_load(1 - G->current_file_index));
    drain();
    CHECK(!G->files[G->current_file_index].failed && !G->graphics.main_image.data);
}

int main() {
    // All writes including the debug log are confined to a fresh test directory.
    char tmp[MAX_PATH], dir[MAX_PATH];
    DWORD tmp_len = GetTempPathA(MAX_PATH, tmp);
    CHECK(tmp_len && tmp_len < MAX_PATH);
    CHECK(GetTempFileNameA(tmp, "cvt", 0, dir));
    CHECK(DeleteFileA(dir) && CreateDirectoryA(dir, nullptr));
    CHECK(SetCurrentDirectoryA(dir) && !_putenv_s("APPDATA", dir));
    CHECK(CreateDirectoryA("CactusViewer", nullptr));
    APPDATA_FOLDER = dir;
    debug_log_init();
    InitializeCriticalSection(&G->thumb_upload_mutex);
    G->thumb_ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(G->thumb_ready);
    G->graphics.MAX_GPU = 16384;
    WW = WH = 700;
    hwnd = CreateWindowW(L"STATIC", L"Loader test", WS_POPUP, 0, 0, WW, WH,
        nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
    CHECK(hwnd);
    init_d3d11(hwnd, WW, WH, D3D_DRIVER_TYPE_WARP);
    G->ui = UI_init_context();
    UI_d3d11_init(G->ui, G->graphics.device, G->graphics.device_ctx);
    UI_init_platform_win32(G->ui);
    char font_path[512] = {};
    CHECK(get_font_file_from_system(font_path, sizeof(font_path), "Segoe UI (TrueType)"));
    int sizes[] = {7,8,9,10,11,12,13,14,15,16,17,20};
    G->ui_font = UI_load_font_file(G->ui, font_path, 32, 126, sizes, array_size(sizes));
    CHECK(G->ui_font);
    CHECK(!UI_load_font_file(G->ui, "missing.ttf", 32, 126, sizes, array_size(sizes)));
    int capacity = G->ui->strings.capacity;
    for (int i = 0; i < 100; ++i) {
        UI_begin_frame(G->ui, 16);
        auto block = UI_push_block(G->ui, nullptr);
        block->string = "a long label";
        block->string = "small";
        CHECK(!strcmp(block->string.data, "small"));
        CHECK(!strcmp(UI_sprintf(&G->ui->strings, "%s:%i", "test", 1), "test:1"));
        CHECK(G->ui->strings.capacity == capacity);
        UI_measure_text(G->ui, G->ui_font, 12, "\x01\xff");
    }
    CHECK(strlen(UI_sprintf(&G->ui->strings, "%0*d", capacity, 0)) == capacity);
    CHECK(G->ui->strings.capacity > capacity);
    puts("PASS UI text arena, label reassignment, unsupported characters, font handling");
    G->graphics.thumbs = create_texture(nullptr, THUMBS_DIM * 2, THUMBS_DIM, false);
    CHECK(G->graphics.thumbs.srv);

    const char config[] = R"({"bg_color":[1],"settings_selected_theme":100,"settings_resetzoom":-1,"settings_copy_color_enclose_type":99})";
    fixture(L"config.json", config, sizeof(config) - 1);
    bg_color[0] = 0.25f;
    load_settings();
    CHECK(bg_color[0] == 0.25f && !G->settings_selected_theme && !G->settings_resetzoom && !G->settings_copy_color_enclose_type);
    save_settings();
    load_settings();
    G->settings_dont_resize = true;
    G->settings_calculate_histograms = true;
    G->settings_preview_thumbs = true;
    G->settings_sort = true;
    G->settings_sort_filepilot = false;
    unsigned char pixel[] = {23, 37, 44, 255};
    calculate_histogram(pixel, 4);
    CHECK(G->histo_r[23] == 1 && G->histo_g[37] == 1 && G->histo_b[44] == 1 && !G->histo_t[255]);
    CHECK(CreateDirectoryA("images", nullptr) && CreateDirectoryA("empty", nullptr));
    CHECK(stbi_write_png("images\\file10.png", 1, 1, 4, pixel, 4));
    CHECK(stbi_write_png("images\\file2.png", 1, 1, 4, pixel, 4));
    drop(L"images");
    drain();
    CHECK(G->files.Count == 2 && !wcscmp(G->files[0].file.name, L"file2.png"));
    CHECK(G->files[0].file_size && G->files[0].modified_time.dwHighDateTime);
    drop(L"empty");
    drain();
    CHECK(G->files.Count == 2);
    fixture(L"empty\\test.txt", "x", 1);
    drop(L"empty");
    drain();
    CHECK(G->files.Count == 2);
    puts("PASS settings, single pixel, sorted directory, metadata, empty and text-only directories");
    G->settings_sort = false;
    const char ppm[] = "P6\n# comment\n1 1\n255\n\x20\x09\x0a";
    fixture(L"whitespace.ppm", ppm, sizeof(ppm)-1);
    fixture(L"short.ppm", ppm, sizeof(ppm)-2);
    fixture(L"bad.png", "bad", 3);
    fixture(L"bad.gif", "bad", 3);
    drop(L"images\\file2.png");
    process_file_requests();
    CHECK(G->image_worker);
    drop(L"bad.png");
    drop(L"whitespace.ppm");
    drain();
    CHECK(!wcscmp(G->files[G->current_file_index].file.name, L"whitespace.ppm"));
    CHECK(G->histo_r[32] && G->histo_g[9] && G->histo_b[10]);
    for (auto path : {L"short.ppm", L"bad.png", L"bad.gif"}) {
        drop(path);
        drain();
        CHECK(G->files[0].failed && !G->files[0].loading && !G->graphics.paint_canvas_uav);
        CHECK(!G->anim_buffer && !G->graphics.main_image.texture.srv);
        CHECK(FAILED(save_image(Format_Png, nullptr)));
    }
    puts("PASS rapid A/B/C drops, PPM samples, invalid PNG/GIF and truncated PPM recovery");
    // Second frame uses GIF disposal 3; the third frame is transparent.
    const unsigned char gif[] = {
        'G','I','F','8','9','a',1,0,1,0,128,0,0,255,0,0,0,255,0,
        33,249,4,4,5,0,0,0,44,0,0,0,0,1,0,1,0,0,2,2,68,1,0,
        33,249,4,12,6,0,0,0,44,0,0,0,0,1,0,1,0,0,2,2,76,1,0,
        33,249,4,5,7,0,1,0,44,0,0,0,0,1,0,1,0,0,2,2,76,1,0,59
    };
    fixture(L"restore.gif", gif, sizeof(gif));
    drop(L"restore.gif");
    drain();
    CHECK(G->anim_frames == 3 && G->anim_frame_delays[2] == 70);
    CHECK(G->anim_buffer[0] == 255 && G->anim_buffer[5] == 255 && G->anim_buffer[8] == 255);
    drop(L"bad.png");
    drain();
    CHECK(!G->anim_buffer && !G->anim_frame_delays && !G->anim_frames && !G->anim_texture.srv);
    puts("PASS GIF restore-previous, frame delays, animation cleanup");
    webp_fixtures();
    drop(L"static.webp");
    drain();
    CHECK(!G->anim_frames && G->graphics.main_image.texture.srv && G->histo_r[255] == 1);
    drop(L"animated.webp");
    drain();
    CHECK(G->anim_frames == 2 && G->anim_frame_delays[0] == 50 && G->anim_frame_delays[1] == 60);
    CHECK(G->anim_buffer[0] == 255 && G->anim_buffer[5] == 255);
    puts("PASS static WebP and two-frame animated WebP pixels and delays");
    for (int i = 0; i < 3; ++i) cycle();
    DWORD before = 0, after = 0;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (int i = 0; i < 50; ++i) cycle();
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after));
    printf("50 cycles (100 PNG uploads, 50 scans, 100 thumbnails): handles %lu -> %lu\n", before, after);
    CHECK(after <= before + 3);
    G->scale = G->truescale = 1;
    G->graphics.aspect_img = G->graphics.aspect_wnd = 1;
    for (int& flag : RGBAflags) flag = 1;
    reset_image_edit();
    G->show_gui = true;
    for (int i = 0; i < 4; ++i) {
        UI_begin_frame(G->ui, 16);
        UI_check_mouse();
        update_gui();
        update_logic();
        render();
        set_framebuffer_size(&G->graphics, iv2(WW + (i % 2 == 0), WH));
        CHECK(Running && G->graphics.frame_buffer_view);
    }
    wchar_t output[] = L"output.png";
    CHECK(SUCCEEDED(save_image(Format_Png, output)));
    ImageJob decoded = {};
    decoded.path = output;
    decoded.max_dimension = 16384;
    CHECK(decode_wic(decoded) && decoded.w == 1 && decoded.h == 1);
    CHECK(DeleteFileW(output));
    puts("PASS hidden window UI, Direct3D resize, PNG export and reopen");
    stop_thumbnails();
    G->pending_thumb_uploads.clear();
    G->files.clear();
    shutdown_graphics();
    CHECK(DestroyWindow(hwnd));
    CloseHandle(G->thumb_ready);
    DeleteCriticalSection(&G->thumb_upload_mutex);
    debug_log_close();
    for (auto path : {"images\\file10.png","images\\file2.png","empty\\test.txt","bad.png",
        "bad.gif","restore.gif","whitespace.ppm","short.ppm","static.webp","animated.webp",
        "config.json","CactusViewer\\debug.log"})
        CHECK(DeleteFileA(path));
    CHECK(RemoveDirectoryA("CactusViewer") && RemoveDirectoryA("images") && RemoveDirectoryA("empty"));
    CHECK(SetCurrentDirectoryA(tmp) && RemoveDirectoryA(dir));
    puts("PASS cleanup");
}
