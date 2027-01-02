// Run from the repository root with ./build.sh test [debug].
#define main viewer_main
#include "../src/linux_main.c"
#undef main
#include <assert.h>
#include <sys/wait.h>

// Exercise the real startup, event loop and shutdown twice without ever
// mapping a window or directing a key to another application.
static int launch;
static unsigned gl_frames;
static const char *capture;
void __real_glXSwapBuffers(Display *, GLXDrawable);
void __wrap_glXSwapBuffers(Display *d, GLXDrawable w)
{
    assert(glGetError() == GL_NO_ERROR);
    if (!gl_frames) {
        printf("OpenGL: %s (%s)\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
        unsigned char pixel[4];
        glReadBuffer(GL_BACK);
        glReadPixels(25,height-56,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        assert(pixel[0] == 255 && pixel[1] == 0 && pixel[2] == 0);
    }
    if (capture && getenv("CV_TEST_CAPTURE")) {
        size_t bytes = (size_t)width*height*3;
        unsigned char *rgb = malloc(bytes);
        assert(rgb);
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,rgb);
        FILE *file = fopen(capture,"wb");
        assert(file);
        fprintf(file,"P6\n%d %d\n255\n",width,height);
        for (int y=height-1;y>=0;--y)
            assert(fwrite(rgb+(size_t)y*width*3,3,width,file)==(size_t)width);
        fclose(file);
        free(rgb);
        capture=NULL;
    }
    ++gl_frames;
    __real_glXSwapBuffers(d,w);
}
int __wrap_XMapWindow(Display *d, Window w)
{
    if (launch == 2)
    {
        assert(app.prefs.nearest_filtering && app.prefs.pixel_grid && app.exif_data_visible);
        assert(!app.prefs.checkerboard && !app.prefs.settings_autoplayGIFs);
        assert(!app.prefs.settings_preview_thumbs && app.prefs.settings_resetzoom == 2);
    }
    const char *keys = launch == 1 ? "fgmkpt2!" : "!";
    for (size_t i = strlen(keys); i; --i)
    {
        XEvent event = {0};
        event.xkey.type = KeyPress;
        event.xkey.window = w;
        event.xkey.display = d;
        event.xkey.keycode = XKeysymToKeycode(d, keys[i - 1]);
        if (keys[i-1]=='!') { event.type=ClientMessage; event.xclient.message_type=atom("WM_PROTOCOLS"); event.xclient.data.l[0]=close_atom; }
        XPutBackEvent(d, &event);
    }
    return 0;
}

static void test_preferences(void)
{
    assert(!setenv("MESA_SHADER_CACHE_DISABLE","true",1));
    char root[] = "bin/cactus-config-XXXXXX";
    assert(mkdtemp(root));
    char *dir = realpath(root, NULL);
    assert(dir && !setenv("HOME", dir, 1) && !setenv("XDG_CONFIG_HOME", "relative", 1));
    char *path = linux_config_path();
    assert(path && !strncmp(path, dir, strlen(dir)) && !strcmp(path + strlen(dir), "/.config/cactusviewer/config.json"));
    free(path);
    assert(!setenv("XDG_CONFIG_HOME", dir, 1));
    path = linux_config_path();
    assert(path && !strncmp(path, dir, strlen(dir)) && !strcmp(path + strlen(dir), "/cactusviewer/config.json"));
    assert(access(path, F_OK) && errno == ENOENT);
    if (getenv("DISPLAY"))
    {
        for (launch = 1; launch <= 2; ++launch)
        {
            pid_t child = fork();
            assert(child >= 0);
            if (!child)
            {
                alarm(10);
                _exit(viewer_main(0, NULL));
            }
            int status;
            assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
        }
        puts("X11 quit and relaunch restored preferences OK");
    }
    else
    {
        load_settings();
        key(XK_f);
        save_settings();
    }
    struct stat st, after;
    assert(!stat(path, &st) && !(st.st_mode & 077));
    linux_defaults();
    load_settings();
    assert(app.prefs.nearest_filtering);
    save_settings();
    assert(!stat(path, &after) && after.st_ino == st.st_ino);
    FILE *large = fopen(path, "wb");
    assert(large && !fseek(large, CV_CONFIG_LIMIT, SEEK_SET) && fputc(' ', large) != EOF);
    assert(!fclose(large));
    config_path = path;
    assert(!preferences_load(&app.prefs, &config_session, linux_config_io));
    assert(!preferences_save(&app.prefs, &config_session, linux_config_io));
    config_path = NULL;
    assert(!stat(path, &after) && after.st_size == CV_CONFIG_LIMIT + 1);
    assert(!unlink(path));
    *strrchr(path, '/') = 0;
    assert(!rmdir(path) && !rmdir(dir));
    free(path);
    free(dir);
    linux_defaults();
    puts("Linux XDG path, HOME fallback, private file and unchanged save OK");
}

static void wait_for_picture(void)
{
    struct pollfd p = {jobs.fd, POLLIN, 0};
    while (loading)
    {
        assert(poll(&p, 1, 5000) > 0);
        receive();
    }
    assert(picture.pixels);
}

// Exercise the real X11 key translation and presentation path without
// creating a visible window or sending input to the user's desktop.
static bool finish_smoke_frame(int wait_ms)
{
    assert(wait_ms == -1 && !app.dirty && app.prefs.nearest_filtering);
    return false;
}

static void pointer_event(int type, int x, int y, unsigned button)
{
    XEvent event = {0};
    event.xbutton.type = type;
    event.xbutton.display = display;
    event.xbutton.window = window;
    event.xbutton.x = x;
    event.xbutton.y = y;
    if (type == MotionNotify) event.xmotion.state = button;
    else event.xbutton.button = button;
    XPutBackEvent(display,&event);
    assert(linux_pump());
    linux_present();
}

static void click(int x, int y)
{
    pointer_event(MotionNotify,x,y,0);
    pointer_event(ButtonPress,x,y,1);
    pointer_event(ButtonRelease,x,y,1);
}

static void test_controls(const char *root)
{
    assert(zoom == (double)width/picture.w);
    assert(!cv_ui_hit(500,15));
    pointer_event(MotionNotify,500,900,0);
    draw();
    assert(cv_ui_hit(500,900));
    for (int i=0;i<4;i++) {
        struct pollfd p = {jobs.fd, POLLIN, 0};
        assert(poll(&p, 1, 5000)>0);
        receive();
        draw();
    }
    assert(tiles[0].index==0);
    click(350,890);
    assert(app.current_file_index==0);
    wait_for_picture();
    assert(picture.w==73 && picture.h==55);
    draw();
    for (int i=0;i<22;i++) draw();
    capture="bin/ui-test.ppm";
    draw();
    click(402,850);
    assert(zoom==1 && !pan_x && !pan_y);
    click(402,780);
    assert(fit==CV_Contain && zoom==(double)width/picture.w);
    click(635,800);
    assert(app.prefs.nearest_filtering);
    click(635,800);
    assert(!app.prefs.nearest_filtering);
    click(702,847);
    assert(controls.config);
    draw();
    capture="bin/ui-config.ppm";
    draw();
    click(267,592);
    assert(!app.prefs.settings_autoplayGIFs);
    click(267,592);
    assert(app.prefs.settings_autoplayGIFs);
    assert(key(XK_Escape) && !controls.config);
    draw();
    click(294,782);
    draw();
    assert(controls.edit);
    capture="bin/ui-edit.ppm";
    draw();
    key(XK_Tab);
    key(XK_c);
    pointer_event(ButtonPress,999,852,1);
    pointer_event(MotionNotify,600,500,Button1Mask);
    pointer_event(ButtonRelease,600,500,1);
    assert(controls.crop && controls.crop_w>1 && controls.crop_w<picture.w);
    char path[256];
    snprintf(path,sizeof path,"%s/crop.png",root);
    assert(export_frame(path) && !export_frame(path));
    Image output=decode(path);
    assert(output.pixels && output.w==controls.crop_w && output.h==controls.crop_h);
    release(output);
    assert(!unlink(path));
    key(XK_c);
    key(XK_0);
    key(XK_b);
    click(500,475);
    assert(paint && processed && pixel(36,27)[0]>240 && pixel(36,27)[1]<10);
    ui_dispatch(UiClear);
    key(XK_b);
    draw();
    assert(!paint && !processed && pixel(36,27)[1]>180);
    click(300,847);
    assert(entering_path && saving_path);
    XKeyEvent cancel={0};
    cancel.display=display;
    cancel.keycode=XKeysymToKeycode(display,XK_Escape);
    path_key(&cancel);
    assert(!entering_path);
    draw();
    click(650,847);
    assert(entering_path && !saving_path);
    path_key(&cancel);
    draw();
    click(560,850);
    assert(confirm_delete);
    key(XK_Escape);
    assert(!confirm_delete);
    pointer_event(MotionNotify,500,300,0);
    assert(!cv_ui_hit(500,900));
    puts("Bottom controls, thumbnails, config, edit, crop/export, paint and dialog cancellation OK");
}

static void test_heif(void)
{
    assert(supported("a.AvIf") && supported("x.AVIFS") && supported("x.hIf") && supported("a.heics") &&
           supported("b.heifs"));
    Image photo = decode("tests/fixtures/photo.heic");
    assert(photo.w == 128 && photo.h == 80 && !strcmp(photo.make, "CactusTest"));
    release(photo);
    Image blue = decode("tests/fixtures/blue.heif");
    assert(blue.w == 98 && blue.h == 66 && blue.depth == 10 &&
           blue.pixels[4 * (33 * 98 + 49) + 2] > 180);
    release(blue);
    Image alpha = decode("tests/fixtures/alpha.avif");
    assert(alpha.w == 73 && alpha.h == 55 && alpha.count == 1);
    assert(alpha.pixels[4 * (27 * 73 + 36) + 1] > 180);
    assert(alpha.pixels[3] >= 46 && alpha.pixels[3] <= 56 && alpha.pixels[4 * 40 + 3] == 255);
    release(alpha);
    Image anim = decode("tests/fixtures/sequence.avif");
    assert(anim.w == 128 && anim.h == 80 && anim.count == 2);
    assert(anim.delay[0] == 120 && anim.delay[1] == 240);
    assert(anim.pixels[4 * (40 * 128 + 64)] > 180 && anim.pixels[128 * 80 * 4 + 2] > 200);
    release(anim);
    u8 buf[45];
    FILE *f = fopen("tests/fixtures/alpha.avif", "rb");
    assert(f && fread(buf, 1, sizeof buf, f) == sizeof buf);
    fclose(f);
    assert(!heif(buf, sizeof buf, false).pixels && !heif(buf, sizeof buf, true).pixels);
    Tile tile;
    make_tile(&tile, "tests/fixtures/alpha.avif");
    assert(((tile.rgb[TileSize / 2][TileSize / 2] >> 8) & 255) > 180);
    make_tile(&tile, "tests/fixtures/sequence.avif");
    assert((tile.rgb[TileSize / 2][TileSize / 2] >> 16) > 180);
    puts("HEIC EXIF, 10-bit HEIF, AVIF alpha, AVIF timing and truncated input OK");
}

int main(void)
{
    linux_defaults();
    test_preferences();
    heic_init();
    test_heif();
    char uri_text[] = "file:///tmp/%E5%9B%BE%202.jpg";
    assert(!strcmp(local_path(uri_text), "/tmp/图 2.jpg"));
    char remote[] = "file://example.org/tmp/a";
    assert(!local_path(remote));
    char root[] = "bin/cactus-test-XXXXXX";
    assert(mkdtemp(root));
    char a[128], b[128], bad[128];
    snprintf(a, sizeof a, "%s/图 2.bmp", root);
    snprintf(b, sizeof b, "%s/图 10.heic", root);
    snprintf(bad, sizeof bad, "%s/invalid.png", root);
    u8 bmp[62] = {'B',      'M', 62,  [10] = 54, [14] = 40, [18] = 2, [22] = 1, [26] = 1, [28] = 24,
                  [54] = 0, 0,   255, 255,       0,         0,        0,        0};
    FILE *f = fopen(a, "wb");
    assert(f && fwrite(bmp, 1, sizeof bmp, f) == sizeof bmp);
    fclose(f);
    f = fopen(bad, "wb");
    assert(f);
    fclose(f);
    char *target = realpath("tests/fixtures/photo.heic", NULL);
    assert(target && !symlink(target, b));
    free(target);
    jobs.fd = eventfd(0, EFD_NONBLOCK);
    pthread_t thread;
    assert(jobs.fd >= 0 && !pthread_create(&thread, NULL, worker, NULL));
    assert(open_path("tests/fixtures/sequence.avif"));
    wait_for_picture();
    assert(picture.count == 2 && app.anim_index == 0);
    key(XK_p);
    assert(!app.anim_play && !app.prefs.settings_autoplayGIFs);
    key(XK_p);
    assert(app.anim_play && app.prefs.settings_autoplayGIFs);
    key(XK_space);
    assert(!app.anim_play);
    key(XK_period);
    assert(app.anim_index == 1 && pixel(0, 0)[2] > 200);
    key(XK_comma);
    assert(app.anim_index == 0);
    key(XK_space);
    assert(app.anim_play);
    assert(open_path(root));
    assert(folder.count == 3 && !strcmp(strrchr(folder.paths[1], '/'), "/图 2.bmp"));
    for (int i = 0; i < 200; i++)
        select_image(i % 3);
    select_image(2);
    wait_for_picture();
    assert(picture.w == 128 && picture.h == 80);
    key(XK_Left);
    wait_for_picture();
    assert(picture.w == 2 && picture.h == 1);
    assert(sample_color(.5, .5, 0) == 0xff0000 && sample_color(1.5, .5, 0) == 255);
    assert(backdrop(NULL) == 0x181b1e && backdrop(app.prefs.checkerboard_color_1) == 0x646464);
    picture.pixels[3] = 0;
    assert(sample_color(.5, .5, 0x123456) == 0x123456);
    key(XK_f);
    assert(sample_color(.5, .5, 0x123456) == 0x123456);
    key(XK_f);
    picture.pixels[3] = 255;
    key(XK_bracketright);
    double u, v;
    assert(coordinates(width / 2, height / 4, &u, &v) && u < 1);
    magnify(2, width / 2, height / 4);
    assert(coordinates(width / 2, height / 4, &u, &v) && u < 1);
    double before = zoom;
    key(XK_bracketleft);
    assert(zoom == before);
    key(XK_0);
    key(XK_2);
    assert(fit == CV_Width);
    key(XK_Right);
    wait_for_picture();
    assert(fit == CV_Width && zoom == (double)width / picture.w);
    key(XK_0);
    key(XK_Left);
    wait_for_picture();
    key(XK_0);
    if (getenv("DISPLAY"))
    {
        display = XOpenDisplay(NULL);
        assert(display);
        assert(create_gl_window(200,146));
        resize(200, 146);
        draw();
        assert(XGetPixel(surface, 25, 50) == 0xff0000 && XGetPixel(surface, 175, 50) == 255);
        key(XK_h);
        key(XK_m);
        draw();
        assert(open_path("tests/fixtures/sequence.avif"));
        wait_for_picture();
        XResizeWindow(display,window,1000,950);
        XSync(display,False);
        resize(1000,950);
        assert(app.prefs.settings_preview_thumbs);
        help=false; app.exif_data_visible=false;
        draw();
        test_controls(root);
        XEvent input = {0};
        input.xkey.type = KeyPress;
        input.xkey.window = window;
        input.xkey.display = display;
        input.xkey.keycode = XKeysymToKeycode(display, XK_f);
        XPutBackEvent(display, &input);
        const ViewerLoop smoke = {linux_pump, linux_prepare, linux_present, finish_smoke_frame};
        viewer_run(&app, &linux_platform, &smoke);
        assert(app.prefs.nearest_filtering);
        XSync(display, False);
        clear_edits();
        XDestroyImage(surface);
        assert(gl_frames >= 7 && glGetError() == GL_NO_ERROR);
        destroy_gl_window();
        XCloseDisplay(display);
        puts("GLX framebuffer, toolbar and overlay OK");
    }
    pthread_mutex_lock(&jobs.lock);
    jobs.stop = true;
    pthread_cond_signal(&jobs.wake);
    pthread_mutex_unlock(&jobs.lock);
    pthread_join(thread, NULL);
    close(jobs.fd);
    release(picture);
    clear_folder(folder);
    unlink(a);
    unlink(b);
    unlink(bad);
    rmdir(root);
    puts("Linux viewer tests passed");
}
