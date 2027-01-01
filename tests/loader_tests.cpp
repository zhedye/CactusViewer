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

static void test_sort_and_alerts() {
    CHECK(natural_wcscmp(L"pic2147483648.png", L"pic2147483649.png") < 0);
    CHECK(natural_wcscmp(L"pic99999999999999999999", L"pic100000000000000000000") < 0);
    CHECK(natural_wcscmp(L"x0000002b99", L"x2b100") < 0);
    CHECK(natural_wcscmp(L"x0", L"x000") < 0);
    CHECK(natural_wcscmp(L"A20", L"a20") == 0);
    CHECK(check_valid_extention(L".GiF") == TYPE_GIF);
    CHECK(check_valid_extention(L".WeBp") == TYPE_WEBP);
    CHECK(check_valid_extention(L".PPM") == TYPE_PPM);
    for (auto ext : {L".HEIC", L".heif", L".hIf", L".AVIF", L".heics", L".HeIfS", L".avifs"})
        CHECK(check_valid_extention(ext) == TYPE_HEIF);
    ULONGLONG start = GetTickCount64();
    push_alert("Test alert", Alert_Info);
    ULONGLONG expires = G->alert.expires_at_ms;
    CHECK(expires >= start + 5000 && expires <= GetTickCount64() + 5000);
    for (int i = 0; i < 1000; ++i) CHECK(alert_timeout(expires - 100) == 100);
    CHECK(alert_timeout(expires) == 0 && alert_timeout(expires + 1) == 0);
    G->alert.expires_at_ms = 0;
    CHECK(alert_timeout(expires) == INFINITE);
    puts("PASS numeric sorting beyond 64 bits, extension dispatch, elapsed-time alert deadline");
}

static void test_ui_growth() {
    auto ctx = G->ui;
    auto font = G->ui_font;
    auto backend = (UI_D3D11_Context*)ctx->backend_context;
    UI_begin_frame(ctx, 16);
    int cursor = 0;
    CHECK(UI_next_codepoint("\xf0\x9f\x8c\xb5", 4, cursor) == 0x1f335 && cursor == 4);
    cursor = 0;
    CHECK(UI_next_codepoint("\xe4\xb8", 2, cursor) == 0xfffd && cursor == 2);
    cursor = 0;
    CHECK(UI_next_codepoint("\xed\xa0\x80", 3, cursor) == 0xfffd);
    char label[] = u8"éΩЖ中";
    v2 measured = UI_measure_text(ctx, font, 16, label);
    size_t entries = font->glyphs->entries.size();
    CHECK(measured.x > 0 && UI_measure_text_upto_pixels(ctx, font, 16, label, 1) == 2);
    CHECK(UI_measure_text(ctx, font, 16, "#FF0080").x > 0);
    v2 drawn = UI_push_text(ctx, font, UI_color4_sld_u32(0xffffffff), 16, v2(1), label, 0, 16);
    CHECK(ctx->vertices.count == 4 && measured.x == drawn.x && font->glyphs->entries.size() == entries);
    int index = 0;
    CHECK(UI_font_size_exists(font, 16, &index));
    auto glyph = UI_glyph(ctx, font, index, 0x00e9);
    CHECK(glyph->y0 >= font->glyphs->first_row && glyph->x1 > glyph->x0);
    bool cjk = font->glyphs->face_for(ctx->ft_lib, 0x4e2d) != nullptr;
    if (cjk) {
        glyph = UI_glyph(ctx, font, index, 0x4e2d);
        CHECK(glyph->y0 >= font->glyphs->first_row && glyph->advance_x > 0);
    }
    auto atlas = backend->textures[font->texture_handle].texture;
    bool ink = false;
    for (int y = glyph->y0; !ink && y < glyph->y1; ++y)
        for (int x = glyph->x0; !ink && x < glyph->x1; ++x)
            ink = read_texture_pixel(atlas, iv2(x, y)).x > 0;
    CHECK(ink);
    font->glyphs->full = true;
    UI_begin_frame(ctx, 16);
    CHECK(font->glyphs->entries.empty());
    CHECK(UI_measure_text(ctx, font, 16, label).x == measured.x);
    UI_Vertex vertex = {};
    vertex.texture_id = -1;
    ctx->vertices.resize(25001, vertex);
    UI_render(ctx);
    CHECK(backend->vertex_capacity >= 25001);
    D3D11_BUFFER_DESC desc = {};
    backend->vertex_buffer->GetDesc(&desc);
    CHECK(desc.ByteWidth == backend->vertex_capacity * sizeof(UI_Vertex));
    D3D11_SHADER_RESOURCE_VIEW_DESC view = {};
    backend->vertex_SRV->GetDesc(&view);
    CHECK(view.Buffer.NumElements == backend->vertex_capacity);
    CHECK(!UI_reserve_vertices(backend, UINT_MAX) && backend->vertex_buffer);
    ctx->vertices.reset_count();
    UI_begin_frame(ctx, 16);
    CvCanvas canvas = UI_canvas(ctx, font);
    ViewerState viewer = viewer_defaults(false, false);
    CvControls panel = {};
    panel.panel = PanelSettings;
    CvInput input = {WW, WH, 0, 0, false, false, false, 0};
    cv_ui(&panel, &viewer, &canvas, input, 1, 1, true);
    UI_end_frame(ctx);
    UI_render(ctx);
    CHECK(ctx->vertices.count > 100 && ctx->renderer.draw == UI_d3d11_render);
    ctx->vertices.reset_count();
    printf("PASS UTF-8, glyph reuse and GPU readback (CJK font: %s), 25001 UI vertices\n", cjk ? "yes" : "unavailable");
}

