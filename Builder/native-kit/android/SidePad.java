package org.sporecreatures.recomp;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;

/** Use the original left margin when available. In wide mode only gestures
 * beginning inside the pad belong to it, so the world remains touchable. */
final class SidePad extends View {
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    private float x,y;
    private float radius;
    private int pointer=-1;
    private boolean wide,overlay;
    private final PadPlacement placement=new PadPlacement();
    private int left,top,right,bottom;

    @Override protected void onAttachedToWindow(){
        super.onAttachedToWindow();
        requestApplyInsets();
    }

    @SuppressWarnings("deprecation")
    @Override public android.view.WindowInsets onApplyWindowInsets(android.view.WindowInsets insets){
        int l,t,r,b;
        if(android.os.Build.VERSION.SDK_INT>=30){
            var safe=insets.getInsetsIgnoringVisibility(android.view.WindowInsets.Type.systemBars()
                    |android.view.WindowInsets.Type.displayCutout()
                    |android.view.WindowInsets.Type.mandatorySystemGestures());
            l=safe.left;t=safe.top;r=safe.right;b=safe.bottom;
        }else{
            l=insets.getStableInsetLeft();t=insets.getStableInsetTop();
            r=insets.getStableInsetRight();b=insets.getStableInsetBottom();
            if(android.os.Build.VERSION.SDK_INT>=28&&insets.getDisplayCutout()!=null){
                var c=insets.getDisplayCutout();
                l=Math.max(l,c.getSafeInsetLeft());t=Math.max(t,c.getSafeInsetTop());
                r=Math.max(r,c.getSafeInsetRight());b=Math.max(b,c.getSafeInsetBottom());
            }
        }
        if(left!=l||top!=t||right!=r||bottom!=b){
            left=l;top=t;right=r;bottom=b;
            requestLayout();
        }
        return insets;
    }

    SidePad(Context context) {
        super(context);
        setContentDescription("Direction tactile");
        setVisibility(GONE);
    }

    void setOverlay(boolean enabled){
        wide=enabled;
        requestLayout();
    }

    @Override protected void onMeasure(int w,int h) {
        int width=MeasureSpec.getSize(w), height=MeasureSpec.getSize(h);
        placement.measure(width,height,getResources().getDisplayMetrics().density,wide,left,top,right,bottom);
        setMeasuredDimension(placement.edge,placement.edge);
        overlay=placement.overlay;
        radius=placement.radius;
        // Android applies the inverse view transform to MotionEvent as well.
        setTranslationX(placement.rightward);
        setTranslationY(-placement.upward);
    }

    @Override protected synchronized void onDraw(Canvas canvas) {
        float half=getWidth()/2f;
        if(overlay){
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0x600a202d);
            canvas.drawCircle(half,half,radius,paint);
        }
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Math.max(1,radius*.025f));
        paint.setColor(0x995e93a5);
        canvas.drawCircle(half,half,radius,paint);
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(overlay?0xc4b1dbe2:0xff9cc4d2);
        canvas.drawCircle(half+x*.68f*radius,half+y*.68f*radius,radius*.29f,paint);
    }

    synchronized void release(){
        pointer=-1;x=y=0;
        invalidate();
    }

    @Override public synchronized boolean onTouchEvent(MotionEvent e){
        if(radius<=0)return false;
        int a=e.getActionMasked();
        if(a==MotionEvent.ACTION_DOWN){
            float dx=e.getX()-getWidth()*.5f,dy=e.getY()-getHeight()*.5f;
            if(overlay && dx*dx+dy*dy>radius*radius)return false;
            pointer=e.getPointerId(0);
        }
        int i=e.findPointerIndex(pointer);
        if(i<0 || a==MotionEvent.ACTION_CANCEL || a==MotionEvent.ACTION_UP ||
                (a==MotionEvent.ACTION_POINTER_UP && e.getActionIndex()==i)){
            release();return true;
        }
        x=(e.getX(i)-getWidth()*.5f)/radius;
        y=(e.getY(i)-getHeight()*.5f)/radius;
        float scale=(float)Math.max(1,Math.sqrt(x*x+y*y));
        x/=scale;y/=scale;
        invalidate();return true;
    }

    synchronized void read(float[] axis) {
        // Neutral pitch from the stable gameplay capture (5.5, 0, 8.1 m/s²).
        double pitch=0.5965+y*.52,roll=x*.48;
        double tilt=Math.cos(roll);
        axis[0]=(float)(-Math.sin(pitch)*tilt);
        axis[1]=(float)-Math.sin(roll);
        axis[2]=(float)(-Math.cos(pitch)*tilt);
    }
}
