#pragma once
#include <Arduino.h>
#include <SD.h>
#include <AudioFileSource.h>

// Reads the MP3 samples of a non-fragmented MP4 as one byte stream.
class Mp4Mp3Source : public AudioFileSource {
  struct Box {uint32_t data=0,end=0,type=0;};
  File f;
  uint32_t sizes=0,map=0,offsets=0,count=0,fixedSize=0,chunks=0;
  uint32_t logical=0,bytes=0,chunk=0,sample=0,mapIndex=0,mapCount=0;
  uint32_t chunkOffset=0,chunkBytes=0,within=0;
  bool valid=false;
  uint32_t sizePage=UINT32_MAX;
  uint8_t sizeCache[512];
  static constexpr uint32_t tag(char a,char b,char c,char d){
    return ((uint32_t)a<<24)|((uint32_t)b<<16)|((uint32_t)c<<8)|(uint32_t)d;
  }
  bool readAt(uint32_t p,void *dst,size_t n){
    return f && p<=f.size() && n<=f.size()-p && f.seek(p) && f.read((uint8_t*)dst,n)==n;
  }
  uint32_t u32(uint32_t p){
    uint8_t b[4];if(!readAt(p,b,4))return 0;
    return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];
  }
  bool box(uint32_t &p,uint32_t end,Box &b){
    if(p>end || end-p<8)return false;
    uint32_t n=u32(p),type=u32(p+4),head=8;
    if(n==1){if(end-p<16 || u32(p+8))return false;n=u32(p+12);head=16;}
    if(!n)n=end-p;
    if(n<head || n>end-p)return false;
    b={p+head,p+n,type};p+=n;return true;
  }
  bool child(const Box &parent,uint32_t type,Box &out){
    uint32_t p=parent.data;Box b;
    while(box(p,parent.end,b))if(b.type==type){out=b;return true;}
    return false;
  }
  bool mp3Entry(const Box &entry){
    if(entry.type!=tag('m','p','4','a') || entry.end-entry.data<28)return false;
    Box ext={entry.data+28,entry.end,0},esds;
    if(!child(ext,tag('e','s','d','s'),esds))return false;
    uint32_t end=min(esds.end,esds.data+80);
    for(uint32_t p=esds.data+4;p+3<end;p++){
      uint8_t a;if(!readAt(p,&a,1) || a!=4)continue;
      uint32_t q=p+1,len=0;bool complete=false;
      for(int k=0;k<4 && q<end;k++){
        if(!readAt(q++,&a,1))return false;
        len=(len<<7)|(a&127);if(!(a&128)){complete=true;break;}
      }
      uint8_t type=0,stream=0;
      if(complete && len>=13 && q+2<=end && readAt(q,&type,1) && readAt(q+1,&stream,1) &&
        (type==0x69 || type==0x6B) && (stream>>2)==5)return true;
    }
    return false;
  }
  bool track(const Box &trak){
    Box mdia,hdlr,minf,stbl,stsd,entry,a,b,c;
    if(!child(trak,tag('m','d','i','a'),mdia) ||
       !child(mdia,tag('h','d','l','r'),hdlr) || u32(hdlr.data+8)!=tag('s','o','u','n') ||
       !child(mdia,tag('m','i','n','f'),minf) || !child(minf,tag('s','t','b','l'),stbl) ||
       !child(stbl,tag('s','t','s','d'),stsd))return false;
    uint32_t p=stsd.data+8;
    if(!box(p,stsd.end,entry) || !mp3Entry(entry) ||
       !child(stbl,tag('s','t','s','z'),a) || !child(stbl,tag('s','t','s','c'),b) ||
       !child(stbl,tag('s','t','c','o'),c))return false;
    sizes=a.data;map=b.data;offsets=c.data;fixedSize=u32(sizes+4);count=u32(sizes+8);
    mapCount=u32(map+4);chunks=u32(offsets+4);
    if(!count || !mapCount || !chunks || u32(map+8)!=1 || u32(map+16)!=1)return false;
    uint64_t sum=0;
    if(fixedSize)sum=(uint64_t)fixedSize*count;
    else {
      uint8_t buf[512];uint32_t i=0;
      while(i<count){
        uint32_t n=min((uint32_t)128,count-i);
        if(!readAt(sizes+12+i*4,buf,n*4))return false;
        for(uint32_t j=0;j<n;j++)
          sum+=((uint32_t)buf[j*4]<<24)|((uint32_t)buf[j*4+1]<<16)|((uint32_t)buf[j*4+2]<<8)|buf[j*4+3];
        i+=n;
      }
    }
    if(!sum || sum>UINT32_MAX)return false;
    bytes=(uint32_t)sum;return true;
  }
  uint32_t sampleSize(uint32_t index){
    if(fixedSize)return fixedSize;
    uint32_t page=index/128;
    if(page!=sizePage){
      uint32_t first=page*128,n=min((uint32_t)128,count-first);
      if(!readAt(sizes+12+first*4,sizeCache,n*4))return 0;
      sizePage=page;
    }
    uint8_t *p=sizeCache+(index%128)*4;
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
  }
  void rewindStream(){logical=0;chunk=0;sample=0;mapIndex=0;chunkOffset=chunkBytes=within=0;}
  bool nextChunk(){
    if(chunk>=chunks || sample>=count)return false;
    ++chunk;
    while(mapIndex+1<mapCount && u32(map+8+(mapIndex+1)*12)<=chunk)++mapIndex;
    uint32_t n=u32(map+12+mapIndex*12);
    if(!n || n>count-sample || u32(map+16+mapIndex*12)!=1)return false;
    chunkOffset=u32(offsets+8+(chunk-1)*4);uint64_t len=0;
    if(fixedSize)len=(uint64_t)n*fixedSize;
    else for(uint32_t j=0;j<n;j++)len+=sampleSize(sample+j);
    if(!len || len>UINT32_MAX || chunkOffset>f.size() || len>f.size()-chunkOffset)return false;
    chunkBytes=(uint32_t)len;within=0;sample+=n;return true;
  }