static void test_histogram_cache() {
    ImageJob job = {};
    job.path = L"histogram.ppm";
    job.type = TYPE_PPM;
    job.max_dimension = 1024;
    const char first[] = "P6\n1 1\n255\n\x01\x02\x03";
    const char changed[] = "P6\n# updated\n1 1\n255\n\x09\x08\x07";
    fixture(job.path.c_str(), first, sizeof(first) - 1);
    auto version = file_version(job.path.c_str());
    CHECK(decode_ppm(job));
    CHECK(!load_histogram(job, version) && job.histogram.r[1] == 1);
    job.histogram = {};
    CHECK(load_histogram(job, version) && job.histogram.r[1] == 1);
    fixture(job.path.c_str(), changed, sizeof(changed) - 1);
    free(job.pixels);
    job.pixels = nullptr;
    CHECK(decode_ppm(job));
    CHECK(!load_histogram(job, file_version(job.path.c_str())) && job.histogram.r[9] == 1);
    CHECK(!load_histogram(job, version)); // file changed during the read
    CHECK(DeleteFileW(job.path.c_str()));
    puts("PASS histogram cache hit, replacement and concurrent-change invalidation");
}

static void click_gallery_tile(int index) {
    G->show_gui = true;
    auto frame = []() {
        UI_begin_frame(G->ui, 16);
        UI_check_mouse();
        update_gui();
        UI_end_frame(G->ui);
    };
    // Wait until the preceding selection has finished scrolling.
    for (int i = 0; i < 24; ++i) frame();
    auto blocks = UI_get_current_frame_buffer(G->ui);
    UI_Block *tile = nullptr;
    int n = 0;
    for (int i = 0; i < blocks->count; ++i) {
        auto& b = (*blocks)[i];
        if ((b.flags & UI_Block_Flags_thumb) && n++ == index) tile = &b;
    }
    CHECK(tile && tile->style.misc == thumbnail_slot(index));
    G->keys.Mouse = tile->position + tile->size * 0.5f;
    frame();
    G->keys.K[MouseL].dn = G->keys.K[MouseL].on = true;
    frame();
    G->keys.K[MouseL].dn = G->keys.K[MouseL].on = false;
    G->keys.K[MouseL].up = true;
    frame();
    CHECK(G->signals.reload_file && G->req_file_index == index);
    G->signals.reload_file = false;
    G->keys.K[MouseL].up = false;
    G->keys.Mouse = v2(0);
    G->mouse_dn_hash = 0;
    CHECK(start_image_load(G->req_file_index));
    drain();
    CHECK(G->viewer.current_file_index == index);
}

