package org.sporecreatures.recomp;
import android.animation.ValueAnimator;
import android.app.ActivityManager;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.View;
import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.security.MessageDigest;
import java.util.Random;

final class LocalArt {
    static Bitmap[] load(File base,File cache)throws Exception {
        return new Bitmap[]{
        read(base,cache,"game/Data/ingametexpack2.dat",27969,7169,128,64,"23c1a5dd3a44be363ebf024661a20de0920d7a2dc8be096d5cc3f60d899e796d"),
        read(base,cache,"game/Data/ingametexpack2.dat",35138,13589,128,128,"387efb38fb877429cae9ba4c0cbb34e0e451407c0fa6fbb2ac35d21f97566b10"),
        read(base,cache,"game/Data/ingametexpack2.dat",75581,6418,128,64,"b1cd92b7a537f84f683abf603e76fed880d5c63d930cf03eb9e6ec2c6b064fd0"),
        read(base,cache,"game/Data/zone3texpack3.dat",436,14535,128,128,"08a6a602ff61f14a657c24acb26afe869f16133fddaf4ffe62f1a6ca7bc66926"),
        read(base,cache,"game/Data/zone3texpack3.dat",71974,9221,128,128,"26ee842a614a8313a483b355aecb53f8c62e6a3892a1b57ca62fe2db252030c8")
        };
    }
    static Bitmap read(File base,File cache,String name,int offset,int size,int w,int h,String hash)throws Exception{
        if(Thread.interrupted())throw new InterruptedException();
        byte[] b=new byte[size];
        try(RandomAccessFile f=new RandomAccessFile(new File(base,name),"r")){
            f.seek(offset);f.readFully(b);
        }
        byte[] digest=MessageDigest.getInstance("SHA-256").digest(b);
        for(int i=0;i<32;i++)if((digest[i]&255)!=Integer.parseInt(hash.substring(i*2,i*2+2),16))throw new IOException(name);
        if(w==0){
            Bitmap image=BitmapFactory.decodeByteArray(b,0,size);
            if(image==null)throw new IOException(name);
            return image;
        }
        File cached=new File(cache,"living1-"+hash);
        if(cached.length()==w*h*4+32){
            byte[] data=new byte[w*h*4],check=new byte[32];
            try(RandomAccessFile f=new RandomAccessFile(cached,"r")){
                f.readFully(check);f.readFully(data);
                if(MessageDigest.isEqual(check,MessageDigest.getInstance("SHA-256").digest(data))){
                    Bitmap result=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
                    result.copyPixelsFromBuffer(java.nio.ByteBuffer.wrap(data));return result;
                }
            }catch(IOException ignored){}
        }
        byte[] rgba=new byte[w*h*2];
        if(b.length==rgba.length)rgba=b;
        else{
            int pos=0;
            for(int j=12;j<b.length;){
                int n=b[j++]&255,v=b[j++]&255;
                if(n>0){java.util.Arrays.fill(rgba,pos,pos+n,(byte)v);pos+=n;}
                else{System.arraycopy(b,j,rgba,pos,v);pos+=v;j+=v;}
            }
            if(pos!=rgba.length)throw new IOException(name);
        }
        int[] pixels=new int[w*h];
        for(int j=0;j<pixels.length;j++){
            int v=(rgba[2*j]&255)|((rgba[2*j+1]&255)<<8);
            pixels[j]=((v&15)*17<<24)|((v>>12)*17<<16)|(((v>>8)&15)*17<<8)|((v>>4)&15)*17;
        }
        Bitmap result=Bitmap.createBitmap(pixels,w,h,Bitmap.Config.ARGB_8888);
        try{
            byte[] data=new byte[w*h*4];result.copyPixelsToBuffer(java.nio.ByteBuffer.wrap(data));
            File temp=File.createTempFile("living","part",cache);
            try(java.io.FileOutputStream stream=new java.io.FileOutputStream(temp)){
                stream.write(MessageDigest.getInstance("SHA-256").digest(data));stream.write(data);
            }
            if(!temp.renameTo(cached))temp.delete();
        }catch(IOException ignored){}
        return result;
    }
}