public:
  ~Mp4Mp3Source(){close();}
  bool open(const char *path) override {
    close();f=SD.open(path);if(!f || f.isDirectory()){close();return false;}
    Box root={0,(uint32_t)f.size(),0},moov,b;
    if(!child(root,tag('m','o','o','v'),moov)){close();return false;}
    uint32_t p=moov.data;
    while(box(p,moov.end,b)){
      if(b.type==tag('t','r','a','k') && track(b)){rewindStream();valid=true;return true;}
    }
    close();return false;
  }
  uint32_t read(void *dst,uint32_t len) override {
    if(!valid || !dst)return 0;
    uint8_t *out=(uint8_t*)dst;uint32_t done=0;
    while(done<len && logical<bytes){
      if(within>=chunkBytes && !nextChunk())break;
      uint32_t n=min(len-done,chunkBytes-within);
      if(!n || !f.seek(chunkOffset+within))break;
      uint32_t got=f.read(out+done,n);if(!got)break;
      within+=got;logical+=got;done+=got;
    }
    return done;
  }
  bool seek(int32_t pos,int dir) override {
    if(!valid)return false;
    int64_t target=dir==SEEK_SET?pos:dir==SEEK_CUR?(int64_t)logical+pos:dir==SEEK_END?(int64_t)bytes+pos:-1;
    if(target<0 || target>bytes)return false;
    if(target<logical)rewindStream();
    while(logical<(uint32_t)target){
      if(within>=chunkBytes && !nextChunk())return false;
      uint32_t n=min((uint32_t)target-logical,chunkBytes-within);
      within+=n;logical+=n;
    }
    return true;
  }
  bool close() override {if(f)f.close();valid=false;bytes=0;sizePage=UINT32_MAX;rewindStream();return true;}
  bool isOpen() override {return valid;}
  uint32_t getSize() override {return bytes;}
  uint32_t getPos() override {return logical;}
};
