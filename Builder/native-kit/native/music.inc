/* AudioToolbox bridge for the nine bundled 22.05 kHz stereo PCM tracks.
 * The AOT BackgroundTrackMgr owns sequencing, looping, gain and refill logic.
 * Only the game thread calls guest code. The output worker copies at most
 * 256 frames under the lock, then releases it before any Android I/O. */
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#include <pthread.h>
static pthread_mutex_t mus_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t mus_ready = PTHREAD_COND_INITIALIZER;
static pthread_t mus_thread;
static int mus_spawned, mus_quit, mus_suspended;
static void music_suspend(int pause){
    pthread_mutex_lock(&mus_lock);mus_suspended=pause;
    pthread_cond_signal(&mus_ready);pthread_mutex_unlock(&mus_lock);
}
#define MUS_LOCK() pthread_mutex_lock(&mus_lock)
#define MUS_UNLOCK() pthread_mutex_unlock(&mus_lock)
#define MUS_WAKE() pthread_cond_signal(&mus_ready)
#else
static unsigned mus_host_phase;
#define MUS_LOCK() ((void)0)
#define MUS_UNLOCK() ((void)0)
#define MUS_WAKE() ((void)0)
#endif

enum { MUS_HZ=22050, MUS_QUEUE=0x71500001, MUS_FILE=0x71600000, MUS_SLOTS=8 };
typedef struct { FILE *file; uint32_t bytes; } MusFile;
typedef struct { uint32_t va, capacity; } MusBuffer;
typedef struct { const int16_t *samples; uint32_t frames, va; } MusPacket;
static MusFile mus_files[12];
static MusBuffer mus_buffers[MUS_SLOTS];
static uint32_t mus_category;
static struct {
    uint32_t refill, user, listener, listener_user, position;
    uint32_t queued, consumed, returned;
    int running, draining, notify;
    float gain;
    MusPacket packet[MUS_SLOTS];
} mus;

/* AudioQueueEnqueueBuffer transfers ownership until the completion callback.
 * Each packet points into the validated guest allocation, never an AAudio buffer. */
static unsigned mus_pull(int16_t *out, unsigned limit) {
    unsigned count=0;
    while(mus.running && mus.consumed!=mus.queued && count<limit) {
        const MusPacket *p=&mus.packet[mus.consumed%MUS_SLOTS];
        unsigned take=p->frames-mus.position;
        if(take>limit-count)take=limit-count;
        const int16_t *src=p->samples+mus.position*2;
        if(out)for(unsigned i=0;i<take*2;i++)out[count*2+i]=(int16_t)(src[i]*mus.gain);
        count+=take;
        mus.position+=take;
        if(mus.position==p->frames){mus.consumed++;mus.position=0;}
    }
    if(mus.draining && mus.consumed==mus.queued){
        mus.running=mus.draining=0;mus.notify=1;
    }
    return count;
}

