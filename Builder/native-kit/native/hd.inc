/* Content key includes guest format and dimensions. Never key on a recycled GL name. */
static uint64_t hd_key(unsigned w,unsigned h,unsigned fmt,unsigned type,const void *p,size_t n){
    uint64_t k=14695981039346656037ull;
    const unsigned header[]={w,h,fmt,type};
    for(unsigned j=0;j<2;j++){
        const unsigned char *s=j?p:(const void*)header;
        for(size_t i=0;i<(j?n:sizeof header);i++)k=(k^s[i])*1099511628211ull;
    }
    return k;
}
#ifdef HD_AUDIT
#include "../tools/hd_audit.inc"
#endif

#if defined(__ANDROID__) || defined(HD_DESKTOP)
typedef struct { uint64_t key; uint32_t w,h,scale,flags; } HdRow;
_Static_assert(sizeof(HdRow)==24,"SCH2");
static struct {
    char dir[768];
    unsigned n,limit,atc,testing;
    HdRow rows[4096];
    struct {uint64_t key;unsigned gl,format,seen;} trace[4096];
} hd;

static int hd_read(const char *file,void *dst,size_t bytes){
    FILE *f=fopen(file,"rb");
    if(!f)return 0;
    int ok=fread(dst,1,bytes,f)==bytes&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);return ok;
}
static void hd_init(void){
    memset(&hd,0,sizeof hd);
    hd.testing=strstr(saveDir,"/hd-test-")!=NULL;
    if(strstr(saveDir,"/hd-test-off"))return;
    char path[840],id[33]={0};
#ifdef HD_DESKTOP
    const char *dir=getenv("HD_PACK");
    if(!dir||strlen(dir)>=sizeof hd.dir)return;
    strcpy(hd.dir,dir);
#else
    if(strlen(gameDir)>640)return;
    snprintf(path,sizeof path,"%s/../hd/enabled",gameDir);
    if(!hd_read(path,id,32)||strspn(id,"0123456789abcdef")!=32)return;
    snprintf(hd.dir,sizeof hd.dir,"%s/../hd/%s",gameDir,id);
#endif
    snprintf(path,sizeof path,"%s/index.bin",hd.dir);
    FILE *f=fopen(path,"rb");
    if(!f)return;
    unsigned header[2];
    int ok=fread(header,8,1,f)==1&&header[0]==0x32484353&&header[1]<=COUNT(hd.rows)
        &&fread(hd.rows,24,header[1],f)==header[1]&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);
    if(!ok)return;
    for(unsigned i=0;i<header[1];i++){
        HdRow v=hd.rows[i];
        if(!v.w||!v.h||v.w>1024||v.h>1024||(v.scale!=2&&v.scale!=4)||
            !v.flags||v.flags>4||(i&&v.key<=hd.rows[i-1].key))return;
    }
    int max=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&max);
    if(max<1)return;
    hd.limit=max;hd.n=header[1];
#ifdef __ANDROID__
    int count=0,formats[512],etc=0,astc=0;
    glGetIntegerv(GL_NUM_COMPRESSED_TEXTURE_FORMATS,&count);
    if(count>0&&count<=512){
        glGetIntegerv(GL_COMPRESSED_TEXTURE_FORMATS,formats);
        for(int i=0;i<count;i++){
            hd.atc|=formats[i]==0x87ee;
            etc|=formats[i]==0x9278;astc|=formats[i]==0x93b0;
        }
    }
    /* The S23+ ES-CM driver omits ATCi from the numeric list even though
       its AMD extension and 4x4 upload/draw/readback both succeed. A driver
       error on an actual block still falls through to the RGBA8 payload. */
    const char *extensions=(const char*)glGetString(GL_EXTENSIONS);
    if(extensions&&strstr(extensions,"GL_AMD_compressed_ATC_texture"))hd.atc=1;
    LOG("HD GLES=%s rows=%u max=%u ATCi=%u ETC2_RGBA=%d ASTC4=%d",glGetString(GL_VERSION),hd.n,hd.limit,hd.atc,etc,astc);
