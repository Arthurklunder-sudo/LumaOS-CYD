#pragma once
#include <Arduino.h>
#include <SD.h>
#include <TinyH264Decoder.h>
#include <new>

// Sequential playback of non-fragmented, single-video-track AVC MP4.
class SmallVideo {
  struct Box {uint32_t data=0,end=0,type=0;};
  static constexpr uint32_t tag(char a,char b,char c,char d){
    return ((uint32_t)a<<24)|((uint32_t)b<<16)|((uint32_t)c<<8)|(uint32_t)d;
  }
  File file;
  tinyh264::TinyH264Decoder<> *decoder=nullptr;
  uint16_t *frame=nullptr;
  uint8_t *nal=nullptr;size_t nalCapacity=0;
  uint8_t config[2048];size_t configSize=0;
  uint32_t stsz=0,stsc=0,stco=0,stts=0,scale=0,total=0;
  uint32_t sample=0,chunk=1,inChunk=0,chunkSamples=0,mapIndex=0,mapCount=0;
  uint32_t chunkPos=0,timeIndex=0,timeCount=0,timeLeft=0,delta=0;
  uint64_t elapsed=0;
  uint32_t started=0;
  int lengthBytes=4,fw=0,fh=0;
  bool gotFrame=false,skipDisplay=false;
  bool readAt(uint32_t pos,void *dst,size_t n){
    return file && pos<=file.size() && n<=file.size()-pos && file.seek(pos) &&
      file.read((uint8_t*)dst,n)==n;
  }
  uint32_t u32(uint32_t p){
    uint8_t b[4];if(!readAt(p,b,4))return 0;
    return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];
  }
  uint16_t u16(uint32_t p){
    uint8_t b[2];if(!readAt(p,b,2))return 0;return ((uint16_t)b[0]<<8)|b[1];
  }
  bool box(uint32_t &pos,uint32_t end,Box &b){
    if(pos>end || end-pos<8)return false;
    uint32_t n=u32(pos),t=u32(pos+4),head=8;
    if(n==1){if(end-pos<16 || u32(pos+8)!=0)return false;n=u32(pos+12);head=16;}
    if(n==0)n=end-pos;
    if(n<head || n>end-pos)return false;
    b={pos+head,pos+n,t};pos+=n;return true;
  }
  bool child(const Box &parent,uint32_t type,Box &out){
    uint32_t p=parent.data;Box b;
    while(box(p,parent.end,b))if(b.type==type){out=b;return true;}
    return false;
  }
  bool configNal(uint32_t &p,uint32_t end){
    if(end-p<2)return false;uint16_t n=u16(p);p+=2;
    if(!n || n>end-p || configSize+4+n>sizeof(config))return false;
    config[configSize++]=0;config[configSize++]=0;config[configSize++]=0;config[configSize++]=1;
    if(!readAt(p,config+configSize,n))return false;
    configSize+=n;p+=n;return true;
  }
  bool track(const Box &trak){
    Box mdia,hdlr,minf,stbl,stsd,entry,avcc,mdhd,a,b,c,d;
    if(!child(trak,tag('m','d','i','a'),mdia) ||
       !child(mdia,tag('h','d','l','r'),hdlr) || u32(hdlr.data+8)!=tag('v','i','d','e') ||
       !child(mdia,tag('m','i','n','f'),minf) || !child(minf,tag('s','t','b','l'),stbl) ||
       !child(stbl,tag('s','t','s','d'),stsd) || !child(mdia,tag('m','d','h','d'),mdhd))return false;
    uint32_t ep=stsd.data+8;
    if(!box(ep,stsd.end,entry) || entry.type!=tag('a','v','c','1') || entry.end-entry.data<78)return false;
    int w=u16(entry.data+24),h=u16(entry.data+26);
    if(w<16 || h<16 || w>176 || h>144)return false;
    Box extensions={entry.data+78,entry.end,0};
    if(!child(extensions,tag('a','v','c','C'),avcc) || avcc.end-avcc.data<7)return false;
    uint8_t head[6];if(!readAt(avcc.data,head,6) || head[0]!=1 || head[1]!=66)return false;
    lengthBytes=(head[4]&3)+1;
    configSize=0;uint32_t p=avcc.data+6;int ns=head[5]&31;
    if(!ns)return false;
    for(int i=0;i<ns;i++)if(!configNal(p,avcc.end))return false;
    uint8_t np=0;if(p>=avcc.end || !readAt(p++,&np,1) || !np)return false;
    for(int i=0;i<np;i++)if(!configNal(p,avcc.end))return false;
    if(!child(stbl,tag('s','t','s','z'),a) || !child(stbl,tag('s','t','s','c'),b) ||
       !child(stbl,tag('s','t','c','o'),c) || !child(stbl,tag('s','t','t','s'),d))return false;
    uint8_t version=0;if(!readAt(mdhd.data,&version,1) || version>1)return false;
    scale=u32(mdhd.data+(version?20:12));if(!scale)return false;
    stsz=a.data;stsc=b.data;stco=c.data;stts=d.data;
    total=u32(stsz+8);mapCount=u32(stsc+4);timeCount=u32(stts+4);
    if(!total || !mapCount || !timeCount || u32(stco+4)==0 ||
       u32(stsc+8)!=1 || u32(stsc+16)!=1)return false;
    return true;
  }
  static void onFrame(tinyh264::TinyH264Decoder<> &d,void *user){
    SmallVideo *v=(SmallVideo*)user;
    if(v->skipDisplay || d.width()>176 || d.height()>144 || !v->frame)return;
    if(d.toRGB565(v->frame,176*144)){v->fw=d.width();v->fh=d.height();v->gotFrame=true;}
  }
  bool fail(const char *msg){error=msg;playing=false;return false;}
  bool loadSample(){
    if(sample>=total)return false;
    if(inChunk==0){
      uint32_t chunks=u32(stco+4);if(chunk>chunks)return fail("Ongeldige MP4-tabel");
      while(mapIndex+1<mapCount && u32(stsc+8+(mapIndex+1)*12)<=chunk)mapIndex++;
      chunkSamples=u32(stsc+12+mapIndex*12);
      if(!chunkSamples || u32(stsc+16+mapIndex*12)!=1)return fail("MP4-indeling niet ondersteund");
      chunkPos=u32(stco+8+(chunk-1)*4);
    }
    uint32_t size=u32(stsz+4);if(!size)size=u32(stsz+12+sample*4);
    if(!size || chunkPos>file.size() || size>file.size()-chunkPos)return fail("Ongeldige videodata");
    uint32_t pos=chunkPos,end=pos+size;
    while(pos<end){
      if(end-pos<(uint32_t)lengthBytes)return fail("Onvolledig videobeeld");
      uint8_t len[4]={};if(!readAt(pos,len,lengthBytes))return fail("SD-leesfout");
      uint32_t n=0;for(int i=0;i<lengthBytes;i++)n=(n<<8)|len[i];pos+=lengthBytes;
      if(!n || n>end-pos)return fail("Onvolledig videobeeld");
      if(n>32768)return fail("Videobeeld te groot");
      if(n+4>nalCapacity){
        void *q=realloc(nal,n+4);if(!q)return fail("Te weinig geheugen");
        nal=(uint8_t*)q;nalCapacity=n+4;
      }
      nal[0]=0;nal[1]=0;nal[2]=0;nal[3]=1;
      if(!readAt(pos,nal+4,n))return fail("SD-leesfout");
      decoder->write(nal,n+4);
      if(decoder->hasError())return fail("H.264-profiel niet ondersteund");
      pos+=n;
    }
    chunkPos=end;if(++inChunk>=chunkSamples){inChunk=0;chunk++;}
    if(!timeLeft){
      if(timeIndex>=timeCount)return fail("Ongeldige timing");
      timeLeft=u32(stts+8+timeIndex*8);delta=u32(stts+12+timeIndex*8);timeIndex++;
      if(!timeLeft || !delta)return fail("Ongeldige timing");
    }
    timeLeft--;elapsed+=delta;sample++;return true;
  }
