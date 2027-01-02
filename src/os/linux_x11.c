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
    controls.fullscreen = !controls.fullscreen;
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
    if (confirm_delete) {
        confirm_delete=false;
        if (k==XK_Return) trash_current();
        app.dirty=true;
        return true;
    }
    float speed=app.prefs.settings_movementmag*8*(app.prefs.settings_movementinvert?-1:1);
    if (controls.shift) speed /= 1+app.prefs.settings_shiftslowmag;
    switch (k)
    {
    case XK_Escape:
        if (controls.config) controls.config=false;
        else if (app.exif_data_visible) app.exif_data_visible=false;
        else if (controls.edit) controls.edit=false;
        else if (controls.crop) controls.crop=false;
        else if (controls.fullscreen) linux_fullscreen();
        else return !app.prefs.settings_esc_to_quit;
        break;
    case XK_q:
        if (controls.ctrl) return false;
        magnify(1.05,width*.5,height*.5); break;
    case XK_e: magnify(1/1.05,width*.5,height*.5); break;
    case XK_w: pan_y-=speed; fit=0; break;
    case XK_s: if (controls.ctrl) ui_dispatch(UiSave); else { pan_y+=speed; fit=0; } break;
    case XK_d: pan_x+=speed; fit=0; break;
    case XK_Tab: if (picture.pixels) controls.edit=!controls.edit; break;
    case XK_b: controls.paint=!controls.paint; break;
    case XK_Delete: ui_dispatch(UiDelete); break;
    case XK_Up: linux_command(CV_FrameBack); break;
    case XK_Down: linux_command(CV_FrameForward); break;
    case XK_Left: case XK_Page_Up: linux_command(CV_Previous); break;
    case XK_Right: case XK_Page_Down: linux_command(CV_Next); break;
    case XK_Home: linux_command(CV_First); break;
    case XK_End: linux_command(CV_Last); break;
    case XK_r: linux_command(CV_Reload); break;
    case XK_F11: linux_command(CV_Fullscreen); break;
    case XK_o: ui_dispatch(UiOpen); break;
    case XK_h:
        help = !help;
        break;
    case XK_t:
        linux_command(CV_Thumbnails);
        if (fit) reset_view(fit);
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
        if (controls.ctrl) ui_dispatch(UiCopy);
        else if (picture.pixels) controls.crop=!controls.crop;
        break;
    case XK_k:
        app.prefs.checkerboard = !app.prefs.checkerboard;
        break;
    case XK_a: pan_x-=speed; fit=0; break;
    case XK_p:
        app.prefs.settings_autoplayGIFs = !app.prefs.settings_autoplayGIFs;
        if (picture.count > 1 && app.anim_play != app.prefs.settings_autoplayGIFs)
            linux_command(CV_PlayPause);
        break;
    case XK_4:
    case XK_5:
    case XK_6:
        channels ^= 1 << (k - XK_4);
        break;
    case XK_0:
    case XK_1:
    case XK_2:
    case XK_3:
        app.prefs.settings_resetzoom = k == XK_0 ? 1 : k == XK_1 ? 4 : (int)(k - XK_0);
        if (k == XK_0) app.prefs.settings_newfilezoom = 0;
        reset_view(viewer_open_fit(&app.prefs, false));
        break;
    case XK_bracketleft:
    case XK_bracketright:
        turn = (turn + (k == XK_bracketleft ? 3 : 1)) & 3;
        controls.crop_x=controls.crop_y=0;
        controls.crop_w=oriented_w(); controls.crop_h=oriented_h();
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
        magnify(app.prefs.zoom_factor, width * .5, height * .5);
        break;
    case XK_minus:
    case XK_KP_Subtract:
        magnify(1.0 / app.prefs.zoom_factor, width * .5, height * .5);
        break;
    case XK_space: linux_command(CV_PlayPause); break;
    case XK_comma: if (controls.ctrl) controls.config=!controls.config; else linux_command(CV_FrameBack); break;
    case XK_period: linux_command(CV_FrameForward); break;
    default:
        return true;
    }
    app.dirty = true;
    return true;
}

static void path_key(XKeyEvent *event)
{
    KeySym sym;
    char buf[64];
    int bytes = XLookupString(event,buf,sizeof buf,&sym,NULL);
    size_t n = strlen(input_path);
    path_error = false;
    if (sym == XK_Escape) entering_path = false;
    else if (sym == XK_Return || sym == XK_KP_Enter)
    {
        const char *path = input_path, *home = getenv("HOME");
        char full[sizeof input_path];
        if (home && path[0] == '~' && path[1] == '/' &&
            snprintf(full,sizeof full,"%s%s",home,path+1) < (int)sizeof full) path = full;
        path_error = entering_path = !(saving_path ? export_frame(path) : open_path(path));
        if (!path_error && saving_path) notice("Image saved successfully");
    }
    else if (sym == XK_BackSpace && n)
    {
        do --n; while (n && (input_path[n]&0xc0) == 0x80);
        input_path[n] = 0;
    }
    else if (bytes > 0 && (unsigned char)buf[0] >= 32 && n+bytes < sizeof input_path)
    {
        memcpy(input_path+n,buf,bytes);
        input_path[n+bytes] = 0;
    }
    overlay_dirty = true;
}

