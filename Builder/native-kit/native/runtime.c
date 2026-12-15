#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <time.h>
#ifdef __ANDROID__
#include <jni.h>
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"SporeAOT",__VA_ARGS__)
#else
#define LOG(...) do{fprintf(stderr,__VA_ARGS__);fprintf(stderr,"\n");}while(0)
#endif
#include "map.h"
#include "objc.h"
#define COUNT(x) (sizeof(x)/sizeof(*(x)))
#define EQ(a,b) (strcmp((a),(b))==0)
enum { BASE=0xed000, END=0x4000000, SENTINEL=0x70000000 };
unsigned char guest_ro0[BASE-4096];
static uint32_t *r,heap,steps,stage,callback,receiver,selector,window,screen,app,pool,ticks;
static const char *gameDir,*saveDir;
static const char *gameLanguage="en";
static const char *supported_language(const char *code){
    static const char *const languages[]={"en","fr","de","es","it","ja"};
    if(code)for(unsigned i=0;i<COUNT(languages);++i)
        if(EQ(code,languages[i]))return languages[i];
    return "en";
}
static char result[512];
static jmp_buf trap;
static _Noreturn void fail(const char *fmt,...) {
    va_list ap;va_start(ap,fmt);vsnprintf(result,sizeof result,fmt,ap);va_end(ap);
    LOG("%s [init=%u pc=%x lr=%x sp=%x r0=%x r1=%x r2=%x r3=%x]",result,stage,r[15],r[14],r[13],r[0],r[1],r[2],r[3]);
    longjmp(trap,1);
}
void guest_memory_fault(uint32_t pc,uint32_t addr,uint32_t n){fail("RAM %x/%u at %x",addr,n,pc);}
static void *writable(uint32_t v,size_t n){
    if(v<BASE||v>=END||n>END-v)fail("Write %x/%zu",v,n);
    return (unsigned char*)(r+17)+(v-BASE);
}
static void *ptr(uint32_t v,size_t n){
    if(v>=4096&&v<BASE&&n<=BASE-v)return guest_ro0+v-4096;
    return writable(v,n);
}
static uint32_t word(uint32_t v){uint32_t x;memcpy(&x,ptr(v,4),4);return x;}
static void put(uint32_t v,uint32_t x){memcpy(writable(v,4),&x,4);}
static float fl(uint32_t x){float f;memcpy(&f,&x,4);return f;}
static uint32_t bits(float x){uint32_t a;memcpy(&a,&x,4);return a;}
static double dbl(uint32_t *x){double d;memcpy(&d,x,8);return d;}
static void retD(double d){memcpy(r,&d,8);}
static uint32_t alloc(uint32_t n){
    if(n>END-0x400000-heap)fail("Heap %x + %x",heap,n);
    uint32_t v=heap;heap+=((n?n:1)+15)&~15u;return v;
}
#include "heap.inc"
static const char *str(uint32_t v){
    if(!v)return "";
    const char *s=ptr(v,1);size_t n=(v<BASE?BASE:END)-v;
    if(!memchr(s,0,n>65536?65536:n))fail("Unterminated %x",v);
    return s;
}
static uint32_t string(const char *s){size_t n=strlen(s)+1;uint32_t v=alloc(n);memcpy(writable(v,n),s,n);return v;}
#include "gl.inc"
#include "files.inc"
static void jump(uint32_t target){r[15]=target&~1u;r[16]=(r[16]&~32u)|((target&1)<<5);}
static void execute(uint32_t entry);
typedef struct {char name[112];uint32_t addr;} Symbol;
static Symbol symbols[512];
static int nsyms;
static uint32_t sym(const char *name){
    for(int i=0;i<nsyms;i++)if(EQ(symbols[i].name,name))return symbols[i].addr;
    if(nsyms>=512||strlen(name)>=112)fail("Bad symbol %.80s",name);
    Symbol *s=symbols+nsyms++;strcpy(s->name,name);return s->addr=alloc(32);
}
static const ObjClass *cls(uint32_t a){
    for(unsigned i=0;i<OBJC_CLASS_COUNT;i++)if(objc_classes[i].addr==a)return &objc_classes[i];
    return NULL;
}
static uint32_t klass(const char *s){
    for(unsigned i=0;i<OBJC_CLASS_COUNT;i++)if(EQ(objc_classes[i].name,s))return objc_classes[i].addr;
    char key[112];snprintf(key,sizeof key,"_OBJC_CLASS_$_%s",s);return sym(key);
}
static const char *cname(uint32_t a){
    const ObjClass *k=cls(a);if(k)return k->name;
    for(int i=0;i<nsyms;i++)if(symbols[i].addr==a&&strncmp(symbols[i].name,"_OBJC_CLASS_$_",14)==0)return symbols[i].name+14;
    return NULL;
}
static uint32_t obj(uint32_t c){
    const ObjClass *k=cls(c);uint32_t self=alloc(k&&k->size>128?k->size:128);put(self,c);return self;
}
static uint32_t ns(const char *s){uint32_t v=obj(klass("NSString"));put(v+8,string(s));put(v+12,(uint32_t)strlen(s));return v;}
static const char *utf(uint32_t v){return v?str(word(v+8)):"";}
static uint32_t method(uint32_t c,const char *sel,int isclass){
    for(const ObjClass *k=cls(c);k;k=cls(k->super_addr)){
        for(unsigned i=0;i<OBJC_METHOD_COUNT;i++){
            const ObjMethod *m=objc_methods+i;
            if(m->is_class==isclass&&EQ(m->owner,k->name)&&EQ(m->sel,sel))return m->imp;
        }
    }
    return 0;
}
static uint32_t layer,context,accel,movie;
#include "format.inc"
static uint32_t finger,touches,event,actions[4];
static float tx,ty,oldx,oldy,gravity[3];
static uint32_t sample,accel_selector;
static int msg(int super,int stret){
    uint32_t *a=r+stret,self=a[0],c=0,arg=a[2];const char *s=str(a[1]);
    if(super){c=word(self+4);self=a[0]=word(self);const ObjClass *k=cls(c);if(k)c=klass(k->super_name);}
    if(!self){r[0]=0;return 0;}
    int isclass=cname(self)!=NULL;
    if(!super)c=isclass?self:word(self);
    const char *name=cname(c);
    if(!name)name=c==sym("___CFConstantStringClassReference")?"NSString":"?";
#ifndef __ANDROID__
    if(ticks<1)LOG("msg %x %x %s %s (%x)",r[14],self,name,s,arg);
#endif
    // No device identifier, commerce, ad view or telemetry queue offline.
    if(isclass&&(EQ(name,"DMGController")||EQ(name,"EAMTX_Controller"))&&EQ(s,"alloc")){r[0]=0;return 0;}
    uint32_t imp=method(c,s,isclass);
    if(imp){jump(imp);return 1;}
#define S(x) EQ(s,x)
    if(stret){
        if(S("locationInView:")||S("previousLocationInView:")){
            put(r[0],bits(S("locationInView:")?tx:oldx));put(r[0]+4,bits(S("locationInView:")?ty:oldy));
        }else if(S("bounds")||S("frame")||S("applicationFrame")){
            put(r[0],0);put(r[0]+4,0);put(r[0]+8,bits(320));put(r[0]+12,bits(480));
        }else fail("stret %s %s",name,s);
    }else if(S("alloc")||S("new")||S("allocWithZone:"))r[0]=obj(self);
    else if(S("class"))r[0]=c;
    else if(S("init")||S("initWithFrame:")||S("initWithAPI:")||S("retain")||S("autorelease")||S("copy")||S("initWithNibName:bundle:"))r[0]=self;
    else if(S("sharedApplication"))r[0]=app;
    else if(S("mainScreen"))r[0]=screen;
    else if(S("scale")||S("contentScaleFactor"))r[0]=bits(1);
    else if(S("view"))r[0]=word(self+4);
    else if(S("setView:"))put(self+4,arg);
    else if(S("objectForKey:")||S("arrayForKey:")||S("preferredLanguages")){
        if(S("preferredLanguages")||EQ(utf(arg),"AppleLanguages")){
            LOG("AppleLanguages=%s lr=%x",gameLanguage,r[14]);
            r[0]=obj(klass("NSArray"));put(r[0]+4,ns(gameLanguage));
        }
        else r[0]=0;
    }else if(S("languageCode"))r[0]=ns(gameLanguage);
    else if(S("lowercaseString")||S("uppercaseString"))r[0]=self;
    else if(S("hasPrefix:"))r[0]=strncmp(utf(self),utf(arg),strlen(utf(arg)))==0;
    else if(S("substringToIndex:")){if(arg>strlen(utf(self)))fail("Substring");r[0]=ns(utf(self));*(char*)writable(word(r[0]+8)+arg,1)=0;put(r[0]+12,arg);}
    else if(S("compare:")||S("caseInsensitiveCompare:")){int cmp=strcmp(utf(self),utf(arg));r[0]=(cmp>0)-(cmp<0);}
    else if(S("lastPathComponent")||S("pathExtension")||S("stringByDeletingLastPathComponent")||S("stringByDeletingPathExtension")){
        const char *p=utf(self),*q=strrchr(p,S("lastPathComponent")||S("stringByDeletingLastPathComponent")?'/':'.');
        if(S("lastPathComponent")||S("pathExtension"))r[0]=ns(q?q+1:(S("lastPathComponent")?p:""));
        else{r[0]=ns(p);if(q){*(char*)writable(word(r[0]+8)+(q-p),1)=0;put(r[0]+12,q-p);}}
    }else if(S("pathForResource:ofType:")||S("pathForResource:ofType:inDirectory:")){
        char path[1024];const char *dir=S("pathForResource:ofType:")?"":utf(word(r[13]));
        snprintf(path,sizeof path,"/Game/%s%s%s%s%s",dir,*dir?"/":"",utf(arg),a[3]?".":"",utf(a[3]));FILE *check=io_open(path,"rb");r[0]=check?ns(path):0;if(check)fclose(check);
    }else if(S("fileURLWithPath:")||S("initFileURLWithPath:")||S("URLWithString:"))r[0]=arg;
    else if(S("initWithContentURL:")){LOG("Movie %s",utf(arg));r[0]=self;}
    else if(S("addObserver:selector:name:object:")){if(EQ(str(a[3]),"NotifyVideoEnd:")||EQ(str(a[3]),"NotifyLoadEnd:"))movie=arg;r[0]=0;}
    else if(S("setMovieControlMode:")||S("setScalingMode:")||S("play")||S("stop")||S("removeObserver:name:object:")||S("removeObserver:"))r[0]=0;
    else if(S("isSourceTypeAvailable:")||S("canOpenURL:")||S("openURL:")||S("canMakePayments")||S("isMultitaskingSupported")||S("isMusicPlaying")||S("boolForKey:")||S("integerForKey:"))r[0]=0;
    else if(S("stringWithFormat:")||S("initWithFormat:")){char text[4096];format_guest(text,sizeof text,utf(arg),3);r[0]=ns(text);}
    else if(S("date")){r[0]=obj(c);double t=(double)time(NULL);memcpy(writable(r[0]+8,8),&t,8);}
    else if(S("timeIntervalSince1970")||S("timeIntervalSinceReferenceDate")){double t;memcpy(&t,ptr(self+8,8),8);retD(t-(S("timeIntervalSince1970")?0:978307200));}
    else if(S("currentCalendar")||S("localTimeZone")||S("defaultTimeZone"))r[0]=obj(c);
    else if(S("secondsFromGMT"))r[0]=0;
    else if(S("unarchiveObjectWithData:")&&!arg)r[0]=0;
    else if(S("dataForKey:")||S("dictionaryForKey:")||S("stringForKey:")||S("objectForInfoDictionaryKey:")||S("infoDictionary"))r[0]=0;
    else if(S("bundleIdentifier"))r[0]=ns("com.ea.sporecreatures.na");
    else if(S("array")||S("dictionary")||S("arrayWithCapacity:")||S("dictionaryWithCapacity:")||S("initWithCapacity:"))r[0]=isclass?obj(c):self;
    else if(S("initWithContentsOfFile:")||S("dictionaryWithContentsOfFile:")){LOG("plist %s",utf(arg));r[0]=0;}
    else if(S("uniqueIdentifier"))r[0]=0;
    else if(S("requestWithURL:cachePolicy:timeoutInterval:")||S("requestWithURL:")||S("connectionWithRequest:delegate:")||S("initWithRequest:delegate:")||S("initWithRequest:delegate:startImmediately:")||S("sendSynchronousRequest:returningResponse:error:"))r[0]=0;
    else if(S("dataUsingEncoding:")||S("dataUsingEncoding:allowLossyConversion:"))r[0]=self;
    else if(S("bytes"))r[0]=word(self+8);
    else if(S("anyObject"))r[0]=finger;
    else if(S("allTouches")||S("touchesForView:")||S("allObjects"))r[0]=touches;
    else if(S("tapCount"))r[0]=1;
    else if(S("countByEnumeratingWithState:objects:count:")){
        if(word(arg))r[0]=0;
        else{put(arg,1);put(arg+4,a[3]);put(arg+8,touches+4);put(a[3],finger);r[0]=1;}
    }
    else if(S("clearColor")||S("whiteColor")||S("blackColor")||S("systemFontOfSize:")||S("boldSystemFontOfSize:")||S("fontWithName:size:"))r[0]=obj(c);
    else if(S("setText:"))put(self+8,arg);
    else if(S("text"))r[0]=word(self+8);
    else if(S("initWithBytes:length:encoding:")||S("stringWithCharacters:length:")||S("initWithCharacters:length:")){
        char t[256];uint32_t n=a[3];if(S("initWithBytes:length:encoding:"))n/=2;if(n>=sizeof t)fail("Text too long");
        for(uint32_t i=0;i<n;i++){uint16_t x;memcpy(&x,ptr(arg+i*2,2),2);t[i]=x<128?x:'?';}
        t[n]=0;r[0]=ns(t);
    }else if(S("getCharacters:")||S("getCharacters:range:")){
        uint32_t off=S("getCharacters:")?0:a[3],len=S("getCharacters:")?word(self+12):word(r[13]);
        if((uint64_t)len+off>strlen(utf(self)))fail("NSString range");
        for(uint32_t i=0;i<len;i++){uint16_t x=(unsigned char)utf(self)[i+off];memcpy(writable(arg+i*2,2),&x,2);}
    }else if(S("isFirstResponder"))r[0]=0;
    else if(self==sample&&(S("x")||S("y")||S("z")))retD(gravity[s[0]-'x']);
    else if(S("layer"))r[0]=layer;
    else if(S("setCurrentContext:")){context=arg;r[0]=1;}
    else if(S("currentContext"))r[0]=context;
    else if(S("renderbufferStorage:fromDrawable:"))r[0]=1;
    else if(S("presentRenderbuffer:")){present();r[0]=1;}
    else if(S("sharedAccelerometer"))r[0]=accel;
    else if(S("scheduledTimerWithTimeInterval:target:selector:userInfo:repeats:")){
        if(!EQ(str(word(r[13]+4)),"Core_Main_UpdateTimer")){LOG("Aux timer %s %s",cname(word(word(r[13]))),str(word(r[13]+4)));r[0]=obj(c);return 0;}
        receiver=word(r[13]);selector=word(r[13]+4);callback=method(word(receiver),str(selector),0);
        LOG("Timer %g target=%x selector=%s imp=%x",dbl(r+2),receiver,str(selector),callback);
        r[0]=obj(c);
    }else if(S("mainBundle")||S("defaultCenter")||S("currentDevice")||S("currentLocale")||S("standardUserDefaults")||S("defaultManager")||S("dictionaryWithObjectsAndKeys:")||S("numberWithBool:"))r[0]=obj(c);
    else if(S("bundlePath")||S("resourcePath"))r[0]=ns("/Game");
    else if(S("UTF8String")||S("fileSystemRepresentation")||S("cStringUsingEncoding:"))r[0]=word(self+8);
    else if(S("length"))r[0]=word(self+12);
    else if(S("initWithUTF8String:")||S("stringWithUTF8String:")||S("initWithCString:encoding:"))r[0]=ns(str(arg));
    else if(S("isEqualToString:"))r[0]=EQ(utf(self),utf(arg));
    else if(S("isEqual:"))r[0]=self==arg;
    else if(S("stringByAppendingPathComponent:")||S("stringByAppendingString:")){
        char buf[1024];int n=snprintf(buf,sizeof buf,"%s%s%s",utf(self),S("stringByAppendingString:")?"":"/",utf(arg));
        if(n<0||n>=sizeof buf)fail("Path too long");r[0]=ns(buf);
    }else if(S("pathComponents")){
        uint32_t arr=obj(klass("NSArray")),num=0;char *p=writable(string(utf(self)),1);
        while(*p&&num<28){char *q=strchr(p,'/');if(q)*q=0;put(arr+4+4*num++,ns(p));if(!q)break;p=q+1;}
        put(arr+120,num);r[0]=arr;
    }else if(S("addObject:")){
        uint32_t n=word(self+120),p=word(self+124);
        if(n>=4096)fail("Array size");
        if(n==28&&!p){p=alloc(4096*4);memcpy(writable(p,112),ptr(self+4,112),112);put(self+124,p);}
        put((p?p:self+4)+n*4,arg);put(self+120,n+1);
    }else if(S("removeAllObjects")){put(self+120,0);put(self+4,0);}
    else if(S("objectAtIndex:")){uint32_t p=word(self+124);r[0]=arg<(p?word(self+120):28)?word((p?p:self+4)+4*arg):0;}
    else if(S("count"))r[0]=word(self+120)?word(self+120):(word(self+4)!=0);
    else if(S("systemVersion"))r[0]=ns("3.0");
    else if(S("model"))r[0]=ns("iPhone");
    else if(S("respondsToSelector:"))r[0]=method(c,str(arg),isclass)!=0;
    else if(S("setStatusBarHidden:")||S("setStatusBarOrientation:")||S("setAutoresizingMask:")||S("setClearsContextBeforeDrawing:")||S("setBackgroundColor:")||S("setAutoresizesSubviews:")||S("setWantsFullScreenLayout:")||S("setExclusiveTouch:")||S("setTransform:")||S("setCenter:")||S("setStatusBarStyle:")||S("setNeedsDisplay")||S("layoutSubviews")||S("setContentMode:")||S("setAlpha:")||S("insertSubview:atIndex:")||S("bringSubviewToFront:")||S("becomeFirstResponder")||S("setRootViewController:")||S("setOrientation:")||S("setContentScaleFactor:")||S("setAnimationInterval:")||S("setStatusBarStyle:animated:")||S("setNeedsLayout")||S("dismissModalViewControllerAnimated:")||S("setSourceType:")||S("setAllowsImageEditing:")||S("setAllowsEditing:")||S("removeFromSuperview")||S("setImage:")||S("setObject:forKey:")||S("synchronize")||S("setValue:forKey:")||S("setBool:forKey:")||S("setKeyboardType:")||S("setKeyboardAppearance:")||S("setTextColor:")||S("setFont:")||S("setBorderStyle:")||S("setTextAlignment:")||S("setAutocorrectionType:")||S("setAutocapitalizationType:")||S("setReturnKeyType:")||S("setEnablesReturnKeyAutomatically:")||S("setClearButtonMode:")||S("setPlaceholder:")||S("setAdjustsFontSizeToFitWidth:")||S("setMinimumFontSize:")||S("setSecureTextEntry:")||S("setClearsOnBeginEditing:")||S("setEnabled:")||S("setContentVerticalAlignment:")||S("setContentHorizontalAlignment:")||S("resignFirstResponder")||S("setEditing:")||S("setShouldReturn:")||S("setDelegate:")||S("setInputView:")||S("setInputAccessoryView:")||S("setHighlighted:")||S("setHidden:")||S("setContentSize:")||S("setContentOffset:")||S("setNeedsDisplayInRect:")||S("release")||S("drain")||S("makeKeyAndVisible")||S("setStatusBarOrientation:animated:")||S("setStatusBarHidden:animated:")||S("setOpaque:")||S("setDrawableProperties:")||S("setMultipleTouchEnabled:")||S("setView:")||S("addSubview:")||S("setDelegate:")||S("setUpdateInterval:")||S("setIdleTimerDisabled:")||S("setHidden:")||S("setFrame:")||S("setBounds:")||S("setUserInteractionEnabled:")||S("addObserver:selector:name:object:"))r[0]=0;
    else fail("ObjC %s %s lr=%x",name,s,r[14]);
#undef S
    return 0;
}
static double suspended_time;
static double now(void){
#ifdef __ANDROID__
    struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);return ts.tv_sec+ts.tv_nsec*1e-9-suspended_time;
