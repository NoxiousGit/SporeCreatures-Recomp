package org.sporecreatures.recomp;

public final class PadTest {
    public static void main(String[] args){
        for(int w:new int[]{1620,1920,2340,2400,2560}){
            for(int notch:new int[]{0,72,108}){
                for(boolean wide:new boolean[]{false,true}){
                    PadPlacement p=new PadPlacement();
                    p.measure(w,1080,2.625f,wide,notch,36,0,63);
                    int old=Math.min(540,Math.max(294,(w-1620)/2));
                    float cx=p.rightward+p.edge/2f,cy=1080-p.upward-p.edge/2f;
                    if(p.radius!=old*.395f||cx-p.radius<notch||cy+p.radius>1080-63||
                       cx<=old*.5f||cy>=1080-42-old*.5f)throw new AssertionError("bounds");
                    for(float a:new float[]{0f,.5f,.99f,1.1f}){
                        float x=cx+a*p.radius-p.rightward;
                        float y=cy-a*p.radius-(1080-p.edge-p.upward);
                        if(Math.abs((x-p.edge*.5f)/p.radius-a)>.00001f||
                            Math.abs((y-p.edge*.5f)/p.radius+a)>.00001f)throw new AssertionError("local");
                    }
                    if(w==2340&&wide)System.out.println("notch="+notch+" centre="+cx+","+cy+" radius="+p.radius);
                }
            }
        }
        System.out.println("PASS 30 layouts and inverse transforms");
    }
}
