static int black(uint32_t p){return !p||word(p)!=0;}
static void replace_node(uint32_t h,uint32_t x,uint32_t y){
    uint32_t p=parent_of(x);
    if(p==h){put(h+4,y);if(y)put(y+4,h);}
    else link_child(p,child_of(p,1)==x,y);
}
static uint32_t extreme(uint32_t x,unsigned side){
    for(unsigned i=0;child_of(x,side);i++){if(i>64)fail("Tree depth");x=child_of(x,side);}
    return x;
}
static uint32_t tree_remove(uint32_t z,uint32_t h){
    uint32_t l=child_of(z,0),right=child_of(z,1),p=parent_of(z),x;
    int fix=black(z);
    if(!l||!right){
        x=l?l:right;replace_node(h,z,x);
    }else{
        uint32_t y=extreme(right,0);
        fix=black(y);x=child_of(y,1);p=parent_of(y);
        if(p==z)p=y;
        else{replace_node(h,y,x);link_child(y,1,right);}
        replace_node(h,z,y);link_child(y,0,l);put(y,word(z));
    }
    if(fix){
        for(unsigned n=0;x!=parent_of(h)&&black(x);++n){
            if(n>64)fail("Tree rebalance");
            unsigned side=child_of(p,0)==x;
            uint32_t w=child_of(p,side);
            if(!black(w)){
                put(w,1);put(p,0);rotate_node(h,p,side);w=child_of(p,side);
            }
            if(black(child_of(w,0))&&black(child_of(w,1))){
                put(w,0);x=p;p=parent_of(p);
            }else{
                if(black(child_of(w,side))){
                    put(child_of(w,!side),1);put(w,0);rotate_node(h,w,!side);w=child_of(p,side);
                }
                put(w,word(p));put(p,1);put(child_of(w,side),1);
                rotate_node(h,p,side);x=parent_of(h);
            }
        }
        if(x)put(x,1);
    }
    uint32_t top=parent_of(h);
    put(h+8,top?extreme(top,0):h);put(h+12,top?extreme(top,1):h);
    return z;
}
