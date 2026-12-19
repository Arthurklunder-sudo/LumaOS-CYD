#pragma once
#include <Adafruit_GFX.h>
#include <esp_heap_caps.h>

// A full-screen RGB565 sprite when memory permits, otherwise a reusable strip.
class ScreenSprite : public Adafruit_GFX {
  uint16_t *pixels=nullptr;
  uint16_t fallback[320*8];
  int capacity=8, top=0, rows=8;
public:
  ScreenSprite():Adafruit_GFX(320,240){pixels=fallback;}
  void begin(){
    const size_t full=320*240*sizeof(uint16_t);
    pixels=(uint16_t*)heap_caps_malloc(full,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!pixels && heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>full+100000)
      pixels=(uint16_t*)heap_caps_malloc(full,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    if(pixels){capacity=240;rows=240;return;}
    pixels=(uint16_t*)heap_caps_malloc(320*32*sizeof(uint16_t),MALLOC_CAP_8BIT);
    if(pixels){capacity=32;rows=32;}
    else {pixels=fallback;capacity=8;rows=8;}
  }
  int bandHeight() const {return capacity;}
  void band(int y,int h){top=y;rows=h;}
  uint16_t *data(){return pixels;}
  void blit(int x,int y,int w,int h,const uint16_t *src){
    if(!src || w<=0 || h<=0)return;
    int x0=max(0,x),x1=min(320,x+w),y0=max(top,y),y1=min(top+rows,y+h);
    if(x1<=x0 || y1<=y0)return;
    for(int yy=y0;yy<y1;yy++)
      memcpy(pixels+(yy-top)*320+x0,src+(yy-y)*w+(x0-x),(x1-x0)*sizeof(uint16_t));
  }
  void drawPixel(int16_t x,int16_t y,uint16_t c) override {
    if(x>=0 && x<320 && y>=top && y<top+rows)pixels[(y-top)*320+x]=c;
  }
  void fillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t c) override {
    int x0=max(0,(int)x),x1=min(320,(int)x+w);
    int y0=max(top,(int)y),y1=min(top+rows,(int)y+h);
    if(x0>=x1 || y0>=y1)return;
    for(int yy=y0;yy<y1;yy++){
      uint16_t *p=pixels+(yy-top)*320+x0;
      for(int xx=x0;xx<x1;xx++)*p++=c;
    }
  }
  void drawFastHLine(int16_t x,int16_t y,int16_t w,uint16_t c) override {fillRect(x,y,w,1,c);}
  void drawFastVLine(int16_t x,int16_t y,int16_t h,uint16_t c) override {fillRect(x,y,1,h,c);}
  void fillScreen(uint16_t c) override {fillRect(0,0,320,240,c);}
};
