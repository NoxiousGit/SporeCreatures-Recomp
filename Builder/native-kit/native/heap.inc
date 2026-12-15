/* Recycle the C and C++ heaps with guest-width headers, separate from
   the lifetime arena used for runtime objects. */
static uint32_t bins[2049];
static uint32_t reserve(uint32_t n){
    if(n>END-16)fail("Heap size %u",n);
    n=(n?n+15:16)&~15u;
    uint32_t bucket=n>=32768?2048:n/16,slot=bins[bucket],prev=0;
    for(unsigned count=0;slot;count++){
        if(count>100000||word(slot+8)!=0x46524545)fail("Free list");
        if(word(slot)>=n){
            if(prev)put(prev+4,word(slot+4));else bins[bucket]=word(slot+4);
            put(slot+8,0x414c4c43);return slot+16;
        }
        prev=slot;slot=word(slot+4);
    }
    slot=alloc(n+16);put(slot,n);put(slot+8,0x414c4c43);return slot+16;
}
static void recycle(uint32_t p){
    if(!p)return;
    uint32_t slot=p-16;
    if(p<0x200010||p>heap||word(slot+8)!=0x414c4c43)fail("Bad free %x lr=%x",p,r[14]);
    uint32_t n=word(slot),bucket=n>=32768?2048:n/16;
    put(slot+8,0x46524545);put(slot+4,bins[bucket]);bins[bucket]=slot;
}
