// Keep the decoded frames immutable. The preview and export use the same
// image-space buffer; ordinary browsing needs no additional frame storage.
static u8 *processed, *paint;
static bool paint_dirty;
static int oriented_w(void) { return turn & 1 ? picture.h : picture.w; }
static int oriented_h(void) { return turn & 1 ? picture.w : picture.h; }
static u8 *current_frame(void)
{
    return picture.pixels + 4*(size_t)app.anim_index*picture.w*picture.h;
}

static void clear_edits(void)
{
    free(processed); free(paint);
    processed = paint = NULL;
}

static u8 byte_color(float v) { return (u8)(fminf(1,fmaxf(0,v))*255+.5f); }

static void blur_pixels(UiEdits e)
{
    int w=picture.w, h=picture.h;
    int radius = (int)ceilf(e.blur_scale * (w>h?w:h) * e.blur_samples * .5f);
    if (radius<1) return;
    if (radius>64) radius=64;
    float kernel[65], sum=0;
    for (int i=0; i<=radius; ++i) {
        kernel[i] = expf(-2.f*i*i/(radius*radius));
        sum += kernel[i]*(i?2:1);
    }
    u8 *temp = malloc(4*(size_t)w*h);
    if (!temp) return;
    for (int pass=0;pass<2;++pass) {
        u8 *src = pass ? temp : processed, *dst = pass ? processed : temp;
        int step = pass ? w : 1, length = pass ? h : w;
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            int j=pass?y:x;
            size_t i=(size_t)y*w+x;
            float color[4]={0};
            for (int k=-radius;k<=radius;k++) {
                int d = j+k<0 ? -j : j+k>=length ? length-1-j : k;
                const u8 *p=src+4*(i+d*step);
                for (int c=0;c<4;c++) color[c] += kernel[abs(k)]*p[c];
            }
            for (int c=0;c<4;c++) dst[4*i+c]=(u8)fminf(255,color[c]/sum+.5f);
        }
    }
    free(temp);
}

static void prepare_edits(void)
{
    static UiEdits last;
    static int last_frame;
    UiEdits e=controls.edits;
    if (controls.new_image) {
        clear_edits();
        return;
    }
    if (!picture.pixels || (!paint && !e.hue && e.saturation==1 && e.contrast==1 &&
        !e.brightness && e.gamma==1 && !e.srgb && !e.blur)) {
        free(processed); processed=NULL;
        return;
    }
    if (processed && !paint_dirty && last_frame==app.anim_index && !memcmp(&last,&e,sizeof e))
        return;
    last=e;
    last_frame=app.anim_index;
    paint_dirty=false;
    size_t count=(size_t)picture.w*picture.h;
    if (!processed && count<=64*MB) processed=malloc(4*count);
    if (!processed) return;
    float co=cosf(e.hue), si=sinf(e.hue)*.57735027f;
    const u8 *p=current_frame();
    for (size_t i=0;i<count;++i,p+=4) {
        float rgb[3]={p[0]/255.f,p[1]/255.f,p[2]/255.f}, rot[3];
        float avg=(rgb[0]+rgb[1]+rgb[2])*(1-co)/3;
        for (int c=0;c<3;++c)
            rot[c]=avg+co*rgb[c]+si*(rgb[(c+1)%3]-rgb[(c+2)%3]);
        float gray=rot[0]*.2125f+rot[1]*.7154f+rot[2]*.0721f;
        for (int c=0;c<3;++c) {
            float v=gray+(rot[c]-gray)*e.saturation;
            v=.5f+(v-.5f)*e.contrast+e.brightness;
            v=e.gamma ? powf(fabsf(v),1/e.gamma) : 1;
            if (e.srgb) v=v<=.04045f?v/12.92f:powf((v+.055f)/1.055f,2.4f);
            processed[4*i+c]=byte_color(v);
        }
        processed[4*i+3]=p[3];
    }
    if (e.blur) blur_pixels(e);
    if (paint) for (size_t i=0;i<count*4;i+=4) {
        float a=paint[i+3]/255.f;
        if (!a) continue;
        float b=(1-a)*processed[i+3]/255.f;
        for (int c=0;c<3;c++)
            processed[i+c]=(u8)((a*paint[i+c]+b*processed[i+c])/(a+b)+.5f);
        processed[i+3]=byte_color(a+b);
    }
}

static void brush_line(double x, double y, double u, double v, bool erase)
{
    size_t n=(size_t)picture.w*picture.h;
    if (!paint && n<=64*MB && !erase) paint=calloc(n,4);
    if (!paint) return;
    double dx=u-x,dy=v-y,len=dx*dx+dy*dy,r=controls.radius*.5;
    int left=fmax(0,fmin(x,u)-r-1), top=fmax(0,fmin(y,v)-r-1);
    int right=fmin(picture.w,fmax(x,u)+r+2), bottom=fmin(picture.h,fmax(y,v)+r+2);
    for (int j=top;j<bottom;j++) for (int i=left;i<right;i++) {
        double a=i+.5-x,b=j+.5-y;
        double t=len ? fmax(0,fmin(1,(a*dx+b*dy)/len)) : 0;
        double d=hypot(a-dx*t,b-dy*t);
        float weight=controls.brush_aa ? fmin(1,fmax(0,r+.5-d)) : d<=r;
        if (!weight) continue;
        u8 *out=paint+4*((size_t)j*picture.w+i);
        if (erase) out[3]=0;
        else {
            for (int c=0;c<3;c++) out[c]=byte_color(controls.brush[c]);
            out[3]=byte_color(controls.brush[3]*weight);
        }
    }
    paint_dirty=app.dirty=true;
}