#else
    return 1000.0+ticks/36.;
#endif
}
#include "tree.inc"
#include "erase.inc"
#include "music.inc"
static void service(const char *s){
    uint32_t a=r[0],b=r[1],c=r[2],d=r[3];
    const unsigned id=(r[15]-0xddea8)/12;
#define F(n) (id==stub_##n)
    if(F(objc_msgSend)||F(objc_msgSendSuper2)||F(objc_msgSend_stret)){
        if(msg(F(objc_msgSendSuper2),F(objc_msgSend_stret)))return;
    }else if(F(UIApplicationMain)){
        if(!EQ(utf(d),"Core_Launch_Delegate"))fail("Unexpected delegate");
        r[0]=obj(klass(utf(d)));put(r[0]+4,window);r[1]=string("applicationDidFinishLaunching:");r[2]=app;
        LOG("UIApplicationMain %s",utf(d));jump(method(word(r[0]),str(r[1]),0));return;
    }else if(F(objc_getProperty))r[0]=word(a+c);
    else if(F(objc_setProperty))put(a+c,d);
    else if(F(malloc)||F(_Znam)||F(_Znwm))r[0]=reserve(a);
    else if(F(free)||F(_ZdaPv)||F(_ZdlPv))recycle(a);
    else if(F(calloc)){if((uint64_t)a*b>END)fail("calloc");r[0]=reserve(a*b);memset(writable(r[0],a*b),0,a*b);}
    else if(F(memset)){if(c)memset(writable(a,c),b,c);}
    else if(F(bzero)){if(b)memset(writable(a,b),0,b);}
    else if(F(memcpy)||F(memmove)){if(c)memmove(writable(a,c),ptr(b,c),c);}
    else if(F(strlen))r[0]=(uint32_t)strlen(str(a));
    else if(F(strcmp))r[0]=strcmp(str(a),str(b));
    else if(F(strncmp))r[0]=strncmp(str(a),str(b),c);
    else if(F(strcpy)||F(strcat)){uint32_t dest=a+(F(strcat)?strlen(str(a)):0);size_t n=strlen(str(b))+1;memmove(writable(dest,n),str(b),n);}
    else if(F(strncpy))strncpy(writable(a,c),str(b),c);
    else if(F(atoi))r[0]=atoi(str(a));
    else if(F(__cxa_guard_acquire))r[0]=!word(a);
    else if(F(__cxa_guard_release))put(a,1);
    else if(F(__cxa_atexit)||F(atexit)||F(_ZNSt8ios_base4InitC1Ev)||F(_ZNSt8ios_base4InitD1Ev)||F(NSLog)||F(puts)||F(printf)||F(_Unwind_SjLj_Register)||F(_Unwind_SjLj_Unregister))r[0]=0;
    else if(F(NSSearchPathForDirectoriesInDomains)){r[0]=obj(klass("NSArray"));put(r[0]+4,ns("/Documents"));}
    else if(F(CFAbsoluteTimeGetCurrent))retD(now());
    else if(F(__divdi3)||F(__muldi3)){
        uint64_t x=a|((uint64_t)b<<32),y=c|((uint64_t)d<<32);
        // A point on the eye plane has no finite screen coordinates.
        // Only handle the three projector calls. Keep all other faults visible.
        if(F(__divdi3)&&!y&&(r[14]==0x426cb||r[14]==0x42709||r[14]==0x4272f)){
            static unsigned clipped;if(++clipped<=3)LOG("Zero w at tick %u lr=%x",ticks,r[14]);
            r[0]=r[1]=0;jump(r[14]);return;
        }
        if(F(__divdi3)&&(!y||(x==(1ull<<63)&&y==UINT64_MAX)))fail("Division i64");
        uint64_t z=F(__divdi3)?(int64_t)x/(int64_t)y:x*y;memcpy(r,&z,8);
    }else if(F(__unorddf2vfp))r[0]=isnan(dbl(r))||isnan(dbl(r+2));
    else if(F(__unordsf2vfp))r[0]=isnan(fl(a))||isnan(fl(b));
    else if(F(pthread_self))r[0]=1;
    else if(F(pthread_mach_thread_np))r[0]=1;
    else if(F(thread_policy_set))r[0]=5;
    else if(F(NSClassFromString)){
        const char *n=utf(a);r[0]=0;
        for(unsigned i=0;i<OBJC_CLASS_COUNT;i++)if(EQ(objc_classes[i].name,n))r[0]=objc_classes[i].addr;
    }
    else if(s[1]=='A' && music(s,r)) {}
    else if(F(CFRunLoopGetCurrent))r[0]=sym("runloop");
    else if(F(CFRelease))r[0]=0;
    else if(F(__tolower))r[0]=a>='A'&&a<='Z'?a+32:a;
    else if(F(strcspn))r[0]=strcspn(str(a),str(b));
    else if(F(sprintf)){char text[4096];size_t len=format_guest(text,sizeof text,str(b),2);memcpy(writable(a,len+1),text,len+1);r[0]=len;}
    else if(F(_ZSt29_Rb_tree_insert_and_rebalancebPSt18_Rb_tree_node_baseS0_RS_))tree_insert(a&1,b,c,d);
    else if(F(_ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base))r[0]=tree_step(a,1);
    else if(F(_ZSt18_Rb_tree_decrementPSt18_Rb_tree_node_base))r[0]=tree_step(a,0);
    else if(F(SCNetworkReachabilityGetFlags)){put(b,0);r[0]=0;}
    else if(F(getifaddrs)){put(a,0);r[0]=~0u;}
    else if(F(freeifaddrs))r[0]=0;
    else if(F(CFURLCreateFromFileSystemRepresentation))r[0]=ns(str(b));
    else if(F(sleep)&&!a)r[0]=0;
    else if(F(_ZSt28_Rb_tree_rebalance_for_erasePSt18_Rb_tree_node_baseRS_))r[0]=tree_remove(a,b);
    else if(F(time)){r[0]=(uint32_t)time(NULL);if(a)put(a,r[0]);}
    else if(F(srand))srand(a);
    else if(F(rand)||F(arc4random))r[0]=rand();
    else if(F(__floatunssidfvfp))retD(a);
    else if(F(__floatsidfvfp))retD((int32_t)a);
    else if(F(__floatsisfvfp))r[0]=bits((int32_t)a);
    else if(F(__floatunssisfvfp))r[0]=bits(a);
    else if(F(__truncdfsf2vfp))r[0]=bits(dbl(r));
    else if(F(__extendsfdf2vfp))retD(fl(a));
    else if(F(__fixdfsivfp))r[0]=(int32_t)dbl(r);
    else if(F(__fixunsdfsivfp))r[0]=(uint32_t)dbl(r);
    else if(F(__fixsfsivfp))r[0]=(int32_t)fl(a);
    else if(F(__fixunssfsivfp))r[0]=(uint32_t)fl(a);
#define OP(op,k) else if(F(__##k##sf3vfp))r[0]=bits(fl(a) op fl(b));else if(F(__##k##df3vfp))retD(dbl(r) op dbl(r+2));
    OP(+,add) OP(-,sub) OP(*,mul) OP(/,div)
#define CMP(op,k) else if(F(__##k##sf2vfp))r[0]=fl(a) op fl(b);else if(F(__##k##df2vfp))r[0]=dbl(r) op dbl(r+2);
    CMP(==,eq) else if(F(__nesf2vfp))r[0]=fl(a)!=fl(b);
    CMP(<,lt) CMP(<=,le) CMP(>,gt) CMP(>=,ge)
    else if(F(__divsi3)||F(__modsi3)){if(!b)fail("Division by zero");int64_t x=(int32_t)a,y=(int32_t)b;r[0]=F(__divsi3)?x/y:x%y;}
    else if(F(__udivsi3)||F(__umodsi3)){if(!b)fail("Division by zero");r[0]=F(__udivsi3)?a/b:a%b;}
    else if(F(sqrtf))r[0]=bits(sqrtf(fl(a)));
    else if(F(sinf))r[0]=bits(sinf(fl(a)));
    else if(F(cosf))r[0]=bits(cosf(fl(a)));
    else if(F(floorf))r[0]=bits(floorf(fl(a)));
    else if(F(ceilf))r[0]=bits(ceilf(fl(a)));
    else if(F(fmodf))r[0]=bits(fmodf(fl(a),fl(b)));
    else if(F(roundf))r[0]=bits(roundf(fl(a)));
    else if(F(lroundf))r[0]=lroundf(fl(a));
    else if(F(round))retD(round(dbl(r)));
    else if(F(atanf))r[0]=bits(atanf(fl(a)));
    else if(F(SCNetworkReachabilityCreateWithAddress))r[0]=0;
    else if(!strncmp(s,"_al",3))fx_service(s);
    else if(!strncmp(s,"_AudioSession",13))r[0]=0;
    else if(!graphics(s,r)&&!files(s,r))fail("Import %s lr=%x",s,r[14]);
    jump(r[14]);
#undef F
}
static int projectsPending;
static int pulling_item(void){
    return (word(0xfe6d4)&0x20)&&word(0x16b8c8)==0x17400c;
}
static void align_pulled_item(void){
    /* One body-space point for the original slot queries and icon.
       Preserve automatic return animations after touch release. */
    if(fp.pointer_live&&pulling_item()&&(word(0xfe6d4)&0x48)!=0x40){
        put(0x17400c,bits(fp.pointer_x));put(0x174010,bits(fp.pointer_y));
    }
}
static void execute(uint32_t entry){
    r[14]=SENTINEL;jump(entry);
    while(r[15]!=SENTINEL){
        /* Map-room transitions rebuild the skinned player (0x671b4) in one
           callback. Retain a finite ceiling even for pathological loads. */
        if(++steps>50000000)fail("Dispatch budget");
        uint32_t pc=r[15];
        /* Optional host-side staging points. No resolver or replacement
           content in the APK. The game owns all returned objects, skinning,
           material setup and resource lifetime. */
#ifdef SPORE_ASSET_LOOKUP
        if(pc==0x45ac4||pc==0x5b32c)
            SPORE_ASSET_LOOKUP(pc==0x45ac4?"texture":"mesh",str(r[0]),r[14]);
#endif
        if(fp.wide)fp_side(pc);
        if(pc==0x4aa1a)fp.pointer_live=0; /* Editor_StatesReleaseTouch1 */
        if((pc==0x17a98&&r[14]==0x4a325)||pc==0x49e4a)align_pulled_item();
        if(fp.ring&&pc<0xddea8)fp_owner(pc);
        /* Only the home caption lookup. Keep UTF-16 storage alive above
           the initial stack (END-0x1000), outside the guest heap. */
        if(pc==0x450bc&&r[14]==0x32047&&(r[0]&65535)==4150){
            static const uint16_t titles[][32]={
                u"Recomp Project",u"Projet Recomp",u"Recomp-Projekt",
                u"Proyecto Recomp",u"Progetto Recomp",u"Recompプロジェクト"
            };
            unsigned k=EQ(gameLanguage,"fr")?1:EQ(gameLanguage,"de")?2:
                EQ(gameLanguage,"es")?3:EQ(gameLanguage,"it")?4:EQ(gameLanguage,"ja")?5:0;
            r[0]=END-sizeof titles[0];
            memcpy(writable(r[0],sizeof titles[0]),titles[k],sizeof titles[0]);
            jump(r[14]);continue;
        }
        /* Home releases the third button at 0x328d6. Never enter EA mode
           6. Defer the Android handoff until the game callback returns. */
        if(pc==0x1a6ac&&(r[16]&32)&&r[14]==0x32911&&r[0]==6){
            projectsPending=1;
            LOG("Projects requested");
            jump(r[14]);continue;
        }
        if(pc==FX_BIND){fx_bind();jump(r[14]);continue;}
        // Same unsigned byte ordering as the two ASCII lowercase copies + strcmp.
        if(pc==0x46ea0&&(r[16]&32)){
            const unsigned char *x=(const unsigned char*)str(r[0]),*y=(const unsigned char*)str(r[1]);
            unsigned u,v;
            do{u=*x++;v=*y++;if(u>='A'&&u<='Z')u+=32;if(v>='A'&&v<='Z')v+=32;}while(u&&u==v);
            r[0]=u-v;jump(r[14]);continue;
        }
        // Optional remote analytics have no local provider. Void session and event hooks.
        if((r[16]&32)&&(pc==0xb0360||pc==0x9a0a8||pc==0xda9c8)){jump(r[14]);continue;}
        if(pc>=0xddea8&&pc<0xdeb8c&&(pc-0xddea8)%12==0&&!(r[16]&32)){
            service(stubs[(pc-0xddea8)/12]);continue;
        }
        if(pc>=0xddea8||!pages[pc>>11])fail("No page %x lr=%x",pc,r[14]);
        if(pages[pc>>11](r))fail("No entry %x T=%d lr=%x",pc,(r[16]>>5)&1,r[14]);
    }
}
static void boot(void){
    projectsPending=0;
#ifndef __ANDROID__
    gameLanguage=supported_language(getenv("SPORE_LANG"));
#endif
    matrix_init();
    memset(bins,0,sizeof bins);heap=0x200000;nsyms=0;movie=stage=steps=ticks=frames=draw_calls=callback=context=0;
    char path[2048];snprintf(path,sizeof path,"%s/Spore2",gameDir);
    FILE *fp=fopen(path,"rb");if(!fp)fail("Open Spore2");
    size_t x=fread(guest_ro0,1,sizeof guest_ro0,fp),y=fread(r+17,1,81920,fp);fclose(fp);
    if(x!=sizeof guest_ro0||y!=81920||word(4096)!=0xfeedface)fail("Invalid Spore2");
    for(size_t i=0;i<COUNT(bindings);i++){
        const char *name=bindings[i].name;uint32_t address=sym(name);
        if(EQ(name,"_CGAffineTransformIdentity")){put(address,bits(1));put(address+12,bits(1));}
        else if(bindings[i].slot<0xed634&&name[0]=='_')put(address,ns(name));
        put(bindings[i].slot,address+bindings[i].add);
    }
    for(unsigned i=0;i<OBJC_REF_COUNT;i++)put(objc_refs[i].slot,klass(objc_refs[i].name));
    // N_WEAK_DEF Thumb slots selected by the indirect symbol table.
    put(0xed56c,0xa287d);put(0xed538,0x9b1c1);put(0xed53c,0x9b181);put(0xed550,0x9ee85);put(0xed5dc,0xcc0d9);
    window=obj(klass("UIWindow"));screen=obj(klass("UIScreen"));app=obj(klass("UIApplication"));layer=obj(klass("CAEAGLLayer"));accel=obj(klass("UIAccelerometer"));
    r[13]=END-0x1000;
    for(;stage<COUNT(initializers);stage++){
        r[0]=r[1]=r[2]=r[3]=0;execute(initializers[stage]);
        if(r[13]!=END-0x1000)fail("SP at initializer %u",stage);
    }
    LOG("Initializers %u done",stage);
    r[0]=1;r[1]=alloc(8);put(r[1],string("/Game/Spore2"));r[2]=r[3]=0;
    execute(0x16f09);
    if(!callback)fail("Missing timer");
    sample=obj(klass("UIAcceleration"));accel_selector=string("accelerometer:didAccelerate:");
    finger=obj(klass("UITouch"));touches=obj(klass("NSSet"));put(touches+4,finger);event=obj(klass("UIEvent"));
    actions[0]=string("touchesBegan:withEvent:");actions[1]=string("touchesEnded:withEvent:");
    actions[2]=string("touchesMoved:withEvent:");actions[3]=string("touchesCanceled:withEvent:");
}
static void accelerate(void){
    r[0]=receiver;r[1]=accel_selector;r[2]=accel;r[3]=sample;execute(0x54bfd);
}
/* 0x3d9dc reads raw xyz. The 10 Hz callback additionally updates the
   historical low-pass and residual, which must keep their own time base. */
