#include <webp/demux/anim_decode.c>

// Return one contiguous RGBA buffer and one duration per frame. Both are
// allocated by the caller's CRT, just like the GIF output.
static bool decode_webp_frames(const WebPData& data, int width, int height,
                               u8 **pixels, int **delays, int *count) {
    std::unique_ptr<WebPAnimDecoder, decltype(&WebPAnimDecoderDelete)> decoder(
        WebPAnimDecoderNew(&data, nullptr), WebPAnimDecoderDelete);
    WebPAnimInfo info = {};
    if (!decoder || !WebPAnimDecoderGetInfo(decoder.get(), &info) ||
        info.canvas_width != width || info.canvas_height != height ||
        !info.frame_count || info.frame_count > INT_MAX) return false;

    size_t stride = size_t(width) * height * 4;
    if (info.frame_count > SIZE_MAX / stride ||
        info.frame_count > SIZE_MAX / sizeof(int)) return false;
    *pixels = (u8*)malloc(info.frame_count * stride);
    *delays = (int*)malloc(info.frame_count * sizeof(int));
    if (!*pixels || !*delays) return false; // caller owns partial output too

    int previous = 0;
    for (u32 i = 0; i < info.frame_count; ++i) {
        u8 *frame = nullptr;
        int timestamp = 0;
        if (!WebPAnimDecoderGetNext(decoder.get(), &frame, &timestamp) ||
            !frame || timestamp < previous) return false;
        (*delays)[i] = timestamp - previous;
        previous = timestamp;
        memcpy(*pixels + i * stride, frame, stride);
    }
    *count = (int)info.frame_count;
    return true;
}