static int mus_start_worker(void);
#include "effects.inc"
static unsigned audio_pull(int16_t *pcm,unsigned frames){
    return fx_mix(pcm,mus_pull(pcm,frames),frames);
}
#ifdef __ANDROID__
static void *mus_output(void *unused) {
    (void)unused;
    AAudioStream *stream=NULL;
    int16_t pcm[256*2];
    for(;;){
        MUS_LOCK();
        while(!mus_quit && (mus_suspended || (!playing && (!mus.running || mus.queued==mus.consumed)))){
            if(stream && (mus_suspended || !mus.running)){
                MUS_UNLOCK();
                AAudioStream_requestStop(stream);
                AAudioStream_close(stream);
                stream=NULL;
                MUS_LOCK();
            }else pthread_cond_wait(&mus_ready,&mus_lock);
        }
        if(mus_quit){MUS_UNLOCK();break;}
        MUS_UNLOCK();
        if(!stream){
            AAudioStreamBuilder *builder=NULL;
            aaudio_result_t rc=AAudio_createStreamBuilder(&builder);
            if(rc==AAUDIO_OK){
                AAudioStreamBuilder_setSampleRate(builder,MUS_HZ);
                AAudioStreamBuilder_setFormat(builder,AAUDIO_FORMAT_PCM_I16);
                AAudioStreamBuilder_setChannelCount(builder,2);
                AAudioStreamBuilder_setSharingMode(builder,AAUDIO_SHARING_MODE_SHARED);
                rc=AAudioStreamBuilder_openStream(builder,&stream);
                AAudioStreamBuilder_delete(builder);
            }
            if(rc==AAUDIO_OK)rc=AAudioStream_requestStart(stream);
            if(rc!=AAUDIO_OK){
                LOG("AAudio music unavailable %d",rc);
                if(stream){AAudioStream_close(stream);stream=NULL;}
                MUS_LOCK();fx_silence();mus.running=0;mus.notify=1;MUS_UNLOCK();
                continue;
            }
            LOG("AAudio music started %d Hz",AAudioStream_getSampleRate(stream));
        }
        MUS_LOCK();
        unsigned n=audio_pull(pcm,256);
        MUS_UNLOCK();
        for(unsigned offset=0;offset<n;){
            int written=AAudioStream_write(stream,pcm+2*offset,n-offset,100000000);
            if(written<=0){
                LOG("AAudio music interrupted %d",written);
                AAudioStream_close(stream);stream=NULL;
                if(written!=AAUDIO_ERROR_DISCONNECTED){
                    MUS_LOCK();fx_silence();mus.running=0;mus.notify=1;MUS_UNLOCK();
                }
                break;
            }
            offset+=(unsigned)written;
        }
    }
    if(stream){AAudioStream_requestStop(stream);AAudioStream_close(stream);}
    return NULL;
}
#endif

static int mus_start_worker(void){
#ifdef __ANDROID__
    if(!mus_spawned){
        if(pthread_create(&mus_thread,NULL,mus_output,NULL))return 0;
        mus_spawned=1;
    }
#endif
    return 1;
}
static void mus_dispose(void) {
    MUS_LOCK();
    memset(&mus,0,sizeof mus);
    MUS_WAKE();
    MUS_UNLOCK();
    for(unsigned i=0;i<MUS_SLOTS;i++)if(mus_buffers[i].va){
        recycle(mus_buffers[i].va);
        mus_buffers[i].va=0;
    }
}

static void music_end(void){
#ifdef __ANDROID__
    if(mus_spawned){
        MUS_LOCK();mus_quit=1;MUS_WAKE();MUS_UNLOCK();
        pthread_join(mus_thread,NULL);
        mus_spawned=mus_quit=0;
    }
#else
    mus_host_phase=0;
#endif
#ifdef __ANDROID__
    mus_suspended=0;
#endif
    fx_end();
    for(unsigned i=0;i<COUNT(mus_files);i++){
        if(mus_files[i].file)fclose(mus_files[i].file);
    }
    memset(mus_files,0,sizeof mus_files);
    memset(mus_buffers,0,sizeof mus_buffers);
    memset(&mus,0,sizeof mus);
    mus_category=0;
}

static void music_pump(void){
    /* AOT callbacks run at simulation boundaries, never on the audio thread. */
#ifndef __ANDROID__
    /* Use one clock for both buses, including the alternating half frame. */
    mus_host_phase+=MUS_HZ;
    unsigned pending=mus_host_phase/36;
    mus_host_phase%=36;
    while(pending){
        unsigned n=pending>256?256:pending;
        audio_pull(NULL,n);
        pending-=n;
    }
#endif
    if(!mus.refill)return;
    for(unsigned i=0;i<=MUS_SLOTS;i++){
        uint32_t cb=0,user=0,arg=0;
        MUS_LOCK();
        if(mus.notify){
            mus.notify=0;cb=mus.listener;user=mus.listener_user;arg=0x6171726e; /* aqrn */
        }else if(mus.running && !mus.draining && mus.returned!=mus.consumed){
            cb=mus.refill;user=mus.user;arg=mus.packet[mus.returned++%MUS_SLOTS].va;
        }
        MUS_UNLOCK();
        if(!cb)break;
        uint32_t saved[17];memcpy(saved,r,sizeof saved);
        unsigned char vfp[64];void *v=(unsigned char *)(r+17)+(END-BASE);
        memcpy(vfp,v,sizeof vfp);
        r[0]=user;r[1]=MUS_QUEUE;r[2]=arg;
        execute(cb);
        memcpy(r,saved,sizeof saved);memcpy(v,vfp,sizeof vfp);
    }
}

