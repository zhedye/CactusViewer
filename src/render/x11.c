static Display *display;
static Window window;
static GC gc;
static XImage *surface;
static Atom close_atom, uri, drop_property;
static int channels = 7;
static bool checker = true;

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
    double z = fmin(256, fmax(0.0001, zoom * factor));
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
    return picture.pixels + 4 * (((size_t)app.anim_index * picture.h + y) * picture.w + x);
}

static uint32_t sample_color(double u, double v, int bg)
{
    if (app.pixel_grid && zoom >= 8 && ((u - (int)u) * zoom < 1 || (v - (int)v) * zoom < 1))
        return 0x505050;
    const u8 *p = pixel((int)u, (int)v);
    uint32_t rgb = 0;
    if (app.nearest_filtering || zoom == 1)
    {
        for (int i = 0; i < 3; i++)
        {
            int c = (channels & (1 << i)) ? p[i] : 0;
            rgb = (rgb << 8) + (c * p[3] + bg * (255 - p[3]) + 127) / 255;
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
        float base = bg;
        for (int i = 0; i < 4; i++)
        {
            weights[i] *= q[i][3] / 255.f;
            base -= bg * weights[i];
        }
        for (int i = 0; i < 3; i++)
        {
            float c = base;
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
    XSetForeground(display, gc, 0x101416);
    XFillRectangle(display, window, gc, x, y, strlen(s) * 6 + 20, 23);
    XSetForeground(display, gc, 0xf0f4ed);
    XDrawString(display, window, gc, x + 10, y + 16, s, strlen(s));
}

static int gallery_hit(int x, int y)
{
    if (!app.settings_preview_thumbs || height < TilePitch + 16 || y < height - TilePitch - 16 || y >= height - 16)
        return -1;
    int n = width / TilePitch;
    if (n > TileCount)
        n = TileCount;
    if (n > folder.count)
        n = folder.count;
    int start = (int)app.current_file_index - n / 2;
    if (start + n > folder.count)
        start = folder.count - n;
    if (start < 0)
        start = 0;
    x -= (width - n * TilePitch) / 2;
    return x < 0 || x >= n * TilePitch ? -1 : start + x / TilePitch;
}

static void draw_gallery(void)
{
    int top = height - TilePitch - 16;
    if (!app.settings_preview_thumbs || top < 0 || loading)
        return;
    for (int x = 0; x < width; ++x)
    {
        int i = gallery_hit(x, top);
        if (i < 0)
            continue;
        Tile *t = &tiles[i % TileCount];
        if (t->index != i)
        {
            pthread_mutex_lock(&jobs.lock);
            if (!jobs.tile_busy && !jobs.tile_ready)
            {
                jobs.preview = strdup(folder.paths[i]);
                jobs.preview_index = i;
                jobs.tile_busy = jobs.preview != NULL;
                pthread_cond_signal(&jobs.wake);
            }
            pthread_mutex_unlock(&jobs.lock);
        }
        for (int y = 0; y < TilePitch; ++y)
        {
            uint32_t *row = (uint32_t *)(surface->data + (top + y) * surface->bytes_per_line) + x;
            for (int j = 0; j < TilePitch; ++j)
                row[j] = i == (int)app.current_file_index ? 0x7cf7aa : 0x222629;
            if (t->index == i && y >= 4 && y < TileSize + 4)
                memcpy(row + 4, t->rgb[y - 4], sizeof t->rgb[0]);
        }
        x += TilePitch - 1;
    }
}

static void draw_metadata(void)
{
    char line[256];
    snprintf(line, sizeof line, "%dx%d   %d/%d   %d ms   %s %s %s", picture.w, picture.h, app.anim_index + 1,
             picture.count, picture.delay ? picture.delay[app.anim_index] : 0, picture.make, picture.model,
             picture.date);
    label(12, 12, line);
    unsigned bins[3][256] = {0}, peak = 1;
    const u8 *p = pixel(0, 0);
    for (size_t i = 0; i < (size_t)picture.w * picture.h; ++i, p += 4)
        for (int c = 0; c < 3; ++c)
        {
            unsigned h = ++bins[c][p[c]];
            if (h > peak)
                peak = h;
        }
    XSetForeground(display, gc, 0x101416);
    XFillRectangle(display, window, gc, 12, 35, 276, 96);
    const unsigned colors[] = {0xff6961, 0x7cf7aa, 0x68afff};
    for (int c = 0; c < 3; ++c)
    {
        XPoint points[256];
        for (int i = 0; i < 256; ++i)
            points[i] = (XPoint){22 + i, 121 - (int)(76 * sqrt((double)bins[c][i] / peak))};
        XSetForeground(display, gc, colors[c]);
        XDrawLines(display, window, gc, points, 256, CoordModeOrigin);
    }
}

static void scrub(int x)
{
    if (picture.count > 1 && !loading)
    {
        app.anim_play = false;
        int i = (int)((int64_t)x * picture.count / width);
        viewer_seek(&app, i, linux_clock_ms());
    }
}

static void draw(void)
{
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
    for (int y = 0; y < height; y++)
    {
        uint32_t *row = (uint32_t *)(surface->data + y * surface->bytes_per_line);
        for (int x = 0; x < width; x++)
        {
            double u, v;
            row[x] = 0x181b1e;
            if (picture.pixels && coordinates(x, y, &u, &v))
            {
                int bg = checker ? ((((x >> 4) ^ (y >> 4)) & 1) ? 100 : 140) : 24;
                row[x] = sample_color(u, v, bg);
            }
        }
    }
    draw_gallery();
    XPutImage(display, window, gc, surface, 0, 0, 0, 0, width, height);
    if (loading)
        label(12, 12, "Loading...");
    else if (!picture.pixels)
        label(12, 12,
              folder.count ? "Cannot decode image. Left / Right to continue."
                           : "Drop a file or folder here. H for help.");
    if (app.exif_data_visible && picture.pixels && !loading)
        draw_metadata();
    if (picture.count > 1 && !loading && ((!app.anim_play) || app.exif_data_visible))
    {
        XSetForeground(display, gc, 0x222629);
        XFillRectangle(display, window, gc, 0, height - 12, width, 12);
        XSetForeground(display, gc, 0x7cf7aa);
        XFillRectangle(display, window, gc, 0, height - 12, (int64_t)width * (app.anim_index + 1) / picture.count,
                       12);
    }
    if (help)
    {
        const char *lines[] = {"Left / Right   Previous / next     Home / End   First / last",
                               "Wheel or +/-   Zoom     Drag   Pan     [ / ]   Rotate",
                               "0   Fit     1   Actual size     2 / 3   Fit width / height",
                               "F   Nearest     G   Grid     I   Inspect     C   Checker",
                               "4 / 5 / 6   Toggle red / green / blue     R   Reload",
                               "Space   Pause / play      , / .   Step frames",
                               "M   Metadata / RGB histogram     T   Thumbnail strip",
                               "Drag timeline to seek when paused or showing metadata",
                               "F11   Fullscreen     H   Help     Esc / Q   Quit"};
        for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++)
            label(12, 40 + 23 * i, lines[i]);
    }
    double u, v;
    if (inspect && picture.pixels && coordinates(mouse_x, mouse_y, &u, &v))
    {
        u8 *p = pixel(u, v);
        char info[128];
        snprintf(info, sizeof info, "%d, %d   #%02X%02X%02X   Alpha %d   Frame %d/%d", (int)u, (int)v,
                 p[0], p[1], p[2], p[3], app.anim_index + 1, picture.count);
        label(12, height - 35, info);
    }
    XFlush(display);
    app.dirty = false;
}