static void test_heif(const std::wstring& fixtures) {
    CHECK(CreateDirectoryW(L"heif", nullptr));
    std::wstring root = absolute_path(L"heif");
    std::wstring paths[] = {
        root + L"\\a-photo.HEIC",
        root + L"\\b-\u84dd" + std::wstring(230, L'x') + L".heif",
        root + L"\\c-alpha.AvIf",
        root + L"\\d-sequence.avif"
    };
    const wchar_t *names[] = {L"photo.heic", L"blue.heif", L"alpha.avif", L"sequence.avif"};
    int widths[] = {128, 98, 73, 128}, heights[] = {80, 66, 55, 80};
    int channels[] = {0, 2, 1, 0};
    CHECK(paths[1].size() >= MAX_PATH);
    for (int i = 0; i < 4; ++i) {
        ImageJob job = {};
        job.path = win32_read_path(paths[i]);
        job.max_dimension = 16384;
        job.read_exif = true;
        CHECK(CopyFileW((fixtures + L"\\" + names[i]).c_str(), job.path.c_str(), TRUE));
        // Exercise native entry points directly. A WIC fallback cannot mask a failure.
        CHECK(decode_heif(job) && job.w == widths[i] && job.h == heights[i]);
        CHECK(job.pixels[4 * (job.w * (job.h / 2) + job.w / 2) + channels[i]] > 180);
        if (i == 0) CHECK(job.has_exif && job.exif.Make == "CactusTest");
        if (i == 2) CHECK(job.pixels[3] >= 46 && job.pixels[3] <= 56 && job.pixels[4*40+3] == 255);
        if (i == 3) {
            CHECK(job.frames == 2 && job.delays[0] == 120 && job.delays[1] == 240);
            CHECK(job.pixels[job.bytes() + 2] > 200);
        } else CHECK(job.frames == 0);
        auto tile = decode_heif_thumbnail(job.path.c_str());
        CHECK(tile && tile[4 * (THUMBS_DIM / 2 * THUMBS_DIM + THUMBS_DIM / 2) + channels[i]] > 180);
        free(tile);
    }
    ImageJob bad = {};
    bad.max_dimension = 32;
    bad.path = paths[0];
    CHECK(!decode_heif(bad) && !bad.pixels);
    bad.path = L"truncated.heic";
    bad.max_dimension = 16384;
    std::vector<u8> bytes;
    CHECK(read_image_bytes(paths[0].c_str(), bytes));
    fixture(bad.path.c_str(), bytes.data(), 45);
    CHECK(!decode_heif(bad) && !decode_heif_thumbnail(bad.path.c_str()));
    CHECK(DeleteFileW(bad.path.c_str()));

    drop(root.c_str());
    drain();
    process_pending_thumb_uploads();
    CHECK(G->files.Count == 4 && G->viewer.current_file_index == 0);
    for (int i : {1, 2, 3, 0, 2}) {
        CHECK(thumbnail_slot(i) >= 0);
        click_gallery_tile(i);
        CHECK(!G->files[i].failed && G->files[i].type == TYPE_HEIF);
        CHECK(G->graphics.main_image.w == widths[i] && G->graphics.main_image.h == heights[i]);
        if (i == 3) CHECK(G->viewer.anim_frames == 2 && G->anim_texture.srv);
        else CHECK(!G->viewer.anim_frames && G->graphics.main_image.texture.srv && G->graphics.main_image.has_histo);
    }
    drop(paths[1].c_str());
    drain();
    process_pending_thumb_uploads();
    CHECK(G->viewer.current_file_index == 1 && !G->files[1].failed && thumbnail_slot(1) >= 0);
    stop_thumbnails();
    G->files.reset_count();
    G->viewer.current_file_index = 0;
    G->show_gui = false;
    for (auto& path : paths) CHECK(DeleteFileW(win32_read_path(path).c_str()));
    CHECK(RemoveDirectoryW(root.c_str()));
    puts("PASS native HEIC/10-bit HEIF/AVIF, EXIF, alpha, animation, malformed input and gallery reselection");
}

