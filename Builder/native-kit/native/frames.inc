/* AOT -> immutable presentation frames. No guest reads on the consumer.
   Match by guest owner, submission site, texture, topology and occurrence.
   A screen-space discontinuity or a reload starts a new history. */
enum { FP_MAX=1536, FP_POOL=4*1024*1024, FP_HASH=4096, FP_SLOTS=5 };
enum { F_BLEND=1,F_DEPTH=2,F_LIGHT=4,F_L0=8,F_SCISSOR=16,F_CULL=32,
       F_NORMALIZE=64,F_ALPHA=128,F_COLOR_MAT=256,F_RESCALE=512,F_T0=1024,F_T1=2048 };
typedef struct {
    unsigned caps,texture[2],env[2],src,dst,depth,shade;
    int view[4],clip[4];
    float color[4],clear[4],light[4][4],material[4][4],shine;
} FixedState;
typedef struct {
    unsigned offset,components,type,width;
} Attribute;
typedef struct {
    FixedState s;
    unsigned owner,site,count,primitive,clear,hash,prior;
    int world,anchor;
    Attribute data[4];
    float mv[16],projection[16],uv[16];
} Submission;
typedef struct {
    unsigned used,n,serial,scene,epoch,revision,menu_bar,table[FP_HASH];
    double stamp;
    /* Entity_Player_Render, before local offsets, in camera coordinates. */
    unsigned avatar;
    float pivot[2],axis[2],turn;
    Submission draw[FP_MAX];
    unsigned char pool[FP_POOL];
} VisualFrame;
static struct {
    FixedState state;
    VisualFrame *ring,*write,*previous,*current,*reading[2];
    unsigned owner,epoch,serial,region,hud_return,anchors,map_key;
    int hz,wide;
    float aspect,dialogX,dialogY,panelWidth;
    unsigned restore,overlay_bit,drag_return;
    int pointer_live;
    float pointer_x,pointer_y;
} fp;
typedef struct {
    unsigned pairs,transforms,deforms,colors,vertices,world,lit;
} FrameStats;

static void fp_reset(VisualFrame *f){
    f->used=f->n=f->menu_bar=0;
    f->avatar=0;f->turn=0;
    memset(f->table,0,sizeof f->table);
}
static void fp_init(int hz,int wide){
    memset(&fp,0,sizeof fp);
    fp.hz=hz;fp.wide=wide;fp.aspect=wide?13.f/9.f:1.f;
#if !defined(__ANDROID__) && !defined(HD_DESKTOP)
    if(hz<=36&&!wide)return;
#endif
    /* Pause chrome also uses the immutable packet path in classic mode.
       At the original rate it presents only once per guest frame. */
    fp.ring=calloc(FP_SLOTS,sizeof(VisualFrame));
    if(!fp.ring)fail("Presentation RAM");
    fp.write=fp.ring;
    FixedState *s=&fp.state;
    s->env[0]=s->env[1]=0x2100;
    s->src=1;s->depth=0x201;s->shade=0x1d01;
    s->view[2]=s->clip[2]=320;s->view[3]=s->clip[3]=480;
    for(int i=0;i<4;i++){
        s->color[i]=s->light[1][i]=s->light[2][i]=1;
        s->material[0][i]=i==3?1:.2f;s->material[1][i]=i==3?1:.8f;
        s->material[2][3]=s->material[3][3]=s->light[0][3]=1;
    }
    s->light[3][2]=1;
}
enum { HUD_LEFT=1, HUD_RIGHT=2, HUD_MAP=4, HUD_VIGNETTE=8, HUD_BAR=16, HUD_BACK=32 };
enum { UI_DRAG=1<<22 };
enum { MAP_GROUND=0xe0000001u, MAP_BORDER=0xe0000002u, MAP_ARROW=0xe0000003u };
/* Only the horizontal distance comparison of World_RenderLayer.
   The normal rejected branch writes bit 6 to entity.flags. Reinstate
   that bit on return from Render before the next simulation observes it.
   Never change LayerBoundsOffscreen, which the game also uses for AI. */