#else
    hd.testing=1;
#endif
}
/* Standard ships only selectors and processing rules. Reconstruct periodic
   two-channel masks once on creation, with texel centres at (i+.5)/width. */
static void hd_pattern(unsigned char *dst,const unsigned char *src,unsigned size,unsigned scale){
    int n=size*scale;
    for(int y=0;y<n;y++)for(int x=0;x<n;x++){
        float fx=(x+.5f)/scale-.5f,fy=(y+.5f)/scale-.5f;
        int ix=(int)floorf(fx),iy=(int)floorf(fy);
        fx-=ix;fy-=iy;
        float sum[2]={0};
        for(int j=-1;j<=2;j++)for(int i=-1;i<=2;i++){
            float a=fabsf(i-fx),b=fabsf(j-fy);
            float u=a<1?1+a*a*(1.5f*a-2.5f):.5f*(2-a)*(2-a)*(1-a);
            float v=b<1?1+b*b*(1.5f*b-2.5f):.5f*(2-b)*(2-b)*(1-b);
            const unsigned char *p=src+2*(((iy+j)&(size-1))*size+((ix+i)&(size-1)));
            for(int k=0;k<2;k++)sum[k]+=u*v*p[k];
        }
        unsigned char *q=dst+4*(y*n+x);
        q[0]=q[1]=q[2]=(unsigned char)fminf(255,fmaxf(0,sum[0]+.5f));
        q[3]=(unsigned char)fminf(255,fmaxf(0,sum[1]+.5f));
    }
}
static int hd_upload(unsigned w,unsigned h,unsigned fmt,unsigned type,const void *pixels){
    if(!hd.n||!pixels||w>1024||h>1024||!w||!h||gs.unit>=MATRIX_UNITS)return 0;
    unsigned bytes=type!=0x1401?2:fmt==0x1908?4:fmt==0x190a?2:0;
    if(!bytes||w*bytes%gs.unpack)return 0;
    uint64_t key=hd_key(w,h,fmt,type,pixels,w*h*bytes);
    unsigned l=0,b=hd.n;
    while(l<b){unsigned m=(l+b)/2;if(hd.rows[m].key<key)l=m+1;else b=m;}
    if(l>=hd.n)return 0;
    HdRow row=hd.rows[l];
    if(row.key!=key||row.w!=w||row.h!=h)return 0;
    unsigned W=w*row.scale,H=h*row.scale;
    if(W>hd.limit||H>hd.limit)return 0;
    for(int codec=2;codec>=1;--codec){
        int local=row.flags==4&&codec==1;
        if(local){
            if(w!=64||h!=64||fmt!=0x190a||type!=0x1401)continue;
        }else if(!(row.flags&codec)||(codec==2&&!hd.atc))continue;
        size_t n=codec==1?4*W*H:((W+3)/4)*((H+3)/4)*16;
        unsigned char *buf=malloc(n);
        if(!buf)continue;
        if(local)hd_pattern(buf,pixels,w,row.scale);
        else {
            char path[840];
            snprintf(path,sizeof path,"%s/%016llx.%s",hd.dir,(unsigned long long)key,codec==2?"atc":"rgba");
            if(!hd_read(path,buf,n)){free(buf);continue;}
        }
        unsigned prior=glGetError();
        if(prior&&hd.testing)LOG("HD prior GL=%x before %016llx",prior,(unsigned long long)key);
        unsigned err;
        {
#ifdef __ANDROID__
            if(codec==2)glCompressedTexImage2D(GL_TEXTURE_2D,0,0x87ee,W,H,0,n,buf);
            else
#endif
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,buf);
            err=glGetError();
        }
        free(buf);
        unsigned id=gs.texture[gs.unit];
        if(err){LOG("HD reject %016llx codec=%d GL=%x",(unsigned long long)key,codec,err);continue;}
        if(hd.testing){
            LOG("HD upload %016llx id=%u %ux%u->%ux%u codec=%d bytes=%zu",(unsigned long long)key,id,w,h,W,H,local?4:codec,n);
            unsigned j=id%COUNT(hd.trace);
            hd.trace[j].key=key;hd.trace[j].gl=id;hd.trace[j].seen=0;
        }
        return 1;
    }
    return 0;
}
static void hd_draw(const Submission *x){
    for(unsigned unit=0;unit<2;unit++){
        if(!(x->s.caps&(unit?F_T1:F_T0)))continue;
        unsigned id=x->s.texture[unit],i=id%COUNT(hd.trace);
        if(!id||hd.trace[i].gl!=id||hd.trace[i].seen)continue;
        hd.trace[i].seen=1;
        LOG("HD draw %016llx id=%u site=%x unit=%u vertices=%u GL=%x",
            (unsigned long long)hd.trace[i].key,id,x->site,unit,x->count,glGetError());
    }
}
#endif


