// Shared by measuring, clipping and drawing. The cursor counts UTF-8 bytes;
// malformed text consumes at least one byte without crossing the supplied span.
static u32 UI_next_codepoint(const char *text, int length, int& cursor) {
    const u8 first = (u8)text[cursor++];
    if (first < 0x80) return first;
    if (first < 0xc2 || first > 0xf4) return 0xfffd;
    int n = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
    u32 code = first & (0x7f >> (n + 1));
    for (int i = 0; i < n; ++i) {
        if (cursor >= length || (text[cursor] & 0xc0) != 0x80) return 0xfffd;
        code = (code << 6) | (text[cursor++] & 0x3f);
    }
    if ((n == 2 && code < 0x800) || (n == 3 && code < 0x10000) ||
        (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return 0xfffd;
    return code;
}

// Keep the ASCII portion of the atlas permanent, and fill the unused rows on
// demand. Never recycle coordinates while the current frame references them.
struct UI_GlyphCache {
    std::vector<u8> bytes;
    FT_Face primary = nullptr;
    struct Fallback { const char *name; FT_Face face; bool tried; };
    Fallback fallback[9] = {
        {"msyh.ttc"}, {"YuGothR.ttc"}, {"malgun.ttf"}, {"simsun.ttc"},
        {"seguisym.ttf"}, {"seguiemj.ttf"}, {"Nirmala.ttf"}, {"LeelawUI.ttf"}, {"arial.ttf"}
    };
    std::unordered_map<u64, UI_Font_Glyph_Info> entries;
    int first_row = 0, x = 0, y = 0, row_height = 0;
    bool full = false;

    ~UI_GlyphCache() {
        for (auto& f : fallback) if (f.face) FT_Done_Face(f.face);
        if (primary) FT_Done_Face(primary);
    }

    void begin_frame() {
        if (!full) return;
        entries.clear();
        x = row_height = 0;
        y = first_row;
        full = false;
    }

    FT_Face face_for(FT_Library library, u32 code) {
        if (FT_Get_Char_Index(primary, code)) return primary;
        for (auto& f : fallback) {
            if (!f.tried) {
                f.tried = true;
                char folder[MAX_PATH] = {};
                if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_FONTS, nullptr, 0, folder))) {
                    std::string path = std::string(folder) + "\\" + f.name;
                    if (FT_New_Face(library, path.c_str(), 0, &f.face)) f.face = nullptr;
                }
            }
            if (f.face && FT_Get_Char_Index(f.face, code)) return f.face;
        }
        return nullptr;
    }
};

static const UI_Font_Glyph_Info *UI_glyph(UI_Context *ctx, UI_Font *font, int size_index, u32 code) {
    auto ascii = font->char_info + size_index * font->char_count;
    if (code >= (u32)font->first && code - font->first < (u32)font->char_count)
        return ascii + (code - font->first);
    auto replacement = ascii + (('?' >= font->first && '?' < font->first + font->char_count)
                                ? '?' - font->first : 0);
    if (code < 32 || code == 127) return replacement;
    UI_GlyphCache& cache = *font->glyphs;
    u64 key = (u64(size_index) << 32) | code;
    auto found = cache.entries.find(key);
    if (found != cache.entries.end()) return &found->second;
    if (cache.full || cache.entries.size() >= 32768) {
        cache.full = true;
        return replacement;
    }
    FT_Face face = cache.face_for(ctx->ft_lib, code);
    if (!face || FT_Set_Char_Size(face, 0, font->sizes[size_index] * 64 * 72 / 69, 0, 0) ||
        FT_Load_Char(face, code, FT_LOAD_RENDER | FT_LOAD_NO_BITMAP | FT_LOAD_TARGET_NORMAL))
        return &cache.entries.emplace(key, *replacement).first->second;

    auto glyph = face->glyph;
    const FT_Bitmap& bitmap = glyph->bitmap;
    if (bitmap.width > (u32)font->w - 2 || bitmap.rows > (u32)font->h - 2)
        return replacement;
    int width = int(bitmap.width), height = int(bitmap.rows);
    UI_Font_Glyph_Info info = {};
    info.x_off = glyph->bitmap_left;
    info.y_off = glyph->bitmap_top;
    info.advance_x = glyph->advance.x >> 6;
    if (width && height) {
        if (!bitmap.buffer || bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) return replacement;
        // A one-pixel transparent border isolates bilinear samples from adjacent glyphs.
        int w = width + 2, h = height + 2;
        if (cache.x + w > font->w) {
            cache.x = 0;
            cache.y += cache.row_height;
            cache.row_height = 0;
        }
        if (cache.y + h > font->h) {
            cache.full = true;
            G->force_loop = true;
            return replacement;
        }
        auto backend = (UI_D3D11_Context*)ctx->backend_context;
        auto texture = backend->textures[font->texture_handle].texture;
        if (!texture) return replacement;
        std::vector<u32> pixels(size_t(w) * h);
        for (int y = 0; y < height; ++y) {
            const u8 *row = bitmap.buffer + y * bitmap.pitch;
            for (int x = 0; x < width; ++x)
                pixels[(y + 1) * w + x + 1] = u32(row[x]) * 0x01010101u;
        }
        D3D11_BOX box = {UINT(cache.x), UINT(cache.y), 0,
                         UINT(cache.x + w), UINT(cache.y + h), 1};
        backend->device_ctx->UpdateSubresource(texture, 0, &box, pixels.data(), w * 4, 0);
        info.x0 = cache.x + 1;
        info.y0 = cache.y + 1;
        info.x1 = info.x0 + width;
        info.y1 = info.y0 + height;
        cache.x += w;
        cache.row_height = max(cache.row_height, h);
    }
    return &cache.entries.emplace(key, info).first->second;
}
