// Unity build: the UI owns G->files. The scanner builds a private list and
// the thumbnail worker only borrows stable paths until stop_thumbnails().
// File indexes are not texture coordinates. Each slot has exactly one owner;
// adjacent windows reuse the overlapping slots without moving GPU pixels.
static constexpr int thumb_columns = 16;
static constexpr int thumb_capacity = thumb_columns * thumb_columns;
static constexpr int thumb_side = thumb_columns * THUMBS_DIM;
static std::atomic<bool> cancel_thumbnails(false);
static struct ThumbnailCache {
    int first = -1;
    int retried = -1;
    int owner[thumb_capacity] = {}; // index + 1; zero denotes an empty slot
    int requests[thumb_capacity];   // immutable while the worker runs
    int count = 0;
} thumbs;

static int thumbnail_slot(int index) {
    if (index < 0 || index >= G->files.Count || !G->graphics.thumbs.srv) return -1;
    int slot = index % thumb_capacity;
    return thumbs.owner[slot] == index + 1 ? slot : -1;
}

static bool ensure_thumbnail_texture() {
    Texture& atlas = G->graphics.thumbs;
    if (atlas.srv) return true;
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = desc.Height = thumb_side;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    auto device = G->graphics.device;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &atlas.srv))) return false;
    atlas.d3d_texture = texture.Detach();
    atlas.size = v2(thumb_side);
    return true;
}

static BYTE *decode_thumbnail(IWICImagingFactory *factory, const wchar_t *path) {
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> embedded;
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmapClipper> clipper;
    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnDemand, &decoder))) return nullptr;
    if (FAILED(decoder->GetThumbnail(&embedded)) && FAILED(decoder->GetFrame(0, &frame)))
        return nullptr;
    IWICBitmapSource *source = embedded ? embedded.Get() : frame.Get();
    UINT w = 0, h = 0;
    if (!source || FAILED(source->GetSize(&w, &h)) || !w || !h || w > INT_MAX || h > INT_MAX)
        return nullptr;
    int side = min(w, h);
    WICRect rect = { (int(w) - side) / 2, (int(h) - side) / 2, side, side };
    if (FAILED(factory->CreateBitmapClipper(&clipper)) ||
        FAILED(clipper->Initialize(source, &rect)) ||
        FAILED(factory->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(clipper.Get(), THUMBS_DIM, THUMBS_DIM, WICBitmapInterpolationModeFant)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) return nullptr;
    constexpr UINT stride = THUMBS_DIM * 4, bytes = stride * THUMBS_DIM;
    BYTE *buffer = (BYTE*)malloc(bytes);
    if (buffer && FAILED(converter->CopyPixels(nullptr, stride, bytes, buffer))) {
        free(buffer);
        return nullptr;
    }
    return buffer;
}

