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

final class Stage extends BaseScene {
    static final class Animal { float lastX,lastY,saveX,saveY;
        int id=-1,side,kind,slot;
        long stamp;
        float vx,vy,goalY,turn,swing,heading,beat,home,phase;
        float facing,pace,arrive,x,y,dx,dy,size,lane,target,speed,v,step,pause,alert,think;
    }
    final Animal[] group=new Animal[5];
    android.graphics.Shader water;
    void water(){
        water=new android.graphics.RadialGradient(.5f,.5f,.50f,0x25209da6,0x00125583,android.graphics.Shader.TileMode.CLAMP);
    }

    void remember(){for(Animal a:group){a.lastX=a.x;a.lastY=a.y;}}
    void mix(float f){
        for(Animal a:group){
            a.saveX=a.x;a.saveY=a.y;
            if(a.id>=0)continue;
            a.x=a.lastX+f*(a.x-a.lastX);
            a.y=a.lastY+f*(a.y-a.lastY);
        }
    }
    void restore(){for(Animal a:group){a.x=a.saveX;a.y=a.saveY;}}
    void reset(){
        water();
        time=0;
        for(int k=0;k<5;k++){
            Animal a=group[k]=new Animal();
            a.kind=k==2&&avatar!=null?5:new int[]{1,4,0,2,3}[k];
            a.slot=k;a.x=w*new float[]{.13f,.79f,.43f,.31f,.87f}[k];
            a.home=new float[]{.186f,.75f,.515f,.29f,.84f}[k];
            a.lane=h*new float[]{.33f,.28f,.59f,.72f,.69f}[k];
            a.size=1.15f*Math.min(w*.131f,h*.447f)*(.75f+k*.062f);
            if(a.kind==5)a.size*=1.19f; a.y=a.lane;a.facing=a.side=k%2==0?1:-1;
            a.speed=w*new float[]{.109f,.177f,.055f,.065f,.081f}[k];
            a.goalY=a.lane;
            a.phase=range(0,6.28f);a.step=range(0,6);a.beat=range(0,6);
            a.side=a.x<w*.5f?1:-1;a.heading=a.side>0?0:180;
            a.target=a.x+a.side*.13f*w;a.think=range(1.2f,4.8f);
        }
    }
    void choose(Animal a){
        int k=a.slot;
        a.pause=time+range(.1f,k==2?2.85f:k==1?.48f:1.15f);
        a.think=a.pause+range(2.25f,k==1?3.62f:6.1f);
        float x=a.x/w,goal=a.home+range(-.21f,.21f);
        if(k==0)goal=rnd.nextFloat()<.32f?.89f:x>.29f?.072f:range(.32f,.59f);
        if(k==1)goal=x<.4f?range(.61f,.93f):range(.12f,.90f);
        if(k==2)goal=range(.25f,.686f);
        if(k==3&&rnd.nextFloat()<.38f)goal=group[2].x/w-.137f;
        if(k==4)goal=x<.72f?.927f:range(.42f,.796f);
        float r=a.size*.56f;
        // Sample the intended destination. Crowded bays invite an excursion.
        int nearby=0;float mean=0;
        for(Animal b:group)if(b!=a){
            float bx=b.x/w;mean+=bx;
            if(Math.abs(goal-bx)<.185f)nearby++;
        }
        if(nearby>1&&rnd.nextFloat()<.85f)
            goal=mean>2?range(.07f,.33f):range(.67f,.93f);
        a.target=limit(goal*w,r,w-r);
        a.goalY=limit(a.lane+h*range(-.19f,.19f),r,h-r);
    }
    void tick(float d,float tilt){
        for(Animal a:group){
            int k=a.slot;
            float beat=(k==1?7.9f:k==2?2.24f:k==0?5.1f:3.9f);
            a.beat+=d*beat*(1.05f+a.pace*.83f+(a.id>=0?.74f:0));
            a.step+=d*(1.61f+Math.abs(a.v)*11.7f/a.size);
            if(a.id>=0)continue;
            if(time>a.think||(time>a.pause+.62f&&Math.abs(a.target-a.x)<a.size*.17f))choose(a);
            float pull=limit((a.target-a.x)/(.124f*w),-1,1);
            float wanted=time<a.pause?0:pull*a.speed*(.9f+.17f*sin(a.beat*.42f));
            float y=a.goalY+h*(k==4?.091f:.062f)*sin(a.step*.74f+a.phase);
            float rx=0,ry=0;
            float centroid=(group[0].x+group[1].x+group[2].x+group[3].x+group[4].x)/5;
            float drift=(centroid/w-.5f);
            if(Math.abs(drift)>.10f)rx=-w*1.2f*(drift-Math.copySign(.10f,drift));
            for(Animal b:group)if(a!=b){
                float x=a.x-b.x,v=a.y-b.y;
                float distance=(float)Math.sqrt(x*x+v*v);
                float r=.515f*(a.size+b.size)*(b.id>=0?1.36f:1);
                if(distance>1.57f*r)continue;
                float force=limit(1.35f-distance/r,0,1)*r;
                rx+=force*3.1f*x/Math.max(1,distance);
                ry+=force*2.8f*v/Math.max(1,distance);
                if(Math.abs(v)<r*.68f&&wanted*x<0){
                    wanted*=limit((distance/r-.67f)*1.4f,.08f,1);
                    ry+=(a.lane<b.lane?-1:1)*force;
                }
                if(b.id>=0)a.alert=time+.32f;
            }
            int side=wanted>1?1:wanted<-1?-1:a.side;
            if(side!=a.side&&time>a.arrive){
                a.side=side;a.turn=time;a.arrive=time+(k==1?.46f:.78f);
                a.swing=a.y>h*.5f?-1:1;
                a.facing=a.heading;
            }
            float u=limit((time-a.turn)/Math.max(.001f,a.arrive-a.turn),0,1);
            if(a.arrive>0&&u<1){
                float start=a.side==1?180:0;
                float arc=180*u*u*(3-2*u);
                a.heading=start-a.side*a.swing*arc;
                y+=a.swing*h*.15f*sin(u*3.14159f);
                wanted*=u;
            }else a.heading=a.side>0?0:180;
            a.v+=(wanted-a.v)*d*(k==1?5.88f:3.8f);
            a.pace+=(Math.abs(a.v)/a.speed-a.pace)*d*6;
            a.vx+=(a.v+rx-a.vx)*d*8;
            a.vy+=((y-a.y)*2.6f+ry-a.vy)*d*7;
            float r=a.size*.57f;
            a.x=limit(a.x+a.vx*d,r,w-r);a.y=limit(a.y+a.vy*d,r,h-r);
        }
        // Resolve remaining contact after steering. Never move a captured pointer.
        for(int i=0;i<5;i++)for(int j=i+1;j<5;j++){
            Animal a=group[i],b=group[j];
            float x=b.x-a.x,y=b.y-a.y,r=(a.size+b.size)*.501f;
            if(Math.abs(x)>r||Math.abs(y)>r)continue;
            float dist=Math.max(.001f,(float)Math.sqrt(x*x+y*y));
            if(dist>=r)continue;
            float q=(r-dist)/dist;
            float m=a.id>=0?0:b.id>=0?1:.5f;
            if(a.id<0){a.x=limit(a.x-x*m*q,a.size*.54f,w-a.size*.54f);a.y=limit(a.y-y*m*q,a.size*.54f,h-a.size*.54f);}
            if(b.id<0){b.x=limit(b.x+x*(1-m)*q,b.size*.54f,w-b.size*.54f);b.y=limit(b.y+y*(1-m)*q,b.size*.54f,h-b.size*.54f);}
        }
    }
    void draw(Canvas c){
        p.setShader(water);p.setAlpha(255);c.save();c.scale(w,h);c.drawRect(0,0,1,1,p);c.restore();p.setShader(null);
        for(int k=0;k<(lite?6:19);k++){
            float t=time*(.057f+.012f*(k%5))+k*.382f;
            float x=w*(.034f+.93f*((k*37)%23)/23f)+sin(t*5)*h*.055f;
            float z=(1-t%1)*h,r=h*(.005f+k%4*.0037f);
            if(k%3==0){
                p.setColor(0x4578d9e3);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(.0055f*h);
                c.drawCircle(x,z,r,p);p.setStyle(Paint.Style.FILL);oval(c,x-.37f*r,z-.46f*r,.27f*r,.27f*r,0x80c4f5fc);
            }else oval(c,x,z,r*.61f,r*.61f,0x4167dbe7);
        }
        for(Animal a:group){
            float f=sin(a.step),r=a.size*(a.slot==4?1+.093f*sin(a.step*.47f):1),flutter=sin(a.beat);
            float hop=a.id>=0?0:Math.max(0,sin(Math.PI*limit((a.alert-time)/.45f,0,1)))*r*.19f;
            float lift=a.kind==1?(.04f+sin(time*3)*.028f)*r:0;
            oval(c,a.x,a.y+r*.36f,r*.39f,r*.064f,0x50041221);
            c.save();c.translate(a.x,a.y-hop-lift-r*.046f*a.pace*Math.abs(f));
            c.rotate(a.heading+(a.id>=0?7*flutter:f*(time<a.pause?4:6)+a.side*limit(a.vy/h*28,-11,11)));
            float scale=r*(a.id>=0?1.075f:1);
            c.scale(scale,scale*(1+.024f*sin(a.beat*.647f)));
            switch(a.kind){
            case 5:player(c,f,a.step);break;
            case 0:
                c.translate(0,.09f);c.rotate(-8+f*4);part(c,0,0,0,63,62,0,0,.015f);
                c.rotate(7*flutter);part(c,0,66,1,26,61,.392f,.12f,.006f);break;
            case 1:
                for(int j=-1;j<=1;j+=2){
                    c.save();c.scale(1,j*(.8f+.37f*flutter));c.rotate(15*flutter);
                    part(c,1,12,1,102,57,-.14f,.27f,.009f);c.restore();
                }
                part(c,1,7,64,51,56,0,0,.011f);
                part(c,1,66,62,55,61,.29f,0,.009f);break;
            case 2:
                for(int j=-1;j<=1;j+=2)for(int l=-1;l<=1;l+=2){
                    c.save();c.translate(.20f*j,.10f*l);c.scale(j,1);
                    c.rotate(33+23*l*j*flutter);part(c,2,96,0,32,46,.105f,.13f,.008f);c.restore();
                }
                part(c,2,0,0,61,64,0,0,.012f);break;
            case 3:
                c.scale(-1,1);
                for(int j=-1;j<=1;j+=2){
                    c.save();c.translate(.15f*j,.18f);c.rotate(29*flutter*j);c.translate(.049f*f*j,-.05f*Math.max(0,j*cos(a.step)));
                    part(c,3,67,0,40,48,0,.08f,.006f);c.restore();
                }
                part(c,3,2,53,124,72,0,0,.0081f);
                c.rotate(6*f);part(c,3,2,1,60,19,.17f,-.218f,.007f);break;
            default:
                for(int j=0;j<3;j++)part(c,4,32,15,23,26,-.40f+j*.20f+.037f*cos(a.step+j*2),.27f+.06f*sin(a.beat+j*2),.008f);
                part(c,4,0,67,108,51,0,0,.009f);
                part(c,4,107,8,21,39,.45f,-.03f+f*.035f,.007f);break;
            }
            c.restore();
        }
    }
    boolean down(int id,float x,float y,long ms){
        for(int i=4;i>=0;i--){
            Animal a=group[i];
            if(a.id<0&&Math.hypot(a.x-x,a.y-y)<a.size*.66f){
                a.id=id;a.dx=a.x-x;a.dy=a.y-y;a.v=a.vx=a.vy=0;a.stamp=ms;return true;
            }
        }
        return false;
    }
    void drag(int id,float x,float y,long ms,boolean up){
        for(Animal a:group)if(a.id==id){
            float r=a.size*.57f;
            float nx=limit(x+a.dx,r,w-r),ny=limit(y+a.dy,r,h-r);
            if(ms>a.stamp&&(!up||ms-a.stamp>58)){
                float inv=1000f/Math.max(8,ms-a.stamp);
                a.vx=.36f*a.vx+.64f*limit((nx-a.x)*inv,-w*.68f,w*.68f);
                a.vy=.36f*a.vy+.64f*limit((ny-a.y)*inv,-h*1.2f,h*1.2f);
            }
            a.stamp=ms;a.x=nx;a.y=ny;
            if(up){a.id=-1;a.alert=time+.45f;a.pause=time+.46f;a.goalY=a.y;a.think=time+.54f;}
        }
    }
    boolean held(){for(Animal a:group)if(a!=null&&a.id>=0)return true;return false;}
    void release(){for(Animal a:group)if(a!=null)a.id=-1;}
    // v54. The application still owns all save writes. No restore, migration or repair.
    static final class Genome {
        static final int LENGTH=0xa8c38,STRIDE=0x8700;
        final float[] axes=new float[6];
        final int[] parts=new int[48],paired=new int[48];
        int primary,secondary,pattern,style;
        byte[] mask;
        static int le(byte[] a,int o){
            return (a[o]&255)|((a[o+1]&255)<<8)|((a[o+2]&255)<<16)|(a[o+3]<<24);
        }
        static float value(byte[] b,int i)throws IOException{
            float v=Float.intBitsToFloat(le(b,i));
            if(!Float.isFinite(v)||Math.abs(v)>5)throw new IOException("body");
            return v;
        }
        static int rgb(byte[] b,int p)throws IOException{
            int c=255;
            for(int j=0;j<3;j++){
                float q=value(b,p+j*4);
                if(q<0||q>1)throw new IOException("color");
                c=(c<<8)|Math.round(255*q);
            }
            return c;
        }
        static byte[] slice(File f,int offset,int n,String hex)throws Exception{
            byte[] b=new byte[n];
            try(RandomAccessFile s=new RandomAccessFile(f,"r")){s.seek(offset);s.readFully(b);}
            byte[] d=MessageDigest.getInstance("SHA-256").digest(b);
            for(int i=0;i<32;i++)if((d[i]&255)!=Integer.parseInt(hex.substring(i*2,i*2+2),16))throw new IOException("digest");
            return b;
        }
        static byte[] readBody(File file)throws IOException{
            long stamp=file.lastModified();
            byte[] buf=new byte[8192], body=new byte[0x334];
            try(RandomAccessFile f=new RandomAccessFile(file,"r")){
                if(f.length()!=LENGTH)return null;
                int sum=0, start=0;
                for(int pos=0;pos<LENGTH-4;pos+=buf.length){
                    int n=Math.min(buf.length,LENGTH-4-pos);
                    f.readFully(buf,0,n);
                    if(pos==0){
                        int selected=le(buf,20)&65535,count=le(buf,20)>>>16;
                        if(le(buf,0)!=54||selected>=count||count>20)return null;
                        start=24+STRIDE*selected;
                    }
                    int a=Math.max(pos,start),z=Math.min(pos+n,start+body.length);
                    if(a<z)System.arraycopy(buf,a-pos,body,a-start,z-a);
                    for(int i=0;i<n;i+=2)sum+=255+4*(buf[i]&255)+(buf[i+1]&255);
                }
                f.readFully(buf,0,4);
                if(sum!=le(buf,0)||stamp!=file.lastModified()||f.length()!=LENGTH)return null;
            }
            return body;
        }
        static Genome read(File base)throws Exception{
            File file=new File(base,"saves/gameinfo.dat");
            if(!file.isFile()||file.length()!=LENGTH)return null;
            // Check every original byte in order. Only retain the selected morphology.
            byte[] b=readBody(file);
            if(b==null)return null;
            int o=0;
            Genome g=new Genome();
            g.style=b[o+0x330]&255;g.pattern=b[o+196]&255;
            int a=b[o+197]&255,h=b[o+198]&255;
            if(g.style>=12||a>=20||h>=20||g.pattern>=20||((le(b,o)&65535)==0))return null;
            byte[] table=slice(new File(base,"game/Spore2"),0xfe53c,1312,"23608387c01bd915049b005db8e8de294826f435f2b4430c55581dd423f18693");
            g.primary=rgb(table,16*a);g.secondary=rgb(table,320+16*h);
            for(int j=0;j<6;j++){
                float t=value(b,o+172+4*j);
                if(t<0||t>1)return null;
                int k=640+56*g.style+8*j;
                g.axes[j]=(1-t)*value(table,k)+t*value(table,k+4);
            }
            for(int i=0;i<48;i++){
                int q=o+0xf0+i*12;
                g.parts[i]=le(b,q);g.paired[i]=le(b,q+4);
                if(((g.parts[i]|g.paired[i])&~0x7fffff)!=0)return null;
            }
            int[] offsets={518978,527170,534166,542358,550550,558742,566934,575126,583318,589284,597476,605668,613860,622052,628018,636210,642590,650782,658974,664204},sizes={8192,6996,8192,8192,8192,8192,8192,8192,5966,8192,8192,8192,8192,5966,8192,6380,8192,8192,5230,8192};
            String[] hashes={"161742a853de00a4b4fc8a4478a5bd753afc9ebb1c2ba93ed12d772cc48d155f","67963990471f56779e980d553b22b535833004361cab27b82c751c040eacafe0","67d5e326f5a18bcae01470da7e7201fb5a2bb5040e95731f037f3ececc6a504e","51d136f9d9d8f7a89ce9f727c2038b36c202e416887de8601d33018311ff4522","896979b72ea08c5d6dea32a3070cabe46ebea8f97265efeed2ff468223cc5d62","f44ee2c568e0639c879c415b4818f21f32270d94708fab42d2f209beb2426690","8e1f2fa994f35df1a9e17782fc23aa0202018b8f379d0c11f8327cc7f963400d","4895349f1ffffb3c3850e59c40b163b4d25acb80aa4143ef4a897ce6bfb2a622","148664ff5b2e34003771ab575dd9f26be5f1dc21ea899d30a0134725e435b198","4ac67603f90b106082c728c1fc124d32929e7c5adf0a6f00e9a3e152a550ad17","ea922a7c29f2bc5d95795dd227fa234a9ea520b0508ac83cbbfb012be35628ed","dfa6f89373ad54c765896dd2da61529cfa140bd98680bd6f1dd320a1f525e4b8","4895349f1ffffb3c3850e59c40b163b4d25acb80aa4143ef4a897ce6bfb2a622","148664ff5b2e34003771ab575dd9f26be5f1dc21ea899d30a0134725e435b198","9e1b6dfa51e508430023af1599f9317e9d7a4a9f778c062bb733b13064edaa1d","92215d6211b77431e129bf949adfde911e8b8aa262026ea417538df6bb5af236","8e1f2fa994f35df1a9e17782fc23aa0202018b8f379d0c11f8327cc7f963400d","9ba251d6e87b333f7142bf92286ac6cf70c42df5f8ff62b43c26f835e4f5914e","b21b27c5760a654f55310ed318cf58662ac7b0a86933fafb4c4bce89bb719166","35d1aa0d0f6b68ea32d9bc58de1ef4e0fe65d2fe910bd0e50e61f704de70ca68"};
            int index=g.pattern;
            byte[] raw=slice(new File(base,"game/Data/editortexpack2.dat"),offsets[index],sizes[index],hashes[index]);
            if(raw.length==8192)g.mask=raw;
            else{
                g.mask=new byte[8192];int pos=0;
                for(int i=12;i<raw.length;){
                    int n=raw[i++]&255,v=raw[i++]&255;
                    if(n==0){System.arraycopy(raw,i,g.mask,pos,v);i+=v;pos+=v;}
                    else{java.util.Arrays.fill(g.mask,pos,pos+n,(byte)v);pos+=n;}
                }
                if(pos!=8192)return null;
            }
            return g;
        }
    }
    Genome avatar;
    Bitmap skin;
    void prepare(File base,File cache){
        try{
            Genome g=Genome.read(base);
            if(g==null)return;
            int[] rgb=new int[4096];
            for(int i=0;i<4096;i++){
                int a=g.mask[i*2+1]&255,v=255;
                for(int shift=16;shift>=0;shift-=8)
                    v=(v<<8)|((((g.primary>>shift)&255)*(255-a)+((g.secondary>>shift)&255)*a)/255);
                rgb[i]=v;
            }
            skin=Bitmap.createBitmap(rgb,64,64,Bitmap.Config.ARGB_8888);g.mask=null;avatar=g;
        }catch(Exception ignored){avatar=null;}
    }
    final android.graphics.Path silhouette=new android.graphics.Path();
    void player(Canvas c,float f,float phase){
        Genome g=avatar;
        float[] axes=g.axes;
        // Project the three body sections and the 16 angular sockets of each ring.
        for(int pass=0;pass<2;pass++){
            if(pass==1){
                silhouette.rewind();
                for(int ring=0;ring<3;ring++){
                    float x=.245f*(1-ring),y=-.028f+axes[3+ring]*.052f;
                    float rx=limit(axes[ring]*.195f,.166f,.255f),ry=rx*(ring==0?1.08f:1);
                    silhouette.addOval(x-rx,y-ry,x+rx,y+ry,android.graphics.Path.Direction.CW);
                }
                p.setColor(0xff15283b);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(.035f);
                c.drawPath(silhouette,p);p.setStyle(Paint.Style.FILL);
                c.save();c.clipPath(silhouette);
                dst.set(-.53f,-.35f,.53f,.35f);p.setColor(-1);c.drawBitmap(skin,null,dst,p);
                oval(c,0,-.20f,.42f,.11f,0x37ffffff);
                oval(c,0,.22f,.62f,.12f,0x33001836);c.restore();
            }
            for(int i=0;i<48;i++){
                int ring=i/16,slot=i%16;
                int bits=g.parts[i],mirror=g.paired[i];
                if(bits==0)continue;
                float theta=slot*.39269908f;
                // Rear sockets fan along the tangent of the last body ring.
                // Project each saved eye on the visible side of the head.
                if(pass==0)for(int flag=11;flag<=13;flag++){
                    if((bits&(1<<flag))==0)continue;
                    float a=(slot-8)*.365f+.072f*sin(phase+slot*.42f);
                    float ox=(1-ring)*.245f,oy=axes[ring+3]*.046f;
                    float len=.29f+.018f*(flag-11);
                    float tx=ox-len*cos(a),ty=oy+len*sin(a);
                    float mx=ox-.20f*cos(a*.88f),my=oy+.19f*sin(a*.88f)+.015f*sin(phase);
                    line(c,ox,oy,mx,my,.041f,0xff213349);
                    line(c,mx,my,tx,ty,.031f,0xff213349);
                    line(c,ox,oy,mx,my,.026f,g.secondary);
                    line(c,mx,my,tx,ty,.019f,g.secondary);
                    oval(c,tx,ty,.018f,.018f,g.secondary);
                }
                if(pass==1&&(bits&1024)!=0){
                    float ex=(1-ring)*.245f+sin(theta)*.157f;
                    float ey=axes[ring+3]*.046f-.026f+cos(theta)*.263f;
                    oval(c,ex,ey,.068f,.070f,0xff142237);
                    oval(c,ex,ey-.004f,.055f,.056f,0xfffffbdf);
                    oval(c,ex+.018f,ey+.005f*f,.032f,.035f,0xff232449);
                    oval(c,ex+.026f,ey-.015f,.009f,.010f,-1);
                }
                bits&=~(15<<10);
                if(bits==0)continue;
                if((cos(theta)<0?0:1)!=pass&&mirror==0)continue;
                float x=(1-ring)*.245f+(slot-7.5f)*.008f,y=axes[ring+3]*.052f;
                for(int bit=0;bit<23;bit++)if((bits&(1<<bit))!=0){
                    float sign=pass==0?-1:1;
                    float bend=sin(phase+ring*2.15f+slot*.36f)*sign;
                    if(bit<10){
                        boolean leg=bit<5;float len=.25f+.022f*(bit%5);
                        float ex=x+sign*.09f+.052f*bend,ey=y+(leg?len:-.23f)+.025f*bend;
                        float mid=x+sign*(leg?.05f:.20f),knee=y+(leg?.2f:-.04f);
                        int shade=pass==0?0xff284051:g.primary;
                        line(c,x,y,mid,knee,.076f,shade);line(c,mid,knee,ex,ey,.058f,shade);
                        oval(c,ex+.023f,ey,.061f,.044f,g.secondary);
                    }else{
                        float dx=.18f*sign,dy=-.22f;
                        line(c,x,y,x+dx,y+dy,.057f,g.primary);
                        float r=.039f+.009f*(bit%4);
                        oval(c,x+dx,y+dy,r*1.28f,r,g.secondary);
                    }
                }
            }
        }
    }

}