static MusBuffer *mus_buffer(uint32_t va){
    for(unsigned i=0;i<MUS_SLOTS;i++)if(mus_buffers[i].va==va)return &mus_buffers[i];
    return NULL;
}

static int mus_open(const char *path,uint32_t dst){
    if(strncmp(path,"/Game/Data/Music/",17))return -43;
    unsigned i=0;
    while(i<COUNT(mus_files) && mus_files[i].file)i++;
    if(i==COUNT(mus_files))return -42;
    FILE *fp=io_open(path,"rb");
    if(!fp)return -43;
    /* These WAVs all use a 16-byte fmt chunk immediately followed by data. */
    uint32_t hdr[11];
    if(fread(hdr,1,44,fp)!=44 || hdr[0]!=0x46464952 || hdr[2]!=0x45564157 ||
       hdr[3]!=0x20746d66 || hdr[4]!=16 || hdr[5]!=0x20001 || hdr[6]!=MUS_HZ ||
       hdr[7]!=MUS_HZ*4 || hdr[8]!=0x100004 || hdr[9]!=0x61746164 ||
       !hdr[10] || hdr[10]>6000000 || (hdr[10]&3) || hdr[1]!=hdr[10]+36){
        fclose(fp);return -50;
    }
    mus_files[i]=(MusFile){fp,hdr[10]};
    put(dst,MUS_FILE+i);
    LOG("Music %s %u PCM frames",path,hdr[10]/4);
    return 0;
}

static int mus_file(const char *s,uint32_t *x){
    uint32_t a=x[0],b=x[1],c=x[2],d=x[3];
    if(EQ(s,"_AudioFileOpenURL"))return b==1?mus_open(utf(a),d):-50;
    if(a-MUS_FILE>=COUNT(mus_files))return -50;
    MusFile *f=mus_files+(a-MUS_FILE);
    if(!f->file)return -50;
    if(EQ(s,"_AudioFileClose")){
        fclose(f->file);f->file=NULL;
    }else if(EQ(s,"_AudioFileGetPropertyInfo")){
        if(b!=0x6d676963 && b!=0x636d6170)return -50; /* no cookie or channel layout */
        put(c,0);if(d)put(d,0);
    }else if(EQ(s,"_AudioFileGetProperty")){
        uint32_t bytes=word(c);
        if(b==0x64666d74 && bytes>=40){ /* dfmt, AudioStreamBasicDescription */
            uint32_t format[10]={0,0,0x6c70636d,12,4,1,4,2,16,0};
            double rate=MUS_HZ;memcpy(format,&rate,sizeof rate);
            memcpy(writable(d,40),format,40);put(c,40);
        }else if((b==0x62636e74 || b==0x70636e74) && bytes>=8){
            put(d,b==0x62636e74?f->bytes:f->bytes/4);put(d+4,0);put(c,8);
        }else if(b==0x706b7562 && bytes>=4){put(d,4);put(c,4);}
        else return -50;
    }else if(EQ(s,"_AudioFileReadPackets")){
        uint32_t sp=x[13],first=word(sp),countp=word(sp+8),out=word(sp+12);
        if(word(sp+4) || first>f->bytes/4)return -50;
        uint32_t n=word(countp),available=f->bytes/4-first;
        if(n>available)n=available;
        MusBuffer *buffer=mus_buffer(out-32);
        if(!buffer || n>buffer->capacity/4)return -50;
        if(fseek(f->file,44+4*first,SEEK_SET) || fread(writable(out,n*4),4,n,f->file)!=n)return -39;
        put(countp,n);put(c,n*4);
        if(d)for(uint32_t i=0;i<n;i++){
            put(d+16*i,4*i);put(d+16*i+4,0);put(d+16*i+8,1);put(d+16*i+12,4);
        }
    }else return -50;
    return 0;
}