static DWORD WINAPI thumbs_thread(void *param) {
    ComScope com;
    ComPtr<IWICImagingFactory> factory;
    // HEIF previews do not need COM or a registered Windows codec.
    if (SUCCEEDED(com.status)) CoCreateInstance(CLSID_WICImagingFactory,
        nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    for (int i = 0; i < thumbs.count && !cancel_thumbnails; ++i) {
        int index = thumbs.requests[i];
        const wchar_t *path = G->files[index].file.path;
        BYTE *pixels = nullptr;
        try {
            std::wstring extended;
            if (wcslen(path) >= MAX_PATH) {
                extended = win32_read_path(path);
                path = extended.c_str();
            }
            // The extension is immutable; file.type may change on the UI thread.
            if (check_valid_extention(G->files[index].file.ext) == TYPE_HEIF)
                pixels = decode_heif_thumbnail(path);
            if (!pixels && factory) pixels = decode_thumbnail(factory.Get(), path);
        } catch (const std::bad_alloc&) {
            return 1;
        }
        if (!pixels) continue;
        Pending_Thumb_Upload upload = {};
        upload.index = index;
        upload.buffer = pixels;
        EnterCriticalSection(&G->thumb_upload_mutex);
        G->pending_thumb_uploads.push_back(upload);
        LeaveCriticalSection(&G->thumb_upload_mutex);
        if (G->thumb_ready) SetEvent(G->thumb_ready);
    }
    return 0;
}

static void stop_thumbnails() {
    cancel_thumbnails = true;
    reap_worker(G->thumb_worker, INFINITE);
    for (int i = 0; i < G->pending_thumb_uploads.Count; ++i)
        free(G->pending_thumb_uploads[i].buffer);
    G->pending_thumb_uploads.reset_count();
    thumbs = {};
}

static void start_thumbnails() {
    if (!G->viewer.prefs.settings_preview_thumbs || !G->files.Count) {
        if (G->thumb_worker) cancel_thumbnails = true;
        else if (thumbs.first >= 0) stop_thumbnails();
        if (G->graphics.thumbs.srv) {
            memset(thumbs.owner, 0, sizeof(thumbs.owner));
            ID3D11ShaderResourceView *empty = nullptr;
            G->graphics.device_ctx->PSSetShaderResources(4, 1, &empty);
            release_texture(G->graphics.thumbs);
            G->graphics.thumbs.size = v2(0);
        }
        return;
    }
    if (!pending_drop_path.empty() || G->pending_folder_scan) return;
    int center = (int)G->viewer.current_file_index;
    int last_start = max(0, G->files.Count - thumb_capacity);
    int first = min(last_start, max(0, center - thumb_capacity / 2));
    // Recenter in batches rather than restarting on every arrow key.
    if (thumbs.first >= 0 && abs(first - thumbs.first) < 32 && !cancel_thumbnails) {
        // A transient read failure used to leave a hole forever in small folders.
        // Retry only the open file, once per selection, after the worker is reaped
        // and its uploads have been processed. Never spin on an unsupported codec.
        if (thumbs.retried != center) thumbs.retried = -1;
        if (!G->thumb_worker && thumbs.count && thumbs.retried < 0 && G->loaded &&
            center >= 0 && center < G->files.Count && !G->files[center].failed &&
            thumbnail_slot(center) < 0) {
            thumbs.retried = center;
            thumbs.requests[0] = center;
            thumbs.count = 1;
            if (!start_worker(G->thumb_worker, thumbs_thread, nullptr))
                push_alert("Failed to retry thumbnail");
        }
        return;
    }
    if (G->thumb_worker) {
        cancel_thumbnails = true;
        return; // completion wakes the UI; never wait on a codec while navigating
    }
    thumbs.first = first;
    thumbs.retried = -1;
    cancel_thumbnails = false;
    if (!ensure_thumbnail_texture()) {
        push_alert("Failed to create thumbnail cache");
        return;
    }
    // Reserve before starting so the worker never allocates inside the lock.
    try {
        G->pending_thumb_uploads.reserve(min(G->files.Count, thumb_capacity));
    } catch (const std::bad_alloc&) {
        push_alert("Not enough memory for thumbnails");
        return;
    }
    thumbs.count = 0;
    int end = min(first + thumb_capacity, G->files.Count);
    for (int step = 0; step < 2 * thumb_capacity; ++step) {
        int index = center + (step % 2 ? -(step + 1) / 2 : step / 2);
        if (index >= first && index < end && thumbnail_slot(index) < 0)
            thumbs.requests[thumbs.count++] = index;
    }
    if (thumbs.count && !start_worker(G->thumb_worker, thumbs_thread, nullptr))
        push_alert("Failed to start thumbnail loader");
}

static bool describe_image(const wchar_t *path, File_Data& file) {
    if (!path || wcslen(path) >= CUTE_FILES_MAX_PATH) return false;
    const wchar_t *slash = wcsrchr(path, L'\\');
    const wchar_t *name = slash ? slash + 1 : path;
    const wchar_t *ext = wcsrchr(name, L'.');
    if (!ext || wcslen(ext) >= CUTE_FILES_MAX_EXT || wcslen(name) >= CUTE_FILES_MAX_FILENAME)
        return false;
    file.type = check_valid_extention(ext);
    if (file.type == TYPE_UNKNOWN) return false;
    wcscpy(file.file.path, path);
    wcscpy(file.file.name, name);
    wcscpy(file.file.ext, ext);
    file.file.is_reg = 1;
    stbi_convert_wchar_to_utf8(file.file.name_utf8, sizeof(file.file.name_utf8), name);
    return true;
}

static std::wstring absolute_path(const wchar_t *path) {
    wchar_t full[CUTE_FILES_MAX_PATH];
    if (!path || !*path) return {};
    DWORD n = GetFullPathNameW(path, array_size(full), full, nullptr);
    if (!n || n >= array_size(full)) return {};
    // A shell launch can supply an 8.3 alias. The rescan reports the long
    // name, so expand the alias before we use this path as a selection key.
    if (wcschr(full, L'~')) {
        wchar_t expanded[CUTE_FILES_MAX_PATH];
        DWORD length = GetLongPathNameW(win32_read_path(full).c_str(), expanded, array_size(expanded));
        if (length && length < array_size(expanded)) return std::wstring(expanded, length);
    }
    return std::wstring(full, n);
}

struct FolderScan {
    std::wstring path;
    bool directory;
    bool sort;
    bool filepilot;
    dynarray<File_Data> files;
    int selected = -1;
    bool complete = false;

    FolderScan(const wchar_t *input, bool is_dir)
        : path(absolute_path(input)), directory(is_dir), sort(G->viewer.prefs.settings_sort),
          filepilot(G->viewer.prefs.settings_sort_filepilot) {}
    ~FolderScan() { files.clear(); }
};

static std::unique_ptr<FolderScan> scan_job;

static DWORD WINAPI folder_scan_thread(void *param) {
    FolderScan& scan = *(FolderScan*)param;
    if (scan.path.empty()) return 1;
    try {
        std::wstring folder = scan.directory ? scan.path :
            scan.path.substr(0, scan.path.find_last_of(L'\\') + 1);
        if (folder.empty()) return 1;
        if (folder.back() != L'\\') folder += L'\\';

        WIN32_FIND_DATAW entry = {};
        HANDLE search = FindFirstFileW(win32_read_path(folder + L"*").c_str(), &entry);
        if (search == INVALID_HANDLE_VALUE) return 1;
        struct SearchGuard { HANDLE h; ~SearchGuard() { FindClose(h); } } guard{search};
        do {
            if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            File_Data file = {};
            if (!describe_image((folder + entry.cFileName).c_str(), file)) continue;
            file.file_size = file.file.size = (u64(entry.nFileSizeHigh) << 32) | entry.nFileSizeLow;
            file.modified_time = entry.ftLastWriteTime;
            scan.files.push_back(file);
        } while (FindNextFileW(search, &entry));
        if (GetLastError() != ERROR_NO_MORE_FILES || !scan.files.Count) return 1;
        if (scan.sort) {
            if (folder.size() > 3) folder.pop_back();
            sort_images(scan.files, scan.path.c_str(), folder.c_str(), scan.filepilot);
        }
        if (scan.directory) scan.selected = 0;
        else for (int i = 0; i < scan.files.Count; ++i) {
            if (!_wcsicmp(scan.path.c_str(), scan.files[i].file.path)) {
                scan.selected = i;
                break;
            }
        }
        scan.complete = scan.selected >= 0;
    } catch (const std::exception&) {
        DLOG_ERROR("Folder enumeration failed");
    }
    return scan.complete ? 0 : 1;
}

static void publish_folder(FolderScan& scan) {
    if (!scan.complete) return;
    stop_thumbnails();
    if (G->viewer.current_file_index < G->files.Count) {
        const File_Data& old = G->files[G->viewer.current_file_index];
        File_Data& match = scan.files[scan.selected];
        if (!_wcsicmp(old.file.path, match.file.path)) {
            match.pos = old.pos;
            match.scale = old.scale;
            match.scaled = old.scaled;
            match.type = old.type;
            match.failed = old.failed;
        }
    }
    (G->files.swap)(scan.files);
    G->viewer.current_file_index = scan.selected;
    G->signals.reload_file = false;
    start_thumbnails();
}

static bool busy_loading() {
    return G->image_worker || G->scan_worker || G->signals.init_step_2;
}

static void start_folder_scan(const wchar_t *path, bool directory) {
    G->pending_folder_scan = false;
    scan_job.reset(new (std::nothrow) FolderScan(path, directory));
    G->scanning_folder = scan_job && start_worker(G->scan_worker, folder_scan_thread, scan_job.get());
    if (!G->scanning_folder) {
        scan_job.reset();
        push_alert("Failed to start folder scan");
    }
}

static void refresh_folder() {
    if (busy_loading() || G->viewer.current_file_index >= G->files.Count) return;
    start_folder_scan(G->files[G->viewer.current_file_index].file.path, false);
}

static void process_file_requests() {
    reap_worker(G->thumb_worker);
    finish_image_load();
    if (reap_worker(G->scan_worker)) {
        G->scanning_folder = false;
        if (pending_drop_path.empty()) {
            if (scan_job->complete) {
                publish_folder(*scan_job);
                if (scan_job->directory) start_image_load(0);
            } else if (scan_job->directory) {
                push_alert("No supported images found or folder unavailable");
            }
        }
        scan_job.reset();
    }
    if (busy_loading()) return;
    if (!pending_drop_path.empty()) {
        // A slow codec must not block the UI waiting for a borrowed path.
        if (G->thumb_worker) {
            cancel_thumbnails = true;
            return;
        }
        std::wstring path = absolute_path(pending_drop_path.c_str());
        pending_drop_path.clear();
        G->signals.next_image = G->signals.prev_image = G->signals.reload_file = false;
        G->signals.delete_current_image = false;
        DWORD attributes = path.empty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(win32_read_path(path).c_str());
        if (path.empty()) {
            push_alert("Invalid or excessively long file path");
        } else if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            start_folder_scan(path.c_str(), true);
        } else {
            File_Data file = {};
            if (!describe_image(path.c_str(), file)) {
                push_alert("File type not supported");
            } else {
                stop_thumbnails();
                G->files.reset_count();
                G->files.push_back(file);
                G->pending_folder_scan = start_image_load(0);
            }
        }
    }
    if (G->pending_folder_scan && G->loaded) refresh_folder();
}
