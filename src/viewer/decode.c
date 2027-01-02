#include "heic/heic.h"
#include "webp/webp/demux.h"

#define MB (1024u * 1024u)
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#define STBI_ONLY_PNM
#define STBI_MAX_DIMENSIONS 65536
#define STBI_ASSERT(x) ((void)0)
#define STBI_REALLOC_SIZED(p, old, n) ((void)(old), STBI_REALLOC(p, n))
#define STBI_REALLOC(p, n) ((size_t)(n) <= 256 * MB ? realloc(p, n) : NULL)
#define STBI_MALLOC(n) ((size_t)(n) <= 256 * MB ? malloc(n) : NULL)
#define STBI_FREE(p) free(p)
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "stb_image.h"
#pragma GCC diagnostic pop

typedef unsigned char u8;
typedef struct
{
    u8 *pixels;
    int w, h, count, *delay;
    int rotation;
    char make[64], model[96], date[32];
    int depth;
    void *exif;
} Image;

static void release(Image im)
{
    free(im.pixels);
    free(im.delay);
    cv_free_exif(im.exif);
}

static Image webp(u8 *data, size_t n)
{
    WebPData src = {data, n};
    WebPAnimDecoder *dec = WebPAnimDecoderNew(&src, NULL);
    WebPAnimInfo info;
    Image im = {0};
    if (!dec)
        return im;
    if (WebPAnimDecoderGetInfo(dec, &info) && info.frame_count && info.frame_count <= 10000)
    {
        size_t stride = (size_t)info.canvas_width * info.canvas_height * 4;
        if (stride && stride <= 256 * MB / info.frame_count)
        {
            im.w = info.canvas_width;
            im.h = info.canvas_height;
            im.pixels = malloc(stride * info.frame_count);
            im.delay = calloc(info.frame_count, sizeof(int));
            int prev = 0, ms;
            u8 *p;
            while (im.pixels && im.delay && im.count < (int)info.frame_count &&
                   WebPAnimDecoderGetNext(dec, &p, &ms))
            {
                memcpy(im.pixels + stride * im.count, p, stride);
                im.delay[im.count++] = ms - prev;
                prev = ms;
            }
            if (im.count != (int)info.frame_count)
            {
                release(im);
                im = (Image){0};
            }
        }
    }
    WebPAnimDecoderDelete(dec);
    return im;
}

static void read_exif(Image *im, const u8 *t, size_t size);

#include "heif.c"

static Image heif(u8 *data, size_t n, bool preview)
{
    Image im = {0};
    heic_ctx *ctx = heic_ctx_new(NULL, NULL, NULL, NULL);
    if (!ctx)
        return im;
    heic_doc *doc = heic_doc_open(ctx, data, n);
    if (doc && preview)
    {
        heic_image *p = viewer_heif_preview(doc);
        if (p)
        {
            size_t row = (size_t)p->width * 4;
            im.pixels = malloc(row * p->height);
            if (im.pixels)
            {
                im.w = p->width;
                im.h = p->height;
                im.count = 1;
                for (int y = 0; y < im.h; ++y)
                    memcpy(im.pixels + y * row, p->data + (size_t)y * p->stride, row);
            }
            heic_image_destroy(ctx, p);
        }
        heic_doc_close(doc);
    }
    else if (doc)
    {
        heic_sequence_info seq;
        if (!heic_doc_sequence_info(doc, &seq))
        {
            ViewerFrames f = viewer_sequence(ctx, doc, seq, 16384);
            im = (Image){.pixels=f.pixels, .w=f.w, .h=f.h, .count=f.count, .delay=f.delay};
        }

        // A failed or over-budget sequence can still have a usable primary item.
        heic_image_info info;
        if (!im.pixels && !heic_doc_info(doc, &info) && info.width && info.height &&
            info.width <= 16384 && info.height <= 16384)
        {
            size_t bytes = (size_t)info.width * info.height * 4;
            if (bytes == heic_doc_output_size(doc, HEIC_FORMAT_RGBA))
            {
                u8 *pixels = calloc(1, bytes);
                if (pixels && !heic_doc_decode_into(doc, HEIC_FORMAT_RGBA, pixels, bytes, 0))
                {
                    im.pixels = pixels;
                    im.w = info.width;
                    im.h = info.height;
                    im.count = 1;
                    im.depth = info.bit_depth;
                    u8 *tiff;
                    size_t size;
                    if (info.has_exif && heic_doc_exif(doc, &tiff, &size))
                    {
                        read_exif(&im, tiff, size);
                        heic_free(ctx, tiff);
                    }
                }
                else
                    free(pixels);
            }
        }
        heic_doc_close(doc);
    }
    heic_ctx_free(ctx);
    return im;
}

