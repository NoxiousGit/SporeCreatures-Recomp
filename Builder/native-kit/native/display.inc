/* Shared GLES resources, separate submission context. The simulation thread
   retains the original off-screen framebuffer and texture creation paths. */
#include <pthread.h>
#include <EGL/eglext.h>
#include <errno.h>
static pthread_mutex_t display_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t resources=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t display_ready=PTHREAD_COND_INITIALIZER;
static struct {
    EGLContext context;
    EGLSurface tiny;
    pthread_t thread;
    int active,stop,failed,dirty,width,height;
    unsigned char *scratch;
    EGLSyncKHR fence;
    PFNEGLCREATESYNCKHRPROC create;
    PFNEGLDESTROYSYNCKHRPROC destroy;
    PFNEGLWAITSYNCKHRPROC wait;
} dp;
static double wall_seconds(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (double)t.tv_sec+t.tv_nsec*1.e-9;
}
static void display_dirty(void){
    if(dp.dirty)return;
    pthread_mutex_lock(&resources);
    dp.dirty=1;fp.epoch++;
}
static void display_publish(void){
    if(dp.dirty){
        if(dp.fence)dp.destroy(gs.display,dp.fence);
        if(dp.create&&dp.destroy&&dp.wait)dp.fence=dp.create(gs.display,EGL_SYNC_FENCE_KHR,NULL);
        glFlush();
    }
    pthread_mutex_lock(&display_lock);
    fp_publish(wall_seconds());
    int error=dp.failed;
    pthread_cond_signal(&display_ready);
    pthread_mutex_unlock(&display_lock);
    if(dp.dirty){dp.dirty=0;pthread_mutex_unlock(&resources);}
    if(error)fail("Display EGL %x",error);
}
static inline void set_cap(unsigned key,unsigned mask,unsigned flags){
    if(flags&mask)glEnable(key);else glDisable(key);
}
/* Move the complete viewport and its scissor by the same pixel offset.
   Use that exact rounded offset for gesture inversion. */
