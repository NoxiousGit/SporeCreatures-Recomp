/* PC only. Sample the exact presentation packets without GPU or guest calls. */
static FrameStats audit;
static unsigned runs[7][5],last_serial,unchanged;
static unsigned char scratch[FP_POOL];
static unsigned moving,peak,drawpeak;
static void replay_begin(unsigned hz){fp_init(hz,0);}
static void replay_present(unsigned hz,unsigned sample_no,unsigned tick_index,double alpha){
    const VisualFrame *f=fp.current;
    if(!f||!fp.ring)return;
    FrameStats stats={0};
    if(f->serial!=last_serial){
        last_serial=f->serial;
        unchanged+=f->serial!=f->revision;
    }
    if(f->used>peak)peak=f->used;
    if(f->n>drawpeak)drawpeak=f->n;
    for(unsigned i=0;i<f->n;i++){
        const Submission *x=f->draw+i;
        if(x->clear)continue;
        Sample s;
        unsigned category=x->anchor==HUD_MAP?1:x->anchor?2:f->scene==5?3:
            x->owner&&x->owner==replay_player?4:x->world?5:x->owner?6:0;
        unsigned *row=runs[category];
        row[0]++;
        unsigned colors=stats.colors,verts=stats.vertices;
        fp_sample(&s,fp.previous,f,x,(float)alpha,scratch,&stats);
        if(!isfinite(s.mv[12])||!isfinite(s.mv[13]))fail("Invalid pose %u",sample_no);
        if(fp.previous&&x->prior&&alpha<1){
            const Submission *y=fp.previous->draw+x->prior-1;
            row[1]++;
            if(memcmp(s.mv,x->mv,64)&&memcmp(s.mv,y->mv,64)){moving++;row[2]++;}
            row[3]+=stats.vertices-verts;
            row[4]+=stats.colors-colors;
        }
    }
    audit.pairs+=stats.pairs;audit.transforms+=stats.transforms;audit.deforms+=stats.deforms;
    audit.vertices+=stats.vertices;audit.world+=stats.world;audit.lit+=stats.lit;
}
static void replay_end(void){
    LOG("Samples pairs=%u transforms=%u between=%u deformations=%u vertices=%u world=%u lit=%u peak=%u draws=%u",
        audit.pairs,audit.transforms,moving,audit.deforms,audit.vertices,audit.world,audit.lit,peak,drawpeak);
    for(int i=0;i<7;i++)LOG("Class %d total=%u pairs=%u between=%u vertices=%u colors=%u",i,
                            runs[i][0],runs[i][1],runs[i][2],runs[i][3],runs[i][4]);
    LOG("Unchanged %u last=%u",unchanged,last_serial);
    if(fp.hz>36&&!moving)fail("No intermediate pose");
    free(fp.ring);fp.ring=NULL;
}
