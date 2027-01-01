// Immediate controls for both hosts. Input and paint use the same geometry;
// buttons commit only on a release over the original control.
#include "canvas.h"
#include "viewer.h"
#include <stdio.h>

typedef enum CvAction {
    ActNone, ActOpen, ActReload, ActFirst, ActPrev, ActNext, ActLast,
    ActFit, ActActual, ActWidth, ActHeight, ActSmaller, ActLarger,
    ActLeft, ActRight, ActFullscreen, ActMeta, ActPlay, ActBack, ActForward,
    ActThumbs, ActAdvanced, ActAutoplay, ActQuit
} CvAction;

enum { PanelClosed, PanelFile, PanelView, PanelPlayback, PanelSettings };
enum { CvToolbarHeight = 46 };
typedef struct CvControls {
    int active, panel, tab, scroll, color;
    bool hidden, capture;
} CvControls;

static int cv_toolbar_height(const CvControls *ui, const ViewerPreferences *p)
{
    return !ui->hidden || p->settings_always_show_gui ? CvToolbarHeight : 0;
}

typedef struct CvInput {
    int w, h, x, y;
    bool press, release, held;
    int wheel;
} CvInput;

typedef struct CvPalette {
    uint32_t panel, key, hover, text, quiet, accent, contrast;
} CvPalette;

static const CvPalette palettes[CV_THEME_COUNT] = {
    {0x19231fff,0x27362fff,0x364c41ff,0xf0f5f0ff,0xa6b9afff,0x99e2afff,0x102b1aff},
    {0x142335ff,0x21364dff,0x304c68ff,0xf0f6ffff,0xa6b9d1ff,0x85caffff,0x11273aff},
    {0x241d30ff,0x342b45ff,0x4a3b61ff,0xfaf3ffff,0xc0aed6ff,0xc9abffff,0x26133eff},
    {0x281b1eff,0x40272eff,0x5c3440ff,0xfff3f4ff,0xcaaeb5ff,0xff9cacff,0x350b15ff},
    {0xf6f8fbff,0xe3eaf1ff,0xcedbe8ff,0x172635ff,0x445e73ff,0x1c657dff,0xffffffff}
};

typedef struct CvFrame {
    CvControls *ui;
    CvInput in;
    CvCanvas *draw;
    CvPalette t;
    CvAction action;
    int id;
} CvFrame;

static bool cv_inside(CvInput in, CvRect r)
{
    return in.x >= r.x && in.x < r.x + r.w && in.y >= r.y && in.y < r.y + r.h;
}

static void cv_box(CvFrame *f, CvRect r, uint32_t color, int radius)
{
    if (f->draw) f->draw->box(f->draw, r, color, radius);
}

static void cv_text(CvFrame *f, CvRect r, uint32_t color, int align, const char *s)
{
    if (f->draw) f->draw->text(f->draw, r, color, 14, align, s);
}

static bool cv_hit(CvFrame *f, CvRect r, bool enabled)
{
    ++f->id;
    if (!enabled || !cv_inside(f->in, r)) return false;
    if (f->in.press) f->ui->active = f->id;
    return f->in.release && f->ui->active == f->id;
}

static bool cv_button(CvFrame *f, CvRect r, const char *label, bool enabled, bool on)
{
    bool clicked = cv_hit(f, r, enabled);
    bool hot = enabled && cv_inside(f->in, r);
    bool bright = on || (f->ui->active == f->id && hot);
    cv_box(f, r, bright ? f->t.accent : hot ? f->t.hover : f->t.key, 6);
    cv_text(f, r, !enabled ? f->t.quiet : bright ? f->t.contrast : f->t.text, 0, label);
    return clicked;
}

static bool cv_toggle(CvFrame *f, CvRect r, const char *name, bool *value)
{
    bool changed = cv_hit(f, r, true);
    if (changed) *value = !*value;
    if (cv_inside(f->in, r)) cv_box(f, r, f->t.key, 5);
    cv_text(f, cv_rect(r.x+6,r.y,r.w-55,r.h), f->t.text, -1, name);
    int x = r.x + r.w - 41, y = r.y + r.h/2 - 9;
    cv_box(f, cv_rect(x,y,35,18), *value ? f->t.accent : f->t.hover, 9);
    cv_box(f, cv_rect(x+(*value ? 20 : 3),y+3,12,12), *value ? f->t.contrast : f->t.text, 6);
    return changed;
}

