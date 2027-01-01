// Run from the repository root with ./build.sh test [debug].
#define main viewer_main
#include "../src/linux_main.c"
#undef main
#include <assert.h>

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
    assert(wait_ms == -1 && !app.dirty && app.nearest_filtering);
    return false;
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
    app = viewer_defaults(true, false);
    app.pause_on_step = true;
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
    key(XK_space);
    assert(!app.anim_play);
    key(XK_period);
    assert(app.anim_index == 1 && pixel(0, 0)[2] > 200);
    key(XK_comma);
    assert(app.anim_index == 0);
    scrub(width - 1);
    assert(app.anim_index == 1 && !app.anim_play);
    scrub(0);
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
    key(XK_bracketright);
    double u, v;
    assert(coordinates(width / 2, height / 4, &u, &v) && u < 1);
    magnify(2, width / 2, height / 4);
    assert(coordinates(width / 2, height / 4, &u, &v) && u < 1);
    double before = zoom;
    key(XK_bracketleft);
    assert(zoom == before);
    key(XK_0);
    if (getenv("DISPLAY"))
    {
        display = XOpenDisplay(NULL);
        assert(display);
        window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 200, 100, 0, 0, 0);
        gc = XCreateGC(display, window, 0, NULL);
        resize(200, 100);
        draw();
        assert(XGetPixel(surface, 25, 50) == 0xff0000 && XGetPixel(surface, 175, 50) == 255);
        key(XK_h);
        key(XK_m);
        draw();
        assert(open_path("tests/fixtures/sequence.avif"));
        wait_for_picture();
        resize(400, 250);
        key(XK_t);
        draw();
        for (int i = 0; i < 4; ++i)
        {
            struct pollfd p = {jobs.fd, POLLIN, 0};
            assert(poll(&p, 1, 5000) > 0);
            receive();
            draw();
        }
        assert(gallery_hit(80, 200) == 0 && tiles[0].index == 0);
        select_image(gallery_hit(80, 200));
        wait_for_picture();
        assert(picture.w == 73 && picture.h == 55);
        draw();
        XEvent input = {0};
        input.xkey.type = KeyPress;
        input.xkey.window = window;
        input.xkey.display = display;
        input.xkey.keycode = XKeysymToKeycode(display, XK_f);
        XPutBackEvent(display, &input);
        const ViewerLoop smoke = {linux_pump, linux_prepare, linux_present, finish_smoke_frame};
        viewer_run(&app, &linux_platform, &smoke);
        assert(app.nearest_filtering);
        XSync(display, False);
        XDestroyImage(surface);
        XFreeGC(display, gc);
        XDestroyWindow(display, window);
        XCloseDisplay(display);
        puts("X11 framebuffer and overlay OK");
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
