static Image load_image(const char *path, bool preview)
{
    Image im = {0};
    FILE *f = fopen(path, "rb");
    if (!f)
        return im;
    struct stat st;
    if (fstat(fileno(f), &st) || !S_ISREG(st.st_mode) || st.st_size < 12 || st.st_size > 512 * MB)
    {
        fclose(f);
        return im;
    }
    size_t n = st.st_size;
    u8 *p = malloc(n);
    if (p && fread(p, 1, n, f) == n)
    {
        int c;
        if (!memcmp(p + 4, "ftyp", 4))
            im = heif(p, n, preview);
        else if (!memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBP", 4))
            im = webp(p, n);
        else if (!preview && !memcmp(p, "GIF8", 4))
            im.pixels = stbi_load_gif_from_memory(p, n, &im.delay, &im.w, &im.h, &im.count, &c, 4);
        else
        {
            im.count = 1;
            // This stb revision computes BMP offsets from its file buffer.
            if (p[0] == 'B' && p[1] == 'M')
            {
                rewind(f);
                im.pixels = stbi_load_from_file(f, &im.w, &im.h, &c, 4);
            }
            else
            {
                im.pixels = stbi_load_from_memory(p, n, &im.w, &im.h, &c, 4);
                // A settings edit must not race this worker. Apply orientation
                // on the UI thread when the decoded image is published.
                im.rotation = jpeg_rotation(&im, p, n);
                if (im.pixels && !preview) im.exif = cv_read_exif(p, (unsigned)n);
            }
        }
    }
    free(p);
    fclose(f);
    if (!im.pixels || im.count <= 0 || im.w <= 0 || im.h <= 0)
    {
        release(im);
        return (Image){0};
    }
    return im;
}

static Image decode(const char *path) { return load_image(path, false); }

enum
{
    TileSize = 50,
    TileCount = 64
};
typedef struct
{
    int index;
    uint32_t rgb[TileSize][TileSize];
} Tile;
static Tile tiles[TileCount];
static void make_tile(Tile *tile, const char *path)
{
    Image im = load_image(path, true);
    memset(tile->rgb, 0, sizeof tile->rgb);
    if (!im.pixels)
        return;
    int side = im.w < im.h ? im.w : im.h;
    for (int y = 0; y < TileSize; ++y)
        for (int x = 0; x < TileSize; ++x)
        {
            int sx = (2 * x + 1) * side / (2 * TileSize) - (side - im.w) / 2;
            int sy = (2 * y + 1) * side / (2 * TileSize) - (side - im.h) / 2;
            if ((unsigned)sx >= (unsigned)im.w || (unsigned)sy >= (unsigned)im.h)
                continue;
            u8 *p = im.pixels + ((size_t)sy * im.w + sx) * 4;
            uint32_t rgb = 0;
            for (int c = 0; c < 3; ++c)
                rgb = (rgb << 8) + (p[c] * p[3] + 40 * (255 - p[3])) / 255;
            tile->rgb[y][x] = 0xff000000u | rgb;
        }
    release(im);
}

typedef struct { double scale, x, y; int mode; } SavedView;
typedef struct
{
    char **paths;
    SavedView *views;
    int count, index;
} Folder;

static bool supported(const char *name)
{
    const char *ext = strrchr(name, '.');
    const char *types[] = {"jpg",  "jpeg", "jfif", "png", "bmp",   "gif",   "tga",  "ppm",   "pgm",
                           "webp", "heic", "heif", "hif", "heics", "heifs", "avif", "avifs", NULL};
    if (ext)
        for (int i = 0; types[i]; i++)
            if (!strcasecmp(ext + 1, types[i]))
                return true;
    return false;
}

static void clear_folder(Folder f)
{
    for (int i = 0; i < f.count; i++)
        free(f.paths[i]);
    free(f.paths);
    free(f.views);
}

static int compare(const void *a, const void *b)
{
    return strverscmp(*(char *const *)a, *(char *const *)b);
}

static Folder scan(const char *path)
{
    Folder f = {0};
    char *dir = realpath(path, NULL);
    struct stat st;
    if (!dir || stat(dir, &st))
    {
        free(dir);
        return f;
    }
    char *name = NULL;
    if (S_ISREG(st.st_mode))
    {
        name = strrchr(dir, '/');
        *name++ = 0;
    }
    else if (!S_ISDIR(st.st_mode))
    {
        free(dir);
        return f;
    }
    DIR *d = opendir(*dir ? dir : "/");
    if (d)
    {
        struct dirent *e;
        int capacity = 0;
        while ((e = readdir(d)))
        {
            char *s = e->d_name;
            if ((s[0] == '.' || !supported(s)) && (!name || strcmp(name, s)))
                continue;
            if (fstatat(dirfd(d), s, &st, 0) || !S_ISREG(st.st_mode))
                continue;
            if (f.count == capacity)
            {
                capacity = capacity ? capacity * 2 : 64;
                char **p = realloc(f.paths, sizeof(char *) * capacity);
                if (!p)
                    break;
                f.paths = p;
            }
            if (asprintf(&f.paths[f.count], "%s/%s", !strcmp(dir, "/") ? "" : dir, s) >= 0)
                f.count++;
        }
        closedir(d);
        if (f.count)
        {
            qsort(f.paths, f.count, sizeof(char *), compare);
            f.views = calloc((size_t)f.count, sizeof *f.views);
        }
        if (name)
            for (int i = 0; i < f.count; i++)
                if (!strcmp(strrchr(f.paths[i], '/') + 1, name))
                    f.index = i;
    }
    free(dir);
    return f;
}

// One active decode, one replaceable request. No borrowed folder pointers.
static struct
{
    pthread_mutex_t lock;
    pthread_cond_t wake;
    int fd;
    bool stop, ready;
    char *pending;
    Image result;
    char *preview;
    int preview_index;
    unsigned generation;
    bool tile_busy, tile_ready;
    Tile tile;
} jobs = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER};

