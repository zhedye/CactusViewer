// CactusViewer: Linux entry point. Only the UI thread touches Xlib.
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <GL/glx.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/eventfd.h>
#include <sys/wait.h>
#include <spawn.h>
#include <unistd.h>
#include "viewer/viewer.c"
#include "viewer/ui_host.h"
#include "render/opengl.h"
#include "viewer/preferences.c"
#include "viewer/decode.c"

static ViewerState app;
static UiHost controls;
static bool entering_path, saving_path, path_error, confirm_delete;
static char input_path[4096];
static int turn, width = 1000, height = 720;
static bool loading, help, inspect;
static double zoom = 1, pan_x, pan_y;
static int fit = CV_Contain, mouse_x, mouse_y;
static void reset_view(int mode);

static void linux_defaults(void)
{
    app = viewer_defaults(true, true);
    app.pause_on_step = true;
    app.prefs.settings_resetzoom = 1;
    app.prefs.settings_resetpos = 2;
    app.prefs.settings_calculate_histograms = true;
    const float background[4] = {24/255.f, 27/255.f, 30/255.f, 0};
    memcpy(app.prefs.bg_color, background, sizeof background);
    for (int i = 0; i < 3; ++i)
    {
        app.prefs.checkerboard_color_1[i] = 100/255.f;
        app.prefs.checkerboard_color_2[i] = 140/255.f;
    }
}

#include "os/linux_preferences.c"
#include "os/linux_loader.c"
#include "os/glx.c"
#include "viewer/edits.c"
#include "render/x11.c"
#include "os/linux_files.c"
#include "os/linux_x11.c"

int main(int argc, char **argv)
{
    linux_defaults();
    heic_init();
    if (argc > 1 && !strcmp(argv[1], "--check"))
    {
        int failed = 0;
        for (int i = 2; i < argc; i++)
        {
            Image im = decode(argv[i]);
            printf("%s: %dx%d (%d frames)\n", argv[i], im.w, im.h, im.count);
            if (!im.pixels)
                failed = 1;
            release(im);
        }
        return failed;
    }
    display = XOpenDisplay(NULL);
    if (!display)
    {
        fprintf(stderr, "CactusViewer needs an X11 or XWayland display.\n");
        return 1;
    }
    if (!create_gl_window(width, height)) {
        fprintf(stderr, "CactusViewer needs OpenGL 3.3 and a double-buffered GLX visual.\n");
        destroy_gl_window();
        XCloseDisplay(display);
        return 1;
    }
    load_settings();
    XClassHint hint = {"cactus", "CactusViewer"};
    XSetClassHint(display, window, &hint);
    close_atom = atom("WM_DELETE_WINDOW");
    XSetWMProtocols(display, window, &close_atom, 1);
    uri = atom("text/uri-list");
    drop_property = atom("CACTUS_DROP");
    long version = 5;
    XChangeProperty(display, window, atom("XdndAware"), XA_ATOM, 32, PropModeReplace, (u8 *)&version, 1);
    XSelectInput(display, window,
                 ExposureMask | StructureNotifyMask | KeyPressMask | ButtonPressMask |
                     ButtonReleaseMask | PointerMotionMask | LeaveWindowMask | EnterWindowMask |
                     KeyReleaseMask | FocusChangeMask);
    resize(width, height);
    jobs.fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    pthread_t thread;
    if (jobs.fd < 0 || pthread_create(&thread, NULL, worker, NULL))
        return 1;
    if (argc > 1)
        open_path(argv[1]);
    XMapWindow(display, window);
    if (app.prefs.settings_start_in_fullscreen) linux_fullscreen();
    const ViewerLoop loop = {linux_pump, linux_prepare, linux_present, linux_finish};
    viewer_run(&app, &linux_platform, &loop);

    pthread_mutex_lock(&jobs.lock);
    jobs.stop = true;
    pthread_cond_signal(&jobs.wake);
    pthread_mutex_unlock(&jobs.lock);
    pthread_join(thread, NULL);
    save_settings();
    free(jobs.pending);
    free(jobs.preview);
    release(jobs.result);
    close(jobs.fd);
    clear_folder(folder);
    clear_edits();
    free(clipboard);
    release(picture);
    XDestroyImage(surface);
    destroy_gl_window();
    XCloseDisplay(display);
    return 0;
}
