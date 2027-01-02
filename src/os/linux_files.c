#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static u8 *clipboard;
static int clipboard_bytes;
static Atom clipboard_type;

static void notice(const char *s)
{
    snprintf(controls.alert,sizeof controls.alert,"%s",s);
    controls.alert_until=linux_clock_ms()+3000;
    overlay_dirty=true;
}

static void copy_data(u8 *data, int bytes, const char *mime)
{
    if (!data || bytes<=0 || bytes/4+64 >= XExtendedMaxRequestSize(display)) {
        free(data);
        notice("Cannot copy: no data or too large for the X server");
        return;
    }
    free(clipboard); clipboard=data; clipboard_bytes=bytes;
    clipboard_type=atom(mime);
    XSetSelectionOwner(display,atom("CLIPBOARD"),window,CurrentTime);
    notice("Copied to clipboard");
}

static void offer_clipboard(XSelectionRequestEvent *r)
{
    XEvent reply={0};
    reply.xselection=(XSelectionEvent){.type=SelectionNotify,.requestor=r->requestor,
        .selection=r->selection,.target=r->target,.time=r->time};
    Atom property=r->property ? r->property : r->target;
    if (clipboard && r->selection==atom("CLIPBOARD")) {
        if (r->target==atom("TARGETS")) {
            Atom types[]={atom("TARGETS"),clipboard_type};
            XChangeProperty(display,r->requestor,property,XA_ATOM,32,PropModeReplace,(u8*)types,2);
            reply.xselection.property=property;
        } else if (r->target==clipboard_type) {
            XChangeProperty(display,r->requestor,property,clipboard_type,8,PropModeReplace,clipboard,clipboard_bytes);
            reply.xselection.property=property;
        }
    }
    XSendEvent(display,r->requestor,False,0,&reply);
    XFlush(display);
}

static void write_data(void *ctx, void *data, int size)
{
    fwrite(data,1,(size_t)size,(FILE *)ctx);
}

// Export the selected frame at native resolution. Never include UI or the
// transparency checker, and never overwrite a file from a typed path.
static bool export_frame(const char *path)
{
    if (!picture.pixels || loading || controls.new_image) return false;
    int x0=controls.crop ? controls.crop_x : 0, y0=controls.crop ? controls.crop_y : 0;
    int w=controls.crop ? controls.crop_w : oriented_w();
    int h=controls.crop ? controls.crop_h : oriented_h();
    if (w<=0 || h<=0 || x0<0 || y0<0 || w>oriented_w()-x0 || h>oriented_h()-y0 ||
        (size_t)w*h>64*MB) return false;
    u8 *out=malloc((size_t)w*h*4);
    if (!out) return false;
    for (int y=0;y<h;y++) for (int x=0;x<w;x++) {
        int a=x+x0,b=y+y0;
        if (turn==1 || turn==2) a=oriented_w()-1-a;
        if (turn>=2) b=oriented_h()-1-b;
        u8 *p=(turn&1) ? pixel(b,a) : pixel(a,b);
        u8 *d=out+4*((size_t)y*w+x);
        for (int c=0;c<4;c++) d[c]=channels&(1<<c)?p[c]:c==3?255:0;
    }
    bool ok=false;
    if (!path) {
        int n=0;
        u8 *png=stbi_write_png_to_mem(out,w*4,w,h,4,&n);
        copy_data(png,n,"image/png");
        ok=clipboard && clipboard==png;
    } else {
        const char *ext=strrchr(path,'.');
        FILE *f=ext ? fopen(path,"wbx") : NULL;
        if (f) {
            if (!strcasecmp(ext,".png")) ok=stbi_write_png_to_func(write_data,f,w,h,4,out,w*4);
            if (!strcasecmp(ext,".bmp")) ok=stbi_write_bmp_to_func(write_data,f,w,h,4,out);
            if (!strcasecmp(ext,".tga")) ok=stbi_write_tga_to_func(write_data,f,w,h,4,out);
            if (!strcasecmp(ext,".jpg") || !strcasecmp(ext,".jpeg"))
                ok=stbi_write_jpg_to_func(write_data,f,w,h,4,out,95);
            if (ferror(f)) ok=false;
            if (fclose(f)) ok=false;
            if (!ok) unlink(path);
        }
    }
    free(out);
    return ok;
}

static void invalidate_tiles(void)
{
    pthread_mutex_lock(&jobs.lock);
    ++jobs.generation;
    jobs.tile_ready=false;
    if (jobs.preview) {
        free(jobs.preview); jobs.preview=NULL; jobs.tile_busy=false;
    }
    pthread_mutex_unlock(&jobs.lock);
    for (int i=0;i<TileCount;i++) tiles[i].index=-1;
}

static void trash_current(void)
{
    if (loading || !folder.count || !picture.pixels || controls.new_image) return;
    int i=(int)app.current_file_index;
    char *args[]={"gio","trash","--",folder.paths[i],NULL};
    pid_t pid;
    int status;
    if (posix_spawnp(&pid,"gio",NULL,NULL,args,environ) || waitpid(pid,&status,0)!=pid ||
        !WIFEXITED(status) || WEXITSTATUS(status)) {
        notice("Could not move the file to Trash");
        return;
    }
    invalidate_tiles();
    free(folder.paths[i]);
    int after=--folder.count-i;
    memmove(folder.paths+i,folder.paths+i+1,after*sizeof *folder.paths);
    if (folder.views) memmove(folder.views+i,folder.views+i+1,after*sizeof *folder.views);
    app.current_file_index=0;
    if (folder.count) {
        loading=true;
        select_image(after?i:i-1);
    } else {
        release(picture); picture=(Image){0};
        controls.new_image=true;
        viewer_begin_image(&app,0,NULL,linux_clock_ms());
    }
    notice("Moved to Trash");
}

static void ui_dispatch(UiAction a)
{
    if (!a) return;
    overlay_dirty=true;
    if (a==UiOpen || a==UiSave) {
        entering_path=true; saving_path=a==UiSave; path_error=false;
        input_path[0]=0;
        return;
    }
    if (a==UiCopyColor) {
        copy_data((u8*)strdup(controls.color),(int)strlen(controls.color),"UTF8_STRING");
        return;
    }
    if (loading || !folder.count) return;
    switch (a) {
    case UiFit: reset_view(controls.value); break;
    case UiZoom: magnify(controls.scale/zoom,width*.5,height*.5); break;
    case UiRotate:
        turn=controls.value;
        if (fit) reset_view(fit);
        app.dirty=true; break;
    case UiSelect: select_image(controls.value); break;
    case UiReload: open_path(folder.paths[app.current_file_index]); break;
    case UiClear: clear_edits(); app.dirty=true; break;
    case UiCopy: export_frame(NULL); break;
    case UiDelete: confirm_delete=picture.pixels && !controls.new_image; break;
    case UiShuffle:
        invalidate_tiles();
        for (int i=folder.count-1;i>0;i--) {
            int j=rand()%(i+1);
            char *path=folder.paths[i]; folder.paths[i]=folder.paths[j]; folder.paths[j]=path;
            if (folder.views) {
                SavedView v=folder.views[i]; folder.views[i]=folder.views[j]; folder.views[j]=v;
            }
        }
        loading=true; select_image(0);
        break;
    default: break;
    }
}
