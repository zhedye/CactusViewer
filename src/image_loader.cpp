// Included by source.cpp in the unity build. Only the UI starts and reaps
// workers. A completed handle is both a wakeup and an ownership boundary.
using Microsoft::WRL::ComPtr;

struct ComScope {
    HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~ComScope() { if (SUCCEEDED(status)) CoUninitialize(); }
};

static bool start_worker(HANDLE& slot, LPTHREAD_START_ROUTINE function, void *data) {
    if (slot) return false;
    slot = CreateThread(nullptr, 0, function, data, 0, nullptr);
    if (!slot) DLOG_ERROR("CreateThread failed: %lu", GetLastError());
    return slot != nullptr;
}

static bool reap_worker(HANDLE& slot, DWORD timeout = 0) {
    if (!slot || WaitForSingleObject(slot, timeout) != WAIT_OBJECT_0) return false;
    CloseHandle(slot);
    slot = nullptr;
    return true;
}

static void unload_anim_image() {
    free(G->anim_buffer);
    free(G->anim_frame_delays);
    G->anim_buffer = nullptr;
    G->anim_frame_delays = nullptr;
    G->anim_index = G->anim_frames = 0;
    G->anim_play = false;
}

struct ImageJob {
    std::wstring path;
    int type, max_dimension;
    bool read_exif;
    u8 *pixels = nullptr;
    int *delays = nullptr;
    int w = 0, h = 0, frames = 0;
    easyexif::EXIFInfo exif;
    bool has_exif = false;
    const char *error = "Loading the image failed";

    ~ImageJob() { free(pixels); free(delays); }

    bool dimensions(UINT width, UINT height) {
        if (!width || !height || width > max_dimension || height > max_dimension ||
            u64(width) * height > UINT_MAX / 4) {
            error = "Invalid image dimensions or image too large";
            return false;
        }
        w = width;
        h = height;
        return true;
    }
    UINT bytes() const { return UINT(w) * h * 4; }
};

// For libraries that require a complete input buffer, reject short reads.
static bool read_image_bytes(const wchar_t *path, std::vector<u8>& bytes) {
    std::unique_ptr<FILE, decltype(&fclose)> file(_wfopen(path, L"rb"), fclose);
    if (!file || _fseeki64(file.get(), 0, SEEK_END)) return false;
    auto length = _ftelli64(file.get());
    if (length <= 0 || length > INT_MAX || _fseeki64(file.get(), 0, SEEK_SET)) return false;
    bytes.resize((size_t)length);
    return fread(bytes.data(), 1, bytes.size(), file.get()) == bytes.size();
}