static inline void fp_side(unsigned pc){
    /* RenderLayer -> Tile_GetGridPos computes trunc(X/92 - 1).
       From X=92 onward its 5-column window trails the camera by a
       whole cell. Bias only the by-value X of that render call. Keep
       the grid size, camera, tile extent and collision queries intact. */
    if(pc==0x5a8fc&&r[14]==0x2aeb1&&fp.aspect>1.24f&&fl(r[1])>=92.f)
        r[1]=bits(fl(r[1])+92.f);
    int horizontal=pc==0xde388&&r[14]==0x2ac57;
    if(fp.restore&&(horizontal||pc==0x2acec||pc==0x2ab2e||pc==0x1a96c||pc==0x23194)){
        /* RenderOverlays (0x52fb0) sets entity+0x18 bit 3 even when
           only the extra columns can see a boss. Preserve that bit as
           it was before the extra render, without touching other flags. */
        unsigned overlay=fp.restore+12;
        if((word(overlay)&8u)!=fp.overlay_bit)
            put(overlay,(word(overlay)&~8u)|fp.overlay_bit);
        put(fp.restore,word(fp.restore)|64u);
        fp.restore=0;
    }
    if(horizontal){
        float x=fl(r[0]),b=fl(r[1]);
        if(b>0&&x>b&&x<=b*fp.aspect){
            fp.restore=r[6]+12;
            fp.overlay_bit=word(r[6]+24)&8u;
            r[1]=bits(b*fp.aspect);
        }
    }
}
static void fp_owner(unsigned pc){
    if(fp.drag_return==pc)fp.drag_return=0;
    if(pc==0x72f70){
        /* Editor_MenuItem::RenderIcon. Exclude the stationary palette
           caller 0x733f1, even if it renders the very same item. */
        switch(r[14]){
            case 0x48283:case 0x48f55:case 0x49517:case 0x70043:case 0x726cf:
                fp.drag_return=r[14]&~1u;break;
            default:fp.drag_return=0;
        }
    }
    /* World_RenderLayer calls MiniMap::Render and RenderFrame separately.
       Spore_HUD_Render is followed by dialogs that stay centered. */
    if(pc==fp.hud_return||pc==0x2ab2e||pc==0x1a96c)fp.region=0;
    if(pc==0x7dfd4||pc==0x7dc1c){
        fp.region=HUD_MAP;
        fp.map_key=pc==0x7dfd4?MAP_GROUND:MAP_BORDER;
        fp.hud_return=pc==0x7dfd4?0x2b230:r[14]&~1u;
    }else if(fp.region==HUD_MAP){
        /* World_RenderLayer walks the entity table at world+0x1a5f0
           using r6. A clipped icon still advances r6. Keep the entity
           pointer, never the ordinal among visible quads. */
        if(pc==0x7eab4)fp.map_key=MAP_ARROW;
        else if(pc==0x7e924&&r[14]==0x2b1cb)fp.map_key=0xd0000000u|r[6];
        else if(pc==0x7e754||pc==0x7e924){
            unsigned world=word(r[13]+0x38);
            fp.map_key=word(world+0x1a5f0+4*r[6]);
        }
    }
    if(pc==0x35274){
        fp.region=HUD_BAR;
        fp.hud_return=r[14]&~1u;
    }
    if(fp.wide){
        if(pc==0x1a96c||pc==0x1aa80){
            fp.region=pc==0x1a96c?HUD_VIGNETTE:HUD_LEFT;
            fp.hud_return=r[14]&~1u;
        }
        if(pc==0x1b7e4){
            fp.region=HUD_LEFT|HUD_RIGHT;
            fp.hud_return=r[14]&~1u;
        }
        /* Both HUD paths call DrawMeterDNA. Its growing strip and fill can
           extend beyond the generic 200 pt button classification. */
        if(pc==0x1aee0)fp.region=HUD_LEFT;
        if(pc==0x1b9ea||pc==0x1be68)fp.region=HUD_LEFT|HUD_RIGHT;
    }
    /* The entity and render-list callbacks in Spore_World_RenderLayer
       supply the owner in r0 even if list order changes. */
    switch(r[14]){
        case 0x2acd7:case 0x2aced:case 0x2ad51:case 0x2b253:
            fp.owner=r[0];return;
    }
    switch(pc){
        case 0x2acd6:case 0x2acec:case 0x2ad50:case 0x2b252:
        case 0x1b7e4:case 0x1a96c:case 0x2ab2e:case 0x228c0:case 0x5ce38:
            fp.owner=0;break;
        case 0x5a978:case 0x69310:case 0x6c368:case 0x72f70:case 0x732d4:
            fp.owner=r[0];break;
        case 0x23194:fp.owner=0xf0000000u|r[0];break;
        case 0x694da:{
            /* Return from crRotatef at 694d6, just after the translation
               at 694b6. This pivot also drives feet, eyes and shadows. */
            const float *m=matrix_current(0x1700);
            VisualFrame *f=fp.write;
            f->avatar=fp.owner;
            memcpy(f->pivot,m+12,8);memcpy(f->axis,m,8);
            break;}
    }
}
static void fp_state(unsigned slot,uint32_t a,uint32_t b,uint32_t c,uint32_t d){
    FixedState *s=&fp.state;
    switch(slot){
    case stub_glEnable: case stub_glDisable:{
        unsigned flag=0;
        switch(a){
        case 0xbe2:flag=F_BLEND;break;case 0xb71:flag=F_DEPTH;break;
        case 0xb50:flag=F_LIGHT;break;case 0x4000:flag=F_L0;break;
        case 0xc11:flag=F_SCISSOR;break;case 0xb44:flag=F_CULL;break;
        case 0xba1:flag=F_NORMALIZE;break;case 0xbc0:flag=F_ALPHA;break;
        case 0xb57:flag=F_COLOR_MAT;break;case 0x803a:flag=F_RESCALE;break;
        case 0xde1:if(gs.unit<2)flag=gs.unit?F_T1:F_T0;break;
        }
        if(slot==stub_glEnable)s->caps|=flag;else s->caps&=~flag;
        break;}
    case stub_glBindTexture:if(a==0xde1&&gs.unit<2)s->texture[gs.unit]=b;break;
    case stub_glTexEnvi:
        if(a==0x2300&&b==0x2200&&gs.unit<2)s->env[gs.unit]=c;
        break;
    case stub_glViewport:case stub_glScissor:{
        int *v=slot==stub_glViewport?s->view:s->clip;
        v[0]=a;v[1]=b;v[2]=c;v[3]=d;break;}
    case stub_glBlendFunc:s->src=a;s->dst=b;break;
    case stub_glDepthFunc:s->depth=a;break;
    case stub_glShadeModel:s->shade=a;break;
    case stub_glClearColor:memcpy(s->clear,r,16);break;
    case stub_glColor4f:memcpy(s->color,r,16);break;
    case stub_glLightfv:
        if(a==0x4000&&b>=0x1200&&b<=0x1203){
            float *v=s->light[b-0x1200];memcpy(v,ptr(c,16),16);
            if(b==0x1203){
                float *m=matrix_current(0x1700),p[4];memcpy(p,v,16);
                for(int i=0;i<4;i++)v[i]=m[i]*p[0]+m[4+i]*p[1]+m[8+i]*p[2]+m[12+i]*p[3];
            }
        }break;
    case stub_glMaterialf:if(b==0x1601)s->shine=fl(c);break;
    case stub_glMaterialfv:
        if(b>=0x1200&&b<=0x1202)memcpy(s->material[b-0x1200],ptr(c,16),16);
        else if(b==0x1600)memcpy(s->material[3],ptr(c,16),16);
        else if(b==0x1602){memcpy(s->material[0],ptr(c,16),16);memcpy(s->material[1],ptr(c,16),16);}
        break;
    }
}
static int fp_screen(void){return !gs.fbo||gs.fbo==gs.screen;}
/* Tricky_RenderMenuBar draws a 480x64 textured ribbon, then its
   separate title. Preserve the curved ends at native scale. Subdivide
   the two triangles in the presentation copy only. */
