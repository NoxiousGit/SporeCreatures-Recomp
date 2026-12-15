/* Tricky lists use the bottom quarter of the controls atlas as an
   additive reflection. Identify it before stretching any panel geometry.
   The alpha is already normalised, but the three RGB values are 255. */
static void ui_reflections(VisualFrame *f){
    for(unsigned i=0;i<f->n;i++){
        Submission *x=f->draw+i;
        FixedState *s=&x->s;
        if(x->site!=0x41167||x->count!=6||x->projection[15]!=1||
           s->src!=0x302||s->dst!=1||!(s->caps&F_SCISSOR)||
           x->data[3].type!=0x1406||x->data[3].components!=2||
           x->data[0].type!=0x1406||s->clip[3]<48)continue;
        const float *uv=(const float*)(f->pool+x->data[3].offset);
        if(uv[0]!=0||uv[1]!=1||uv[2]!=1||uv[3]!=1||uv[4]!=1||uv[5]!=.75f)continue;
        const float *p=(const float*)(f->pool+x->data[0].offset);
        float y=0;
        for(int k=0;k<6;k++,p+=x->data[0].components)
            y+=(x->mv[1]*p[0]+x->mv[5]*p[1]+x->mv[13])/6;
        int *clip=s->clip;
        float edge=320-y-clip[0];
        /* Lists also submit a partial row after the final option. Keep
           that reflection out of the rounded lip, even while scrolling. */
        float fade=fminf(1,fmaxf(0,(fminf(edge,clip[2]-edge)-4)*.25f));
        s->color[0]=s->color[1]=s->color[2]=1;
        s->color[3]=fade*fminf(.32f,s->color[3]*1.6f);
        int left=fp.wide?5:7,right=left;
        /* Leave the track clear if this list has a vertical scrollbar. */
        for(int k=(int)i-1;k>=0&&k>=(int)i-12;k--){
            const Submission *track=f->draw+k;
            if(track->site!=0x41167||track->count!=6||track->data[0].type!=0x1406)continue;
            if(ui_quad(f,track,480-clip[1]-10,320-clip[0]-clip[2]+4,5,clip[2]-6)){
                right=14;break;
            }
        }
        clip[1]+=right;clip[3]-=left+right;
    }
}
/* Only the four-row pause list has this pressed state and hit mapping. */
static void pause_panel(VisualFrame *f,unsigned i){
    if(i+4>=f->n||(f->scene!=3&&f->scene!=4))return;
    Submission *q=f->draw+i;
    for(int j=1;j<=3;j++){
        const Submission *d=q+j;
        if(!(d->s.caps&F_SCISSOR)||d->s.clip[2]!=126||
           d->s.texture[0]!=q[1].s.texture[0]||!ui_quad(f,d,124,108+32*j,232,16))return;
    }
    int pressed=-1;
    for(int row=0;row<4;row++)
        if(ui_quad(f,q+4,122,116+32*row,236,32))pressed=row;
    if(pressed<0&&q[4].site!=0x410f5)return;
    /* The original text has a black offset shadow. Keep the painted panel
       visible underneath and the stock yellow text on the selected row. */
    q->s.color[0]*=.89f;q->s.color[1]*=.92f;q->s.color[2]*=.96f;
    if(pressed>=0){
        FixedState *s=&q[4].s;
        s->color[3]*=.68f;
        if((s->caps&F_SCISSOR)&&s->clip[3]==230){
            int inset=fp.wide?5:7;
            s->clip[1]+=inset;
            s->clip[3]-=2*inset;
        }
    }
    q->anchor=UI_PAUSE;
}