static bool decode_wic(ImageJob& job) {
    ComScope com;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(com.status) || FAILED(CoCreateInstance(CLSID_WICImagingFactory,
        nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return false;
    HRESULT hr = factory->CreateDecoderFromFilename(job.path.c_str(), nullptr,
        GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
    if (FAILED(hr)) {
        if (hr == WINCODEC_ERR_COMPONENTNOTFOUND) job.error = "Unsupported image or missing codec";
        return false;
    }
    UINT w = 0, h = 0;
    if (FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) ||
        !job.dimensions(w, h) || FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    job.pixels = (u8*)malloc(job.bytes());
    if (!job.pixels || FAILED(converter->CopyPixels(nullptr, w * 4, job.bytes(), job.pixels))) return false;
    if (job.read_exif) {
        std::vector<u8> bytes;
        if (read_image_bytes(job.path.c_str(), bytes))
            job.has_exif = job.exif.parseFrom(bytes.data(), (unsigned)bytes.size()) == PARSE_EXIF_SUCCESS;
    }
    return true;
}

static bool decode_webp(ImageJob& job) {
    std::vector<u8> bytes;
    if (!read_image_bytes(job.path.c_str(), bytes)) return false;
    WebPBitstreamFeatures info = {};
    if (WebPGetFeatures(bytes.data(), bytes.size(), &info) != VP8_STATUS_OK ||
        !job.dimensions(info.width, info.height)) return false;
    if (info.has_animation) {
        job.type = TYPE_WEBP_ANIM;
        WebPData data = {bytes.data(), bytes.size()};
        return decode_webp_frames(data, job.w, job.h, &job.pixels, &job.delays, &job.frames);
    }
    job.type = TYPE_WEBP;
    job.pixels = (u8*)malloc(job.bytes());
    return job.pixels && WebPDecodeRGBAInto(bytes.data(), bytes.size(), job.pixels,
                                           job.bytes(), job.w * 4);
}

static bool decode_ppm(ImageJob& job) {
    std::unique_ptr<FILE, decltype(&fclose)> file(_wfopen(job.path.c_str(), L"rb"), fclose);
    FILE *f = file.get();
    if (!f || fgetc(f) != 'P' || fgetc(f) != '6') return false;
    unsigned header[3] = {};
    for (unsigned& field : header) {
        int c = fgetc(f);
        if (!isspace(c)) return false;
        do {
            if (c == '#') while (c != EOF && c != '\n') c = fgetc(f);
            c = fgetc(f);
        } while (isspace(c) || c == '#');
        if (!isdigit(c)) return false;
        do {
            if (field > 65535) return false;
            field = field * 10 + c - '0';
            c = fgetc(f);
        } while (isdigit(c));
        if (ungetc(c, f) == EOF) return false;
    }
    // Consume only the header delimiter. The first binary sample may be whitespace.
    int sep = fgetc(f);
    if (!isspace(sep) || header[2] != 255 || !job.dimensions(header[0], header[1])) return false;
    if (sep == '\r') { int c = fgetc(f); if (c != '\n') ungetc(c, f); }
    job.pixels = (u8*)malloc(job.bytes());
    if (!job.pixels) return false;
    std::vector<u8> row(size_t(job.w) * 3);
    u8 *out = job.pixels;
    for (int y = 0; y < job.h; ++y) {
        if (fread(row.data(), 1, row.size(), f) != row.size()) return false;
        for (int x = 0; x < job.w; ++x) {
            memcpy(out, &row[x * 3], 3);
            out[3] = 255;
            out += 4;
        }
    }
    return true;
}

static DWORD WINAPI loader_thread(void *data) {
    ImageJob& job = *(ImageJob*)data;
    bool ok = false;
    try {
        switch (job.type) {
        case TYPE_GIF:
            job.pixels = stbi_xload_file(job.path.c_str(), &job.w, &job.h, &job.frames, &job.delays);
            ok = job.pixels && job.delays && job.frames > 0 && job.dimensions(job.w, job.h);
            break;
        case TYPE_WEBP:
        case TYPE_WEBP_ANIM: ok = decode_webp(job); break;
        case TYPE_PPM: ok = decode_ppm(job); break;
        default: ok = decode_wic(job); break;
        }
    } catch (const std::exception&) {
        job.error = "Image decoding failed";
    }
    if (ok) job.error = nullptr;
    return 0;
}

static std::unique_ptr<ImageJob> image_job;
static void discard_image();

static void load_failed(const char *message) {
    discard_image();
    SetWindowTextW(hwnd, L"CactusViewer");
    if (G->current_file_index < G->files.Count) {
        File_Data& file = G->files[G->current_file_index];
        file.loading = false;
        file.failed = true;
    }
    G->pending_folder_scan = false;
    G->loaded = true;
    G->graphics.main_image.has_exif = false;
    G->graphics.main_image.has_histo = false;
    set_to_no_file();
    push_alert(message);
}

static bool start_image_load(u32 index) {
    if (G->image_worker || G->scan_worker || G->signals.init_step_2 || index >= G->files.Count) return false;
    File_Data& file = G->files[index];
    G->current_file_index = index;
    G->loaded = false;
    G->alert.timer = 0;
    file.failed = false;
    file.loading = true;
    image_job.reset(new (std::nothrow) ImageJob);
    if (image_job) {
        image_job->path = file.file.path;
        image_job->type = file.type;
        image_job->read_exif = G->settings_exif;
        image_job->max_dimension = G->graphics.MAX_GPU;
        debug_log_wstr("LOAD", "Starting image", file.file.path);
        if (start_worker(G->image_worker, loader_thread, image_job.get())) return true;
    }
    image_job.reset();
    load_failed("Failed to start image loader");
    return false;
}

static void finish_image_load() {
    if (!reap_worker(G->image_worker)) return;
    auto job = std::move(image_job);
    if (G->current_file_index >= G->files.Count) return;
    File_Data& file = G->files[G->current_file_index];
    file.loading = false;
    if (job->error) {
        load_failed(job->error);
        return;
    }

    unload_anim_image();
    Image& image = G->graphics.main_image;
    image.w = job->w;
    image.h = job->h;
    image.orientation = 0;
    image.has_histo = false;
    image.has_exif = job->has_exif;
    image.exif_info = std::move(job->exif);
    if (image.has_exif) {
        switch (image.exif_info.Orientation) {
            case 3: image.orientation = 2; break;
            case 6: image.orientation = 3; break;
            case 8: image.orientation = 1; break;
        }
    }
    G->signals.update_orientation_step_2 = image.orientation != 0;
    file.type = job->type;
    if (job->frames) {
        G->anim_frames = job->frames;
        G->anim_frame_delays = std::exchange(job->delays, nullptr);
        G->anim_buffer = std::exchange(job->pixels, nullptr);
        G->anim_play = G->settings_autoplayGIFs;
    } else {
        image.data = std::exchange(job->pixels, nullptr);
        calculate_histogram(image.data, job->bytes());
    }
    G->signals.init_step_2 = true;
    G->force_loop = true;
}
