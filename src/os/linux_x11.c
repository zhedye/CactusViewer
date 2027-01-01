static void message(Window target, Window subject, Atom type, long a, long b, long c, long d, long e)
{
    XEvent ev = {0};
    ev.xclient = (XClientMessageEvent){.type = ClientMessage,
                                       .display = display,
                                       .window = subject,
                                       .message_type = type,
                                       .format = 32,
                                       .data.l = {a, b, c, d, e}};
    long mask =
        target == DefaultRootWindow(display) ? SubstructureRedirectMask | SubstructureNotifyMask : 0;
    XSendEvent(display, target, False, mask, &ev);
}


static void linux_fullscreen(void)
{
    message(DefaultRootWindow(display), window, atom("_NET_WM_STATE"), 2,
            atom("_NET_WM_STATE_FULLSCREEN"), 0, 1, 0);
}

static void linux_reload(void) { open_path(folder.paths[app.current_file_index]); }
static void linux_load_index(uint32_t index) { select_image((int)index); }
static const ViewerPlatform linux_platform = {
    linux_clock_ms, linux_fullscreen, linux_reload, linux_load_index
};

static void linux_command(ViewerCommand cmd)
{
    viewer_command(&app, &linux_platform, cmd, (uint32_t)folder.count);
}

static bool key(KeySym k)
{
    switch (k)
    {
    case XK_Escape:
    case XK_q:
        return false;
    case XK_Left: case XK_Page_Up: linux_command(CV_Previous); break;
    case XK_Right: case XK_Page_Down: linux_command(CV_Next); break;
    case XK_Home: linux_command(CV_First); break;
    case XK_End: linux_command(CV_Last); break;
    case XK_r: linux_command(CV_Reload); break;
    case XK_F11: linux_command(CV_Fullscreen); break;
    case XK_h:
        help = !help;
        break;
    case XK_t:
        linux_command(CV_Thumbnails);
        break;
    case XK_m:
        linux_command(CV_Metadata);
        break;
    case XK_i:
        inspect = !inspect;
        break;
    case XK_f:
        linux_command(CV_Filter);
        break;
    case XK_g:
        linux_command(CV_Grid);
        break;
    case XK_c:
        checker = !checker;
        break;
    case XK_4:
    case XK_5:
    case XK_6:
        channels ^= 1 << (k - XK_4);
        break;
    case XK_0:
        reset_view(1);
        break;
    case XK_1:
        reset_view(0);
        break;
    case XK_2:
    case XK_3:
        reset_view(k - XK_0);
        break;
    case XK_bracketleft:
    case XK_bracketright:
        turn = (turn + (k == XK_bracketleft ? 3 : 1)) & 3;
        if (fit)
            reset_view(fit);
        else
        {
            double x = pan_x;
            pan_x = k == XK_bracketleft ? pan_y : -pan_y;
            pan_y = k == XK_bracketleft ? -x : x;
        }
        break;
    case XK_equal:
    case XK_plus:
    case XK_KP_Add:
        magnify(1.25, width * .5, height * .5);
        break;
    case XK_minus:
    case XK_KP_Subtract:
        magnify(.8, width * .5, height * .5);
        break;
    case XK_space: linux_command(CV_PlayPause); break;
    case XK_comma: linux_command(CV_FrameBack); break;
    case XK_period: linux_command(CV_FrameForward); break;
    default:
        return true;
    }
    app.dirty = true;
    return true;
}

// Accept only local file URIs. Decode escapes after splitting the URI list.
static char *local_path(char *s)
{
    if (!strncmp(s, "file://localhost/", 17))
        s += 16;
    else if (!strncmp(s, "file:///", 8))
        s += 7;
    else
        return NULL;
    char *out = s;
    for (char *p = s; *p; p++)
    {
        if (*p == '%')
        {
            unsigned n;
            if (!p[1] || !p[2] || strspn(p + 1, "0123456789abcdefABCDEF") < 2 ||
                sscanf(p + 1, "%2x", &n) != 1 || !n)
                return NULL;
            *out++ = n;
            p += 2;
        }
        else
            *out++ = *p;
    }
    *out = 0;
    return s;
}

