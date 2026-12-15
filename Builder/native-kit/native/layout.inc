/* Work on immutable presentation copies only. Coordinates are 480x320 guest
   points. Keep actual controls at the original height scale. */
enum { UI_SIDE=64, UI_LOGO=128, UI_NAME=256, UI_PLATE=512, UI_TOOLS=1024,
       UI_BODY=2048, UI_EDGE=4096, UI_MODAL=8192, UI_SKY=16384, UI_FILL=32768, UI_FRAME=65536,
       UI_GUIDE=131072, UI_LIST=262144, UI_OPTIONS=524288, UI_DIALOG=1048576, UI_PAUSE=2097152 };
static int ui_quad(const VisualFrame *f,const Submission *x,float l,float t,float w,float h){
    if(x->count!=6||x->site!=0x41167||x->projection[15]!=1||x->data[0].type!=0x1406)return 0;
    const float *v=(const float*)(f->pool+x->data[0].offset);
    unsigned corners=0;
    for(int j=0;j<6;j++,v+=x->data[0].components){
        const float *m=x->mv;
        float a=m[0]*v[0]+m[4]*v[1]+m[12]-l,b=m[1]*v[0]+m[5]*v[1]+m[13]-t;
        if(fminf(fabsf(a),fabsf(a-w))>.8f||fminf(fabsf(b),fabsf(b-h))>.8f)return 0;
        corners|=1u<<((a>w/2)+2*(b>h/2));
    }
    return corners==15;
}
/* Preserve painted corners and the seven DNA indicators. Extend only
   homogeneous regions. Reuse the frame arena and the original draw. */
