// Run the exact same UI as C11 and C++14 with no OS or GPU.
#include "../src/viewer/viewer.c"
#include "../src/viewer/ui.c"
#include <assert.h>

static ViewerState state;
static CvControls controls;
static int boxes, labels;

static void box(CvCanvas *c, CvRect r, uint32_t color, int radius)
{
    (void)c; (void)color; (void)radius;
    assert(r.w >= 0 && r.h > 0);
    ++boxes;
}
static void text(CvCanvas *c, CvRect r, uint32_t color, int size, int align, const char *s)
{
    (void)c; (void)r; (void)color; (void)size; (void)align;
    assert(s && *s);
    ++labels;
}
static CvAction click_at(int x, int y)
{
    CvInput input = {960,540,x,y,true,false,true,0};
    assert(cv_ui(&controls,&state,NULL,input,3,1,true) == ActNone);
    input.press = input.held = false;
    input.release = true;
    return cv_ui(&controls,&state,NULL,input,3,1,true);
}
int main(void)
{
    state = viewer_defaults(false,true);
    CvCanvas canvas = {NULL,NULL,box,text};
    CvInput in = {960,540,0,0,false,false,false,0};
    cv_ui(&controls,&state,&canvas,in,3,1,true);
    assert(boxes && labels);
    assert(click_at(333,21)==ActNone); // no previous image at start
    assert(click_at(390,21)==ActNext);
    assert(click_at(920,21)==ActNone && controls.panel==PanelSettings);
    click_at(920,146);
    assert(state.prefs.settings_selected_theme==1);
    click_at(760,105);
    assert(controls.tab==1);
    click_at(920,146);
    assert(state.prefs.settings_resetzoom==1 && viewer_open_fit(&state.prefs,false)==CV_Contain);
    assert(click_at(695,380)==ActAdvanced && !controls.panel);
    click_at(920,20);
    click_at(880,104);
    assert(controls.tab==2);
    click_at(870,180);
    assert(state.prefs.bg_color[0]>.7f);
    assert(cv_dismiss(&controls));
    int delays[] = {20,40};
    viewer_begin_image(&state,2,delays,0);
    assert(click_at(820,20)==ActPlay);
    assert(cv_common_action(ActMeta,&state,NULL,3) && state.exif_data_visible);
    click_at(80,20);
    click_at(450,480);
    assert(!controls.panel && !controls.active);
    in.w = 200;
    in.x = 112; in.y = 21;
    in.press = true;
    cv_ui(&controls,&state,NULL,in,3,1,false);
    in.press = false;
    in.release = true;
    cv_ui(&controls,&state,NULL,in,3,1,false);
    assert(controls.panel == PanelView);
    cv_dismiss(&controls);
    controls.hidden = true;
    controls.panel = PanelSettings;
    in.press = true; in.release = false; in.y = 500;
    cv_ui(&controls,&state,NULL,in,3,1,false);
    in.press = false; in.release = true;
    cv_ui(&controls,&state,NULL,in,3,1,false);
    assert(!controls.active && !controls.panel);
    cv_ui(&controls,&state,NULL,in,3,1,false);
    assert(!controls.capture);
    puts("Portable UI controls and draw callbacks OK");
    return 0;
}
