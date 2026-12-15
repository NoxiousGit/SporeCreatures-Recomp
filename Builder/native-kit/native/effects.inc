/* OpenAL subset used by SoundEngine_BindLoopingEffect. The guest sends
   AL_FORMAT_MONO16 at the music rate via alBufferDataStatic. Keep a snapshot
   until alDeleteBuffers so a level change cannot race the output thread. */
enum { FX_LIMIT=512, FX_BIND=0x70000100, FX_FIFO=8 };
typedef struct { int live; unsigned frames; int16_t *pcm; } FxBuffer;
/* A source has either a static buffer or a FIFO. The game queues an optional
   intro, a body and an optional release. A processed buffer stays queued
   until the guest retrieves its ID. */
typedef struct {
    int live,playing,loop;
    unsigned id,pos,count,current;
    float gain;
    uint16_t fifo[FX_FIFO];
} FxVoice;
static FxBuffer fxbuf[FX_LIMIT];
static FxVoice voices[FX_LIMIT];
static unsigned playing,fx_count,fx_error;
static float listener=1;
static void fx_end(void){
    for(unsigned i=1;i<FX_LIMIT;i++)free(fxbuf[i].pcm);
    memset(fxbuf,0,sizeof fxbuf);memset(voices,0,sizeof voices);
    listener=1;playing=fx_count=fx_error=0;
}
static void fx_error_once(unsigned code){if(!fx_error)fx_error=code;}
static void fx_stop(FxVoice *v){
    if(v->playing){v->playing=0;playing--;}
    v->current=v->count;
    v->pos=0;
}
static void fx_silence(void){
    for(unsigned i=1;i<FX_LIMIT;i++)fx_stop(&voices[i]);
}
static void fx_bind(void){
    unsigned id=r[0],n=r[3],rate=word(r[13]);
    if(id>=FX_LIMIT||!fxbuf[id].live||r[1]!=0x1101||rate!=MUS_HZ||!n||(n&1)||n>4194304)
        fail("AL buffer %u 0x%x %u %u",id,r[1],n,rate);
    const void *in=ptr(r[2],n);
    int16_t *data=malloc(n);if(!data)fail("AL allocation");
    memcpy(data,in,n);
    MUS_LOCK();
    int16_t *old=fxbuf[id].pcm;
    fxbuf[id]=(FxBuffer){1,n/2,data};
    MUS_UNLOCK();free(old);
}
static unsigned fx_mix(int16_t *out,unsigned frames,unsigned limit){
    if(!playing)return frames;
    int32_t mix[512]={0};
    for(unsigned i=1;i<FX_LIMIT;i++){
        FxVoice *v=&voices[i];
        if(!v->playing)continue;
        float gain=v->gain*listener;
        unsigned j=0;
        while(j<limit && v->playing){
            FxBuffer *b=&fxbuf[v->count?v->fifo[v->current]:v->id];
            if(!b->frames || v->pos>=b->frames){fx_stop(v);break;}
            unsigned n=b->frames-v->pos;
            if(n>limit-j)n=limit-j;
            if(out)for(unsigned k=0;k<n;k++)mix[j+k]+=(int)(b->pcm[v->pos+k]*gain);
            v->pos+=n;j+=n;
            if(v->pos==b->frames){
                v->pos=0;
                if(v->count && ++v->current<v->count)continue;
                if(v->loop)v->current=0;
                else fx_stop(v);
            }
        }
        if(j>frames){if(out)memset(out+2*frames,0,4*(j-frames));frames=j;}
    }
    if(out)for(unsigned j=0;j<2*frames;j++){
        int s=out[j]+mix[j/2];out[j]=s>32767?32767:s< -32768?-32768:s;
    }
    return frames;
}
static void fx_queue(FxVoice *v,unsigned count,uint32_t dest,int remove){
    if(!count)return;
    if(count>FX_FIFO){fx_error_once(0xa003);return;}
    /* Validate guest memory before locking. A failed mapping can longjmp. */
    uint32_t ids[FX_FIFO];
    void *memory=remove?writable(dest,count*4):ptr(dest,count*4);
    if(!remove)memcpy(ids,memory,count*4);
    MUS_LOCK();
    if(v->id)fx_error_once(0xa004);
    else if(remove){
        if(v->loop||count>v->current)fx_error_once(0xa003);
        else{
            for(unsigned i=0;i<count;i++)ids[i]=v->fifo[i];
            v->count-=count;v->current-=count;
            memmove(v->fifo,v->fifo+count,v->count*sizeof(*v->fifo));
            memcpy(memory,ids,count*4);
        }
    }else if(count>FX_FIFO-v->count)fx_error_once(0xa005);
    else{
        unsigned i=0;
        for(;i<count;i++)if(ids[i]>=FX_LIMIT||!fxbuf[ids[i]].frames)break;
        if(i!=count)fx_error_once(0xa001);
        else for(i=0;i<count;i++)v->fifo[v->count++]=(uint16_t)ids[i];
    }
    MUS_UNLOCK();
}
static float fx_gain(uint32_t x){return fminf(1,fmaxf(0,fl(x)));}
static void fx_service(const char *s){
    uint32_t a=r[0],b=r[1],c=r[2];r[0]=0;
    if(EQ(s,"_alcGetProcAddress")){if(EQ(str(b),"alBufferDataStatic"))r[0]=FX_BIND;return;}
    if(!strncmp(s,"_alc",4)){r[0]=1;return;}
    if(EQ(s,"_alGetError")){r[0]=fx_error;fx_error=0;return;}
    int gen=!strncmp(s,"_alGen",6);
    if(gen||!strncmp(s,"_alDelete",9)){
        if(a>=FX_LIMIT)fail("AL count");
        int buf=strstr(s,"Buffers")!=NULL;
        for(unsigned k=0;k<a;k++){
            unsigned i=gen?1:word(b+4*k);
            int16_t *retired=NULL;
            MUS_LOCK();
            if(gen)while(i<FX_LIMIT&&(buf?fxbuf[i].live:voices[i].live))i++;
            if(!i||i>=FX_LIMIT){MUS_UNLOCK();fail("AL object %u",i);}
            if(buf){
                retired=fxbuf[i].pcm;fxbuf[i]=(FxBuffer){.live=gen};
            }else{
                fx_stop(&voices[i]);voices[i]=(FxVoice){.live=gen,.gain=1};
            }
            MUS_UNLOCK();
            free(retired);
            if(gen)put(b+4*k,i);
        }
        return;
    }
    if(EQ(s,"_alListenerf")){
        MUS_LOCK();if(a==0x100a)listener=fx_gain(b);MUS_UNLOCK();return;
    }
    if(!a||a>=FX_LIMIT||!voices[a].live)return;
    FxVoice *v=voices+a;
    if(EQ(s,"_alSourceQueueBuffers")||EQ(s,"_alSourceUnqueueBuffers")){
        fx_queue(v,b,c,EQ(s,"_alSourceUnqueueBuffers"));return;
    }
    if(EQ(s,"_alGetSourcei")){
        MUS_LOCK();
        unsigned value=b==0x1010?(v->playing?0x1012:0x1014):b==0x1009?v->id:
            b==0x1015?(v->id?1:v->count):b==0x1016?(v->loop?0:v->current):
            b==0x1007?(unsigned)v->loop:0;
        MUS_UNLOCK();put(c,value);return;
    }
    if(EQ(s,"_alSourcePlay")&&!mus_start_worker())return;
    MUS_LOCK();
    if(EQ(s,"_alSourcei")){
        if(b==0x1009&&c<FX_LIMIT){fx_stop(v);v->count=v->current=0;v->id=c;}
        if(b==0x1007)v->loop=!!c;
    }else if(EQ(s,"_alSourcef")&&b==0x100a)v->gain=fx_gain(c);
    else if(EQ(s,"_alSourceStop"))fx_stop(v);
    else if(EQ(s,"_alSourcePlay")&&(v->count||fxbuf[v->id].frames)){
        if(!v->playing)playing++;
        v->playing=1;v->current=v->pos=0;MUS_WAKE();
        unsigned id=v->count?v->fifo[0]:v->id;
        if(++fx_count<=3)LOG("SFX %u %u mono frames gain=%.2f",id,fxbuf[id].frames,v->gain*listener);
    }
    MUS_UNLOCK();
}
