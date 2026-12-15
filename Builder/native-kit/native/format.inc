static uint32_t argument(unsigned i){
    if(i>=64)fail("Format arguments");
    return i<4?r[i]:word(r[13]+(i-4)*4);
}
static size_t format_guest(char *buf,size_t cap,const char *fmt,unsigned i){
    size_t pos=0;
    for(const char *p=fmt;*p;p++){
        if(pos+1>=cap)fail("Format length");
        if(*p!='%'){buf[pos++]=*p;continue;}
        if(*++p=='%'){buf[pos++]='%';continue;}
        char spec[24]="%";unsigned n=1;
        while(*p&&strchr("-+ #0.123456789",*p)){
            if(n>=12)fail("Format width");spec[n++]=*p++;
        }
        if(*p=='l'||*p=='h')p++;
        spec[n++]=*p=='@'?'s':*p;spec[n]=0;
        uint32_t v=argument(i++);int len;
        if(*p=='s'||*p=='@')len=snprintf(buf+pos,cap-pos,spec,*p=='s'?str(v):utf(v));
        else if(*p&&strchr("dic",*p))len=snprintf(buf+pos,cap-pos,spec,(int32_t)v);
        else if(*p&&strchr("uoxX",*p))len=snprintf(buf+pos,cap-pos,spec,v);
        else if(*p&&strchr("efg",*p)){uint32_t pair[]={v,argument(i++)};len=snprintf(buf+pos,cap-pos,spec,dbl(pair));}
        else fail("Unknown format %.70s",fmt);
        if(len<0||len>=cap-pos)fail("Format overflow");pos+=len;
    }
    buf[pos]=0;return pos;
}
