// Only this file knows how an X11 drawable becomes a current GL context.
static Display *display;
static Window window;
static GLXContext gl_context;
static Colormap gl_colormap;

static bool create_gl_window(int w, int h)
{
    int attrs[] = {GLX_RGBA, GLX_DOUBLEBUFFER, GLX_RED_SIZE, 8,
                   GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, None};
    XVisualInfo *vi = glXChooseVisual(display, DefaultScreen(display), attrs);
    if (!vi) return false;
    Window root = RootWindow(display, vi->screen);
    gl_colormap = XCreateColormap(display, root, vi->visual, AllocNone);
    XSetWindowAttributes a = {0};
    a.colormap = gl_colormap;
    window = XCreateWindow(display, root, 0, 0, w, h, 0, vi->depth, InputOutput,
                           vi->visual, CWColormap | CWBorderPixel, &a);
    gl_context = glXCreateContext(display, vi, NULL, True);
    XFree(vi);
    if (!gl_context || !glXMakeCurrent(display, window, gl_context)) return false;
    const char *fonts[] = {
        "/usr/share/fonts/Adwaita/AdwaitaSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/JetBrainsMonoNerdFont-Regular.ttf",
        NULL
    };
    return cv_gl_init(fonts);
}

static void destroy_gl_window(void)
{
    if (gl_context) {
        cv_gl_shutdown();
        glXMakeCurrent(display, None, NULL);
        glXDestroyContext(display, gl_context);
    }
    if (window) XDestroyWindow(display, window);
    if (gl_colormap) XFreeColormap(display, gl_colormap);
    gl_context = NULL;
    window = gl_colormap = None;
}
