package org.sporecreatures.recomp;

import java.util.Arrays;

/** Offline inputs, with no sensors or Android API dependency. */
public final class VerifyTilt {
    private static final float G=9.80665f;
    private static void require(boolean ok) {
        if(!ok)throw new AssertionError();
    }
    public static void main(String[] args) {
        TiltSample s=new TiltSample();
        float[] out=new float[3];
        long stamp=0;
        for(float pitch:new float[]{0,.5965f,1.1f})
            for(float roll:new float[]{-.48f,0,.48f})
                for(int rotation=0;rotation<4;rotation++){
                    // Right and top components of specific force in screen space.
                    float right=(float)-Math.sin(roll);
                    float top=(float)(Math.sin(pitch)*Math.cos(roll));
                    float face=(float)(Math.cos(pitch)*Math.cos(roll));
                    float a=new float[]{right,top,-right,-top}[rotation];
                    float b=new float[]{top,-right,-top,right}[rotation];
                    s.offer(++stamp,rotation,a*G,b*G,face*G,G);
                    require(s.read(out)==stamp);
                    require(Math.abs(out[0]+top)<1e-6 && Math.abs(out[1]-right)<1e-6 &&
                            Math.abs(out[2]+face)<1e-6);
                }
        float[] expected=out.clone();
        s.offer(stamp-1,1,0,0,0,G);
        s.offer(stamp+1,1,Float.NaN,0,0,G);
        require(s.read(out)==stamp && Arrays.equals(out,expected));
        s.clear();
        require(s.read(out)==0);
        System.out.println("TiltSample: 36 poses, stale and invalid events, resume OK");
    }
}
