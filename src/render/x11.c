static CvCanvas canvas;
static bool overlay_dirty;
static XImage *surface;
static Atom close_atom, uri, drop_property;
static int channels = 15;

// Match the Windows shader: background alpha mixes the solid color over each tile.
static uint32_t backdrop(const float *tile)
{
    const float *bg = app.prefs.bg_color;
    float alpha = tile && app.prefs.checkerboard ? bg[3] : 1;
    uint32_t rgb = 0;
    for (int i = 0; i < 3; ++i)
    {
        float c = tile ? tile[i] * (1 - alpha) + bg[i] * alpha : bg[i];
        rgb = (rgb << 8) | (unsigned)(255 * c + .5f);
    }
    return rgb;
}

static Atom atom(const char *s) { return XInternAtom(display, s, False); }

static void resize(int w, int h)
{
    if (surface)
        XDestroyImage(surface);
    int screen = DefaultScreen(display);
    surface = XCreateImage(display, DefaultVisual(display, screen), DefaultDepth(display, screen),
                           ZPixmap, 0, NULL, w, h, 32, 0);
    if (!surface || surface->bits_per_pixel != 32 || surface->red_mask != 0xff0000 ||
        surface->green_mask != 0xff00 || surface->blue_mask != 255 ||
        !(surface->data = calloc(h, surface->bytes_per_line)))
    {
        fprintf(stderr, "Cannot allocate XRGB framebuffer\n");
        exit(1);
    }
    width = w;
    height = h;
    if (fit)
        reset_view(fit);
    app.dirty = true;
}

static void reset_view(int mode)
{
    fit = mode;
    pan_x = pan_y = 0;
    zoom = viewer_scale(mode, width, height, (turn & 1) ? picture.h : picture.w,
                        (turn & 1) ? picture.w : picture.h);
    app.dirty = true;
}

static void magnify(double factor, double x, double y)
{
    double z = fmin(500, fmax(0.0001, zoom * factor));
    pan_x += (x - width * .5 - pan_x) * (1 - z / zoom);
    pan_y += (y - height * .5 - pan_y) * (1 - z / zoom);
    zoom = z;
    fit = 0;
    app.dirty = true;
}

static bool coordinates(int x, int y, double *u, double *v)
{
    double a = (x + .5 - width * .5 - pan_x) / zoom;
    double b = (y + .5 - height * .5 - pan_y) / zoom;
    if (turn & 1)
    {
        double t = a;
        a = b;
        b = -t;
    }
    if (turn & 2)
    {
        a = -a;
        b = -b;
    }
    *u = picture.w * .5 + a;
    *v = picture.h * .5 + b;
    return *u >= 0 && *v >= 0 && *u < picture.w && *v < picture.h;
}

static u8 *pixel(int x, int y)
{
    return (processed ? processed : current_frame()) + 4 * ((size_t)y * picture.w + x);
}

static uint32_t sample_color(double u, double v, uint32_t bg)
{
    if (app.prefs.nearest_filtering && app.prefs.pixel_grid && zoom >= 8 && ((u - (int)u) * zoom < 1 || (v - (int)v) * zoom < 1))
        return 0x505050;
    const u8 *p = pixel((int)u, (int)v);
    uint32_t rgb = 0;
    if (app.prefs.nearest_filtering || zoom == 1)
    {
        for (int i = 0; i < 3; i++)
        {
            int c = (channels & (1 << i)) ? p[i] : 0;
            int base = (bg >> (16 - i * 8)) & 255;
            int alpha = (channels & 8) ? p[3] : 255;
            rgb = (rgb << 8) + (c * alpha + base * (255 - alpha) + 127) / 255;
        }
    }
    else
    {
        // Interpolate premultiplied components to avoid transparent fringes.
        u = fmax(0, u - .5);
        v = fmax(0, v - .5);
        int x = u, y = v;
        int r = x + (x + 1 < picture.w), b = y + (y + 1 < picture.h);
        const u8 *q[] = {pixel(x, y), pixel(r, y), pixel(x, b), pixel(r, b)};
        float fx = u - x, fy = v - y;
        float weights[] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
        float base = 1;
        for (int i = 0; i < 4; i++)
        {
            if (channels & 8) weights[i] *= q[i][3] / 255.f;
            base -= weights[i];
        }
        for (int i = 0; i < 3; i++)
        {
            float c = base * ((bg >> (16 - i * 8)) & 255);
            if (channels & (1 << i))
                for (int j = 0; j < 4; j++)
                    c += weights[j] * q[j][i];
            rgb = (rgb << 8) + (int)(c + .5f);
        }
    }
    return rgb;
}

