/* PC only. Sample the exact presentation packets without GPU or guest calls. */
static FrameStats audit;
static unsigned char scratch[FP_POOL];
static unsigned moving,peak,drawpeak;
static void replay_begin(unsigned hz){fp_init(hz,0);}
static void replay_present(unsigned hz,unsigned sample_no,unsigned tick_index,double alpha){
    const VisualFrame *f=fp.current;
    if(!f||!fp.ring)return;
    FrameStats stats={0};
    if(f->used>peak)peak=f->used;
    if(f->n>drawpeak)drawpeak=f->n;
    for(unsigned i=0;i<f->n;i++){
        const Submission *x=f->draw+i;
        if(x->clear)continue;
        Sample s;
        fp_sample(&s,fp.previous,f,x,(float)alpha,scratch,&stats);
        if(!isfinite(s.mv[12])||!isfinite(s.mv[13]))fail("Invalid pose %u",sample_no);
        if(fp.previous&&x->prior&&alpha<1){
            const Submission *y=fp.previous->draw+x->prior-1;
            if(memcmp(s.mv,x->mv,64)&&memcmp(s.mv,y->mv,64))moving++;
        }
    }
    audit.pairs+=stats.pairs;audit.transforms+=stats.transforms;audit.deforms+=stats.deforms;
    audit.vertices+=stats.vertices;audit.world+=stats.world;audit.lit+=stats.lit;
}
static void replay_end(void){
    LOG("Samples pairs=%u transforms=%u between=%u deformations=%u vertices=%u world=%u lit=%u peak=%u draws=%u",
        audit.pairs,audit.transforms,moving,audit.deforms,audit.vertices,audit.world,audit.lit,peak,drawpeak);
    if(fp.hz>36&&!moving)fail("No intermediate pose");
    free(fp.ring);fp.ring=NULL;
}
