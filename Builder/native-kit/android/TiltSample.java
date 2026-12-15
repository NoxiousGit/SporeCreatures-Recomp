package org.sporecreatures.recomp;

/** One coherent accelerometer sample in the portrait axes used by Core_AppMain. */
final class TiltSample {
    private long stamp;
    private float x, y, z;

    synchronized void clear() { stamp=0; }

    synchronized void offer(long time,int rotation,float a,float b,float c,float g) {
        if(time<=stamp || !Float.isFinite(a) || !Float.isFinite(b) || !Float.isFinite(c))return;
        a/=g;
        b/=g;
        // Display rotations 0, 90, 180 and 270. Android reports specific force
        // in natural device axes. UIAcceleration uses the opposite sign.
        switch(rotation) {
            case 0: x=-b;y=a;break;
            case 1: x=-a;y=-b;break;
            case 2: x=b;y=-a;break;
            case 3: x=a;y=b;break;
            default: return;
        }
        z=-c/g;
        stamp=time;
    }

    synchronized long read(float[] out) {
        if(stamp!=0){out[0]=x;out[1]=y;out[2]=z;}
        return stamp;
    }
}