static void label(int x, int y, const char *s)
{
    int w = (int)strlen(s)*8+20;
    if (w > width-x) w = width-x;
    canvas.box(&canvas,cv_rect(x,y,w,24),0x101416ee,4);
    canvas.text(&canvas,cv_rect(x+10,y,w-20,24),0xf0f4edff,13,-1,s);
}

static int thumbnail_slot(int i)
{
    if (loading || i<0 || i>=folder.count) return -1;
    int slot = i % TileCount;
    if (tiles[slot].index == i) return slot;
    pthread_mutex_lock(&jobs.lock);
    if (!jobs.tile_busy && !jobs.tile_ready)
    {
        jobs.preview = strdup(folder.paths[i]);
        jobs.preview_index = i;
        jobs.tile_busy = jobs.preview != NULL;
        pthread_cond_signal(&jobs.wake);
    }
    pthread_mutex_unlock(&jobs.lock);
    return -1;
}

static const ViewerPlatform linux_platform;
static void ui_dispatch(UiAction action);

static void draw_image(void)
{
    prepare_edits();
    char title[1024];
    const char *name = folder.count ? strrchr(folder.paths[app.current_file_index], '/') + 1 : "";
    snprintf(title, sizeof title, "CactusViewer  %s  [%d/%d]  %dx%d  %.1f%%  %s", name,
             folder.count ? (int)app.current_file_index + 1 : 0, folder.count, picture.w, picture.h, zoom * 100,
             loading  ? "Loading"
             : picture.count > 1 && (!app.anim_play) ? "Paused"
                      : "");
    XStoreName(display, window, title);
    XChangeProperty(display, window, atom("_NET_WM_NAME"), atom("UTF8_STRING"), 8, PropModeReplace,
                    (u8 *)title, strlen(title));
    uint32_t background = backdrop(NULL);
    uint32_t tiles_rgb[] = {backdrop(app.prefs.checkerboard_color_2), backdrop(app.prefs.checkerboard_color_1)};
    for (int y = 0; y < height; y++)
    {
        uint32_t *row = (uint32_t *)(surface->data + y * surface->bytes_per_line);
        for (int x = 0; x < width; x++)
        {
            double u, v;
            row[x] = background;
            if (picture.pixels && coordinates(x, y, &u, &v))
            {
                uint32_t bg = tiles_rgb[((x >> 4) ^ (y >> 4)) & 1];
                row[x] = sample_color(u, v, bg);
                if (controls.crop && !controls.new_image) {
                    int ix = (turn & 1) ? (int)v : (int)u;
                    int iy = (turn & 1) ? (int)u : (int)v;
                    if (turn == 1 || turn == 2) ix = oriented_w()-1-ix;
                    if (turn >= 2) iy = oriented_h()-1-iy;
                    if (ix < controls.crop_x || ix >= controls.crop_x+controls.crop_w ||
                        iy < controls.crop_y || iy >= controls.crop_y+controls.crop_h)
                        row[x] = (row[x]>>2) & 0x3f3f3f;
                }
            }
        }
    }

}