static void pointer_input(XEvent *e)
{
    static int drag, edge_x, edge_y;
    static double prev_u,prev_v;
    enum { NoneDrag, Pan, Crop, Paint, Erase, Widget };
    bool move=e->type==MotionNotify, down=e->type==ButtonPress;
    int b=move ? 0 : (int)e->xbutton.button;
    int x=move?e->xmotion.x:e->xbutton.x, y=move?e->xmotion.y:e->xbutton.y;
    int dx=x-mouse_x, dy=y-mouse_y;
    mouse_x=x; mouse_y=y;
    controls.inside=x>=0 && y>=0 && x<width && y<height;
    overlay_dirty=true;
    if (!controls.held) drag=NoneDrag;
    if (entering_path || confirm_delete) return;
    if (b==8 || b==9) {
        if (down) linux_command(b==8 ? CV_Previous : CV_Next);
        return;
    }
    bool hit=cv_ui_hit(x,y) || controls.config || app.exif_data_visible;
    if (b==4 || b==5) {
        if (!down) return;
        if (hit) controls.wheel=b==4?1:-1;
        else if (controls.paint || controls.shift)
            controls.radius=fmin(100,fmax(1,controls.radius+(b==4?1:-1)));
        else {
            double z=pow(app.prefs.zoom_factor,1/(1+controls.shift*app.prefs.settings_shiftslowmag));
            magnify(b==4?z:1/z,x,y);
        }
        return;
    }
    if (b>3) return;
    double u,v;
    bool valid=coordinates(x,y,&u,&v) && picture.pixels && !loading && !controls.new_image;
    double ix=(x-width*.5-pan_x)/zoom+oriented_w()*.5;
    double iy=(y-height*.5-pan_y)/zoom+oriented_h()*.5;
    if (down) {
        controls.press=b;
        controls.held|=1<<(b-1);
        drag=Widget;
        if (!hit && !(controls.held&2) && !controls.ctrl && !inspect) {
            if (controls.crop && b==1 && !loading && picture.pixels) {
                // The Windows crop tool grabs edges and corners within five
                // screen pixels. A drag anywhere else still pans the image.
                double dx=ix-controls.crop_x, dy=iy-controls.crop_y;
                edge_x=fabs(dx)*zoom<5 ? -1 : fabs(dx-controls.crop_w)*zoom<5;
                edge_y=fabs(dy)*zoom<5 ? -1 : fabs(dy-controls.crop_h)*zoom<5;
                drag=edge_x || edge_y ? Crop : Pan;
            }
            else if (valid && (controls.paint || controls.shift)) drag=b==1 ? Paint : Erase;
            else if (b==1) drag=Pan;
        }
        prev_u=u; prev_v=v;
    }
    controls.dragging=drag!=Widget && drag!=NoneDrag;
    if (move && drag==Pan) {
        pan_x+=dx; pan_y+=dy; fit=0;
        app.dirty=true;
    }
    if (drag==Crop && controls.crop && !loading && !controls.new_image) {
        int x1=controls.crop_x+controls.crop_w, y1=controls.crop_y+controls.crop_h;
        if (edge_x<0) controls.crop_x=fmax(0,fmin(x1-1,round(ix)));
        if (edge_y<0) controls.crop_y=fmax(0,fmin(y1-1,round(iy)));
        if (edge_x>0) x1=fmin(oriented_w(),fmax(controls.crop_x+1,round(ix)));
        if (edge_y>0) y1=fmin(oriented_h(),fmax(controls.crop_y+1,round(iy)));
        controls.crop_w=x1-controls.crop_x; controls.crop_h=y1-controls.crop_y;
        app.dirty=true;
    } else if (valid && (down || move) && (drag==Paint || drag==Erase)) {
        brush_line(prev_u,prev_v,u,v,drag==Erase);
        prev_u=u; prev_v=v;
    }
    if (!down && !move) {
        controls.release=b;
        controls.held &= ~(1<<(b-1));
        drag=NoneDrag; controls.dragging=false;
    }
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
                entering_path = false;
                controls.config=false;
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
        case KeyRelease: {
            KeySym sym=XLookupKeysym(&e.xkey,0);
            bool down=e.type==KeyPress;
            if (sym==XK_Control_L || sym==XK_Control_R) controls.ctrl=down;
            else if (sym==XK_Shift_L || sym==XK_Shift_R) controls.shift=down;
            else if (down) {
                if (entering_path) path_key(&e.xkey);
                else running=key(sym);
            }
            overlay_dirty=true;
        } break;
        case FocusOut:
            controls.ctrl=controls.shift=controls.dragging=false;
            controls.inside=false;
            controls.held=0;
            confirm_delete=false;
            mouse_x=mouse_y=-1;
            controls.release=1;
            overlay_dirty=true;
            break;
        case EnterNotify: case LeaveNotify:
            controls.inside=e.type==EnterNotify;
            mouse_x=e.xcrossing.x; mouse_y=e.xcrossing.y;
            overlay_dirty=true;
            break;
        case ButtonPress: case ButtonRelease: case MotionNotify:
            if (e.type==ButtonPress && overlay_dirty && !controls.held)
                draw();
            pointer_input(&e);
            // Do not collapse a press and release into one immediate-mode frame.
            if (e.type!=MotionNotify) return running;
            break;
        case SelectionRequest: offer_clipboard(&e.xselectionrequest); break;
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
    if (app.dirty || overlay_dirty) draw();
}

static bool linux_finish(int wait_ms)
{
    if (XPending(display) || app.dirty) return true;
    if (overlay_dirty && (wait_ms<0 || wait_ms>16)) wait_ms=16;
    uint64_t now=linux_clock_ms();
    if (controls.alert_until>now && (wait_ms<0 || controls.alert_until-now<(uint64_t)wait_ms))
        wait_ms=(int)(controls.alert_until-now);
    else if (controls.alert_until && controls.alert_until<=now) {
        controls.alert_until=0;
        overlay_dirty=true;
        return true;
    }
    struct pollfd fds[] = {{ConnectionNumber(display), POLLIN, 0}, {jobs.fd, POLLIN, 0}};
    return poll(fds, 2, wait_ms) >= 0 || errno == EINTR;
}