static int hud_pixels(int anchor){
    if(!fp.wide||!anchor||anchor==HUD_BAR||anchor==HUD_VIGNETTE)return 0;
    switch(anchor){
        case UI_SIDE:return -gs.left;
        case UI_NAME:case UI_TOOLS:return -(int)roundf(gs.left*.55f);
        case UI_PLATE:return (int)roundf(gs.left*.18f);
        case UI_LOGO:case UI_BODY:return (int)roundf(gs.left*.36f);
        case UI_EDGE:return gs.left;
        case UI_DRAG:case UI_FILL:case UI_FRAME:case UI_SKY:case UI_MODAL:case UI_GUIDE:
        case UI_LIST:case UI_OPTIONS:case UI_DIALOG:case UI_PAUSE:return 0;
    }
    if(anchor==HUD_BACK)return gs.left;
    int edge=gs.left-gs.height/96;
    if(edge<0)edge=0;
    if(anchor==HUD_MAP)return edge+gs.width*380/480;
    return anchor==HUD_LEFT?-edge:edge;
}
static float hud_gesture(float x,float y){
    float units=480.f/gs.width;
    float margin=240*(fp.aspect-1);
    if(fp.anchors&UI_DIALOG)
        return fabsf(x-fp.dialogX)<=38&&fabsf(y-fp.dialogY)<=38?fminf(50,margin*.36f):0;
    if(fp.anchors&UI_MODAL)return 0;
    if(fp.anchors&UI_TOOLS){
        float a=units*hud_pixels(UI_TOOLS),b=units*hud_pixels(UI_BODY);
        if(x>=408+units*gs.left&&y>245)return units*gs.left;
        if(y>=258&&x<242+a)return a;
        float gap=fminf(1.f,fmaxf(0.f,(x-177-a)/(32+b-a)));
        return a+(b-a)*gap;
    }
    if((fp.anchors&HUD_BACK)&&x>=418+units*gs.left&&y>=11&&y<=75)return units*gs.left;
    if(fp.anchors&UI_SIDE)return units*hud_pixels(UI_SIDE);
    if((fp.anchors&UI_NAME)&&y>54)return units*hud_pixels(UI_NAME);
    if(fp.anchors&HUD_BAR){
        if(fp.anchors&UI_PAUSE){
            float half=114+fminf(78,margin*.62f);
            if(y>=116&&y<244&&fabsf(x-240)<=half)return (x-240)*(1-114/half);
            return 0;
        }
        if(y>75&&(fp.anchors&(UI_LIST|UI_OPTIONS))){
            float g=fminf(78,margin*.62f);
            if((fp.anchors&UI_OPTIONS)&&x>212+g*.78f)return g*.78f;
            float half=fp.panelWidth*.5f-18;
            if(fabsf(x-240)<=half+g+12)return x-fminf(240+half,fmaxf(240-half,x));
        }
        return 0;
    }
    static const int targets[]={HUD_LEFT,HUD_MAP};
    for(unsigned j=0;j<2;j++){
        int id=targets[j];
        if(!(fp.anchors&id))continue;
        float shift=hud_pixels(id)*480.f/gs.width;
        float local=x-shift;
        if(id==HUD_LEFT&&local>=-4&&local<=181&&y>=-4&&y<=83)return shift;
        if(id==HUD_MAP&&local>=-4&&local<=105&&y>=225&&y<=324)return shift;
    }
    return 0;
}
static void render_rect(const int *v,int clip,int expanded,int shift){
    int w=gs.width,h=gs.height,x=gs.left;
    if(expanded){w=dp.width;x=0;}
    int left=x+shift+(int)((480LL-v[1]-v[3])*w/480);
    int right=x+shift+(int)((480LL-v[1])*w/480);
    int bottom=gs.bottom+(int)((int64_t)v[0]*h/320);
    int top=gs.bottom+(int)((int64_t)(v[0]+v[2])*h/320);
    if(clip)glScissor(left,bottom,right-left,top-bottom);
    else glViewport(left,bottom,right-left,top-bottom);
}
static int cover_screen(const Submission *x,const Sample *s){
    if(x->world||(x->count!=6&&x->count!=150)||x->data[0].type!=GL_FLOAT||x->projection[15]!=1)return 0;
    /* Full-screen fades, shadows, vignettes. Do not stretch artwork of
       dialogs or menus. Test projected bounds instead of texture names. */
    const float *v=s->attr[0];
    if(!v)return 0;
    float l=1000,b=1000,h=-1000,t=-1000;
    for(unsigned i=0;i<x->count;i++,v+=x->data[0].components){
        const float *m=s->mv,*p=s->proj;
        float z=x->data[0].components>2?v[2]:0;
        float X=m[0]*v[0]+m[4]*v[1]+m[8]*z+m[12];
        float Y=m[1]*v[0]+m[5]*v[1]+m[9]*z+m[13];
        float a=-(p[1]*X+p[5]*Y+p[13]),d=p[0]*X+p[4]*Y+p[12];
        l=fminf(l,a);h=fmaxf(h,a);b=fminf(b,d);t=fmaxf(t,d);
    }
    return l<-.996f&&h>.996f&&b<-.996f&&t>.996f;
}
#include "avd_light.inc"
static void draw_frame(const VisualFrame *p,const VisualFrame *f,float mix,FrameStats *stats){
    const FixedState *last=NULL;
    int waswide=-1,wasShift=0;
    unsigned arrays=0;
    static const GLenum array_caps[]={GL_VERTEX_ARRAY,GL_NORMAL_ARRAY,GL_COLOR_ARRAY,GL_TEXTURE_COORD_ARRAY};
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    for(int k=0;k<4;k++)glDisableClientState(array_caps[k]);
    for(unsigned j=0;j<f->n;j++){
        const Submission *x=f->draw+j;
        const FixedState *a=&x->s;
        if(x->clear){
            if(a->caps&F_SCISSOR){glEnable(GL_SCISSOR_TEST);render_rect(a->clip,1,0,0);}
            else glDisable(GL_SCISSOR_TEST);
            glClearColor(a->clear[0],a->clear[1],a->clear[2],a->clear[3]);
            glClear(x->clear);last=NULL;continue;
        }
        if(!x->count)continue;
        Sample v;fp_sample(&v,p,f,x,mix,dp.scratch,stats);
        /* Screen-space labels are attached to world positions, and can
           extend past x=0/480. Preserve their size while removing the old
           viewport clip. Keep local scissor rectangles at original scale. */
        int gameplay=f->scene==4||f->scene==3;
        int menus=f->scene==2||f->scene==5;
        int fill=x->anchor==HUD_VIGNETTE||x->anchor==UI_FILL||x->anchor==UI_SKY||
            (!x->anchor&&(gameplay||menus)&&cover_screen(x,&v));
        int large=fp.wide&&(fill||x->anchor==UI_DRAG||x->anchor==HUD_BAR||x->anchor==UI_FRAME||x->anchor==UI_PLATE||
            x->anchor==UI_GUIDE||x->anchor==UI_LIST||x->anchor==UI_OPTIONS||x->anchor==UI_DIALOG||x->anchor==UI_PAUSE||
            x->world||(!x->anchor&&gameplay&&x->projection[15]==1));
        int shift=hud_pixels(x->anchor);
        int moved=waswide!=large||wasShift!=shift;
        if(!last||moved||memcmp(a->view,last->view,16))render_rect(a->view,0,large,shift);
        if((a->caps&F_SCISSOR)&&(!last||moved||!(last->caps&F_SCISSOR)||memcmp(a->clip,last->clip,16)))
            render_rect(a->clip,1,large&&(x->world||fill||a->clip[3]>=480),shift);
        unsigned change=last?(last->caps^a->caps):~0u;
#define CHANGE(key,bit) if(change&bit)set_cap(key,bit,a->caps)
        CHANGE(GL_BLEND,F_BLEND);CHANGE(GL_DEPTH_TEST,F_DEPTH);CHANGE(GL_LIGHTING,F_LIGHT);
        CHANGE(GL_LIGHT0,F_L0);CHANGE(GL_SCISSOR_TEST,F_SCISSOR);CHANGE(GL_CULL_FACE,F_CULL);
        CHANGE(GL_NORMALIZE,F_NORMALIZE);CHANGE(GL_ALPHA_TEST,F_ALPHA);
        CHANGE(GL_COLOR_MATERIAL,F_COLOR_MAT);CHANGE(GL_RESCALE_NORMAL,F_RESCALE);
        if(!last||a->src!=last->src||a->dst!=last->dst)glBlendFunc(a->src,a->dst);
        if(!last||a->depth!=last->depth)glDepthFunc(a->depth);
        if(!last||a->shade!=last->shade)glShadeModel(a->shade);
        if(!last||(change&F_T1)||a->texture[1]!=last->texture[1]||a->env[1]!=last->env[1]){
            glActiveTexture(GL_TEXTURE1);
            CHANGE(GL_TEXTURE_2D,F_T1);
            glBindTexture(GL_TEXTURE_2D,a->texture[1]);
            if(!last||a->env[1]!=last->env[1])glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,a->env[1]);
            glActiveTexture(GL_TEXTURE0);
        }
        CHANGE(GL_TEXTURE_2D,F_T0);
#undef CHANGE
        if(!last||a->env[0]!=last->env[0])glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,a->env[0]);
        if(!last||a->texture[0]!=last->texture[0])glBindTexture(GL_TEXTURE_2D,a->texture[0]);
        if(!last||memcmp(x->uv,(x-1)->uv,64)){
            glMatrixMode(GL_TEXTURE);glLoadMatrixf(x->uv);
        }
        /* Apply the portrait-to-landscape rotation only on the real surface. */
        float k=(large&&!fill)?(float)gs.width/dp.width:1.f;
        /* Translate in clip space so both ends of the full viewport
           remain usable. This also works for the 3D colour swatches. */
        float drag=large&&x->anchor==UI_DRAG?2.f*hud_pixels(UI_BODY)/dp.width:0;
        for(int i=0;i<16;i+=4){
            float q=v.proj[i];v.proj[i]=-v.proj[i+1]*k;v.proj[i+1]=q;
            if(drag)v.proj[i]+=drag*v.proj[i+3];
            if(x->anchor==UI_SKY)v.proj[i+1]*=fp.aspect;
        }
        glMatrixMode(GL_PROJECTION);glLoadMatrixf(v.proj);
        glMatrixMode(GL_MODELVIEW);
        if(a->caps&F_LIGHT){
            if(!last||!(last->caps&F_LIGHT)||memcmp(a->light,last->light,sizeof a->light)){
                glLoadIdentity();
                for(int i=0;i<4;i++)glLightfv(GL_LIGHT0,GL_AMBIENT+i,a->light[i]);
            }
            for(int i=0;i<4;i++)glMaterialfv(GL_FRONT_AND_BACK,i==3?GL_EMISSION:GL_AMBIENT+i,a->material[i]);
            glMaterialf(GL_FRONT_AND_BACK,GL_SHININESS,a->shine);
        }
        glLoadMatrixf(v.mv);
        for(unsigned i=0;i<4;i++){
            Attribute d=x->data[i];
            unsigned bit=1u<<i;
            if(!d.width){
                if(arrays&bit){glDisableClientState(array_caps[i]);arrays&=~bit;}
                continue;
            }
            if(!(arrays&bit)){glEnableClientState(array_caps[i]);arrays|=bit;}
            if(i==0)glVertexPointer(d.components,d.type,0,v.attr[i]);
            if(i==1)glNormalPointer(d.type,0,v.attr[i]);
            if(i==2)glColorPointer(d.components,d.type,0,v.attr[i]);
            if(i==3)glTexCoordPointer(d.components,d.type,0,v.attr[i]);
        }
        if(!(arrays&4))glColor4f(v.color[0],v.color[1],v.color[2],v.color[3]);