static void draw(void)
{
    if (app.dirty) draw_image();
    canvas = cv_gl_begin(width,height,mouse_x,mouse_y,app.dirty ? surface->data : NULL,surface->bytes_per_line);
    controls.viewer = &app;
    controls.os = &linux_platform;
    controls.thumbnail = thumbnail_slot;
    controls.count = folder.count;
    controls.w = picture.w; controls.h = picture.h;
    controls.turn = turn; controls.zoom = zoom;
    controls.channels = channels;
    controls.modal = entering_path || confirm_delete;
    controls.loading = loading;
    controls.inspect = inspect;
    controls.pixels = picture.pixels;
    controls.make = picture.make;
    controls.model = picture.model;
    controls.date = picture.date;
    controls.exif = app.prefs.settings_exif ? picture.exif : NULL;
    controls.x = mouse_x; controls.y = mouse_y;
    if (controls.crop && !controls.new_image && picture.pixels) {
        int x=round(width*.5+pan_x+(controls.crop_x-oriented_w()*.5)*zoom);
        int y=round(height*.5+pan_y+(controls.crop_y-oriented_h()*.5)*zoom);
        int w=round(controls.crop_w*zoom), h=round(controls.crop_h*zoom);
        canvas.box(&canvas,cv_rect(x,y,w,1),0xffffffff,0);
        canvas.box(&canvas,cv_rect(x,y+h,w,1),0xffffffff,0);
        canvas.box(&canvas,cv_rect(x,y,1,h),0xffffffff,0);
        canvas.box(&canvas,cv_rect(x+w,y,1,h),0xffffffff,0);
    }
    if (coordinates(mouse_x,mouse_y,&controls.pixel_x,&controls.pixel_y) && picture.pixels)
        memcpy(controls.rgba,pixel((int)controls.pixel_x,(int)controls.pixel_y),4);
    else memset(controls.rgba,0,4);
    ViewerPreferences before = app.prefs;
    UiEdits edits = controls.edits;
    bool crop = controls.crop;
    app.dirty = false;
    cv_ui_frame(&controls);
    if (help)
    {
        const char *lines[] = {"Left / Right   Previous / next     Home / End   First / last",
                               "Wheel or +/-   Zoom     Drag   Pan     [ / ]   Rotate",
                               "0   Fit     1   Actual size     2 / 3   Fit width / height",
                               "F   Nearest     G   Grid     I   Inspect     C   Crop",
                               "4 / 5 / 6   Toggle red / green / blue     R   Reload",
                               "Space   Pause / play     , / .   Step frames",
                               "M   Metadata     T   Thumbnails     Tab   Edit     B   Paint",
                               "WASD   Pan     Q / E   Zoom     Ctrl+C   Copy",
                               "O   Open     Ctrl+S   Save as     Ctrl+,   Config",
                               "F11   Fullscreen     H   Help     Esc   Dismiss or quit"};
        for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++)
            label(12, 84 + 24 * i, lines[i]);
    }
    if (entering_path) {
        int w = width < 580 ? width-20 : 560, x = (width-w)/2;
        canvas.box(&canvas,cv_rect(x,56,w,112),0x19231fff,10);
        canvas.text(&canvas,cv_rect(x+16,62,w-32,31),0x99e2afff,16,-1,
                    saving_path ? "Save as   (.png, .jpg, .bmp, .tga)" : "Open file or folder");
        canvas.box(&canvas,cv_rect(x+14,96,w-28,30),0x101416ff,5);
        size_t n = strlen(input_path), limit = w > 60 ? (size_t)(w-48)/9 : 0;
        canvas.text(&canvas,cv_rect(x+22,96,w-44,30),0xffffffff,14,-1,
                    n ? input_path+(n>limit ? n-limit : 0) : "Type a path");
        canvas.text(&canvas,cv_rect(x+16,130,w-32,30),path_error ? 0xff9cacff : 0xa6b9afff,13,-1,
                    path_error ? (saving_path ? "Cannot save. Use a new filename." : "No readable images here.") :
                    (saving_path ? "Enter to save    Esc to cancel" : "Enter to open    Esc to cancel"));
    }
    if (confirm_delete) label(12,12,"Move this file to Trash?    Enter to confirm    Esc to cancel");
    cv_gl_end();
    glXSwapBuffers(display,window);
    overlay_dirty = controls.repaint;
    app.dirty = app.dirty || channels != controls.channels || memcmp(&before,&app.prefs,sizeof before) ||
                memcmp(&edits,&controls.edits,sizeof edits) || crop!=controls.crop;
    channels = controls.channels;
    controls.press = controls.release = controls.wheel = 0;
    controls.new_image = false;
    ui_dispatch(controls.action);
}