static void cv_slider(CvFrame *f, CvRect r, const char *label, float *v, float lo, float hi)
{
    int x = r.x + r.w/3, span = r.w - r.w/3 - 61;
    if (span < 8) return;
    cv_hit(f, cv_rect(x-6,r.y,span+12,r.h), true);
    if (f->ui->active == f->id && (f->in.held || f->in.release || f->in.press)) {
        float t = (float)(f->in.x-x)/span;
        *v = t < 0 ? lo : t > 1 ? hi : lo + (hi-lo)*t;
    }
    int filled = (int)(span * (*v-lo)/(hi-lo) + .5f);
    int y = r.y + r.h/2;
    cv_text(f, cv_rect(r.x+6,r.y,r.w/3-14,r.h), f->t.text, -1, label);
    cv_box(f, cv_rect(x,y-2,span,4), f->t.hover, 2);
    cv_box(f, cv_rect(x,y-2,filled,4), f->t.accent, 2);
    cv_box(f, cv_rect(x+filled-6,y-6,12,12), f->t.accent, 6);
    char number[24];
    snprintf(number,sizeof number,"%.2f",*v);
    cv_text(f, cv_rect(x+span+10,r.y,45,r.h), f->t.quiet, 1, number);
}

static void cv_choice(CvFrame *f, CvRect r, const char *name, int32_t *index,
                      const char *const *options, int count)
{
    cv_text(f, cv_rect(r.x+6,r.y,r.w/3-8,r.h), f->t.text,-1,name);
    int x = r.x+r.w/3, w = r.w-r.w/3;
    if (cv_button(f,cv_rect(x,r.y+2,25,r.h-4),"<",true,false)) *index = (*index+count-1)%count;
    cv_text(f, cv_rect(x+27,r.y,w-54,r.h), f->t.accent,0,options[*index]);
    if (cv_button(f,cv_rect(x+w-25,r.y+2,25,r.h-4),">",true,false)) *index = (*index+1)%count;
}

static void cv_panel(CvFrame *f, CvRect r)
{
    if (f->in.press && !cv_inside(f->in,r) && f->in.y >= CvToolbarHeight) f->ui->panel = PanelClosed;
    cv_box(f, cv_rect(r.x+2,r.y+4,r.w,r.h),0x00000055,10);
    cv_box(f, r,f->t.hover,10);
    cv_box(f, cv_rect(r.x+1,r.y+1,r.w-2,r.h-2),f->t.panel,9);
}

static void cv_settings(CvFrame *f, ViewerPreferences *p, bool advanced)
{
    static const char *const tabs[] = {"Display","Behavior","Colors"};
    static const char *const themes[] = {"Cactus Green","Cyber Blue","Dark Purple","Crimson Black","Polar White"};
    static const char *const zooms[] = {"Keep zoom","Per image","Fit width","Fit height","Actual size"};
    static const char *const first[] = {"Fit window","Actual size"};
    static const char *const positions[] = {"Keep position","Per image","Center"};
    static const char *const colors[] = {"Background","Light tile","Dark tile"};
    CvControls *ui = f->ui;
    int w = f->in.w < 404 ? f->in.w-12 : 392;
    int x = f->in.w-w-6, y = 50;
    int rows = ui->tab == 0 ? 8 : ui->tab == 1 ? 7 + (int)advanced : 6;
    int visible = (f->in.h-y-102)/34;
    if (visible < 1) visible = 1;
    if (visible > rows) visible = rows;
    if (f->in.w < 160) { ui->panel = PanelClosed; return; }
    cv_panel(f,cv_rect(x,y,w,92+34*visible));
    cv_text(f,cv_rect(x+16,y+5,w-98,34),f->t.text,-1,"Settings");
    if (cv_button(f,cv_rect(x+w-72,y+7,60,27),"Done",true,false)) ui->panel = PanelClosed;
    int cell = (w-24)/3;
    for (int i=0;i<3;i++)
        if (cv_button(f,cv_rect(x+12+i*cell,y+43,cell-3,29),tabs[i],true,ui->tab==i)) {
            ui->tab = i; ui->scroll = 0;
            return;
        }
    ui->scroll -= f->in.wheel;
    if (ui->scroll > rows-visible) ui->scroll = rows-visible;
    if (ui->scroll < 0) ui->scroll = 0;
    if (visible < rows)
        cv_box(f,cv_rect(x+w-7,y+80+34*visible*ui->scroll/rows,3,34*visible*visible/rows),f->t.quiet,1);
    for (int i=ui->scroll;i<ui->scroll+visible;++i) {
        CvRect r = cv_rect(x+12,y+80+(i-ui->scroll)*34,w-24,32);
        f->id = 1000 + 100*ui->tab + 10*i;
        if (!ui->tab) switch (i) {
        case 0: cv_choice(f,r,"Theme",&p->settings_selected_theme,themes,CV_THEME_COUNT); break;
        case 1: cv_toggle(f,r,"Nearest filtering",&p->nearest_filtering); break;
        case 2: cv_toggle(f,r,"Pixel grid",&p->pixel_grid); break;
        case 3: cv_toggle(f,r,"Transparency checker",&p->checkerboard); break;
        case 4: if (cv_toggle(f,r,"Thumbnail strip",&p->settings_preview_thumbs)) f->action = ActThumbs; break;
        case 5: cv_toggle(f,r,"Calculate histograms",&p->settings_calculate_histograms); break;
        case 6: cv_slider(f,r,"Zoom step",&p->zoom_factor,1.01f,4); break;
        case 7: cv_toggle(f,r,"Always show controls",&p->settings_always_show_gui); break;
        }
        else if (ui->tab == 1) switch (i) {
        case 0: cv_choice(f,r,"Zoom mode",&p->settings_resetzoom,zooms,5); break;
        case 1: cv_choice(f,r,"New image",&p->settings_newfilezoom,first,2); break;
        case 2: cv_choice(f,r,"Position",&p->settings_resetpos,positions,3); break;
        case 3: if (cv_toggle(f,r,"Autoplay animations",&p->settings_autoplayGIFs)) f->action = ActAutoplay; break;
        case 4: cv_toggle(f,r,"Read JPEG orientation",&p->settings_exif); break;
        case 5: cv_toggle(f,r,"Start in fullscreen",&p->settings_start_in_fullscreen); break;
        case 6: cv_toggle(f,r,"Escape to quit",&p->settings_esc_to_quit); break;
        case 7: if (cv_button(f,r,"Advanced settings",true,false)) {
                    ui->panel = PanelClosed; f->action = ActAdvanced;
                } break;
        }
        else {
            float *rgb = ui->color == 0 ? p->bg_color : ui->color == 1 ? p->checkerboard_color_1 : p->checkerboard_color_2;
            static const char *const names[] = {"Red","Green","Blue","Opacity"};
            if (!i) cv_choice(f,r,"Edit",&ui->color,colors,3);
            else if (i <= 3 || (i == 4 && !ui->color)) cv_slider(f,r,names[i-1],rgb+i-1,0,1);
            else if (i == 5) {
                uint32_t color = 255;
                for (int j=0;j<3;++j) color |= (uint32_t)(rgb[j]*255+.5f) << (24-8*j);
                cv_box(f,r,color,5);
            }
        }
    }
}

