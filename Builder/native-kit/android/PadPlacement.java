package org.sporecreatures.recomp;

/** Pixel offsets relative to the bottom-left of the content view. */
final class PadPlacement {
    int edge, rightward, upward;
    float radius;
    boolean overlay;

    void measure(int width,int height,float density,boolean wide,
                 int left,int top,int right,int bottom){
        int margin=Math.max(0,(width-3*height/2)/2);
        int minimum=Math.min(height/3,Math.round(112*density));
        edge=Math.min(width,Math.min(Math.max(minimum,margin),height/2));
        radius=edge*.395f;
        int inset=(int)(edge*.5f-radius*1.013f);
        int gap=Math.round(8*density);
        int dx=Math.round(Math.min(20*density,height*.05f));
        int dy=Math.round(16*density+Math.min(16*density,height*.04f));
        rightward=offset(dx,left,right,inset,gap,width-edge);
        upward=offset(dy,bottom,top,inset,gap,height-edge);
        overlay=wide || rightward+edge>margin;
    }

    private static int offset(int preferred,int near,int far,int inset,int gap,int room){
        int min=Math.max(0,near-inset+gap);
        int max=Math.min(room,room+inset-far-gap);
        return Math.max(0,Math.min(max,Math.max(preferred,min)));
    }
}
