/* CPU copy of the guest ES 1.x matrix stacks. Values are column-major and
   exclude the Android presentation rotation. No GL readback is needed. */
#include <math.h>

enum { MATRIX_DEPTH=32 };
typedef struct {
    unsigned top;
    float entries[MATRIX_DEPTH][16];
} MatrixStack;
static MatrixStack matrices[2+MATRIX_UNITS];
static const float matrix_identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

static void matrix_init(void) {
    gs.mode=0x1700;
    gs.unit=0;
    for (unsigned i=0; i<2+MATRIX_UNITS; ++i) {
        matrices[i].top=0;
        memcpy(matrices[i].entries[0],matrix_identity,sizeof matrix_identity);
    }
}

static MatrixStack *matrix_stack(uint32_t mode) {
    if (mode==0x1700) return &matrices[0];
    if (mode==0x1701) return &matrices[1];
    if (mode==0x1702 && gs.unit<MATRIX_UNITS) return &matrices[2+gs.unit];
    fail("GL matrix mode 0x%x unit %u",mode,gs.unit);
    return NULL;
}

static float *matrix_current(uint32_t mode) {
    MatrixStack *stack=matrix_stack(mode);
    return stack->entries[stack->top];
}

static void matrix_post(const float rhs[16]) {
    float *m=matrix_current(gs.mode), out[16];
    for (int col=0;col<16;col+=4)
        for (int i=0;i<4;++i)
            out[col+i]=m[i]*rhs[col]+m[4+i]*rhs[col+1]+m[8+i]*rhs[col+2]+m[12+i]*rhs[col+3];
    memcpy(m,out,sizeof out);
}

static void matrix_rotate(float a,float x,float y,float z) {
    double length=sqrt((double)x*x+(double)y*y+(double)z*z);
    if (!length || !a) return;
    x=(float)(x/length); y=(float)(y/length); z=(float)(z/length);
    double rad=(double)a*0.01745329251994329577;
    float c=(float)cos(rad), s=(float)sin(rad), t=1-c;
    const float rotation[16]={
        x*x*t+c,   x*y*t+z*s, x*z*t-y*s, 0,
        x*y*t-z*s, y*y*t+c,   y*z*t+x*s, 0,
        x*z*t+y*s, y*z*t-x*s, z*z*t+c,   0,
        0,0,0,1
    };
    matrix_post(rotation);
}

static void matrix_ortho(float l,float right,float b,float t,float n,float f) {
    if (l==right || b==t || n==f) return; /* GL_INVALID_VALUE leaves the matrix alone */
    const float ortho[16]={
        2/(right-l),0,0,0, 0,2/(t-b),0,0, 0,0,-2/(f-n),0,
        -(right+l)/(right-l),-(t+b)/(t-b),-(f+n)/(f-n),1
    };
    matrix_post(ortho);
}
