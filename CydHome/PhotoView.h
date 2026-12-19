#pragma once
#include <Arduino.h>
#include <SD.h>
#include <TJpg_Decoder.h>
#include <algorithm>
#include <vector>

inline bool photoFile(String p){p.toLowerCase();return p.endsWith(".jpg")||p.endsWith(".jpeg")||p.endsWith(".bmp");}
inline bool videoFile(String p){p.toLowerCase();return p.endsWith(".mp4");}
inline String mediaName(const String &p){return p.substring(p.lastIndexOf('/')+1);}

class MediaList {
public:
  std::vector<String> paths;
  void addDir(const String &dir,bool video){
    File d=SD.open(dir);if(!d || !d.isDirectory()){if(d)d.close();return;}
    File f=d.openNextFile();
    while(f && paths.size()<128){
      if(!f.isDirectory()){
        String n=mediaName(String(f.name()));
        if(video?videoFile(n):photoFile(n)){
          String p=dir=="/"?"/"+n:dir+"/"+n;
          if(std::find(paths.begin(),paths.end(),p)==paths.end())paths.push_back(p);
        }
      }
      f.close();f=d.openNextFile();
    }
    if(f)f.close();d.close();
  }
  void scan(bool video){
    paths.clear();addDir(video?"/Videos":"/Pictures",video);addDir("/",video);
    std::sort(paths.begin(),paths.end(),[](const String &a,const String &b){return a.compareTo(b)<0;});
  }
};

class PhotoView {
  uint16_t *pixels=nullptr;
  int sw=0,sh=0,w=0,h=0;
  static PhotoView *&active(){static PhotoView *p=nullptr;return p;}
  static bool tile(int16_t x,int16_t y,uint16_t tw,uint16_t th,uint16_t *p){
    PhotoView *v=active();if(!v || !v->pixels)return false;
    int x0=(x*v->w+v->sw-1)/v->sw, x1=min(v->w,((x+(int)tw)*v->w+v->sw-1)/v->sw);
    int y0=(y*v->h+v->sh-1)/v->sh, y1=min(v->h,((y+(int)th)*v->h+v->sh-1)/v->sh);
    for(int yy=max(0,y0);yy<y1;yy++)for(int xx=max(0,x0);xx<x1;xx++){
      int sx=xx*v->sw/v->w-x,sy=yy*v->sh/v->h-y;
      if(sx>=0 && sy>=0 && sx<tw && sy<th)v->pixels[yy*v->w+xx]=p[sy*tw+sx];
    }
    return true;
  }
  bool allocate(int iw,int ih){
    if(iw<=0 || ih<=0)return false;
    sw=iw;sh=ih;w=iw;h=ih;
    if(w>304){h=max(1,(int)((int64_t)h*304/w));w=304;}
    if(h>136){w=max(1,(int)((int64_t)w*136/h));h=136;}
    pixels=(uint16_t*)calloc((size_t)w*h,sizeof(uint16_t));return pixels!=nullptr;
  }
  static uint16_t le16(File &f){int a=f.read(),b=f.read();return (uint16_t)((a&255)|((b&255)<<8));}
  static uint32_t le32(File &f){uint32_t a=le16(f);return a|((uint32_t)le16(f)<<16);}
  bool bmp(const String &path){
    File f=SD.open(path);if(!f)return false;
    if(le16(f)!=0x4D42){f.close();return false;}
    le32(f);le32(f);uint32_t offset=le32(f),header=le32(f);
    int32_t iw=(int32_t)le32(f),ih=(int32_t)le32(f);
    uint16_t planes=le16(f),bits=le16(f);uint32_t compression=le32(f);
    if(header<40 || iw<=0 || iw>16384 || ih==0 || ih < -16384 || ih>16384 ||
       planes!=1 || bits!=24 || compression!=0){f.close();return false;}
    int height=ih<0?-ih:ih;
    if(!allocate(iw,height)){f.close();return false;}
    uint32_t stride=((uint32_t)iw*3+3)&~3u;
    uint8_t *row=(uint8_t*)malloc(stride);
    if(!row){f.close();return false;}
    for(int y=0;y<h;y++){
      int sy=y*height/h;if(ih>0)sy=height-1-sy;
      if(!f.seek(offset+(uint32_t)sy*stride) || f.read(row,stride)!=stride){
        free(row);f.close();return false;
      }
      for(int x=0;x<w;x++){
        int i=(x*iw/w)*3;uint8_t b=row[i],g=row[i+1],r=row[i+2];
        pixels[y*w+x]=((r&248)<<8)|((g&252)<<3)|(b>>3);
      }
    }
    free(row);
    f.close();return true;
  }
public:
  ~PhotoView(){close();}
  void close(){free(pixels);pixels=nullptr;w=h=sw=sh=0;}
  bool open(const String &path){
    close();String lower=path;lower.toLowerCase();
    if(lower.endsWith(".bmp")){bool ok=bmp(path);if(!ok)close();return ok;}
    uint16_t jw=0,jh=0;
    if(TJpgDec.getSdJpgSize(&jw,&jh,path.c_str())!=JDR_OK || !jw || !jh)return false;
    int scale=1;
    while(scale<8 && ((jw+scale-1)/scale>304 || (jh+scale-1)/scale>136))scale*=2;
    int iw=(jw+scale-1)/scale,ih=(jh+scale-1)/scale;
    if(!allocate(iw,ih))return false;
    TJpgDec.setJpgScale(scale);TJpgDec.setSwapBytes(false);TJpgDec.setCallback(tile);
    active()=this;JRESULT result=TJpgDec.drawSdJpg(0,0,path.c_str());active()=nullptr;
    if(result!=JDR_OK){close();return false;}return true;
  }
  const uint16_t *data() const{return pixels;}
  int width() const{return w;}
  int height() const{return h;}
};
