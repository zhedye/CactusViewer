// Adapter for the original widgets. Only the host translates native events
// and executes file operations. The viewer is borrowed, not a state copy.
typedef uint32_t b32;
#include "ui_shared.h"
#define send_signal(s) ((s) = true)
#define swap(type,a,b) std::swap(a,b)
#define array_size(a) ARRAY_SIZE(a)
#define VERSION "2.3.0"
static int WW, WH;
static bool RGBAflags[4];
static UiHost *host;
struct GlControls : ViewerUI {
    ViewerState &viewer;
    struct {
        struct {
            int w, h, orientation, frac1, frac2;
            float aspect_ratio;
            bool has_exif, has_histo;
            easyexif::EXIFInfo exif_info;
        } main_image;
    } graphics;
    explicit GlControls(ViewerState &v) : ViewerUI{}, viewer(v), graphics{} {}
};
static GlControls *G;
static bool keydn(int key) { return G->keys.K[key].dn; }
static bool keyup(int key) { return G->keys.K[key].up; }
static bool keypress(int key) { return G->keys.K[key].on; }
static bool ui_preview(v2 *) { return false; } // The current tile uses the same atlas.
static bool ui_has_paint() { return G->loaded; }
static void ui_clear_paint() { host->action = UiClear; }
static void refresh_folder() { host->action = UiReload; }
static void shuffle_folder() { host->action = UiShuffle; }
static int thumbnail_slot(int i) { return host->thumbnail(i); }
static void reset_image_edit()
{
    G->hue = G->brightness = 0;
    G->saturation = G->gamma = G->contrast = 1;
    G->srgb = G->crop_mode = G->do_blur = false;
    G->blur_samples = 32;
    G->blur_scale = .001f;
    G->crop_a = iv2(0,0);
    G->crop_b = iv2(G->graphics.main_image.w, G->graphics.main_image.h);
}
static void ui_fit(int mode) { host->action = UiFit; host->value = mode; }
static void fit_image_in() { ui_fit(CV_Contain); }
static void fit_image_w() { ui_fit(CV_Width); }
static void fit_image_h() { ui_fit(CV_Height); }
static void fit_image_1() { ui_fit(CV_Actual); }
static bool ui_fullscreen() { return host->fullscreen; }
static bool ui_loading() { return host->loading; }
static const char *ui_codecs="BMP, GIF, JPEG, PNG, TGA, WebP, HEIC, HEIF, AVIF, PGM, PPM";
static const char *ui_codec_note="Save as PNG, JPEG, BMP or TGA. Use a new filename.";
static const bool ui_windows_shell=false;
// Keep the original centered panel when it fits. Scroll only the overflow.
static void ui_settings_position(UI_Block *menu, UI_Block *prev)
{
    static float scroll;
    if (!prev) { scroll=0; request_frame=true; return; }
    float overflow=prev->size.y+8-WH;
    if (overflow<=0) { scroll=0; return; }
    scroll=clamp(scroll-host->wheel*48,0.f,overflow);
    menu->style.position[axis_y]={UI_Position_t::absolute,4-scroll};
    G->keys.scroll_y_diff=0;
}
static int ui_file_count() { return host->count; }
static uint64_t ui_clock_ms() { return host->os->clock_ms(); }
static void ui_play_pause() { viewer_command(host->viewer,host->os,CV_PlayPause,host->count); }
static void ui_save_as() { host->action = UiSave; }
static void ui_copy() { host->action = UiCopy; }
static void file_open_dialogue() { host->action = UiOpen; }
static void set_clipboard_text(const char *s)
{
    snprintf(host->color,sizeof host->color,"%s",s);
    host->action = UiCopyColor;
}

#include "../gui.cpp"
#include "ui_layout.cpp"

void *cv_read_exif(const unsigned char *p, unsigned n)
{
    if (n < 4 || p[0]!=255 || p[1]!=216) return nullptr;
    auto info = new easyexif::EXIFInfo;
    if (!info->parseFrom(p,n)) return info;
    delete info;
    return nullptr;
}
void cv_free_exif(void *info) { delete (easyexif::EXIFInfo *)info; }