static int fp_banner(VisualFrame *f,Submission *x){
    Attribute *pos=x->data,*uv=x->data+3;
    if(fp.aspect<=1||x->primitive!=4||pos->components<2||pos->components>3||
       uv->components!=2||uv->type!=0x1406||x->data[1].width||x->data[2].width)return 0;
    unsigned n=pos->components;
    const float *v=(const float *)(f->pool+pos->offset),*u=(const float *)(f->pool+uv->offset);
    if(f->used+18*(n+2)*4>FP_POOL)return 0;
    float u0=u[0],u1=u[0];
    for(int j=0;j<6;j++){
        if(v[n*j]!=0&&v[n*j]!=480)return 0;
        u0=fminf(u0,u[2*j]);u1=fmaxf(u1,u[2*j]);
    }
    float extra=240.f*(fp.aspect-1);
    const float dst[]={-extra,84-extra,396+extra,480+extra},src[]={0,84,396,480};
    pos->offset=f->used;f->used+=18*n*4;
    uv->offset=f->used;f->used+=18*2*4;
    float *out=(float *)(f->pool+pos->offset),*tex=(float *)(f->pool+uv->offset);
    for(int slice=0;slice<3;slice++)for(int j=0;j<6;j++){
        int k=slice+(v[j*n]>240);
        *out++=dst[k];
        for(unsigned i=1;i<n;i++)*out++=v[j*n+i];
        *tex++=u0+(u1-u0)*(src[k]/480.f);*tex++=u[2*j+1];
    }
    x->count=18;
    return 1;
}
static void fp_capture(unsigned mode,unsigned first,unsigned count,unsigned clear){
    VisualFrame *f=fp.write;
    if(f->n==FP_MAX)fail("Presentation draw capacity %u",f->n);
    Submission *x=&f->draw[f->n++];
    x->s=fp.state;x->site=r[14];x->owner=fp.region==HUD_MAP?fp.map_key:fp.owner;x->count=count;x->primitive=mode;
    x->clear=clear;x->hash=0;x->prior=0;x->anchor=0;
    memcpy(x->projection,matrix_current(0x1701),64);
    memcpy(x->mv,matrix_current(0x1700),64);
    memcpy(x->uv,matrices[2].entries[matrices[2].top],64);
    unsigned scene=word(0xfdd68);
    if(scene==5&&fp.drag_return)x->anchor=UI_DRAG;
    x->world=(scene==4||scene==3) && x->projection[11]<-.9f && x->projection[15]==0;
    memset(x->data,0,sizeof x->data);
    if(clear||!count)return;
    unsigned h=(x->owner*2654435761u)^(x->site*3733u)^(count*193u)^(x->s.texture[0]*1009u)^mode;
    for(int i=0;i<4;i++){
        GuestArray *v=gs.arrays+i;
        if(!v->enabled)continue;
        size_t bytes=(size_t)count*v->width;
        if(bytes>FP_POOL-f->used)fail("Presentation vertex capacity %u+%zu",f->used,bytes);
        x->data[i]=(Attribute){f->used,v->components,v->type,v->width};
        unsigned char *dest=f->pool+f->used;
        const unsigned char *src=(const unsigned char*)ptr(v->address,((size_t)first+count-1)*v->stride+v->width)+(size_t)first*v->stride;
        if(v->stride==v->width)memcpy(dest,src,bytes);
        else for(unsigned j=0;j<count;j++)memcpy(dest+j*v->width,src+j*v->stride,v->width);
        f->used+=(unsigned)(bytes+3)&~3u;
        h=(h*16777619u)^(v->width+v->type+31*i);
    }
    if(fp.region&&x->projection[15]==1&&x->data[0].type==0x1406){
        if(fp.region==HUD_MAP){
            x->anchor=HUD_MAP;
        }else if(fp.region==HUD_BAR){
            if((scene==2||scene==3||scene==4)&&count==6&&x->site==0x41167&&(!fp.wide||fp_banner(f,x))){
                f->menu_bar=1;x->anchor=HUD_BAR;
            }else if(fp.wide&&f->menu_bar&&x->site==0x410f5){
                /* Title and its shadow use the original x=230 baseline. */
                x->mv[12]+=10;
            }
        }else if(fp.region==HUD_VIGNETTE){
            x->anchor=HUD_VIGNETTE;
        }else{
            /* Classify by transformed bounds, including the DNA needle
               and the small overlay draws whose coordinates are local. */
            const float *v=(const float *)(f->pool+x->data[0].offset),*m=x->mv;
            float l=1000,hx=-1000,top=1000,bot=-1000;
            for(unsigned i=0;i<count;i++,v+=x->data[0].components){
                float X=m[0]*v[0]+m[4]*v[1]+m[12],Y=m[1]*v[0]+m[5]*v[1]+m[13];
                l=fminf(l,X);hx=fmaxf(hx,X);top=fminf(top,Y);bot=fmaxf(bot,Y);
            }
            if(top<84&&bot<116){
                if(fp.region==HUD_LEFT||hx<=200)x->anchor=HUD_LEFT;
                else if(l>=288)x->anchor=HUD_RIGHT;
            }
        }
    }
    /* The back disk is a separate 64x64 image after the item list.
       Its transparent fringe extends two logical units past the edge. */
    if(f->menu_bar&&!x->anchor&&count==6&&x->site==0x41167&&
       x->projection[15]==1&&x->data[0].type==0x1406&&!(x->s.caps&F_SCISSOR)){
        const float *v=(const float *)(f->pool+x->data[0].offset);
        unsigned j=0;
        for(;j<6;j++,v+=x->data[0].components)
            if((v[0]!=418&&v[0]!=482)||(v[1]!=11&&v[1]!=75))break;
        if(j==6)x->anchor=HUD_BACK;
    }
    h^=h>>16;
    unsigned k=h&(FP_HASH-1);
    while(f->table[k])k=(k+1)&(FP_HASH-1);
    f->table[k]=f->n;x->hash=h;
}
static void fp_match(VisualFrame *f,const VisualFrame *p){
    if(!p||f->scene!=p->scene||f->stamp-p->stamp>.085)return;
    if(f->avatar&&f->avatar==p->avatar){
        float dot=p->axis[0]*f->axis[0]+p->axis[1]*f->axis[1];
        float cross=p->axis[0]*f->axis[1]-p->axis[1]*f->axis[0];
        if(dot<0||fabsf(cross)>.01f)f->turn=atan2f(cross,dot);
    }
    unsigned char used[FP_MAX]={0};
    for(unsigned i=0;i<f->n;i++){
        Submission *x=f->draw+i;
        /* A texture upload anywhere used to freeze *every* moving object.
           Only consume previous CPU geometry for matching world draws.
           GL state and texture names still come from the live frame. */
        if(!x->count||(f->epoch!=p->epoch&&(!x->world||!x->owner)))continue;
        int particle=(x->owner>>28)==15&&x->world&&x->site==0x410f5&&x->count==6;
        float best=144.f;
        for(unsigned k=x->hash&(FP_HASH-1);p->table[k];k=(k+1)&(FP_HASH-1)){
            unsigned j=p->table[k]-1;
            const Submission *y=p->draw+j;
            if(used[j]||x->hash!=y->hash||x->owner!=y->owner||x->site!=y->site||
                x->anchor!=y->anchor||x->world!=y->world||x->count!=y->count||x->primitive!=y->primitive||
                x->s.texture[0]!=y->s.texture[0]||x->s.texture[1]!=y->s.texture[1]||
                x->s.env[0]!=y->s.env[0]||x->s.env[1]!=y->s.env[1]||
                x->s.src!=y->s.src||x->s.dst!=y->s.dst||x->s.caps!=y->s.caps||x->projection[15]!=y->projection[15])continue;
            int ok=1;
            for(int l=0;l<4;l++)if(memcmp(&x->data[l].components,&y->data[l].components,12))ok=0;
            if(!ok)continue;
            if(particle){
                /* VFX records compact and can emit several sprites each.
                   A birth/death must not shift every following match. */
                float dx=x->mv[12]-y->mv[12],dy=x->mv[13]-y->mv[13];
                float d=dx*dx+dy*dy;
                if(!(d<best&&fabsf(x->mv[14]-y->mv[14])<12))continue;
                if(x->data[3].width&&memcmp(f->pool+x->data[3].offset,
                       p->pool+y->data[3].offset,6*x->data[3].width))continue;
                x->prior=j+1;best=d;
                if(d>0)continue;
                break;
            }
            used[j]=1;
            if(fabsf(x->mv[12]-y->mv[12])<56&&fabsf(x->mv[13]-y->mv[13])<56&&
               fabsf(x->mv[14]-y->mv[14])<48)x->prior=j+1;
            break;
        }
        if(x->prior)used[x->prior-1]=1;
    }
}
#include "layout.inc"
static void fp_publish(double t){
    if(fp.restore)fp_side(0x1a96c);
    VisualFrame *f=fp.write;
    f->serial=++fp.serial;f->stamp=t;f->epoch=fp.epoch;f->scene=word(0xfdd68);
    ui_layout(f);
    fp.drag_return=0;
    fp.anchors=fp.region=0;
    for(unsigned j=0;j<f->n;j++)fp.anchors|=f->draw[j].anchor;
    fp_match(f,fp.current);
    /* Only exact copies can reuse a presented endpoint. This includes
       resource writes, camera, clips, all arrays and matching metadata.
       Never stall the producer, the UI event pump or the audio mixer. */
    const VisualFrame *p=fp.current;
    f->revision=f->serial;
    if(p&&p->epoch==f->epoch&&p->scene==f->scene&&p->n==f->n&&p->used==f->used&&
       !memcmp(f->draw,p->draw,f->n*sizeof(Submission))&&!memcmp(f->pool,p->pool,f->used))
        f->revision=p->revision;
    fp.previous=fp.current;fp.current=f;fp.owner=0;
    fp.write=fp.ring+((f-fp.ring+1)%FP_SLOTS);
    while(fp.write==fp.reading[0]||fp.write==fp.reading[1]||fp.write==fp.previous||fp.write==fp.current)
        fp.write=fp.ring+((fp.write-fp.ring+1)%FP_SLOTS);
    fp_reset(fp.write);
}
static inline float fp_lerp(float a,float b,float t){return a+(b-a)*t;}
static inline void fp_mix(float *d,const float *a,const float *b,unsigned n,float t){
    for(unsigned j=0;j<n;j++)d[j]=fp_lerp(a[j],b[j],t);
}
static void fp_pose(float *out,const float *a,const float *b,float t){
    fp_mix(out,a,b,16,t);
    /* Preserve bone lengths while moving between nearby transformed bases.
       Reject a flip instead of shrinking a mirrored sprite through zero. */
    for(int i=0;i<12;i+=4){
        float aa=0,bb=0,ab=0,mm=0;
        for(int k=i;k<i+3;k++){aa+=a[k]*a[k];bb+=b[k]*b[k];ab+=a[k]*b[k];mm+=out[k]*out[k];}
        if(ab<=0 || mm<1e-12f){memcpy(out+i,b+i,12);continue;}
        if(ab*ab<.99999f*aa*bb){
            float scale=fp_lerp(sqrtf(aa),sqrtf(bb),t)/sqrtf(mm);
            for(int k=i;k<i+3;k++)out[k]*=scale;
        }
    }
}
/* Carry the previous pose into the current heading before interpolating
   local movement. The same arc is applied to every attachment, including
   the offset body mesh. No animation code or simulation runs here. */