// Optional real camera still. Only the private test directory is scanned.
static void test_camera_heic(const wchar_t *source) {
    CHECK(CreateDirectoryW(L"camera", nullptr));
    auto root = absolute_path(L"camera");
    auto photo = root + L"\\b.heic";
    auto neighbor = root + L"\\a.png";
    CHECK(CopyFileW(source, photo.c_str(), TRUE));
    CHECK(CopyFileW(L"images\\file2.png", neighbor.c_str(), TRUE));
    int w, h;
    bool exif;
    {
        ImageJob job = {};
        job.path = photo;
        job.read_exif = true;
        job.max_dimension = G->graphics.MAX_GPU;
        CHECK(decode_heif(job) && job.pixels);
        w = job.w;
        h = job.h;
        exif = job.has_exif;
        auto tile = decode_heif_thumbnail(photo.c_str());
        CHECK(tile);
        free(tile);
    }
    bool old_exif = G->viewer.prefs.settings_exif;
    G->viewer.prefs.settings_exif = true;
    auto check_photo = [&]() {
        auto& image = G->graphics.main_image;
        CHECK(G->viewer.current_file_index == 1 && !G->files[1].failed && G->files[1].type == TYPE_HEIF);
        CHECK(image.w == w && image.h == h && image.texture.srv);
        CHECK(image.has_histo && image.has_exif == exif && thumbnail_slot(1) >= 0);
    };
    drop(root.c_str());
    drain();
    process_pending_thumb_uploads();
    CHECK(G->files.Count == 2 && G->viewer.current_file_index == 0);
    click_gallery_tile(1);
    check_photo();
    click_gallery_tile(0);
    click_gallery_tile(1);
    check_photo();
    drop(photo.c_str());
    drain();
    process_pending_thumb_uploads();
    CHECK(G->files.Count == 2);
    check_photo();
    G->viewer.prefs.settings_exif = old_exif;
    stop_thumbnails();
    G->files.reset_count();
    G->viewer.current_file_index = 0;
    G->show_gui = false;
    CHECK(DeleteFileW(photo.c_str()) && DeleteFileW(neighbor.c_str()) && RemoveDirectoryW(root.c_str()));
    printf("PASS camera HEIC %dx%d EXIF=%d, thumbnail, histogram, folder, reselection and drop\n", w, h, exif);
}

static void test_long_gallery_path() {
    std::wstring unc = L"\\\\server\\share\\" + std::wstring(247, L'a') + L".png";
    CHECK(win32_read_path(unc) == L"\\\\?\\UNC\\" + unc.substr(2));
    CHECK(win32_read_path(win32_read_path(unc)) == win32_read_path(unc));
    CHECK(win32_read_path(L"C:\\image.png") == L"C:\\image.png");
    // Optional read-only reproduction against an existing folder. Otherwise
    // create a valid component shorter than 255 with a path longer than MAX_PATH.
    auto folder = _wgetenv(L"CACTUS_TEST_GALLERY");
    std::wstring root = folder ? folder : absolute_path(L"long-gallery");
    std::wstring generated = root + L"\\" + std::wstring(241, L'z') + L".png";
    if (!folder) {
        CHECK(CreateDirectoryW(root.c_str(), nullptr));
        CHECK(CopyFileW(L"images\\file2.png", (root + L"\\a.png").c_str(), TRUE));
        CHECK(CopyFileW(L"images\\file2.png", (L"\\\\?\\" + generated).c_str(), TRUE));
    }
    drop(root.c_str());
    drain();
    process_pending_thumb_uploads();
    int target = -1;
    for (int i = 0; i < G->files.Count; ++i)
        if (wcslen(G->files[i].file.path) >= MAX_PATH && !_wcsicmp(G->files[i].file.ext, L".png"))
            target = i;
    CHECK(G->files.Count >= 2 && target >= 0);
    int count = G->files.Count;
    int other = target == 0 ? 1 : target - 1;
    CHECK(thumbnail_slot(target) >= 0);
    std::wstring path = G->files[target].file.path;
    for (int index : {target, other, target}) {
        click_gallery_tile(index);
        CHECK(!G->files[index].failed && G->graphics.main_image.texture.srv);
        CHECK(thumbnail_slot(index) >= 0);
    }
    auto direct_open = [&](const wchar_t *name) {
        drop(name);
        drain();
        process_pending_thumb_uploads();
        CHECK(G->files.Count == count && G->viewer.current_file_index == target);
        CHECK(!G->files[target].failed && thumbnail_slot(target) >= 0);
        click_gallery_tile(other);
        click_gallery_tile(target);
        CHECK(!G->files[target].failed && G->graphics.main_image.texture.srv);
    };
    direct_open(path.c_str());
    wchar_t short_name[CUTE_FILES_MAX_PATH];
    DWORD length = GetShortPathNameW(win32_read_path(path).c_str(), short_name, array_size(short_name));
    if (length && length < MAX_PATH && wcsstr(short_name, L"~")) {
        // Exercise the ordinary DOS alias that the shell can supply.
        bool prefixed_drive = length > 6 && !wcsncmp(short_name, L"\\\\?\\", 4) && short_name[5] == L':';
        direct_open(short_name + (prefixed_drive ? 4 : 0));
        puts("PASS short alias resolves to the same long gallery entry");
    }
    G->show_gui = false;
    UI_begin_frame(G->ui, 16);
    UI_end_frame(G->ui);
    stop_thumbnails();
    G->files.reset_count();
    G->viewer.current_file_index = 0;
    if (!folder) {
        CHECK(DeleteFileW((L"\\\\?\\" + generated).c_str()));
        CHECK(DeleteFileW((root + L"\\a.png").c_str()) && RemoveDirectoryW(root.c_str()));
    }
    puts("PASS folder-first long PNG thumbnail, gallery clicks, reselection and direct open");
}