static unsigned read16(const u8 *p, bool le) { return le ? p[0] + 256u * p[1] : p[1] + 256u * p[0]; }

static uint32_t read32(const u8 *p, bool le)
{
    return read16(p + (le ? 0 : 2), le) | (read16(p + (le ? 2 : 0), le) << 16);
}

static void read_exif(Image *im, const u8 *t, size_t size)
{
    if (size < 8 || (t[0] != 'I' && t[0] != 'M') || t[0] != t[1])
        return;
    bool le = t[0] == 'I';
    size_t start = read32(t + 4, le);
    if (read16(t + 2, le) != 42 || start > size - 2)
        return;
    unsigned count = read16(t + start, le);
    for (size_t i = start + 2; count && i + 12 <= size; i += 12, --count)
    {
        unsigned tag = read16(t + i, le);
        if (read16(t + i + 2, le) != 2)
            continue;
        size_t len = read32(t + i + 4, le);
        size_t pos = len <= 4 ? i + 8 : read32(t + i + 8, le);
        if (pos > size || len > size - pos)
            continue;
        char *dst;
        size_t cap;
        switch (tag)
        {
        case 271:
            dst = im->make;
            cap = sizeof im->make;
            break;
        case 272:
            dst = im->model;
            cap = sizeof im->model;
            break;
        case 306:
            dst = im->date;
            cap = sizeof im->date;
            break;
        default:
            continue;
        }
        if (len >= cap)
            len = cap - 1;
        memcpy(dst, t + pos, len);
        dst[len] = 0;
    }
}

// JPEG APP1, TIFF IFD0. Match the Windows viewer's three rotations.
static int jpeg_rotation(Image *im, const u8 *p, size_t n)
{
    if (n < 2 || p[0] != 255 || p[1] != 216)
        return 0;
    for (size_t off = 2; off + 4 <= n && p[off] == 255;)
    {
        int marker = p[off + 1];
        if (marker == 218 || marker == 217)
            break;
        size_t len = read16(p + off + 2, false);
        if (len < 2 || len > n - off - 2)
            break;
        const u8 *data = p + off + 4;
        off += 2 + len;
        if (marker != 225 || len < 18 || memcmp(data, "Exif\0\0", 6))
            continue;
        const u8 *t = data + 6;
        size_t size = len - 8;
        read_exif(im, t, size);
        bool le = t[0] == 'I';
        if ((!le && t[0] != 'M') || t[1] != t[0] || read16(t + 2, le) != 42)
            break;
        size_t start = read16(t + (le ? 4 : 6), le);
        if (read16(t + (le ? 6 : 4), le) || start > size - 2)
            break;
        unsigned count = read16(t + start, le);
        for (size_t i = start + 2; count && i + 12 <= size; i += 12, count--)
        {
            if (read16(t + i, le) == 274 && read16(t + i + 2, le) == 3)
            {
                int v = read16(t + i + 8, le);
                return v == 6 ? 1 : v == 3 ? 2 : v == 8 ? 3 : 0;
            }
        }
    }
    return 0;
}