public:
  bool playing=false,finished=false;
  String error,path;
  const uint16_t *pixels() const{return frame;}
  int width() const{return fw;}
  int height() const{return fh;}
  ~SmallVideo(){close();}
  void close(){
    playing=false;finished=false;
    if(decoder){decoder->end();delete decoder;decoder=nullptr;}
    free(frame);frame=nullptr;free(nal);nal=nullptr;nalCapacity=0;
    if(file)file.close();fw=fh=0;gotFrame=false;
  }
  bool open(const String &p){
    close();error="";path=p;file=SD.open(p);
    if(!file || file.isDirectory())return fail("Kan video niet openen");
    Box root={0,(uint32_t)file.size(),0},moov,b;
    if(!child(root,tag('m','o','o','v'),moov))return fail("Geen MP4-videotabel");
    uint32_t pos=moov.data;bool found=false;
    while(box(pos,moov.end,b))if(b.type==tag('t','r','a','k') && track(b)){found=true;break;}
    if(!found)return fail("Gebruik Baseline AVC max 176x144");
    frame=(uint16_t*)calloc(176*144,sizeof(uint16_t));
    decoder=new(std::nothrow) tinyh264::TinyH264Decoder<>();
    if(!frame || !decoder)return fail("Te weinig geheugen");
    decoder->setMaxDimension(176,144);decoder->setMaxRefFrames(1);decoder->setCallback(onFrame,this);
    if(!decoder->begin())return fail("Te weinig geheugen");
    decoder->write(config,configSize);
    if(decoder->hasError())return fail("H.264-config niet ondersteund");
    sample=0;chunk=1;inChunk=0;mapIndex=0;timeIndex=0;timeLeft=0;delta=0;
    elapsed=0;started=millis();playing=true;finished=false;return true;
  }
  void syncClock(){started=millis();}
  void pause(){
    if(playing)playing=false;
    else if(!finished && !error.length() && decoder){
      started=millis()-(uint32_t)(elapsed*1000/scale);playing=true;
    }
  }
  bool tick(){
    if(!playing)return false;
    if(sample>=total){playing=false;finished=true;return true;}
    if((int32_t)(millis()-(started+(uint32_t)(elapsed*1000/scale)))<0)return false;
    int32_t late=(int32_t)(millis()-(started+(uint32_t)(elapsed*1000/scale)));
    skipDisplay=late>180;gotFrame=false;
    if(!loadSample()){playing=false;return true;}
    return gotFrame || !playing;
  }
};
