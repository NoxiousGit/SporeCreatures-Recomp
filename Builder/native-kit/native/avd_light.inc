/* SwiftShader's GLES 1 translator loses the material tint in the two-pass
   editor. Reconstruct the single directional light in eye space on the
   AVD only, leaving modulation, texture alpha, depth and blending to GL. */
#if defined(__x86_64__)
static void avd_unit(float *v){
    float len=sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if(len>1e-12f)for(int i=0;i<3;i++)v[i]/=len;
}
static int avd_tint(const Submission *x,const Sample *v){
    static float rgba[16384][4];
    const FixedState *a=&x->s;
    if(!gs.materialFix||x->count>COUNT(rgba)||v->attr[2]||!v->attr[1]||
       (a->caps&(F_LIGHT|F_L0|F_COLOR_MAT))!=(F_LIGHT|F_L0)||
       x->data[1].type!=GL_FLOAT||x->data[1].width!=12||a->light[3][3]!=0)return 0;
    const float *m=v->mv;
    float co[9];
    for(int i=0;i<3;i++){
        const float *u=m+4*((i+1)%3),*w=m+4*((i+2)%3);
        for(int j=0;j<3;j++)co[3*i+j]=u[(j+1)%3]*w[(j+2)%3]-u[(j+2)%3]*w[(j+1)%3];
    }
    float det=m[0]*co[0]+m[1]*co[1]+m[2]*co[2];
    if(fabsf(det)<1e-16f)return 0;
    float l[3];memcpy(l,a->light[3],12);avd_unit(l);
    float h[]={l[0],l[1],l[2]+1};avd_unit(h);
    const float *n=(const float *)v->attr[1];
    for(unsigned i=0;i<x->count;i++,n+=3){
        float normal[3];
        for(int j=0;j<3;j++)normal[j]=(co[j]*n[0]+co[3+j]*n[1]+co[6+j]*n[2])/det;
        if(a->caps&(F_NORMALIZE|F_RESCALE))avd_unit(normal);
        float d=0,s=0;
        for(int j=0;j<3;j++){d+=normal[j]*l[j];s+=normal[j]*h[j];}
        s=d>0?powf(fmaxf(0,fminf(s,1)),a->shine):0;
        for(int k=0;k<3;k++){
            float c=a->material[3][k]+(.2f+a->light[0][k])*a->material[0][k]
                +fmaxf(0,d)*a->material[1][k]*a->light[1][k]+s*a->material[2][k]*a->light[2][k];
            rgba[i][k]=fmaxf(0,fminf(1,c));
        }
        rgba[i][3]=a->material[1][3];
    }
    glDisable(GL_LIGHTING);glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4,GL_FLOAT,0,rgba);
    glDrawArrays(x->primitive,0,x->count);
    glDisableClientState(GL_COLOR_ARRAY);glEnable(GL_LIGHTING);
    return 1;
}
#endif
