// Small, fixed Latin atlas for the portable controls. No platform font API.
static const UI_Font_Glyph_Info *UI_glyph(UI_Context *, UI_Font *font, int index, u32 code)
{
    if (code < (u32)font->first || code - font->first >= (u32)font->char_count) code = '?';
    return font->char_info + index * font->char_count + (code - font->first);
}

static UI_Font *UI_load_font_memory(UI_Context *ctx, unsigned char *data, size_t bytes,
                                    int first, int last, int *sizes, int count)
{
    if (bytes < 12 || first > '?' || last < '?' || count < 1) return nullptr;
    stbtt_fontinfo face = {};
    int offset = stbtt_GetFontOffsetForIndex(data, 0);
    if (offset < 0 || !stbtt_InitFont(&face, data, offset)) return nullptr;
    UI_Font f = {};
    f.first = first;
    f.char_count = last - first + 1;
    f.sizes_count = count;
    f.w = 1024;
    f.h = 1024;
    f.sizes = (int *)calloc(count, sizeof(int));
    f.true_sizes = (int *)calloc(count, sizeof(int));
    f.char_info = (UI_Font_Glyph_Info *)calloc(count * f.char_count, sizeof *f.char_info);
    std::vector<u8> mask(f.w * f.h);
    std::vector<u32> pixels(f.w * f.h);
    std::vector<stbtt_bakedchar> glyphs(f.char_count);
    int row = 0;
    if (!f.sizes || !f.true_sizes || !f.char_info) goto fail;
    for (int i = 0; i < count; ++i) {
        f.sizes[i] = sizes[i];
        float scale = stbtt_ScaleForMappingEmToPixels(&face, (float)sizes[i]);
        float height = scale / stbtt_ScaleForPixelHeight(&face, 1);
        int rows = stbtt_BakeFontBitmap(data, offset, height, mask.data() + row * f.w,
                                        f.w, f.h - row, first, f.char_count, glyphs.data());
        if (rows <= 0) goto fail;
        for (int j = 0; j < f.char_count; ++j) {
            const auto &g = glyphs[j];
            auto &out = f.char_info[i * f.char_count + j];
            out.x0 = g.x0; out.y0 = row + g.y0;
            out.x1 = g.x1; out.y1 = row + g.y1;
            out.x_off = (int)g.xoff; out.y_off = -(int)g.yoff;
            out.advance_x = (int)(g.xadvance + .5f);
            f.true_sizes[i] = max(f.true_sizes[i], out.y_off);
        }
        row += rows;
    }
    for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = 0x00ffffffu | ((u32)mask[i] << 24);
    f.texture_handle = UI_create_texture(ctx, (u8 *)pixels.data(), f.w, f.h);
    if (f.texture_handle >= 0) return ctx->fonts.push_back(f);
fail:
    free(f.sizes); free(f.true_sizes); free(f.char_info);
    return nullptr;
}