static void ui_extend(VisualFrame *f,Submission *x,unsigned count,const float *src,const float *dst){
    Attribute *pos=x->data,*uv=x->data+3;
    unsigned n=pos->components;
    if(x->primitive!=4||n<2||n>3||uv->components!=2||uv->type!=0x1406||
       x->data[1].width||x->data[2].width||f->used+24*count*(n+2)>FP_POOL)return;
    const float *p=(const float*)(f->pool+pos->offset),*u=(const float*)(f->pool+uv->offset);
    float ends[2]={0};
    for(int j=0;j<6;j++)ends[p[j*n]>(src[0]+src[count])*.5f]=u[2*j];
    pos->offset=f->used;f->used+=count*24*n;
    uv->offset=f->used;f->used+=count*48;
    float *out=(float*)(f->pool+pos->offset),*tex=(float*)(f->pool+uv->offset);
    for(unsigned i=0;i<count;i++)for(int j=0;j<6;j++){
        unsigned k=i+(p[j*n]>(src[0]+src[count])*.5f);
        *out++=dst[k];
        for(unsigned a=1;a<n;a++)*out++=p[j*n+a];
        *tex++=ends[0]+(ends[1]-ends[0])*(src[k]-src[0])/(src[count]-src[0]);*tex++=u[j*2+1];
    }
    x->count=6*count;x->anchor=UI_FRAME;
}
static void ui_scale_x(Submission *x,float pivot,float scale,float offset){
    for(int j=0;j<12;j+=4)x->mv[j]*=scale;
    x->mv[12]=pivot+(x->mv[12]-pivot)*scale+offset;
}
static void ui_tutorial(VisualFrame *f,float margin){
    /* The two sliders use the same bubblebar atlas. Keep caps, thumbs and
       phone at original scale. Only extend the straight horizontal track. */
    for(unsigned i=0;i+8<f->n;i++){
        Submission *q=f->draw+i;
        if(q->world||!ui_quad(f,q,-26,286,64,44)||!ui_quad(f,q+1,38,286,410,44)||
           !ui_quad(f,q+2,448,286,56,44)||!ui_quad(f,q+3,-8,-2,49,64))continue;
        int match=1;
        for(unsigned j=0;j<9;j++)if(q[j].count!=6||q[j].site!=0x41167||
            (j<8&&q[j].s.texture[0]!=q->s.texture[0]))match=0;
        if(!match)continue;
        float e=fmaxf(0,margin-9);
        for(int j=0;j<9;j++){
            Submission *x=q+j;
            x->anchor=UI_GUIDE;
            if(j==1)ui_scale_x(x,243,1+2*e/410,0);
            else if(j==6){
                const float *p=(const float*)(f->pool+x->data[0].offset);
                float mid=0;
                for(int k=0;k<6;k++,p+=x->data[0].components)mid+=(x->mv[0]*p[0]+x->mv[4]*p[1]+x->mv[12])/6;
                x->mv[12]+=(mid-240)*e/205;
            }else if(j>=3){
                /* Leave the lower left control clear even at 16:9. */
                x->mv[12]-=margin+fminf(2,margin*.1f);
            }else x->mv[12]+=j==2?e:-e;
        }
        break;
    }
}
#include "pause.inc"
static void ui_panels(VisualFrame *f,float margin){
    float grow=fminf(78,margin*.62f);
    int after=0,options=0;
    fp.panelWidth=0;
    for(unsigned i=0;i<f->n;i++){
        Submission *x=f->draw+i;
        if(x->anchor==HUD_BAR){after=1;continue;}
        if(!after||x->anchor||x->projection[15]!=1||x->data[0].type!=0x1406||!x->count)continue;
        const float *p=(const float*)(f->pool+x->data[0].offset);
        float lo=1000,hi=-1000;
        for(unsigned j=0;j<x->count;j++,p+=x->data[0].components){
            float X=x->mv[0]*p[0]+x->mv[4]*p[1]+x->mv[12];
            lo=fminf(lo,X);hi=fmaxf(hi,X);
        }
        int clip=x->s.caps&F_SCISSOR;
        float w=hi-lo;
        if(x->site==0x41167&&x->count==6&&w>165&&w<470&&fabsf(lo+hi-480)<3&&
           (!clip||fp.panelWidth)){
            const float src[]={lo,lo+32,hi-32,hi},dst[]={lo-grow,lo+32-grow,hi-32+grow,hi+grow};
            if(!grow){pause_panel(f,i);continue;}
            if(x->mv[0]==1&&x->mv[12]==0)ui_extend(f,x,3,src,dst);
            if(x->anchor!=UI_FRAME){
                ui_scale_x(x,(lo+hi)/2,1+2*grow/w,0);
                x->anchor=UI_FRAME;
            }
            if(!clip){
                options=fabsf(w-313)<1;
                fp.panelWidth=w;
                x->anchor=options?UI_OPTIONS:UI_LIST;
                pause_panel(f,i);
            }else{
                int padding=(int)roundf(grow);
                x->s.clip[1]-=padding;x->s.clip[3]+=2*padding;
            }
        }else if(options&&clip&&x->s.clip[3]==290){
            if(hi<230)x->mv[12]-=grow*.78f;
            else if(lo>212)x->mv[12]+=grow*.78f;
            int padding=(int)roundf(grow);
            x->s.clip[1]-=padding;x->s.clip[3]+=2*padding;
        }
    }
}
static void ui_dialog(VisualFrame *f,float margin){
    /* Tricky's nine frame pieces. The tick is part of the last sprite.
       Preserve the text block and hit radius, recenter the frame on screen. */
    for(unsigned i=0;i+8<f->n;i++){
        Submission *q=f->draw+i;
        if(q->world||q->count!=6||q->site!=0x41167||q->projection[15]!=1||q->data[0].type!=0x1406||
           q->mv[0]!=1||q->mv[12]!=0||q->s.caps&F_SCISSOR)continue;
        float l=1000,t=1000;
        const float *p=(const float*)(f->pool+q->data[0].offset);
        for(int j=0;j<6;j++,p+=q->data[0].components){l=fminf(l,p[0]);t=fminf(t,p[1]);}
        if(!ui_quad(f,q,l,t,32,32)||q[8].count!=6||q[8].data[0].type!=0x1406)continue;
        float right=l,bottom=t;
        p=(const float*)(f->pool+q[8].data[0].offset);
        for(int j=0;j<6;j++,p+=q[8].data[0].components){right=fmaxf(right,p[0]);bottom=fmaxf(bottom,p[1]);}
        float span=right-l-64;
        if(span<64||span>416||bottom-t<96||bottom-t>320||
           !ui_quad(f,q+1,l+32,t,span,32)||!ui_quad(f,q+2,right-32,t,32,32)||
           !ui_quad(f,q+6,l,bottom-32,32,32)||!ui_quad(f,q+7,l+32,bottom-32,span-32,32)||
           !ui_quad(f,q+8,right-64,bottom-64,64,64))continue;
        float g=fminf(50,margin*.36f);
        for(int j=0;j<9;j++){
            Submission *x=q+j;
            x->anchor=UI_DIALOG;
            if(j%3==0)x->mv[12]-=g;
            else if(j%3==2)x->mv[12]+=g;
            else {
                float w=j==7?span-32:span;
                ui_scale_x(x,l+32,1+2*g/w,-g);
            }
        }
        fp.dialogX=right-32+g;fp.dialogY=bottom-32;
        break;
    }
}
/* Resolve the visible map as a unit before pairing presentation packets.
   A slide from behind the historic left edge is visible in the middle of
   the new viewport. Keep the atlas scroll, marker motion and alpha. */
