static struct {unsigned wrap[2],seen[2],filter; uint64_t key;} art[32768];
static void hd_snapshot(unsigned level,unsigned w,unsigned h,unsigned fmt,unsigned type,void *pixels){
    unsigned id=gs.texture[gs.unit];
    if(id>=COUNT(art))fail("trace id");
    if(level||!pixels){LOG("EMPTY %u %u %u %u %x %x %x",id,level,w,h,fmt,type,r[14]);return;}
    unsigned stride=type!=0x1401?2:fmt==0x1908?4:fmt==0x1907?3:fmt==0x190a?2:1;
    if((w*stride)%gs.unpack)fail("pitch");
    size_t n=w*h*stride;
    unsigned long long key=hd_key(w,h,fmt,type,pixels,n);
    art[id].key=key;
    art[id].seen[0]=art[id].seen[1]=0;
    LOG("IMAGE %016llx %u %u %x %x %u %x %u",key,w,h,fmt,type,id,r[14],ticks);
    char path[200];sprintf(path,"../../dump/%016llx.%u.%u.%x.%x",key,w,h,fmt,type);
    FILE *f=fopen(path,"rb");
    if(!f){f=fopen(path,"wb");if(!f||fwrite(pixels,1,n,f)!=n)fail("dump");}
    fclose(f);
}
static void hd_trace(unsigned count){
    for(unsigned u=0;u<2;u++){
        unsigned id=gs.texture[u];
        if(!count||id>=COUNT(art)||!(fp.state.caps&(u?F_T1:F_T0)))continue;
        unsigned pass=fp_screen();
        if(art[id].seen[pass]++)continue;
        LOG("USE %016llx %u %x %x %x %x %u %u %u %x %x %x %u", (unsigned long long)art[id].key,id,
            art[id].wrap[0],art[id].wrap[1],art[id].filter,r[14],u,pass,ticks,fp.state.src,fp.state.dst,fp.owner,count);
    }
}