static void test_gallery_preview() {
    CHECK(CreateDirectoryA("gallery", nullptr));
    const char *neighbors[] = {"gallery\\a.png", "gallery\\b.png", "gallery\\x.png", "gallery\\y.png"};
    for (auto name : neighbors) CHECK(CopyFileA("images\\file2.png", name, TRUE));
    const char *sample = "gallery\\SCREEN-1.PNG";
    if (auto path = _wgetenv(L"CACTUS_TEST_PREVIEW_PNG")) {
        CHECK(CopyFileW(path, L"gallery\\SCREEN-1.PNG", TRUE));
    } else {
        std::vector<u8> rgba(296 * 217 * 4, 255);
        for (int y = 0; y < 217; ++y)
            for (int x = 0; x < 296; ++x)
                if (y % 20 < 5) memset(&rgba[4 * (296 * y + x)], 48, 3);
        CHECK(stbi_write_png(sample, 296, 217, 4, rgba.data(), 296 * 4));
    }
    drop(L"gallery\\SCREEN-1.PNG");
    drain();
    CHECK(G->files.Count == 5 && G->viewer.current_file_index == 2 && !G->files[2].failed);
    auto& gfx = G->graphics;
    G->show_gui = true;
    auto draw = [&]() {
        UI_begin_frame(G->ui, 16);
        UI_check_mouse();
        update_gui();
        UI_end_frame(G->ui);
        gfx.device_ctx->OMSetRenderTargets(1, &gfx.frame_buffer_view, nullptr);
        UI_render(G->ui);
        auto blocks = UI_get_current_frame_buffer(G->ui);
        UI_Block *selected = nullptr;
        int tiles = 0;
        for (int i = 0; i < blocks->count; ++i) {
            auto& b = (*blocks)[i];
            if (!(b.flags & UI_Block_Flags_thumb)) continue;
            CHECK(b.style.misc == thumbnail_slot(tiles));
            if (tiles++ == G->viewer.current_file_index) selected = &b;
            else CHECK(!b.first && !(b.flags & UI_Block_Flags_draw_image));
        }
        CHECK(tiles == 5 && selected && selected->first);
        CHECK(bool(selected->flags & UI_Block_Flags_draw_image) == (selected->style.misc < 0 && G->loaded));
        int x = int(selected->position.x), y = int(selected->position.y);
        CHECK(read_texture_pixel(gfx.frame_buffer, iv2(x, y + 25)).y > 0.95f);
        CHECK(read_texture_pixel(gfx.frame_buffer, iv2(x + 2, y + 25)).y < 0.1f);
        return iv2(x + 25, y + 25);
    };
    // A bright PNG with fine dark detail must not turn into a blank tile.
    auto check_detail = [&](iv2 center, float threshold) {
        float darkest = 1, brightest = 0;
        for (int y = -20; y <= 20; ++y) {
            float green = read_texture_pixel(gfx.frame_buffer, iv2(center.x, center.y + y)).y;
            darkest = min(darkest, green);
            brightest = max(brightest, green);
        }
        CHECK(brightest > threshold && brightest - darkest > 0.10f);
    };
    CHECK(thumbnail_slot(2) < 0);
    iv2 center = draw(); // Hold back the worker upload to exercise the fallback.
    CHECK(center.x == WW / 2);
    check_detail(center, 0.90f);
    // Simulate a missed thumbnail even though the full image decoded.
    for (int i = 0; i < G->pending_thumb_uploads.Count; ++i) {
        auto& upload = G->pending_thumb_uploads[i];
        if (upload.index == 2) upload.index = -1;
    }
    process_pending_thumb_uploads();
    CHECK(thumbnail_slot(2) < 0);
    start_thumbnails();
    CHECK(thumbs.count == 1 && thumbs.requests[0] == 2 && reap_worker(G->thumb_worker, 15000));
    start_thumbnails();
    CHECK(!G->thumb_worker); // Still missing: no unbounded retry loop.
    process_pending_thumb_uploads();
    for (int i = 0; i < 5; ++i) CHECK(thumbnail_slot(i) == i);
    check_detail(draw(), 0.90f);
    G->keys.Mouse = v2(center.x, center.y);
    for (int i = 0; i < 20; ++i) draw();
    check_detail(draw(), 0.80f);
    // Click the next tile, then test both ends and return during animation.
    G->keys.Mouse.x += THUMBS_DIM;
    draw();
    G->keys.K[MouseL].dn = G->keys.K[MouseL].on = true;
    draw();
    G->keys.K[MouseL].dn = G->keys.K[MouseL].on = false;
    G->keys.K[MouseL].up = true;
    draw();
    CHECK(G->signals.reload_file && G->req_file_index == 3);
    G->signals.reload_file = false;
    G->keys.K[MouseL].up = false;
    G->keys.Mouse = v2(0);
    G->mouse_dn_hash = 0;
    for (int index : {3, 4, 0, 2}) {
        CHECK(start_image_load(index));
        draw();
        drain();
        draw();
    }
    for (int i = 0; i < 25; ++i) draw();
    CHECK(draw().x == WW / 2);
    check_detail(draw(), 0.90f);
    stop_thumbnails();
    G->files.reset_count();
    G->viewer.current_file_index = 0;
    G->show_gui = false;
    for (auto name : neighbors) CHECK(DeleteFileA(name));
    CHECK(DeleteFileA(sample) && RemoveDirectoryA("gallery"));
    puts("PASS five-file gallery: bright PNG, fallback, bounded retry, hover, click and moving selection border");
}