static void fp_turn(float *m,float x,float y,float c,float s){
    for(int i=0;i<=12;i+=4){
        float u=m[i]-(i==12?x:0),v=m[i+1]-(i==12?y:0);
        m[i]=u*c-v*s+(i==12?x:0);m[i+1]=u*s+v*c+(i==12?y:0);
    }
}
static void fp_sprite_pose(float *out,const float *a,const float *b,float t){
    /* An obtuse rotation in the map plane isn't a sprite flip. A change
       of handedness, or a tilted basis, still takes the guarded path. */
    float dot=a[0]*b[0]+a[1]*b[1];
    if(dot<=0&&fabsf(a[2])+fabsf(a[6])+fabsf(b[2])+fabsf(b[6])<.001f&&
       (a[0]*a[5]-a[1]*a[4])*(b[0]*b[5]-b[1]*b[4])>0){
        float theta=atan2f(a[0]*b[1]-a[1]*b[0],dot);
        float aligned[16];memcpy(aligned,a,64);
        fp_turn(aligned,a[12],a[13],cosf(theta),sinf(theta));
        fp_pose(out,aligned,b,t);
        theta*=t-1;
        fp_turn(out,out[12],out[13],cosf(theta),sinf(theta));
        if(t==0)memcpy(out,a,64);
    }else fp_pose(out,a,b,t);
}
typedef struct { float mv[16],proj[16],color[4];const void *attr[4]; } Sample;
static void fp_sample(Sample *s,const VisualFrame *p,const VisualFrame *f,const Submission *x,
                      float t,unsigned char *scratch,FrameStats *stats){
    memcpy(s->mv,x->mv,64);memcpy(s->proj,x->projection,64);memcpy(s->color,x->s.color,16);
    for(int i=0;i<4;i++)s->attr[i]=x->data[i].width?f->pool+x->data[i].offset:NULL;
    stats->world+=x->world;stats->lit+=!!(x->s.caps&F_LIGHT);
    if(!p||!x->prior||t>=1)return;
    const Submission *y=p->draw+x->prior-1;
    stats->pairs++;
    if(memcmp(y->mv,x->mv,64)){
        if(x->world&&x->owner==f->avatar&&f->turn!=0){
            float local[16];memcpy(local,y->mv,64);
            fp_turn(local,p->pivot[0],p->pivot[1],cosf(f->turn),sinf(f->turn));
            fp_pose(s->mv,local,x->mv,t);
            float a=(t-1)*f->turn;
            fp_turn(s->mv,fp_lerp(p->pivot[0],f->pivot[0],t),
                    fp_lerp(p->pivot[1],f->pivot[1],t),cosf(a),sinf(a));
            if(t==0)memcpy(s->mv,y->mv,64);
        }else if(x->world&&x->owner&&x->site==0x410f5)
            fp_sprite_pose(s->mv,y->mv,x->mv,t);
        else fp_pose(s->mv,y->mv,x->mv,t);
        stats->transforms++;
    }
    if(memcmp(y->projection,x->projection,64))fp_mix(s->proj,y->projection,x->projection,16,t);
    /* Only the terrain has a continuously scrolling UV window. Atlas
       choices, marker visibility and marker colors are current-tick data. */
    if(x->anchor==HUD_MAP&&x->owner==MAP_GROUND&&x->count==6&&
       x->data[3].type==0x1406&&x->data[3].components==2){
        Attribute uv=x->data[3];
        const float *a=(const float *)(p->pool+y->data[3].offset),*b=s->attr[3];
        unsigned i=0;
        for(;i<12;i++)if(!(fabsf(a[i]-b[i])<.125f))break;
        if(i==12&&memcmp(a,b,48)){
            float *out=(float *)(scratch+uv.offset);
            fp_mix(out,a,b,12,t);s->attr[3]=out;stats->deforms++;
        }
    }
    if(x->anchor!=HUD_MAP&&memcmp(y->s.color,x->s.color,16)){fp_mix(s->color,y->s.color,x->s.color,4,t);stats->colors++;}
    for(int i=0;i<3;i++){
        Attribute a=x->data[i];
        if(!a.width)continue;
        unsigned n=a.width*x->count;
        const unsigned char *before=p->pool+y->data[i].offset,*after=s->attr[i];
        if(!memcmp(before,after,n))continue;
        unsigned char *buf=scratch+a.offset;
        if(a.type==0x1406){
            const float *u=(const float*)before,*v=(const float*)after;
            if(!i){
                unsigned k=0;
                for(;k<n/4;k++)if(!(fabsf(u[k]-v[k])<48.f))break;
                if(k<n/4)continue;
                stats->deforms++;stats->vertices+=x->count;
            }
            fp_mix((float*)buf,u,v,n/4,t);
        }else if(i==2&&a.type==0x1401){
            for(unsigned j=0;j<n;j++)buf[j]=(unsigned char)(fp_lerp(before[j],after[j],t)+.5f);
            stats->colors++;
        }else continue;
        s->attr[i]=buf;
    }
}