#if defined(__x86_64__)
        if(!avd_tint(x,&v))
#endif
        glDrawArrays(x->primitive,0,x->count);
        if(hd.testing)hd_draw(x);
        last=a;waswide=large;wasShift=shift;
    }
}
static void *display_loop(void *unused){
    int error=0;
    if(!eglMakeCurrent(gs.display,gs.surface,gs.surface,dp.context)){
        error=eglGetError();goto finished;
    }
    eglSwapInterval(gs.display,1);
    unsigned endpoint=0,parked=0;
    unsigned swaps=0,changed=0,serial=0,missed=0,vertices=0,transforms=0,pairs=0,peak=0;
    double due=0,period=1.0/fp.hz,start=wall_seconds();
    for(;;){
        double time=wall_seconds();
        if(time<due){
            struct timespec wait={0,(long)((due-time)*1e9)};
            nanosleep(&wait,NULL);
        }
        pthread_mutex_lock(&display_lock);
        while(!dp.stop&&(!fp.current||(fp.hz==36&&fp.current->serial==serial)||
              (endpoint&&fp.current->revision==endpoint))){
            if(endpoint&&fp.current&&fp.current->revision==endpoint){
                parked++;due=0;
            }
            pthread_cond_wait(&display_ready,&display_lock);
        }
        if(dp.stop){pthread_mutex_unlock(&display_lock);break;}
        const VisualFrame *f=fp.current,*p=fp.previous;
        fp.reading[0]=fp.current;fp.reading[1]=fp.previous;
        pthread_mutex_unlock(&display_lock);
        pthread_mutex_lock(&resources);
        if(f->epoch!=fp.epoch){
            /* This revision cannot become valid again. Wait for a producer
               publication instead of retrying a retired texture batch. */
            endpoint=f->revision;
            pthread_mutex_unlock(&resources);continue;
        }
        if(dp.fence){
            dp.wait(gs.display,dp.fence,0);
            dp.destroy(gs.display,dp.fence);dp.fence=NULL;
        }
        time=wall_seconds();
        if(!due||time-due>2*period){if(due)missed++;due=time;}
        due+=period;
        double dt=p?f->stamp-p->stamp:0;
        float t=fp.hz>36&&dt>.001&&dt<.085?fminf(1,(float)((time-f->stamp)/dt)):1;
        FrameStats st={0};
        draw_frame(p,f,t,&st);
        pthread_mutex_unlock(&resources);
        serial=f->serial;
        endpoint=(t>=1||(p&&p->revision==f->revision))?f->revision:0;
        if(!eglSwapBuffers(gs.display,gs.surface)){error=eglGetError();break;}
        swaps++;pairs+=st.pairs;vertices+=st.vertices;transforms+=st.transforms;
        if(st.transforms||st.deforms||st.colors)changed++;
        if(f->used>peak)peak=f->used;
        if(time-start>=5){
            LOG("Display target=%d wide=%d swaps=%u seconds=%.3f serial=%u interpolated=%u pairs=%u transforms=%u vertices=%u peak=%u late=%u parked=%u",
                fp.hz,fp.wide,swaps,time-start,serial,changed,pairs,transforms,vertices,peak,missed,parked);
            parked=0;
            swaps=changed=vertices=transforms=pairs=peak=missed=0;start=time;
        }
    }
finished:
    eglMakeCurrent(gs.display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglReleaseThread();
    pthread_mutex_lock(&display_lock);
    if(error&&!dp.stop)dp.failed=error;
    pthread_mutex_unlock(&display_lock);
    return NULL;
}
static int display_start(void){
    if(!fp.ring)return 1;
    EGLint attrs[]={EGL_CONTEXT_CLIENT_VERSION,1,EGL_NONE};
    EGLint sz[]={EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE};
    if(!dp.tiny)dp.tiny=eglCreatePbufferSurface(gs.display,gs.config,sz);
    if(!dp.context)dp.context=eglCreateContext(gs.display,gs.config,gs.context,attrs);
    if(!dp.scratch)dp.scratch=malloc(FP_POOL);
    if(!dp.context||!dp.tiny||!dp.scratch)return 0;
    dp.create=(PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
    dp.destroy=(PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
    dp.wait=(PFNEGLWAITSYNCKHRPROC)eglGetProcAddress("eglWaitSyncKHR");
    eglQuerySurface(gs.display,gs.surface,EGL_WIDTH,&dp.width);
    eglQuerySurface(gs.display,gs.surface,EGL_HEIGHT,&dp.height);
    fp.aspect=fp.wide?fmaxf(1.f,(float)dp.width/gs.width):1.f;
    if(!eglMakeCurrent(gs.display,dp.tiny,dp.tiny,gs.context))return 0;
    dp.stop=dp.failed=0;
    fp.current=fp.previous=fp.reading[0]=fp.reading[1]=NULL;
    fp_reset(fp.write);
    if(pthread_create(&dp.thread,NULL,display_loop,NULL))return 0;
    dp.active=1;
    return 1;
}
static void display_stop(void){
    if(!dp.active)return;
    pthread_mutex_lock(&display_lock);
    dp.stop=1;pthread_cond_signal(&display_ready);
    pthread_mutex_unlock(&display_lock);
    if(dp.dirty){dp.dirty=0;pthread_mutex_unlock(&resources);}
    pthread_join(dp.thread,NULL);
    dp.active=0;
}
static void display_close(void){
    display_stop();
    if(dp.context)eglDestroyContext(gs.display,dp.context);
    if(dp.tiny)eglDestroySurface(gs.display,dp.tiny);
    if(dp.fence)dp.destroy(gs.display,dp.fence);
    free(dp.scratch);memset(&dp,0,sizeof dp);
    free(fp.ring);memset(&fp,0,sizeof fp);
}