static void test_thumbnail_window() {
    // Real WIC decoding and GPU uploads, with an in-memory list instead of
    // creating thousands of copies of a test file on the user's disk.
    File_Data file = {};
    CHECK(describe_image(absolute_path(L"images\\file2.png").c_str(), file));
    G->files.resize(6700, file);
    G->viewer.prefs.settings_preview_thumbs = false;
    start_thumbnails();
    CHECK(!G->graphics.thumbs.srv && !G->thumb_worker);
    G->viewer.prefs.settings_preview_thumbs = true;
    auto move_to = [](int selected) {
        G->viewer.current_file_index = selected;
        start_thumbnails();
        CHECK(reap_worker(G->thumb_worker, 15000));
        process_pending_thumb_uploads();
        CHECK(thumbnail_slot(selected) == selected % thumb_capacity);
    };
    move_to(0);
    CHECK(G->graphics.thumbs.size.x == thumb_side && thumbs.count == thumb_capacity);
    move_to(6400);
    CHECK(thumbnail_slot(0) == -1);
    move_to(6432);
    CHECK(thumbs.count == 32 && thumbnail_slot(6400) >= 0);
    move_to(6699);
    CHECK(thumbnail_slot(6400) == -1);
    move_to(0);
    G->viewer.prefs.settings_preview_thumbs = false;
    start_thumbnails();
    CHECK(!G->graphics.thumbs.d3d_texture && thumbnail_slot(0) == -1);
    G->viewer.prefs.settings_preview_thumbs = true;
    move_to(6699);
    G->files.reset_count();
    G->viewer.current_file_index = 0;
    start_thumbnails();
    CHECK(!G->graphics.thumbs.srv);
    puts("PASS 6700-entry sliding thumbnail window, cache reuse, eviction, disable and re-enable");
}

static void cycle() {
    drop(L"images\\file2.png");
    drain();
    CHECK(G->files.Count == 2 && G->pending_thumb_uploads.Count == 2);
    process_pending_thumb_uploads();
    CHECK(thumbnail_slot(0) == 0 && thumbnail_slot(1) == 1);
    CHECK(G->graphics.paint_canvas_uav && G->graphics.paint_canvas_preview_srv);
    CHECK(start_image_load(1 - G->viewer.current_file_index));
    drain();
    CHECK(!G->files[G->viewer.current_file_index].failed && !G->graphics.main_image.data);
}