static int mus_queue(const char *s,uint32_t *x){
    uint32_t a=x[0],b=x[1],c=x[2],d=x[3];
    if(EQ(s,"_AudioQueueNewOutput")){
        if(!b || word(a+8)!=0x6c70636d || word(a+24)!=4)return -50;
        mus_dispose();
        mus.refill=b;mus.user=c;mus.gain=1;
        put(word(x[13]+8),MUS_QUEUE);
        return 0;
    }
    if(a!=MUS_QUEUE || !mus.refill)return -50;
    if(EQ(s,"_AudioQueueDispose"))mus_dispose();
    else if(EQ(s,"_AudioQueueAllocateBuffer")){
        MusBuffer *buf=mus_buffer(0);
        if(!buf || !b || b>6000000)return -50;
        uint32_t v=reserve(32+b);*buf=(MusBuffer){v,b};
        memset(writable(v,32),0,32);put(v,b);put(v+4,v+32);put(c,v);
    }else if(EQ(s,"_AudioQueueFreeBuffer")){
        MusBuffer *buf=mus_buffer(b);
        if(!buf||!b)return -50;
        int in_use=0;
        MUS_LOCK();
        for(uint32_t k=mus.returned;k!=mus.queued;k++)if(mus.packet[k%MUS_SLOTS].va==b)in_use=1;
        MUS_UNLOCK();
        if(in_use)return -50;
        recycle(b);buf->va=0;
    }else if(EQ(s,"_AudioQueueEnqueueBuffer")){
        MusBuffer *buf=mus_buffer(b);
        if(!buf||!b)return -50;
        uint32_t bytes=word(b+8);
        if(!bytes || (bytes&3) || bytes>buf->capacity || word(b+4)!=b+32)return -50;
        MusPacket packet={ptr(b+32,bytes),bytes/4,b};
        MUS_LOCK();
        int full=(mus.queued-mus.returned)>=MUS_SLOTS;
        if(!full){mus.packet[mus.queued++%MUS_SLOTS]=packet;MUS_WAKE();}
        MUS_UNLOCK();
        if(full)return -50;
    }else if(EQ(s,"_AudioQueueAddPropertyListener")&&b==0x6171726e){
        mus.listener=c;mus.listener_user=d;
    }else if(EQ(s,"_AudioQueueGetProperty")&&b==0x6171726e){
        MUS_LOCK();uint32_t playing=mus.running;MUS_UNLOCK();
        put(c,playing);put(d,4);
    }else if(EQ(s,"_AudioQueueSetParameter")&&b==1){
        MUS_LOCK();mus.gain=fminf(1,fmaxf(0,fl(c)));MUS_UNLOCK();
    }else if(EQ(s,"_AudioQueuePrime")){
        if(c)put(c,0);
    }else if(EQ(s,"_AudioQueueStart")){
        if(!mus_start_worker())return -50;
        MUS_LOCK();mus.running=mus.notify=1;mus.draining=0;MUS_WAKE();MUS_UNLOCK();
    }else if(EQ(s,"_AudioQueueStop")||EQ(s,"_AudioQueuePause")){
        int stop=EQ(s,"_AudioQueueStop");
        MUS_LOCK();
        if(stop && !b && mus.running && mus.consumed!=mus.queued)mus.draining=1;
        else{
            mus.running=mus.draining=0;mus.notify=1;
            if(stop){mus.position=0;mus.consumed=mus.returned=mus.queued;}
        }
        MUS_WAKE();MUS_UNLOCK();
    }else return -50;
    return 0;
}

static int music(const char *s,uint32_t *x){
    if(!strncmp(s,"_AudioFile",10))x[0]=mus_file(s,x);
    else if(!strncmp(s,"_AudioQueue",11))x[0]=mus_queue(s,x);
    else if(EQ(s,"_AudioSessionGetProperty")){
        uint32_t value=x[0]==0x63686f76?bits(1):x[0]==0x61636174?mus_category:0;
        put(x[1],4);put(x[2],value);x[0]=0;
    }else if(EQ(s,"_AudioSessionSetProperty")){
        if(x[0]==0x61636174 && x[1]==4)mus_category=word(x[2]);
        x[0]=0;
    }else return 0;
    return 1;
}
#undef MUS_LOCK
#undef MUS_UNLOCK
#undef MUS_WAKE
