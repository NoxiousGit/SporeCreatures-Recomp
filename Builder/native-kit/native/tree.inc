/* Guest libstdc++ 32-bit tree header, color 0=red and 1=black.
   Links are guest addresses. The end iterator points at the header. */
static uint32_t parent_of(uint32_t x){return word(x+4);}
static uint32_t child_of(uint32_t x,unsigned right){return word(x+8+4*right);}
static void link_child(uint32_t p,unsigned right,uint32_t x){
    put(p+8+4*right,x);if(x)put(x+4,p);
}
static void rotate_node(uint32_t h,uint32_t x,unsigned left){
    uint32_t p=parent_of(x),y=child_of(x,left);
    link_child(x,left,child_of(y,!left));
    if(p==h){put(h+4,y);put(y+4,h);}
    else link_child(p,child_of(p,1)==x,y);
    link_child(y,!left,x);
}
static void tree_insert(unsigned left,uint32_t x,uint32_t p,uint32_t h){
    put(x,0);put(x+4,p);put(x+8,0);put(x+12,0);
    if(p==h){put(h+4,x);put(h+8,x);put(h+12,x);}
    else{
        link_child(p,!left,x);
        if(child_of(h,!left)==p)put(h+8+4*!left,x);
    }
    for(unsigned n=0;x!=parent_of(h)&&!word(parent_of(x));n++){
        if(n>64)fail("tree cycle");
        p=parent_of(x);uint32_t g=parent_of(p);
        unsigned side=child_of(g,1)==p;uint32_t u=child_of(g,!side);
        if(u&&!word(u)){put(p,1);put(u,1);put(g,0);x=g;continue;}
        if(x==child_of(p,!side)){x=p;rotate_node(h,x,!side);p=parent_of(x);}
        put(p,1);put(g,0);rotate_node(h,g,side);
    }
    put(parent_of(h),1);
}
static uint32_t tree_step(uint32_t x,unsigned forward){
    if(!forward&&!word(x)&&parent_of(parent_of(x))==x)return child_of(x,1);
    if(child_of(x,forward)){
        x=child_of(x,forward);
        for(int n=0;child_of(x,!forward);n++){
            if(n>64)fail("tree descent");x=child_of(x,!forward);
        }return x;
    }
    uint32_t p=parent_of(x);
    for(int n=0;x==child_of(p,forward);n++){
        if(n>64)fail("tree parent");x=p;p=parent_of(p);
    }
    return forward&&child_of(x,1)==p?x:p;
}
