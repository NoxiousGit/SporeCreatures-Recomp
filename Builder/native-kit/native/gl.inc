/* GLES 1.x bridge. The host replay counts submissions only. No host pixel output. */
#include <stdint.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/native_window_jni.h>
#include <android/log.h>
#include <EGL/egl.h>
#define GL_GLEXT_PROTOTYPES 1
#include <GLES/gl.h>
#include <GLES/glext.h>
#define DEVICE(call) do { call; } while (0)
#else
#define DEVICE(call) ((void)0)
#endif

enum { MATRIX_UNITS=8 };
static int frames;
static unsigned draw_calls;
typedef struct {
    uint32_t address, stride, width, components, type;
    int enabled;
} GuestArray;
static struct {
    uint32_t fbo, rbo, screen, texture[MATRIX_UNITS], unpack, mode, unit;
    GuestArray arrays[4]; /* GL_VERTEX_ARRAY through GL_TEXTURE_COORD_ARRAY */
#ifdef __ANDROID__
    ANativeWindow *window;
    EGLDisplay display;
    EGLSurface surface;
    EGLContext context;
    EGLConfig config;
    EGLint format;
    int left, bottom, width, height;
    int scissor, box[4];
    GLfloat clear[4],diffuse[4],ambient[4],color[4];
    int lit, materialFix;
#else
    uint32_t next,resource_dirty;
#endif
} gs = { .unpack = 4, .mode = 0x1700 };

#include "matrix.inc"
#include "frames.inc"
#include "hd.inc"
#ifdef __ANDROID__
#include "display.inc"
#else
/* Mirror one resource generation per producer batch on PC. */
static void display_dirty(void){
    if(!gs.resource_dirty){gs.resource_dirty=1;fp.epoch++;}
}
#endif