static void *worker(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&jobs.lock);
    while (!jobs.stop)
    {
        if (!jobs.pending && jobs.preview)
        {
            char *path = jobs.preview;
            jobs.preview = NULL;
            unsigned generation = jobs.generation;
            Tile t = {.index = jobs.preview_index};
            pthread_mutex_unlock(&jobs.lock);
            make_tile(&t, path);
            free(path);
            pthread_mutex_lock(&jobs.lock);
            if (generation == jobs.generation)
            {
                jobs.tile = t;
                jobs.tile_ready = true;
            }
            jobs.tile_busy = false;
            eventfd_write(jobs.fd, 1);
            continue;
        }
        if (!jobs.pending)
        {
            pthread_cond_wait(&jobs.wake, &jobs.lock);
            continue;
        }
        char *path = jobs.pending;
        jobs.pending = NULL;
        pthread_mutex_unlock(&jobs.lock);
        Image im = decode(path);
        free(path);
        pthread_mutex_lock(&jobs.lock);
        if (jobs.pending || jobs.stop)
            release(im);
        else
        {
            jobs.result = im;
            jobs.ready = true;
            eventfd_write(jobs.fd, 1);
        }
    }
    pthread_mutex_unlock(&jobs.lock);
    return NULL;
}

static Folder folder;
static Image picture;
static uint64_t linux_clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void select_image(int i)
{
    confirm_delete=false;
    if (!folder.count)
        return;
    if (!loading && picture.pixels && folder.views && app.current_file_index < (unsigned)folder.count)
        folder.views[app.current_file_index] = (SavedView){zoom, pan_x, pan_y, fit};
    app.current_file_index = (uint32_t)((i + folder.count) % folder.count);
    char *path = strdup(folder.paths[app.current_file_index]);
    if (!path)
    {
        perror("strdup");
        exit(1);
    }
    pthread_mutex_lock(&jobs.lock);
    free(jobs.pending);
    jobs.pending = path;
    release(jobs.result);
    jobs.result = (Image){0};
    jobs.ready = false;
    pthread_cond_signal(&jobs.wake);
    pthread_mutex_unlock(&jobs.lock);
    loading = app.dirty = true;
}

static bool open_path(const char *path)
{
    Folder next = scan(path);
    if (!next.count)
    {
        fprintf(stderr, "No readable images: %s\n", path);
        return false;
    }
    clear_folder(folder);
    folder = next;
    loading = true; // Don't carry the old folder's selection into this cache.
    pthread_mutex_lock(&jobs.lock);
    ++jobs.generation;
    if (jobs.preview)
    {
        free(jobs.preview);
        jobs.preview = NULL;
        jobs.tile_busy = false;
    }
    jobs.tile_ready = false;
    pthread_mutex_unlock(&jobs.lock);
    for (int i = 0; i < TileCount; ++i)
        tiles[i].index = -1;
    select_image(next.index);
    return true;
}

static void receive(void)
{
    eventfd_t value;
    if (eventfd_read(jobs.fd, &value))
        return;
    pthread_mutex_lock(&jobs.lock);
    if (jobs.tile_ready)
    {
        tiles[jobs.tile.index % TileCount] = jobs.tile;
        if (controls.viewer) cv_gl_tile(jobs.tile.index % TileCount, jobs.tile.rgb);
        jobs.tile_ready = false;
    }
    if (app.prefs.settings_preview_thumbs)
        app.dirty = true;
    if (jobs.ready)
    {
        release(picture);
        picture = jobs.result;
        jobs.result = (Image){0};
        jobs.ready = loading = false;
        controls.new_image = true;
        confirm_delete = false;
        turn = app.prefs.settings_exif ? picture.rotation : 0;
        viewer_begin_image(&app, picture.count, picture.delay, linux_clock_ms());
        SavedView saved = folder.views ? folder.views[app.current_file_index] : (SavedView){0};
        double x = pan_x, y = pan_y;
        ViewerFit mode = viewer_open_fit(&app.prefs, saved.scale > 0);
        if (mode == CV_RestoreZoom) { zoom = saved.scale; fit = saved.mode; }
        if (mode == CV_KeepZoom || mode == CV_RestoreZoom)
        {
            if (fit) reset_view(fit);
        }
        else reset_view(mode);
        switch (app.prefs.settings_resetpos)
        {
        case 0: pan_x = x; pan_y = y; break;
        case 1: pan_x = saved.x; pan_y = saved.y; break;
        case 2: pan_x = pan_y = 0; break;
        }
    }
    pthread_mutex_unlock(&jobs.lock);
}