bool cv_ui_hit(int x, int y)
{
    if (!G) return false;
    for (u32 hash : G->check_mouse_hashes) {
        auto block = UI_find_block(G->ui, hash, UI_CURRENT);
        if (block && UI_point_in_rect(block->position, block->position + block->size, v2(x,y)))
            return true;
    }
    return G->mouse_dn_hash != 0;
}

static void gl_histogram()
{
    if (!G || !G->histo_block) return;
    auto c = UI_canvas(G->ui,G->ui_font);
    v2 origin = G->histo_block->position + v2(1,2);
    auto line = [&](v2 *points, u32 color) {
        for (int i=0; i<256; ++i) {
            int a = (int)points[i].y, b = (int)points[i ? i-1 : i].y;
            c.box(&c,cv_rect((int)origin.x+i,(int)origin.y+min(a,b),1,1+abs(a-b)),color,0);
        }
    };
    if (G->draw_histo_r) line(G->p_histo_r,0xff0000dd);
    if (G->draw_histo_g) line(G->p_histo_g,0x00ff00dd);
    if (G->draw_histo_b) line(G->p_histo_b,0x0000ffdd);
    if (G->draw_histo_t) line(G->p_histo_t,0xffffffdd);
}

void cv_ui_frame(UiHost *h)
{
    host = h;
    if (!G) {
        G = new GlControls(*h->viewer);
        G->ui = gpu.ctx;
        G->ui_font = gpu.font;
        G->paint_brush_color = v4(1,0,0,1);
        G->paint_brush_size = 8;
        G->paint_brush_aa = true;
        reset_image_edit();
    }
    auto &img = G->graphics.main_image;
    WW = gpu.width; WH = gpu.height;
    img.w = h->turn&1 ? h->h : h->w;
    img.h = h->turn&1 ? h->w : h->h;
    img.orientation = (4-h->turn)&3;
    int a=img.w,b=img.h;
    while (b) { int r=a%b; a=b; b=r; }
    img.frac1 = a ? img.w/a : 0;
    img.frac2 = a ? img.h/a : 0;
    img.aspect_ratio = img.h ? float(img.w)/img.h : 0;
    G->loaded = h->pixels && !h->loading;
    G->scanning_folder = h->loading;
    if (h->new_image) {
        reset_image_edit();
        img.has_histo = false;
        img.has_exif = h->exif || *h->make || *h->model || *h->date;
        img.exif_info = h->exif ? *(easyexif::EXIFInfo *)h->exif : easyexif::EXIFInfo();
        if (!h->exif && img.has_exif) {
            img.exif_info.Make=h->make; img.exif_info.Model=h->model;
            img.exif_info.DateTime=h->date;
            img.exif_info.ImageWidth=h->w; img.exif_info.ImageHeight=h->h;
        }
    } else {
        G->crop_mode = h->crop;
        G->crop_a = iv2(h->crop_x,h->crop_y);
        G->crop_b = G->crop_a + iv2(h->crop_w,h->crop_h);
    }
    if (G->loaded && G->viewer.prefs.settings_calculate_histograms && !img.has_histo) {
        auto &hist = G->histogram;
        hist = {};
        const u8 *p = h->pixels;
        for (size_t i=0; i<(size_t)h->w*h->h; ++i,p+=4) {
            ++hist.r[p[0]]; ++hist.g[p[1]]; ++hist.b[p[2]];
            ++hist.total[(54*p[0]+183*p[1]+19*p[2])/256];
        }
        for (int i=0;i<256;++i)
            hist.peak = max(hist.peak,max(max(hist.r[i],hist.g[i]),max(hist.b[i],hist.total[i])));
        G->histo_max_edit = max(hist.peak,1u);
        img.has_histo = true;
    }
    UI_hit_test(G->ui,UI_get_previous_frame_buffer(G->ui));
    if (h->modal) G->ui->hit_test_result={};
    G->check_mouse_hashes.reset_count();
    G->signals = {};
    G->force_loop = false;
    G->histo_block = nullptr;
    if (h->edit != G->edit_panel_visible || h->config != G->settings_visible) request_frame=true;
    G->settings_visible = h->config;
    G->edit_panel_visible = h->edit;
    G->paint_mode_toggled = h->paint;
    G->truescale = G->truescale_edit = (float)h->zoom;
    G->mouse_dragging = h->dragging || h->modal;
    int detect = WH-170-60*(G->viewer.anim_frames>1)-(3+THUMBS_DIM)*G->viewer.prefs.settings_preview_thumbs;
    G->show_gui = h->inside && h->y>detect && !h->config && !G->mouse_dragging;
    G->keys.Mouse = v2(h->x,h->y);
    G->keys.scroll_y_diff = h->wheel;
    int buttons[] = {MouseL,MouseM,MouseR};
    for (int i=0;i<3;i++)
        G->keys.K[buttons[i]] = {h->release==i+1,h->press==i+1,!!(h->held & (1<<i))};
    G->keys.K[Key_Shift].on = h->shift;
    G->keys.K[Key_Ctrl].on = h->ctrl || h->inspect;
    if (h->modal) G->keys = {};
    if (h->radius>0) G->paint_brush_size=h->radius;
    if (G->loaded && h->inside && !h->modal && !h->crop && !h->config &&
        (h->paint || h->shift) && !h->ctrl && !h->inspect && !G->ui->hit_test_result.hash) {
        float r=G->paint_brush_size*h->zoom*.5f;
        UI_Vertex v={};
        v.texture_id=-1;
        v.dst_p0=G->keys.Mouse-v2(r);
        v.dst_p1=G->keys.Mouse+v2(r);
        v.roundness=v4(r);
        v.softness=.75f;
        v.depth=1;
        v.clp_p0=v.clp_p1=v2(-1);
        for (auto &color:v.colors) color=G->paint_brush_color;
        UI_push_vertex(G->ui,v);
    }
    G->pixel_mouse = v2(h->pixel_x,h->pixel_y);
    for (int i=0;i<4;++i) {
        G->read_px[i] = h->rgba[i]/255.f;
        RGBAflags[i] = !!(h->channels & (1<<i));
    }
    G->alert.expires_at_ms = h->alert_until;
    G->alert.type = Alert_Info;
    snprintf(G->alert.string,sizeof G->alert.string,"%s",h->alert);
    h->action = UiNone;
    update_gui();
    if (h->release==1) G->mouse_dn_hash = 0;
    h->channels = 0;
    for (int i=0;i<4;++i) {
        if (RGBAflags[i]) h->channels |= 1<<i;
        h->brush[i] = G->paint_brush_color[i];
    }
    h->crop = G->crop_mode;
    h->crop_x = G->crop_a.x; h->crop_y = G->crop_a.y;
    h->crop_w = G->crop_b.x-G->crop_a.x; h->crop_h = G->crop_b.y-G->crop_a.y;
    h->paint = !h->crop && G->paint_mode_toggled;
    h->brush_aa = G->paint_brush_aa; h->radius = G->paint_brush_size;
    h->edits = {G->hue,G->saturation,G->contrast,G->brightness,G->gamma,
                G->blur_scale,G->blur_samples,G->srgb,!!G->do_blur};
    h->config = G->settings_visible; h->edit = G->edit_panel_visible;
    h->repaint = G->force_loop || request_frame || G->force_loop_frames > 0 ||
                 h->press || h->release || h->wheel;
    if (G->force_loop_frames>0) --G->force_loop_frames;
    if (G->signals.update_scale_ui) { h->action = UiZoom; h->scale = G->truescale_edit; }
    if (img.orientation != ((4-h->turn)&3)) { h->action = UiRotate; h->value = (4-img.orientation)&3; }
    if (G->signals.delete_current_image) h->action = UiDelete;
    if (G->signals.reload_file || G->signals.next_image || G->signals.prev_image) {
        h->action = UiSelect;
        h->value = G->signals.reload_file ? (int)G->req_file_index :
            (int)G->viewer.current_file_index + G->signals.next_image - G->signals.prev_image;
    }
}