static void gl_end(void) {
#ifdef __ANDROID__
    display_close();
    if (gs.display != EGL_NO_DISPLAY) {
        eglMakeCurrent(gs.display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if (gs.surface) eglDestroySurface(gs.display,gs.surface);
        if (gs.context) eglDestroyContext(gs.display,gs.context);
        eglTerminate(gs.display);
        eglReleaseThread();
    }
    if (gs.window) ANativeWindow_release(gs.window);
#endif
    memset(&gs,0,sizeof gs);
    gs.unpack = 4;
    gs.mode = 0x1700;
}

#ifdef __ANDROID__
/* crSetClipRect maps landscape coordinates into a portrait drawable. Rotate
   clip space back once, with no framebuffer copy and no change to modelview. */
static const GLfloat gl_landscape[] = {0,1,0,0, -1,0,0,0, 0,0,1,0, 0,0,0,1};
static void gl_rect(int clip, int x, int y, int w, int h) {
    if (!gs.fbo || gs.fbo == gs.screen) {
        int l = (int)((480LL-y-h)*gs.width/480);
        int b = (int)((int64_t)x*gs.height/320);
        int t = (int)(((int64_t)x+w)*gs.height/320);
        w = (int)((480LL-y)*gs.width/480) - l;
        h = t - b;
        x = gs.left + l;
        y = gs.bottom + b;
    }
    if (clip) {
        gs.box[0]=x; gs.box[1]=y; gs.box[2]=w; gs.box[3]=h;
        glScissor(x,y,w,h);
    } else glViewport(x,y,w,h);
}
static void gl_detach(void){
    display_stop();
    eglMakeCurrent(gs.display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    if(gs.surface)eglDestroySurface(gs.display,gs.surface);
    gs.surface=EGL_NO_SURFACE;
    if(gs.window)ANativeWindow_release(gs.window);
    gs.window=NULL;
}
static int gl_attach(JNIEnv *env,jobject surface){
    EGLint w,h;
    gs.window=ANativeWindow_fromSurface(env,surface);
    if(!gs.window || ANativeWindow_setBuffersGeometry(gs.window,0,0,gs.format))return 0;
    gs.surface=eglCreateWindowSurface(gs.display,gs.config,gs.window,NULL);
    if(!gs.surface||!eglMakeCurrent(gs.display,gs.surface,gs.surface,gs.context)
        ||!eglQuerySurface(gs.display,gs.surface,EGL_WIDTH,&w)
        ||!eglQuerySurface(gs.display,gs.surface,EGL_HEIGHT,&h)||w<=0||h<=0)return 0;
    eglSwapInterval(gs.display,1);
    gs.width=w*2>h*3?h*3/2:w;gs.height=gs.width*2/3;
    gs.left=(w-gs.width)/2;gs.bottom=(h-gs.height)/2;
    gl_rect(0,0,0,320,480);
    gl_rect(1,0,0,320,480);
    return display_start();
}
static int gl_start(JNIEnv *env, jobject surface,int hz,int wide) {
    gl_end();
    fp_init(hz,wide);
    frames = 0;
    draw_calls = 0;
    gs.window = ANativeWindow_fromSurface(env,surface);
    EGLint cfg[] = {
        EGL_SURFACE_TYPE,EGL_WINDOW_BIT|(fp.ring?EGL_PBUFFER_BIT:0),EGL_RENDERABLE_TYPE,EGL_OPENGL_ES_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE
    };
    EGLint attrs[] = {EGL_CONTEXT_CLIENT_VERSION,1,EGL_NONE};
    EGLint n, fmt, w, h, depth;
    EGLConfig config;
    gs.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!gs.window || !gs.display || !eglInitialize(gs.display,0,0) ||
        !eglBindAPI(EGL_OPENGL_ES_API) || !eglChooseConfig(gs.display,cfg,&config,1,&n) || !n ||
        !eglGetConfigAttrib(gs.display,config,EGL_NATIVE_VISUAL_ID,&fmt) ||
        ANativeWindow_setBuffersGeometry(gs.window,0,0,fmt)) goto error;
    gs.surface = eglCreateWindowSurface(gs.display,config,gs.window,0);
    gs.context = eglCreateContext(gs.display,config,EGL_NO_CONTEXT,attrs);
    if (!gs.surface || !gs.context ||
        !eglMakeCurrent(gs.display,gs.surface,gs.surface,gs.context) ||
        !eglQuerySurface(gs.display,gs.surface,EGL_WIDTH,&w) ||
        !eglQuerySurface(gs.display,gs.surface,EGL_HEIGHT,&h) || w<=0 || h<=0) goto error;
    glGetIntegerv(GL_DEPTH_BITS,&depth);
    if (depth < 24) goto error;
    gs.config=config;gs.format=fmt;
    hd_init();
    const char *ext=(const char*)glGetString(GL_EXTENSIONS);
    LOG("GLES texture support ATC=%d ETC1=%d PVRTC=%d",!!strstr(ext,"compressed_ATC_texture"),!!strstr(ext,"compressed_ETC1_RGB8"),!!strstr(ext,"texture_compression_pvrtc"));
    gs.materialFix=strstr((const char*)glGetString(GL_RENDERER),"SwiftShader")!=NULL;
    for(int i=0;i<4;i++)gs.color[i]=1;
    eglSwapInterval(gs.display,1);
    gs.width = w*2 > h*3 ? h*3/2 : w;
    gs.height = gs.width*2/3;
    gs.left = (w-gs.width)/2;
    gs.bottom = (h-gs.height)/2;
    gl_rect(0,0,0,320,480);
    gl_rect(1,0,0,320,480);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(gl_landscape);
    glMatrixMode(GL_MODELVIEW);
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glClearColor(0,0,0,0);
    __android_log_print(ANDROID_LOG_INFO,"SporeRecomp","%s D%d surface %dx%d viewport %d,%d %dx%d",
                        glGetString(GL_RENDERER),depth,w,h,gs.left,gs.bottom,gs.width,gs.height);
    return display_start();
error:
    __android_log_print(ANDROID_LOG_ERROR,"SporeRecomp","EGL initialization failed 0x%x",eglGetError());
    gl_end();
    return 0;
}
#endif

#ifdef __ANDROID__
static int session_active(void);
#endif
static void present(void) {
    if(fp.ring){
#ifdef __ANDROID__
        display_publish();
#else
        fp_publish(ticks/36.);gs.resource_dirty=0;
#endif
        ++frames;return;
    }
#ifdef __ANDROID__
    if (!eglSwapBuffers(gs.display,gs.surface)) {
        EGLint e=eglGetError();
        /* onPause can release the SurfaceView during the final guest draw.
           Only discard that frame after the activity requested shutdown. */
        if ((e==EGL_BAD_SURFACE || e==EGL_BAD_NATIVE_WINDOW) && !session_active()) return;
        fail("eglSwapBuffers 0x%x",e);
    }
    if (!frames) __android_log_print(ANDROID_LOG_INFO,"SporeRecomp","First swap, %u draw calls",draw_calls);
#endif
    ++frames;
}

static unsigned gl_component(uint32_t type) {
    switch (type) {
    case 0x1400: case 0x1401: return 1;
    case 0x1402: case 0x1403: return 2;
    case 0x1406: case 0x140c: return 4;
    default: fail("GL component type 0x%x",type); return 0;
    }
}

static void *gl_pixels(uint32_t address,uint32_t w,uint32_t h,uint32_t format,uint32_t type) {
    if (w>16384 || h>16384) fail("GL texture %ux%u",w,h);
    unsigned bytes;
    if (type==0x8033 || type==0x8034 || type==0x8363) bytes=2;
    else if (type==0x1401 && (format==0x1906 || format==0x1909)) bytes=1;
    else if (type==0x1401 && format==0x190a) bytes=2;
    else if (type==0x1401 && format==0x1907) bytes=3;
    else if (type==0x1401 && format==0x1908) bytes=4;
    else { fail("GL texture format 0x%x type 0x%x",format,type); return 0; }
    if (!address || !w || !h) return 0;
    size_t pitch=(w*bytes+gs.unpack-1)&~(gs.unpack-1);
    return ptr(address,pitch*(h-1)+w*bytes);
}

/* AAPCS soft-float, four argument registers then 32-bit slots at sp. */
#define ARG(i) word(r[13]+4*((i)-4))
#define GL_CALL(fn) if (slot==stub_##fn)
#define GL_FORWARD(fn,...) GL_CALL(fn) { DEVICE(fn(__VA_ARGS__)); return 1; }
static unsigned gl_uploads,gl_subimages,gl_offscreen;
static int graphics(const char *name,uint32_t *r) {
    if (strncmp(name,"_gl",3)) return 0;
    const unsigned slot=(r[15]-0xddea8)/12;
    uint32_t a=r[0], b=r[1], c=r[2], d=r[3];
    if(fp.ring)fp_state(slot,a,b,c,d);
    GL_CALL(glDrawArrays) {
        if (b>0x7fffffff || c>0x7fffffff) fail("GL draw range %u+%u",b,c);
        for (int i=0; i<4 && c; ++i) {
            GuestArray *v=&gs.arrays[i];
            if (v->enabled) {
                if (!v->address) fail("GL array %d unset",i);
                ptr(v->address,((size_t)b+c-1)*v->stride+v->width);
            }
        }
        if(!fp_screen())++gl_offscreen;
#ifdef HD_AUDIT
        hd_trace(c);
#endif
        if(fp.ring&&fp_screen()){
            fp_capture(a,b,c,0);++draw_calls;return 1;
        }
#ifdef __ANDROID__
        /* SwiftShader's ES 1 translator lost the mesh tint in the editor.
           Tracking color is equivalent only for equal ambient/diffuse terms.
           The title never enables GL_COLOR_MATERIAL itself in this scene. */
        int fix=gs.materialFix && gs.lit && !gs.arrays[2].enabled &&
            gs.diffuse[3]>0 && !memcmp(gs.ambient,gs.diffuse,16);
        if(fix){
            glEnable(GL_COLOR_MATERIAL);
            glColor4f(gs.diffuse[0],gs.diffuse[1],gs.diffuse[2],gs.diffuse[3]);
        }
        glDrawArrays(a,b,c);
        if(fix){
            glDisable(GL_COLOR_MATERIAL);
            glColor4f(gs.color[0],gs.color[1],gs.color[2],gs.color[3]);
        }
#endif
        ++draw_calls;
        return 1;
    }
    GL_CALL(glBindTexture) {
        if (a==0xde1 && gs.unit<MATRIX_UNITS) gs.texture[gs.unit]=b;
        DEVICE(glBindTexture(a,b));
        return 1;
    }
    GL_CALL(glActiveTexture) {
        if(a-0x84c0u<MATRIX_UNITS)gs.unit=a-0x84c0;
        DEVICE(glActiveTexture(a));
        return 1;
    }
    GL_CALL(glBindBuffer) {
        /* No glBufferData or glGenBuffers imports. A nonzero VBO is not guest RAM. */
        if (b) fail("GL buffer %u without storage",b);
        DEVICE(glBindBuffer(a,b));
        return 1;
    }
    GL_CALL(glBindFramebufferOES) {
        if(fp.ring&&b!=gs.screen&&b)display_dirty();
        gs.fbo=b;
        DEVICE(glBindFramebufferOES(a,b==gs.screen ? 0 : b));
        return 1;
    }
    GL_CALL(glBindRenderbufferOES) {
        gs.rbo=b;
        DEVICE(glBindRenderbufferOES(a,b));
        return 1;
    }
    GL_CALL(glFramebufferRenderbufferOES) {
        /* EAGLView._createSurface attaches drawable color first, then depth.
           The two other FBOs are texture backed and retain their own storage. */
        if (b==0x8ce0 && d) {
            gs.screen=gs.fbo;
            DEVICE(glBindFramebufferOES(a,0));
        } else if (gs.fbo!=gs.screen) DEVICE(glFramebufferRenderbufferOES(a,b,c,d));
        return 1;
    }
    GL_CALL(glRenderbufferStorageOES) {
        if (gs.fbo!=gs.screen) DEVICE(glRenderbufferStorageOES(a,b,c,d));
        return 1;
    }
    GL_FORWARD(glFramebufferTexture2DOES,a,b,c,d,ARG(4))
    GL_CALL(glGetIntegerv) {
        if (a==0x8ca6) put(b,gs.fbo);
        else if (a==0x8ca7) put(b,gs.rbo);
        else if (a==0x8069) {
#ifdef __ANDROID__
            GLint current;
            glGetIntegerv(a,&current);
            put(b,current);
#else
            put(b,gs.texture[gs.unit]);
#endif
        } else fail("GL integer query 0x%x",a);
        return 1;
    }
    GL_CALL(glGetFloatv) {
        if (a<0xba6 || a>0xba8) fail("GL float query 0x%x",a);
        memcpy(writable(b,64),matrix_current(0x1700+(a-0xba6)),64);
        return 1;
    }
    GL_CALL(glGetError) {
        r[0]=0;
        DEVICE(r[0]=glGetError());
        return 1;
    }
#ifdef __ANDROID__
#define GEN(fn) GL_CALL(fn) { fn(a,ptr(b,(size_t)a*4)); return 1; }
#else
#define GEN(fn) GL_CALL(fn) { ptr(b,(size_t)a*4); for(uint32_t i=0;i<a;++i) put(b+4*i,++gs.next); return 1; }
#endif
    GEN(glGenFramebuffersOES)
    GEN(glGenRenderbuffersOES)
    GEN(glGenTextures)
#undef GEN
    GL_FORWARD(glDeleteFramebuffersOES,a,ptr(b,(size_t)a*4))
    GL_FORWARD(glDeleteRenderbuffersOES,a,ptr(b,(size_t)a*4))
    GL_FORWARD(glDeleteBuffers,a,ptr(b,(size_t)a*4))
    GL_CALL(glDeleteTextures) {
        if(fp.ring)display_dirty();
        /* Deleting a bound name implicitly binds zero on every active
           texture unit of the producer. Mirror it before name recycling. */
        ptr(b,(size_t)a*4);
        for(unsigned i=0;i<a;i++){
            unsigned id=word(b+4*i);
            if(!id)continue;
#if defined(__ANDROID__) || defined(HD_DESKTOP)
            if(hd.testing)hd.trace[id%COUNT(hd.trace)].gl=0;
#endif
            for(unsigned u=0;u<MATRIX_UNITS;u++)if(gs.texture[u]==id){
                gs.texture[u]=0;
                if(fp.ring&&u<2)fp.state.texture[u]=0;
            }
        }
        DEVICE(glDeleteTextures(a,ptr(b,(size_t)a*4)));
        return 1;
    }
    GL_CALL(glPixelStorei) {
        if (a==0xcf5) {
            if (b!=1 && b!=2 && b!=4 && b!=8) fail("GL unpack alignment %u",b);
            gs.unpack=b;
        }
        DEVICE(glPixelStorei(a,b));
        return 1;
    }
    GL_CALL(glTexImage2D) {
        ++gl_uploads;
        if(fp.ring)display_dirty();
        void *pixels=gl_pixels(ARG(8),d,ARG(4),ARG(6),ARG(7));
#ifdef HD_AUDIT
        hd_snapshot(b,d,ARG(4),ARG(6),ARG(7),pixels);
#endif
        (void)pixels;
#if defined(__ANDROID__) || defined(HD_DESKTOP)
        if(hd.testing&&gs.unit<MATRIX_UNITS)hd.trace[gs.texture[gs.unit]%COUNT(hd.trace)].gl=0;
        if(a==0xde1&&!b&&!ARG(5)&&r[14]==0x462a9&&hd_upload(d,ARG(4),ARG(6),ARG(7),pixels))return 1;
#endif
        DEVICE(glTexImage2D(a,b,c,d,ARG(4),ARG(5),ARG(6),ARG(7),pixels));
        /* Core's 16x16 white fallback has only level zero. The default min
           filter needs mipmaps, unlike every atlas set up by Core_GetTexture. */
        if(r[14]==0x414ef && !b && d==16 && ARG(4)==16 && ARG(7)==0x8033)
            DEVICE(glTexParameteri(a,GL_TEXTURE_MIN_FILTER,GL_LINEAR));
        return 1;
    }
    GL_CALL(glTexSubImage2D) {
        ++gl_subimages;
#ifdef HD_AUDIT
        LOG("SUB %u %u %u %u %u %x %u",gs.texture[gs.unit],c,d,ARG(4),ARG(5),r[14],ticks);
#endif
        if(fp.ring)display_dirty();
        void *pixels=gl_pixels(ARG(8),ARG(4),ARG(5),ARG(6),ARG(7));
        if (!pixels && ARG(4) && ARG(5)) fail("GL missing subimage");
        DEVICE(glTexSubImage2D(a,b,c,d,ARG(4),ARG(5),ARG(6),ARG(7),pixels));
        return 1;
    }
    GL_CALL(glCompressedTexImage2D) {
        fail("Compressed texture 0x%x %ux%u requires decoder",c,d,ARG(4));
        return 1;
    }
    GL_CALL(glMatrixMode) {
        if (a>=0x1700 && a<=0x1702) gs.mode=a;
        DEVICE(glMatrixMode(a));
        return 1;
    }
    GL_CALL(glLoadIdentity) {
        memcpy(matrix_current(gs.mode),matrix_identity,sizeof matrix_identity);
        if (gs.mode==0x1701) DEVICE(glLoadMatrixf(gl_landscape));
        else DEVICE(glLoadIdentity());
        return 1;
    }
    GL_CALL(glPushMatrix) {
        MatrixStack *s=matrix_stack(gs.mode);
        if (s->top+1>=MATRIX_DEPTH) fail("GL matrix stack overflow 0x%x",gs.mode);
        memcpy(s->entries[s->top+1],s->entries[s->top],64);
        ++s->top;
        DEVICE(glPushMatrix());
        return 1;
    }
    GL_CALL(glPopMatrix) {
        MatrixStack *s=matrix_stack(gs.mode);
        if (s->top) --s->top;
        DEVICE(glPopMatrix());
        return 1;
    }
    GL_CALL(glMultMatrixf) {
        float rhs[16];
        memcpy(rhs,ptr(a,64),sizeof rhs);
        matrix_post(rhs);
        DEVICE(glMultMatrixf(rhs));
        return 1;
    }
    GL_CALL(glOrthof) {
        float n=fl(ARG(4)), f=fl(ARG(5));
        matrix_ortho(fl(a),fl(b),fl(c),fl(d),n,f);
        DEVICE(glOrthof(fl(a),fl(b),fl(c),fl(d),n,f));
        return 1;
    }
    GL_CALL(glRotatef) {
        matrix_rotate(fl(a),fl(b),fl(c),fl(d));
        DEVICE(glRotatef(fl(a),fl(b),fl(c),fl(d)));
        return 1;
    }
    GL_CALL(glScalef) {
        float *m=matrix_current(gs.mode);
        for (int i=0;i<4;++i) {
            m[i]*=fl(a); m[4+i]*=fl(b); m[8+i]*=fl(c);
        }
        DEVICE(glScalef(fl(a),fl(b),fl(c)));
        return 1;
    }
    GL_CALL(glTranslatef) {
        float *m=matrix_current(gs.mode);
        for (int i=0;i<4;++i)
            m[12+i]+=m[i]*fl(a)+m[4+i]*fl(b)+m[8+i]*fl(c);
        DEVICE(glTranslatef(fl(a),fl(b),fl(c)));
        return 1;
    }
    if (slot==stub_glEnableClientState || slot==stub_glDisableClientState) {
        int enabled=name[3]=='E';
        if (a<0x8074 || a>0x8078 || a==0x8077) fail("GL array 0x%x",a);
        gs.arrays[a==0x8078 ? 3 : a-0x8074].enabled=enabled;
        if (enabled) DEVICE(glEnableClientState(a));
        else DEVICE(glDisableClientState(a));
        return 1;
    }
    int index = slot==stub_glVertexPointer ? 0 : slot==stub_glNormalPointer ? 1 :
                slot==stub_glColorPointer ? 2 : slot==stub_glTexCoordPointer ? 3 : -1;
    if (index>=0) {
        if (index==1) { d=c; c=b; b=a; a=3; }
        if (a<2 || a>4 || c>0x7fffffff) fail("GL invalid array layout");
        GuestArray *v=&gs.arrays[index];
        v->components=a;v->type=b;
        v->address=d;
        v->width=a*gl_component(b);
        v->stride=c ? c : v->width;
        void *p=d ? ptr(d,v->width) : NULL;
        (void)p;
        if (index==0) DEVICE(glVertexPointer(a,b,c,p));
        if (index==1) DEVICE(glNormalPointer(b,c,p));
        if (index==2) DEVICE(glColorPointer(a,b,c,p));
        if (index==3) DEVICE(glTexCoordPointer(a,b,c,p));
        return 1;
    }
    GL_CALL(glViewport) { DEVICE(gl_rect(0,a,b,c,d)); return 1; }
    GL_CALL(glScissor) { DEVICE(gl_rect(1,a,b,c,d)); return 1; }
    GL_FORWARD(glBlendFunc,a,b)
    GL_CALL(glClearColor) {
#ifdef __ANDROID__
        for (int i=0;i<4;++i) gs.clear[i]=fl(r[i]);
        glClearColor(gs.clear[0],gs.clear[1],gs.clear[2],gs.clear[3]);
#endif
        return 1;
    }
    GL_CALL(glClear) {
        if(fp.ring&&fp_screen()){fp_capture(0,0,0,a);return 1;}
#ifdef __ANDROID__
        if ((a & GL_COLOR_BUFFER_BIT) && !gs.scissor && (!gs.fbo || gs.fbo==gs.screen)
            && (gs.left || gs.bottom) && (gs.clear[0] || gs.clear[1] || gs.clear[2])) {
            glClearColor(0,0,0,1);
            glClear(GL_COLOR_BUFFER_BIT);
            glClearColor(gs.clear[0],gs.clear[1],gs.clear[2],gs.clear[3]);
            glEnable(GL_SCISSOR_TEST);
            glScissor(gs.left,gs.bottom,gs.width,gs.height);
            glClear(a);
            glScissor(gs.box[0],gs.box[1],gs.box[2],gs.box[3]);
            glDisable(GL_SCISSOR_TEST);
        } else glClear(a);
#endif
        return 1;
    }
    GL_CALL(glColor4f) {
        DEVICE(memcpy(gs.color,r,16));
        DEVICE(glColor4f(fl(a),fl(b),fl(c),fl(d)));
        return 1;
    }
    GL_FORWARD(glDepthFunc,a)
    GL_CALL(glDisable) {
        DEVICE(if (a==GL_SCISSOR_TEST) gs.scissor=0);
        DEVICE(if(a==GL_LIGHTING)gs.lit=0);
        DEVICE(glDisable(a));
        return 1;
    }
    GL_CALL(glEnable) {
        DEVICE(if (a==GL_SCISSOR_TEST) gs.scissor=1);
        DEVICE(if(a==GL_LIGHTING)gs.lit=1);
        DEVICE(glEnable(a));
        return 1;
    }
    GL_FORWARD(glLightfv,a,b,ptr(c,16))
    GL_FORWARD(glMaterialf,a,b,fl(c))
    GL_CALL(glMaterialfv) {
        DEVICE(if(b==GL_DIFFUSE)memcpy(gs.diffuse,ptr(c,16),16));
        DEVICE(if(b==GL_AMBIENT)memcpy(gs.ambient,ptr(c,16),16));
        DEVICE(glMaterialfv(a,b,ptr(c,16)));
        return 1;
    }
    GL_FORWARD(glShadeModel,a)
    GL_FORWARD(glTexEnvi,a,b,c)
#ifdef HD_AUDIT
    if(slot==stub_glTexParameteri && gs.texture[gs.unit]<COUNT(art)){
        unsigned id=gs.texture[gs.unit];
        if(b==0x2802||b==0x2803)art[id].wrap[b-0x2802]=c;
        if(b==0x2801)art[id].filter=c;
    }
#endif
    GL_FORWARD(glTexParameteri,a,b,c)
    return 0;
}
#undef GL_FORWARD
#undef GL_CALL
#undef ARG
#undef DEVICE