static void ui_map(VisualFrame *f){
    float dx=0;
    for(unsigned i=0;i<f->n;i++){
        Submission *x=f->draw+i;
        if(x->anchor!=HUD_MAP)continue;
        if(x->owner==MAP_GROUND&&x->s.clip[2]==64&&x->s.clip[3]==64&&x->s.clip[0]==15&&
           x->s.clip[1]>=407&&x->s.clip[1]<=485&&x->count==6&&x->data[0].type==0x1406){
            const float *p=(const float*)(f->pool+x->data[0].offset);
            float l=1000;
            for(int k=0;k<6;k++,p+=x->data[0].components)
                l=fminf(l,x->mv[0]*p[0]+x->mv[4]*p[1]+x->mv[12]);
            if(fabsf(416-l-x->s.clip[1])<1.1f)dx=9-l;
        }
        if(dx){
            x->mv[12]+=dx;
            if((x->s.caps&F_SCISSOR)&&x->s.clip[3]==64)x->s.clip[1]=407;
        }
    }
}
/* Fit both concentric sprites and all the preview batches in the same
   portrait projection. The caller has already separated the sky, list
   and 3D avatar. Do not change depth or the position of the menu's text. */
static void ui_preview(VisualFrame *f,unsigned first,int collection,float margin){
    const Submission *disk=f->draw+first+1;
    const float *v=(const float*)(f->pool+disk->data[0].offset);
    float cx=0,cy=0;
    for(int i=0;i<6;i++,v+=disk->data[0].components){
        cx+=(disk->mv[0]*v[0]+disk->mv[4]*v[1]+disk->mv[12])/6;
        cy+=(disk->mv[1]*v[0]+disk->mv[5]*v[1]+disk->mv[13])/6;
    }
    /* Keep the slide intact. At 3:2 the space between the list's right
       edge and the viewport is narrower than the original 230 pt disk. */
    float width=480+.82f*margin-273;
    float scale=fminf(1,(width-10)/230);
    float delta=fminf(0,480+.82f*margin-5-115*scale-400);
    float radius2=0;
    for(unsigned j=first+2;j<f->n;j++){
        const Submission *x=f->draw+j;
        if(x->anchor!=UI_PLATE||x->projection[15]!=0||x->data[0].type!=0x1406)break;
        const float *p=x->projection,*m=x->mv;
        const float *a=(const float*)(f->pool+x->data[0].offset);
        for(unsigned k=0;k<x->count;k++,a+=x->data[0].components){
            float z=x->data[0].components>2?a[2]:0;
            float X=m[0]*a[0]+m[4]*a[1]+m[8]*z+m[12];
            float Y=m[1]*a[0]+m[5]*a[1]+m[9]*z+m[13];
            float Z=m[2]*a[0]+m[6]*a[1]+m[10]*z+m[14];
            float w=p[3]*X+p[7]*Y+p[11]*Z+p[15];
            if(w<=0)continue;
            float dx=240*(1-(p[1]*X+p[5]*Y+p[9]*Z+p[13])/w)-cx;
            float dy=160*(1-(p[0]*X+p[4]*Y+p[8]*Z+p[12])/w)-cy;
            radius2=fmaxf(radius2,dx*dx+dy*dy);
        }
    }
    /* Large accessories must fit too. Use a common scale for the whole
       model, never a separate correction per articulated part. */
    float fit=collection&&radius2>107*107?107/sqrtf(radius2):1;
    for(unsigned j=first;j<f->n&&f->draw[j].anchor==UI_PLATE;j++){
        float *p=f->draw[j].projection;
        float k=scale*(j<first+2?1:fit);
        for(int i=0;i<16;i+=4){
            p[i]=p[i]*k+p[i+3]*(1-cy/160)*(1-k);
            p[i+1]=p[i+1]*k+p[i+3]*((1-cx/240)*(1-k)-delta/240);
        }
    }
}
static void ui_layout(VisualFrame *f){
    if(!f->n)return;
    if(f->menu_bar)ui_reflections(f);
    if((!fp.wide||fp.aspect<=1.001f)&&f->scene!=2){
        if(f->menu_bar)ui_panels(f,0);
        return;
    }
    float margin=(fp.aspect-1)*240;
    if(f->scene==3||f->scene==4){
        ui_map(f);ui_tutorial(f,margin);
        /* During resume the tutorial can take over from the menu. Both
           opacities pass through 0.5 and HUD alpha briefly peaks at .25.
           Suppress only this overlap, preserving each individual fade. */
        if(f->menu_bar){
            unsigned i=0;
            while(i<f->n&&f->draw[i].anchor!=UI_GUIDE)i++;
            if(i<f->n)for(i=0;i<f->n;i++){
                Submission *x=f->draw+i;
                if(x->anchor==HUD_LEFT||x->anchor==HUD_RIGHT)x->s.color[3]=0;
            }
        }
    }
    if(f->scene==5){
        int group=0,finish=0;
        for(unsigned i=0;i<f->n;i++){
            Submission *x=f->draw+i;
            if(!x->count||x->anchor==UI_DRAG)continue;
            if(ui_quad(f,x,0,0,480,320)){
                if(!group){x->anchor=UI_FILL;group=UI_BODY;}
                else if(!finish){
                    const float src[]={0,20,100,250,425,480};
                    const float dst[]={-margin,20-margin,100-.55f*margin,250-.55f*margin,425+margin,480+margin};
                    ui_extend(f,x,5,src,dst);finish=1;group=UI_TOOLS;
                }else x->anchor=UI_FILL;
                continue;
            }
            if(!group)continue;
            if(finish){
                if(x->site==0x410f5&&!(x->s.caps&F_SCISSOR)&&group==UI_TOOLS){
                    x->anchor=UI_TOOLS;continue;
                }
                group=UI_MODAL;
                if(x->count==6&&x->site==0x41167&&x->data[0].type==0x1406){
                    const float *p=(const float*)(f->pool+x->data[0].offset);
                    if(p[0]<430)x->anchor=UI_MODAL;
                }
                continue;
            }
            /* Palette slides out during the shape tutorial. Its tabs stay
               put throughout the transition, even when the panel is hidden. */
            if(group==UI_BODY&&x->site==0x41167&&x->count==6&&x->data[0].type==0x1406&&
               x->mv[0]==1&&x->mv[4]==0){
                const float *p=(const float*)(f->pool+x->data[0].offset);
                float l=p[0];
                for(int j=1;j<6;j++)l=fminf(l,p[j*x->data[0].components]);
                if(ui_quad(f,x,l+x->mv[12],0,256,323)){
                    group=UI_TOOLS;
                    const float src[]={l,l+50,l+256},dst[]={l-margin,l+50-.55f*margin,l+256-.55f*margin};
                    ui_extend(f,x,2,src,dst);continue;
                }
                if(ui_quad(f,x,2,267,62,64)||ui_quad(f,x,2,262,64,64))group=UI_TOOLS;
            }
            if(ui_quad(f,x,327,0,210,110))group=UI_EDGE;
            if(ui_quad(f,x,194,0,16,32))group=UI_TOOLS;
            x->anchor=ui_quad(f,x,408,253,64,64)?UI_EDGE:group;
        }
    }else if(f->scene==2){
        unsigned side=0,plate=0,bar=0,collection=0;
        for(unsigned i=0;i<f->n;i++){
            Submission *x=f->draw+i;
            if(x->site==0x41167&&x->count==6&&x->projection[15]==1&&x->data[0].type==0x1406){
                const float *p=(const float*)(f->pool+x->data[0].offset);
                float l=1000;
                for(int k=0;k<6;k++,p+=x->data[0].components)
                    l=fminf(l,x->mv[0]*p[0]+x->mv[4]*p[1]+x->mv[12]);
                if(l>=-192&&l<=1&&ui_quad(f,x,l,0,192,320))side=i+1;
            }
            if(ui_quad(f,x,237,27,326,326)||ui_quad(f,x,280,70,240,240)){
                if(!plate)plate=i+1-(unsigned)(i>0&&f->draw[i-1].s.texture[0]==x->s.texture[0]);
            }
            if(x->anchor==HUD_BAR||ui_quad(f,x,0,0,480,64))bar=i+1;
        }
        if(!plate&&bar&&!side){
            for(unsigned i=1;i<bar;i++){
                const Submission *a=f->draw+i-1,*b=a+1;
                if(a->projection[15]!=1||b->projection[15]!=1||a->count!=6||b->count!=6||
                   a->site!=0x41167||b->site!=0x41167||a->s.texture[0]!=b->s.texture[0])continue;
                if(a->data[0].type!=0x1406)continue;
                const float *p=(const float*)(f->pool+a->data[0].offset);
                float l=1000,r=-1000;
                for(int j=0;j<6;j++,p+=a->data[0].components){
                    float u=a->mv[0]*p[0]+a->mv[4]*p[1]+a->mv[12];l=fminf(l,u);r=fmaxf(r,u);
                }
                /* The plate is two concentric sprites. Their animated rotation
                   changes the corners, while their projected centres agree. */
                int tray=fabsf(r-l-338.2f)<3;
                if(l<225||l>445||(!tray&&fabsf(r-l-326.8f)>3)||b->data[0].type!=0x1406)continue;
                p=(const float*)(f->pool+b->data[0].offset);
                float left=1000,right=-1000;
                for(int j=0;j<6;j++,p+=b->data[0].components){
                    float u=b->mv[0]*p[0]+b->mv[4]*p[1]+b->mv[12];
                    left=fminf(left,u);right=fmaxf(right,u);
                }
                if(fabsf(right-left-239.2f)<3&&fabsf(l+r-left-right)<2){plate=i;collection=tray;break;}
            }
        }
        for(unsigned i=0;i<f->n;i++){
            Submission *x=f->draw+i;
            if(!x->count||x->anchor)continue;
            if(ui_quad(f,x,0,0,480,320)){x->anchor=UI_FILL;continue;}
            if(x->projection[15]==0){x->anchor=plate&&i+1>=plate?UI_PLATE:UI_SKY;continue;}
            if(side&&i+1>=side)x->anchor=UI_SIDE;
            else if(side&&ui_quad(f,x,192,110,220,110))x->anchor=UI_LOGO;
            else if(plate&&i+1>=plate&&i+1<bar)x->anchor=collection&&i+1>=plate+2?UI_NAME:UI_PLATE;
            else if(plate&&i+1>bar+2)x->anchor=UI_NAME;
        }
        if(plate&&plate<f->n&&(collection||margin<50)&&
           f->draw[plate].data[0].type==0x1406&&f->draw[plate].count==6)
            ui_preview(f,plate-1,collection,margin);
    }
    if(f->menu_bar)ui_panels(f,margin);
    if(f->scene>=2&&f->scene<=5)ui_dialog(f,margin);
}