static Window source;
static bool accepts;
static void client(XClientMessageEvent *e)
{
    long *a = e->data.l;
    if (e->message_type == atom("XdndEnter"))
    {
        source = a[0];
        accepts = false;
        if (a[1] & 1)
        {
            Atom type;
            int format;
            unsigned long count, left;
            u8 *data = NULL;
            if (XGetWindowProperty(display, source, atom("XdndTypeList"), 0, 256, False, XA_ATOM, &type,
                                   &format, &count, &left, &data) == Success &&
                type == XA_ATOM && format == 32)
                for (unsigned long i = 0; i < count; i++)
                    if (((Atom *)data)[i] == uri)
                        accepts = true;
            XFree(data);
        }
        else
            for (int i = 2; i <= 4; i++)
                if ((Atom)a[i] == uri)
                    accepts = true;
    }
    else if (e->message_type == atom("XdndPosition"))
    {
        message(a[0], a[0], atom("XdndStatus"), window, accepts ? 3 : 0, 0, 0,
                accepts ? atom("XdndActionCopy") : None);
    }
    else if (e->message_type == atom("XdndDrop"))
    {
        if (accepts && source == (Window)a[0])
            XConvertSelection(display, atom("XdndSelection"), uri, drop_property, window, a[2]);
        else
            message(a[0], a[0], atom("XdndFinished"), window, 0, 0, 0, 0);
    }
}

static void selection(XSelectionEvent *e)
{
    bool ok = false;
    Atom type;
    int format;
    unsigned long count, left;
    u8 *data = NULL;
    if (e->property == drop_property &&
        XGetWindowProperty(display, window, drop_property, 0, 65536, True, AnyPropertyType, &type,
                           &format, &count, &left, &data) == Success &&
        format == 8 && data)
    {
        char *state = NULL;
        for (char *s = strtok_r((char *)data, "\r\n", &state); s; s = strtok_r(NULL, "\r\n", &state))
        {
            char *p = local_path(s);
            if (p && open_path(p))
            {
                ok = true;
                break;
            }
        }
    }
    XFree(data);
    if (source)
        message(source, source, atom("XdndFinished"), window, ok, ok ? atom("XdndActionCopy") : None, 0,
                0);
    source = None;
}


static bool linux_pump(void)
{
    bool running = true;
    while (running && XPending(display))
    {
        XEvent e;
        XNextEvent(display, &e);
        switch (e.type)
        {
        case Expose:
            app.dirty = true;
            break;
        case ConfigureNotify:
            if (e.xconfigure.width != width || e.xconfigure.height != height)
                resize(e.xconfigure.width, e.xconfigure.height);
            break;
        case KeyPress:
            running = key(XLookupKeysym(&e.xkey, 0));
            break;
        case ButtonRelease:
            scrubbing = false;
            break;
        case ButtonPress:
            mouse_x = e.xbutton.x;
            mouse_y = e.xbutton.y;
            if (e.xbutton.button == 1 && !loading && gallery_hit(mouse_x, mouse_y) >= 0)
                select_image(gallery_hit(mouse_x, mouse_y));
            if (e.xbutton.button == 1 && mouse_y >= height - 12 && picture.count > 1 &&
                ((!app.anim_play) || app.exif_data_visible) && !loading)
            {
                scrubbing = true;
                scrub(mouse_x);
            }
            if (e.xbutton.button == 4 || e.xbutton.button == 5)
                magnify(e.xbutton.button == 4 ? 1.25 : .8, mouse_x, mouse_y);
            if (e.xbutton.button == 8 || e.xbutton.button == 9)
                linux_command(e.xbutton.button == 8 ? CV_Previous : CV_Next);
            break;
        case MotionNotify:
            if (scrubbing)
                scrub(e.xmotion.x);
            else if (e.xmotion.state & (Button1Mask | Button2Mask))
            {
                pan_x += e.xmotion.x - mouse_x;
                pan_y += e.xmotion.y - mouse_y;
                fit = 0;
                app.dirty = true;
            }
            mouse_x = e.xmotion.x;
            mouse_y = e.xmotion.y;
            if (inspect)
                app.dirty = true;
            break;
        case ClientMessage:
            if (e.xclient.message_type == atom("WM_PROTOCOLS") &&
                (Atom)e.xclient.data.l[0] == close_atom)
                running = false;
            else
                client(&e.xclient);
            break;
        case SelectionNotify:
            selection(&e.xselection);
            break;
        }
    }
    return running;
}

static bool linux_prepare(void)
{
    receive();
    return !loading;
}

static void linux_present(void)
{
    if (app.dirty) draw();
}

static bool linux_finish(int wait_ms)
{
    if (XPending(display)) return true;
    struct pollfd fds[] = {{ConnectionNumber(display), POLLIN, 0}, {jobs.fd, POLLIN, 0}};
    return poll(fds, 2, wait_ms) >= 0 || errno == EINTR;
}
