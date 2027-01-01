// Included by image_loader.cpp. One context per operation: the main image and
// thumbnail workers may be decoding different files at the same time.
#include <heic/heic.h>

struct HeifInput {
    static void diagnostic(void *, heic_severity severity, const char *message) {
        if (severity >= HEIC_SEVERITY_ERROR) DLOG_ERROR("heicdec: %s", message);
    }

    // The decoder borrows the input. Destroy the document before the context
    // and the backing bytes, including on errors and exceptions.
    std::vector<u8> bytes;
    std::unique_ptr<heic_ctx, decltype(&heic_ctx_free)> ctx{
        heic_ctx_new(nullptr, nullptr, diagnostic, nullptr), heic_ctx_free};
    std::unique_ptr<heic_doc, decltype(&heic_doc_close)> doc{nullptr, heic_doc_close};

    bool open(const wchar_t *path, const char **error = nullptr) {
        if (!ctx) {
            if (error) *error = "Could not initialize HEIF decoder";
            return false;
        }
        if (!read_image_bytes(path, bytes, 512 * 1024 * 1024)) {
            if (error) *error = "Could not read HEIF file (512 MiB limit)";
            return false;
        }
        doc.reset(heic_doc_open(ctx.get(), bytes.data(), bytes.size()));
        if (!doc && error) *error = "Could not open HEIF container";
        return doc != nullptr;
    }

    struct Release {
        heic_ctx *ctx;
        void operator()(heic_image *image) const { heic_image_destroy(ctx, image); }
        void operator()(u8 *metadata) const { heic_free(ctx, metadata); }
    };
    using Frame = std::unique_ptr<heic_image, Release>;

    void read_metadata(ImageJob& job) {
        u8 *tiff = nullptr;
        size_t size = 0;
        if (!heic_doc_exif(doc.get(), &tiff, &size)) return;
        std::unique_ptr<u8, Release> owned(tiff, Release{ctx.get()});
        if (!tiff || size < 8 || size > 16 * 1024 * 1024) return;
        // heicdec returns TIFF data; easyexif expects the JPEG APP1 prefix.
        std::vector<u8> segment(6 + size);
        memcpy(segment.data(), "Exif\0\0", 6);
        memcpy(segment.data() + 6, tiff, size);
        job.has_exif = job.exif.parseFromEXIFSegment(segment.data(), (unsigned)segment.size())
                        == PARSE_EXIF_SUCCESS;
    }
};

// The existing animation renderer owns a contiguous RGBA buffer. Bound that
// buffer independently of the decoder's own allocation limits.
static bool decode_heif_sequence(HeifInput& input, ImageJob& job, const heic_sequence_info& seq) {
    if (!seq.timescale || !seq.frame_count || seq.frame_count > 10000) return false;
    std::unique_ptr<heic_sequence_decoder, decltype(&heic_sequence_decoder_destroy)> decoder(
        heic_sequence_decoder_new(input.doc.get(), HEIC_FORMAT_RGBA), heic_sequence_decoder_destroy);
    if (!decoder) return false;
    std::unique_ptr<u8, decltype(&free)> pixels(nullptr, free);
    std::unique_ptr<int, decltype(&free)> delays((int*)malloc(sizeof(int) * seq.frame_count), free);
    if (!delays) return false;
    for (u32 i = 0; i < seq.frame_count; ++i) {
        heic_sequence_frame_info timing = {};
        if (heic_doc_sequence_frame_info(input.doc.get(), i, &timing)) return false;
        HeifInput::Frame frame(heic_sequence_decoder_decode_frame(decoder.get(), i),
                               HeifInput::Release{input.ctx.get()});
        if (!frame || !frame->data || frame->format != HEIC_FORMAT_RGBA) return false;
        if (!i) {
            if (!job.dimensions(frame->width, frame->height) ||
                u64(job.bytes()) * seq.frame_count > 256ull * 1024 * 1024) return false;
            pixels.reset((u8*)malloc(size_t(job.bytes()) * seq.frame_count));
            if (!pixels) return false;
        }
        if (frame->width != job.w || frame->height != job.h || frame->stride != job.w * 4)
            return false;
        memcpy(pixels.get() + size_t(i) * job.bytes(), frame->data, job.bytes());
        u64 ms = (u64(timing.duration) * 1000 + seq.timescale / 2) / seq.timescale;
        delays.get()[i] = ms > INT_MAX ? INT_MAX : (ms ? (int)ms : 1);
    }
    job.pixels = pixels.release();
    job.delays = delays.release();
    job.frames = (int)seq.frame_count;
    return true;
}

static bool decode_heif(ImageJob& job) {
    HeifInput input;
    if (!input.open(job.path.c_str(), &job.error)) return false;
    job.error = "Could not decode HEIC, HEIF or AVIF image";
    auto doc = input.doc.get();
    heic_sequence_info seq = {};
    if (!heic_doc_sequence_info(doc, &seq) && seq.frame_count > 1 &&
        decode_heif_sequence(input, job, seq)) return true;

    // A sequence too large for playback can still have a usable primary still.
    heic_image_info info = {};
    if (heic_doc_info(doc, &info) || !job.dimensions(info.width, info.height) ||
        heic_doc_output_size(doc, HEIC_FORMAT_RGBA) != job.bytes()) return false;
    std::unique_ptr<u8, decltype(&free)> pixels((u8*)calloc(1, job.bytes()), free);
    if (!pixels || heic_doc_decode_into(doc, HEIC_FORMAT_RGBA, pixels.get(), job.bytes(), 0))
        return false;
    if (job.read_exif && info.has_exif) input.read_metadata(job);
    job.pixels = pixels.release();
    return true;
}

static u8 *decode_heif_thumbnail(const wchar_t *path) {
    HeifInput input;
    if (!input.open(path)) return nullptr;
    auto doc = input.doc.get();
    HeifInput::Frame frame(heic_doc_decode_thumbnail(doc, HEIC_FORMAT_RGBA),
                           HeifInput::Release{input.ctx.get()});
    if (!frame) frame.reset(heic_doc_decode(doc, HEIC_FORMAT_RGBA));
    if (!frame && heic_doc_kind(doc) == HEIC_KIND_SEQUENCE)
        frame.reset(heic_doc_decode_sequence_frame(doc, 0, HEIC_FORMAT_RGBA));
    if (!frame || !frame->data || !frame->width || !frame->height ||
        frame->width > 16384 || frame->height > 16384 || frame->stride < int(frame->width) * 4)
        return nullptr;
    int side = min(frame->width, frame->height);
    const u8 *crop = frame->data + size_t((frame->height - side) / 2) * frame->stride
                    + ((frame->width - side) / 2) * 4;
    u8 *tile = (u8*)malloc(THUMBS_DIM * THUMBS_DIM * 4);
    if (tile && !stbir_resize_uint8_srgb(crop, side, side, frame->stride,
                                          tile, THUMBS_DIM, THUMBS_DIM, 0, 4, 3, 0)) {
        free(tile);
        return nullptr;
    }
    return tile;
}