static inline void tilt_sample(int callback_due){
    if(callback_due)accelerate();
    else for(unsigned i=0;i<3;i++)put(0x1613e0+4*i,bits(gravity[i]));
}
static void touch(int action,float x,float y){
    if((unsigned)action>3)return;
    oldx=tx;oldy=ty;tx=320-y;ty=x;if(!action){oldx=tx;oldy=ty;}
    r[0]=word(receiver+12);r[1]=actions[action];r[2]=touches;r[3]=event;
    execute(method(word(r[0]),str(r[1]),0));
}
#if defined(__ANDROID__) || defined(HD_DESKTOP)
static void touch_surface(int action,const float v[4],float *offset){
    /* MotionEvent reports coordinates in the already rotated SurfaceView
       in either landscape orientation. Keep the lateral margins signed. */
    float scale=fminf(v[2]/480.f,v[3]/320.f);if(scale<=0)return;
    float x=(v[0]-v[2]*.5f)/scale+240.f,y=(v[1]-v[3]*.5f)/scale+160.f;
    int editor=word(0xfdd68)==5;
    if(!action)*offset=fp.wide?hud_gesture(x,y):0;
    if(editor){
        float body=480.f*hud_pixels(UI_BODY)/gs.width;
        fp.pointer_x=x-body;fp.pointer_y=y;
        fp.pointer_live=action!=3;
        /* Keep the initial hit-test frame during the press/scroll decision.
           An active pull uses the body's inverse projection across the
           entire surface, independent of tooltips and palette position. */
        if(action&&pulling_item()){
            *offset=body;
            align_pulled_item();
        }
    }else fp.pointer_live=0;
    touch(action,x-*offset,y);
}
#endif
#ifdef __ANDROID__
static JNIEnv *worker;
static jclass activity;
static jmethodID active;
static int session_active(void){
    return (*worker)->CallStaticBooleanMethod(worker,activity,active);
}
#endif
static void tick(void){
    if(movie){
#ifdef __ANDROID__
        jmethodID play=(*worker)->GetStaticMethodID(worker,activity,"playCutscene","()V");
        (*worker)->CallStaticVoidMethod(worker,activity,play);
#endif
        uint32_t m=movie;movie=0;r[0]=m;r[1]=string("NotifyVideoEnd:");r[2]=0;execute(0x570dd);}
    ticks++;steps=0;music_pump();r[0]=receiver;r[1]=selector;execute(callback);
    if(projectsPending){
        projectsPending=0;
#ifdef __ANDROID__
        jmethodID open=(*worker)->GetStaticMethodID(worker,activity,"openProjects","()V");
        (*worker)->CallStaticVoidMethod(worker,activity,open);
#endif
    }
    if(steps>5000000)LOG("Large callback tick=%u steps=%u",ticks,steps);
    if(ticks==1||ticks==36||ticks%180==0)LOG("ticks=%u frames=%d draws=%u heap=%x uploads=%u sub=%u offscreen=%u revision=%u",
        ticks,frames,draw_calls,heap,gl_uploads,gl_subimages,gl_offscreen,fp.current?fp.current->revision:0);
}
#ifdef __ANDROID__
static int compare_time(const void *a,const void *b){
    unsigned x=*(const unsigned *)a,y=*(const unsigned *)b;return (x>y)-(x<y);
}
JNIEXPORT jstring JNICALL Java_org_sporecreatures_recomp_MainActivity_run(JNIEnv *env,jclass type,jstring game,jstring save,jobject surface,jint hz,jboolean wide,jstring language){
    const char *code=(*env)->GetStringUTFChars(env,language,NULL);
    if(!code)return NULL;
    gameLanguage=supported_language(code);
    (*env)->ReleaseStringUTFChars(env,language,code);
    worker=env;activity=type;suspended_time=0;
    gameDir=(*env)->GetStringUTFChars(env,game,NULL);saveDir=(*env)->GetStringUTFChars(env,save,NULL);
    r=calloc(1,68+END-BASE+64);
    if(!r)return (*env)->NewStringUTF(env,"RAM");
    if(!setjmp(trap)){
        if(!gl_start(env,surface,hz,wide))fail("EGL");
        active=(*env)->GetStaticMethodID(env,type,"isActive","()Z");
        boot();
        jmethodID pad=(*env)->GetStaticMethodID(env,type,"setEditor","(Z)V");
        int editor=-1;
        jmethodID input=(*env)->GetStaticMethodID(env,type,"readTouch","([F)I");
        jmethodID tilt=(*env)->GetStaticMethodID(env,type,"readTilt","([F)J");
        jmethodID tiltMode=(*env)->GetStaticMethodID(env,type,"tiltMode","()I");
        int mode=(*env)->CallStaticIntMethod(env,type,tiltMode);
        jlong stamp=0;
        unsigned age[72],gap[72],used=0,updates=0;
        int64_t lastChange=0;
        double nextTilt=0;
        double previous=0;
        unsigned elapsed[180],size=0;
        jfloatArray coords=(*env)->NewFloatArray(env,4);
        jmethodID waitSurface=(*env)->GetStaticMethodID(env,type,"awaitSurface","()Landroid/view/Surface;");
        int touching=0;float hudOffset=0;
        unsigned samples=0;
        double nextLog=0;
        for(;;){
            if(!session_active()){
                double pause=now();
                music_suspend(1);
                gl_detach();
                LOG("Suspend tick=%u",ticks);
                jobject next=(*env)->CallStaticObjectMethod(env,type,waitSurface);
                if(!next)break;
                int ok=gl_attach(env,next);
                (*env)->DeleteLocalRef(env,next);
                if(!ok)fail("Surface resume EGL %x",eglGetError());
                suspended_time+=now()-pause;
                previous=nextTilt=nextLog=0;
                stamp=lastChange=0;used=updates=0;
                music_suspend(0);
                if(touching){fp.pointer_live=0;touch(3,ty,320-tx);touching=0;}
                LOG("Resume tick=%u",ticks);
            }
            double start=now();
            int due=start>=nextTilt;
            jlong oldStamp=stamp;
            if(due||(mode&3)==2){
                stamp=(*env)->CallStaticLongMethod(env,type,tilt,coords);
                if(stamp){
                    (*env)->GetFloatArrayRegion(env,coords,0,3,gravity);
                    tilt_sample(due);
                    if(due)nextTilt=(start-nextTilt>=.1?start:nextTilt)+.1;
                    ++samples;
                    if(start>=nextLog){LOG("gravity %.3f %.3f %.3f samples=%u",gravity[0],gravity[1],gravity[2],samples);nextLog=start+5;}
                }
            }
            if((mode&4)&&stamp>0){
                struct timespec ts;
                clock_gettime(CLOCK_BOOTTIME,&ts);
                int64_t ns=(int64_t)ts.tv_sec*1000000000LL+ts.tv_nsec;
                age[used++]=(unsigned)(ns>stamp?(ns-stamp)/1000:0);
                if(oldStamp!=stamp){
                    if(lastChange)gap[updates++]=(unsigned)((ns-lastChange)/1000);
                    lastChange=ns;
                }
                if(used==COUNT(age)){
                    qsort(age,used,sizeof *age,compare_time);
                    qsort(gap,updates,sizeof *gap,compare_time);
                    LOG("Tilt21 tick=%u mode=%s n=%u age_us p50=%u p95=%u max=%u gaps=%u gap50=%u gap95=%u",
                        ticks,(mode&3)==1?"legacy":"latest",used,age[35],age[68],age[71],updates,
                        updates?gap[(updates-1)/2]:0,updates?gap[(updates*95-1)/100]:0);
                    used=updates=0;
                }
            }
            if(previous&&frames>0){
                elapsed[size++]=(unsigned)((start-previous)*1e6);
                if(size==180){
                    qsort(elapsed,size,sizeof *elapsed,compare_time);
                    LOG("tick=%u dt_us median=%u p95=%u p99=%u max=%u",ticks,elapsed[89],elapsed[170],elapsed[178],elapsed[179]);
                    size=0;
                }
            }
            previous=start;
            for(int k=0;k<32;k++){
                int action=(*env)->CallStaticIntMethod(env,type,input,coords);if(action<0)break;
                float v[4];(*env)->GetFloatArrayRegion(env,coords,0,4,v);
                touching=action==0||action==2;
                touch_surface(action,v,&hudOffset);
                if(action!=2)break;
            }
            tick();
            int editing=word(0xfdd68)==5||(fp.wide&&(word(0xfdd68)==2||(fp.anchors&HUD_BAR)));
            if(editing!=editor){
                editor=editing;
                (*env)->CallStaticVoidMethod(env,type,pad,(jboolean)editor);
            }
            double wait=1./36-(now()-start);
            if(wait>0){struct timespec ts={0,(long)(wait*1e9)};nanosleep(&ts,NULL);}
        }
        strcpy(result,"Pause");
    }
    music_end();gl_end();files_end();free(r);(*env)->ReleaseStringUTFChars(env,game,gameDir);(*env)->ReleaseStringUTFChars(env,save,saveDir);
    return (*env)->NewStringUTF(env,result);
}
#else
int main(int argc,char **argv){
    gameDir=argv[1];saveDir=argv[2];r=calloc(1,68+END-BASE+64);
    if(setjmp(trap))return 1;
    boot();while(ticks<550){if(ticks%4==0){gravity[0]=-.65f;gravity[2]=-.76f;accelerate();}if(ticks==410)touch(0,42,72);if(ticks==414)touch(1,42,72);if(ticks==530)touch(0,141,244);if(ticks==534)touch(1,141,244);tick();}music_end();gl_end();files_end();free(r);return 0;
}
#endif
