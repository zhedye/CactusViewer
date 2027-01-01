// Both hosts feed the existing UI vertex and font queues. The application
// layer sees neither GPU handles nor the C++ block and font types.
#include "../../src/viewer/canvas.h"

static void UI_canvas_box(CvCanvas *c, CvRect r, u32 color, int radius)
{
    if (r.w <= 0 || r.h <= 0) return;
    UI_Vertex v = {};
    v.dst_p0 = v2(r.x, r.y);
    v.dst_p1 = v2(r.x + r.w, r.y + r.h);
    v.clp_p0 = v.clp_p1 = v2(-1);
    v.texture_id = -1;
    v.roundness = v4((float)radius);
    v.softness = radius ? .75f : 0;
    for (auto &corner : v.colors) corner = UI_u32_to_v4(color);
    UI_push_vertex((UI_Context *)c->context, v);
}

static void UI_canvas_text(CvCanvas *c, CvRect r, u32 color, int size, int align, const char *label)
{
    if (r.w <= 0 || r.h <= 0 || !*label) return;
    auto ctx = (UI_Context *)c->context;
    auto font = (UI_Font *)c->font;
    v2 dim = UI_measure_text(ctx, font, size, (char *)label);
    int dx = align < 0 ? 0 : (r.w - (int)dim.x) / (align == 0 ? 2 : 1);
    v2 start(r.x + max(0, dx), r.y + (r.h - (int)dim.y) / 2);
    UI_push_text(ctx, font, UI_color4_sld_u32(color), size, start, (char *)label,
                 0, dim.y, v2(max(0, r.x), max(0, r.y)), v2(r.x + r.w, r.y + r.h));
}

static CvCanvas UI_canvas(UI_Context *ctx, UI_Font *font)
{
    return {ctx, font, UI_canvas_box, UI_canvas_text};
}
