// CactusViewer: Linux entry point. Only the UI thread touches Xlib.
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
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
#include <unistd.h>
#include "viewer/viewer.c"
#include "viewer/decode.c"

static ViewerState app;
static int turn, width = 1000, height = 720;
static bool loading, help, inspect, scrubbing;
static double zoom = 1, pan_x, pan_y;
static int fit = CV_Contain, mouse_x, mouse_y;
static void reset_view(int mode);

#include "os/linux_loader.c"
#include "render/x11.c"
#include "os/linux_x11.c"

int main(int argc, char **argv)
{
    app = viewer_defaults(true, false);
    app.pause_on_step = true;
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
    window =
        XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, width, height, 0, 0, 0x181b1e);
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
                     ButtonReleaseMask | PointerMotionMask);
    gc = XCreateGC(display, window, 0, NULL);
    resize(width, height);
    jobs.fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    pthread_t thread;
    if (jobs.fd < 0 || pthread_create(&thread, NULL, worker, NULL))
        return 1;
    if (argc > 1)
        open_path(argv[1]);
    XMapWindow(display, window);
    const ViewerLoop loop = {linux_pump, linux_prepare, linux_present, linux_finish};
    viewer_run(&app, &linux_platform, &loop);

    pthread_mutex_lock(&jobs.lock);
    jobs.stop = true;
    pthread_cond_signal(&jobs.wake);
    pthread_mutex_unlock(&jobs.lock);
    pthread_join(thread, NULL);
    free(jobs.pending);
    free(jobs.preview);
    release(jobs.result);
    close(jobs.fd);
    clear_folder(folder);
    release(picture);
    XDestroyImage(surface);
    XFreeGC(display, gc);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return 0;
}