#ifdef __ANDROID__
/* Restricted to the shell test entry. Independent pbuffer, no game state,
   one synchronous read per supported codec, never in the display loop. */
JNIEXPORT void JNICALL Java_org_sporecreatures_recomp_HdTestActivity_formats(JNIEnv *env,jclass cls){
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLSurface s=EGL_NO_SURFACE;
    EGLContext c=EGL_NO_CONTEXT;
    EGLConfig cfg;
    EGLint n,props[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
    EGLint size[]={EGL_WIDTH,8,EGL_HEIGHT,8,EGL_NONE},attrs[]={EGL_CONTEXT_CLIENT_VERSION,1,EGL_NONE};
    if(!eglInitialize(d,NULL,NULL))return;
    if(!eglBindAPI(EGL_OPENGL_ES_API)||!eglChooseConfig(d,props,&cfg,1,&n)||!n)goto done;
    s=eglCreatePbufferSurface(d,cfg,size);
    c=eglCreateContext(d,cfg,EGL_NO_CONTEXT,attrs);
    if(!c||!s||!eglMakeCurrent(d,s,s,c))goto done;
    LOG("HD probe %s %s",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    const float xy[]={-1,-1,1,-1,-1,1,1,1},uv[]={0,0,1,0,0,1,1,1};
    glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(2,GL_FLOAT,0,xy);glTexCoordPointer(2,GL_FLOAT,0,uv);glEnable(GL_TEXTURE_2D);
    glViewport(0,0,8,8);
    const unsigned formats[]={GL_RGBA,0x87ee,0x9278,0x93b0};
    for(unsigned i=0;i<COUNT(formats);i++){
        unsigned tex;
        glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        unsigned char block[64]={0},pixel[]={0,0,0,0};
        if(i==0)for(int j=0;j<16;j++)block[j*4]=block[j*4+3]=255;
        if(i==1){block[0]=block[1]=255;block[9]=0x7c;block[11]=0xf8;}
        if(i==2){block[0]=255;block[8]=0xff;}
        if(i==3){memset(block,255,16);block[0]=0xfc;block[1]=0xfd;memset(block+10,0,4);}
        if(i==0)glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,block);
        else glCompressedTexImage2D(GL_TEXTURE_2D,0,formats[i],4,4,0,16,block);
        unsigned error=glGetError(),draw=~0u;
        if(!error){
            glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
            glReadPixels(4,4,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            draw=glGetError();
        }
        LOG("HD format=%x upload=%x draw=%x sample=%u,%u,%u,%u",formats[i],error,draw,pixel[0],pixel[1],pixel[2],pixel[3]);
        glDeleteTextures(1,&tex);
    }
    eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
done:
    if(c)eglDestroyContext(d,c);
    if(s)eglDestroySurface(d,s);
    eglTerminate(d);eglReleaseThread();
}
#endif

