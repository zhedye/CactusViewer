// Common frame decoder. Caller owns pixels and delay on success.
#include <heic/heic.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct ViewerFrames
{
    unsigned char *pixels;
    int w, h, count, *delay;
} ViewerFrames;

static heic_image *viewer_heif_preview(heic_doc *doc)
{
    heic_image *p = heic_doc_decode_thumbnail(doc, HEIC_FORMAT_RGBA);
    if (!p) p = heic_doc_decode(doc, HEIC_FORMAT_RGBA);
    if (!p && heic_doc_kind(doc) == HEIC_KIND_SEQUENCE)
        p = heic_doc_decode_sequence_frame(doc, 0, HEIC_FORMAT_RGBA);
    return p;
}

static ViewerFrames viewer_sequence(heic_ctx *ctx, heic_doc *doc, heic_sequence_info seq, uint32_t limit)
{
    ViewerFrames im = {NULL, 0, 0, 0, NULL};
    if (!seq.timescale || seq.frame_count < 2 || seq.frame_count > 10000)
        return im;
    heic_sequence_decoder *decoder = heic_sequence_decoder_new(doc, HEIC_FORMAT_RGBA);
    if (!decoder)
        return im;

    size_t bytes = 0;
    for (uint32_t i = 0; i < seq.frame_count; ++i)
    {
        heic_sequence_frame_info timing;
        if (heic_doc_sequence_frame_info(doc, i, &timing))
            break;
        heic_image *p = heic_sequence_decoder_decode_frame(decoder, i);
        if (!p)
            break;
        if (!i && p->width && p->height && p->width <= limit && p->height <= limit &&
            (uint64_t)p->width * p->height <= 256u * 1024u * 1024u / 4 / seq.frame_count)
        {
            bytes = (size_t)p->width * p->height * 4;
            if (bytes <= 256u * 1024u * 1024u / seq.frame_count)
            {
                im.w = p->width;
                im.h = p->height;
                im.pixels = (unsigned char *)malloc(bytes * seq.frame_count);
                im.delay = (int *)malloc(sizeof(int) * seq.frame_count);
            }
        }
        bool valid = im.pixels && im.delay && p->data && p->format == HEIC_FORMAT_RGBA &&
                     p->width == (unsigned)im.w && p->height == (unsigned)im.h && p->stride == im.w * 4;
        if (valid)
        {
            memcpy(im.pixels + i * bytes, p->data, bytes);
            uint64_t ms = ((uint64_t)timing.duration * 1000 + seq.timescale / 2) / seq.timescale;
            im.delay[i] = ms > INT_MAX ? INT_MAX : ms ? (int)ms : 1;
            ++im.count;
        }
        heic_image_destroy(ctx, p);
        if (!valid)
            break;
    }
    heic_sequence_decoder_destroy(decoder);
    if (im.count != (int)seq.frame_count)
    {
        free(im.pixels);
        free(im.delay);
        memset(&im, 0, sizeof im);
    }
    return im;
}