typedef struct CvItem { const char *name; CvAction action; } CvItem;
static void cv_menu(CvFrame *f, int x, const CvItem *items, int n, bool files, bool animated)
{
    int w = f->in.w < 220 ? f->in.w-8 : 208;
    if (x+w > f->in.w-4) x = f->in.w-4-w;
    int visible = (f->in.h-68)/32;
    if (visible < 1) visible = 1;
    if (visible > n) visible = n;
    cv_panel(f,cv_rect(x,50,w,16+visible*32));
    int start = f->ui->scroll - f->in.wheel;
    f->ui->scroll = start = start < 0 ? 0 : start > n-visible ? n-visible : start;
    for (int i=start;i<start+visible;++i) {
        CvRect r = cv_rect(x+7,58+32*(i-start),w-14,31);
        CvAction act = items[i].action;
        bool enabled = act == ActOpen || act == ActFullscreen || act == ActQuit ||
                       (act >= ActPlay && act <= ActForward ? animated : files);
        f->id = 100*f->ui->panel+i;
        if (cv_hit(f,r,enabled)) {
            f->action = act; f->ui->panel = PanelClosed;
        }
        if (enabled && cv_inside(f->in,r)) cv_box(f,r,f->t.hover,5);
        cv_text(f,cv_rect(r.x+9,r.y,r.w-18,r.h), enabled ? f->t.text : f->t.quiet,-1,items[i].name);
    }
}

static void cv_opener(CvFrame *f, CvRect r, const char *name, int panel)
{
    if (cv_button(f,r,name,true,f->ui->panel==panel)) {
        f->ui->panel = f->ui->panel==panel ? PanelClosed : panel;
        f->ui->scroll = 0;
    }
}