int main() {
    heic_init();
    auto fixtures = absolute_path(L"tests\\fixtures");
    // All writes including the debug log are confined to a fresh test directory.
    char tmp[MAX_PATH], dir[MAX_PATH];
    DWORD tmp_len = GetTempPathA(MAX_PATH, tmp);
    CHECK(tmp_len && tmp_len < MAX_PATH);
    CHECK(GetTempFileNameA(tmp, "cvt", 0, dir));
    CHECK(DeleteFileA(dir) && CreateDirectoryA(dir, nullptr));
    CHECK(SetCurrentDirectoryA(dir) && !_putenv_s("APPDATA", dir));
    CHECK(CreateDirectoryA("CactusViewer", nullptr));
    APPDATA_FOLDER = absolute_path(L".");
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
    CHECK(!G->graphics.thumbs.srv);

    test_sort_and_alerts();
    test_ui_growth();
    test_histogram_cache();

    const char config[] = R"({"bg_color":[1],"settings_selected_theme":100,"settings_resetzoom":-1,"settings_copy_color_enclose_type":99})";
    fixture(L"config.json", config, sizeof(config) - 1);
    G->viewer.prefs.bg_color[0] = 0.25f;
    load_settings();
    CHECK(G->viewer.prefs.bg_color[0] == 0.25f && !G->viewer.prefs.settings_selected_theme && !G->viewer.prefs.settings_resetzoom && !G->viewer.prefs.settings_copy_color_enclose_type);
    G->viewer.prefs.pixel_grid = true;
    save_settings();
    G->viewer.prefs.pixel_grid = false;
    load_settings();
    CHECK(G->viewer.prefs.pixel_grid);
    G->viewer.prefs.pixel_grid = false;
    G->viewer.prefs.settings_dont_resize = true;
    G->viewer.prefs.settings_calculate_histograms = true;
    G->viewer.prefs.settings_preview_thumbs = true;
    G->viewer.prefs.settings_sort = true;
    G->viewer.prefs.settings_sort_filepilot = false;
    unsigned char pixel[] = {23, 37, 44, 255};
    G->histogram = calculate_histogram(pixel, 4);
    CHECK(G->histogram.r[23] == 1 && G->histogram.g[37] == 1 && G->histogram.b[44] == 1 && !G->histogram.total[255]);
    CHECK(CreateDirectoryA("images", nullptr) && CreateDirectoryA("empty", nullptr));
    CHECK(stbi_write_png("images\\file10.png", 1, 1, 4, pixel, 4));
    CHECK(stbi_write_png("images\\file2.png", 1, 1, 4, pixel, 4));
    test_heif(fixtures);
    if (auto photo = _wgetenv(L"CACTUS_TEST_HEIC")) test_camera_heic(photo);
    test_long_gallery_path();
    test_gallery_preview();
    test_thumbnail_window();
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
    G->viewer.prefs.settings_sort = false;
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
    CHECK(!wcscmp(G->files[G->viewer.current_file_index].file.name, L"whitespace.ppm"));
    CHECK(G->histogram.r[32] && G->histogram.g[9] && G->histogram.b[10]);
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
    CHECK(G->viewer.anim_frames == 3 && G->viewer.anim_frame_delays[2] == 70);
    CHECK(G->anim_buffer[0] == 255 && G->anim_buffer[5] == 255 && G->anim_buffer[8] == 255);
    drop(L"bad.png");
    drain();
    CHECK(!G->anim_buffer && !G->viewer.anim_frame_delays && !G->viewer.anim_frames && !G->anim_texture.srv);
    puts("PASS GIF restore-previous, frame delays, animation cleanup");
    webp_fixtures();
    drop(L"static.webp");
    drain();
    CHECK(!G->viewer.anim_frames && G->graphics.main_image.texture.srv && G->histogram.r[255] == 1);
    drop(L"animated.webp");
    drain();
    CHECK(G->viewer.anim_frames == 2 && G->viewer.anim_frame_delays[0] == 50 && G->viewer.anim_frame_delays[1] == 60);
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