static CvAction cv_ui(CvControls *ui, ViewerState *v, CvCanvas *canvas, CvInput in,
                      int count, double scale, bool advanced)
{
    CvFrame frame = {ui,in,canvas,palettes[v->prefs.settings_selected_theme],ActNone,0};
    CvFrame *f = &frame;
    bool visible = cv_toolbar_height(ui, &v->prefs) || ui->panel;
    ui->capture = ui->active || ui->panel || (visible && in.y >= 0 && in.y < CvToolbarHeight);
    if (!visible) {
        if (in.release) ui->active = 0;
        return ActNone;
    }
    if (in.press && ui->capture) ui->active = -1;
    bool anim = v->anim_frames > 1 && count > 0;
    cv_box(f,cv_rect(0,0,in.w,CvToolbarHeight),f->t.panel,0);
    cv_box(f,cv_rect(0,CvToolbarHeight-1,in.w,1),f->t.hover,0);
    cv_opener(f,cv_rect(8,7,48,31),"File",PanelFile);
    if (in.w >= 121)
        cv_opener(f,cv_rect(60,7,53,31),"View",PanelView);
    if (in.w >= 306)
        cv_opener(f,cv_rect(117,7,88,31),"Playback",PanelPlayback);
    // An optional button appearing during a resize must not inherit a press.
    f->id = 3;
    if (in.w >= 205)
        cv_opener(f,cv_rect(in.w-88,7,80,31),"Settings",PanelSettings);
    else if (in.w >= 160)
        cv_opener(f,cv_rect(in.w-43,7,35,31),"S",PanelSettings);
    if (in.w >= 436) {
        int x = in.w >= 810 ? (in.w-344)/2 : 214;
        if (cv_button(f,cv_rect(x,7,56,31),"Prev",count>1 && (v->wrap_navigation || v->current_file_index>0),false)) f->action=ActPrev;
        if (cv_button(f,cv_rect(x+59,7,56,31),"Next",count>1 && (v->wrap_navigation || v->current_file_index+1<(uint32_t)count),false)) f->action=ActNext;
        if (in.w >= 576) {
            if (cv_button(f,cv_rect(x+128,7,43,31),"Fit",count>0,false)) f->action=ActFit;
            if (cv_button(f,cv_rect(x+174,7,43,31),"1:1",count>0,false)) f->action=ActActual;
        }
        if (in.w >= 696) {
            if (cv_button(f,cv_rect(x+230,7,30,31),"-",count>0,false)) f->action=ActSmaller;
            char zoom_label[32];
            snprintf(zoom_label,sizeof zoom_label,"%.0f%%",scale*100);
            cv_text(f,cv_rect(x+260,7,65,31),f->t.text,0,zoom_label);
            if (cv_button(f,cv_rect(x+325,7,30,31),"+",count>0,false)) f->action=ActLarger;
        }
        if (anim && in.w >= 900 && cv_button(f,cv_rect(in.w-164,7,70,31),
                    v->anim_play ? "Pause" : "Play",true,true)) f->action=ActPlay;
    }
    if (f->action != ActNone) ui->panel = PanelClosed;
    static const CvItem file[] = {{"Open...",ActOpen},{"Reload",ActReload},{"First image",ActFirst},
        {"Previous image",ActPrev},{"Next image",ActNext},{"Last image",ActLast},{"Quit",ActQuit}};
    static const CvItem view[] = {{"Fit window",ActFit},{"Actual pixels",ActActual},{"Fit width",ActWidth},
        {"Fit height",ActHeight},{"Zoom in",ActLarger},{"Zoom out",ActSmaller},{"Rotate left",ActLeft},
        {"Rotate right",ActRight},{"Metadata",ActMeta},{"Fullscreen",ActFullscreen}};
    const CvItem play[] = {{v->anim_play ? "Pause" : "Play",ActPlay},
        {"Previous frame",ActBack},{"Next frame",ActForward}};
    f->id = 40;
    switch (ui->panel) {
    case PanelFile: cv_menu(f,8,file,sizeof file/sizeof *file,count>0,anim); break;
    case PanelView: cv_menu(f,60,view,sizeof view/sizeof *view,count>0,anim); break;
    case PanelPlayback: cv_menu(f,117,play,3,count>0,anim); break;
    case PanelSettings: cv_settings(f,&v->prefs,advanced); break;
    }
    if (in.release) ui->active = 0;
    return f->action;
}

static bool cv_dismiss(CvControls *ui)
{
    if (!ui->panel && !ui->active) return false;
    ui->panel = ui->active = ui->scroll = 0;
    return true;
}

static bool cv_common_action(CvAction a, ViewerState *v, const ViewerPlatform *os, uint32_t count)
{
    ViewerCommand cmd;
    switch (a) {
    case ActFirst: cmd=CV_First; break;
    case ActPrev: cmd=CV_Previous; break;
    case ActNext: cmd=CV_Next; break;
    case ActLast: cmd=CV_Last; break;
    case ActReload: cmd=CV_Reload; break;
    case ActFullscreen: cmd=CV_Fullscreen; break;
    case ActMeta: cmd=CV_Metadata; break;
    case ActBack: cmd=CV_FrameBack; break;
    case ActForward: cmd=CV_FrameForward; break;
    case ActAutoplay:
        if (v->anim_play == v->prefs.settings_autoplayGIFs) return true;
        cmd=CV_PlayPause; break;
    case ActPlay: cmd=CV_PlayPause; break;
    default: return false;
    }
    viewer_command(v,os,cmd,count);
    return true;
}
