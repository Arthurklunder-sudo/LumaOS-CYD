#pragma once
#include <Arduino.h>
#include <SD.h>
#include <vector>
#include <algorithm>
#include <new>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <driver/dac_continuous.h>
#include <driver/dac_oneshot.h>
#include <AudioOutput.h>
#include <AudioFileSourceSD.h>
#include <AudioGenerator.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include "Mp4Mp3Source.h"

// Only GPIO26 is used. GPIO25 belongs to the touch controller.
class CydDacOutput : public AudioOutput {
  dac_continuous_handle_t dac=nullptr;
  uint8_t buf[1024];
  size_t used=0;
  int rate=44100, budget=0;
  bool openDac() {
    if(dac) return true;
    dac_continuous_config_t cfg={};
    cfg.chan_mask=DAC_CHANNEL_MASK_CH1;
    cfg.desc_num=8; cfg.buf_size=1024; cfg.freq_hz=rate;
    cfg.clk_src=DAC_DIGI_CLK_SRC_APLL;
    cfg.chan_mode=DAC_CHANNEL_MODE_SIMUL;
    if(dac_continuous_new_channels(&cfg,&dac)!=ESP_OK) {dac=nullptr;failed=true;return false;}
    if(dac_continuous_enable(dac)!=ESP_OK) {
      dac_continuous_del_channels(dac);dac=nullptr;failed=true;return false;
    }
    return true;
  }
  bool send() {
    size_t written=0;
    if(dac_continuous_write(dac,buf,sizeof(buf),&written,-1)!=ESP_OK || written!=sizeof(buf)) {
      failed=true;return false;
    }
    used=0;return true;
  }
public:
  int volume=30, limit=8;
  bool failed=false;
  void allowFrame() {budget=4096;}
  bool begin() override {failed=false;used=0;return true;}
  bool SetRate(int hz) override {
    if(hz<8000 || hz>48000){failed=true;return false;}
    if(hz!=rate) {stop();rate=hz;}
    hertz=hz;return true;
  }
  bool SetChannels(int ch) override {channels=ch;return ch==1 || ch==2;}
  bool ConsumeSample(int16_t sample[2]) override {
    if(budget<=0 || failed) return false;
    if(!openDac()) return false;
    int32_t mono=((int32_t)sample[0]+sample[1])/2;
    int v=128+(mono*volume*limit)/(10000*256);
    buf[used++]=(uint8_t)constrain(v,0,255);
    budget--;
    if(used==sizeof(buf) && !send()) return false;
    return true;
  }
  bool stop() override {
    if(dac) {
      if(used && !failed) {memset(buf+used,128,sizeof(buf)-used);send();}
      dac_continuous_disable(dac);dac_continuous_del_channels(dac);dac=nullptr;
    }
    used=0;
    pinMode(26,OUTPUT);digitalWrite(26,LOW);
    return true;
  }
};

inline void playUiTone(int hz,int ms) {
  static const int8_t wave[32]={0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25,0,-25,-49,-71,-90,-106,-117,-125,-127,-125,-117,-106,-90,-71,-49,-25};
  dac_oneshot_handle_t dac=nullptr;
  dac_oneshot_config_t cfg={};cfg.chan_id=DAC_CHAN_1;
  if(dac_oneshot_new_channel(&cfg,&dac)!=ESP_OK) return;
  uint32_t phase=0,start=micros();
  int count=ms*20;
  for(int i=0;i<count;i++) {
    bool second=i>=count*45/100;
    int local=second?i-count*45/100:i;
    int length=second?count-count*45/100:count*45/100;
    int env=min(1000,min(local*10,(length-1-local)*8));
    uint32_t step=(uint32_t)(((uint64_t)(second?hz*5/4:hz)<<32)/20000);
    int v=128+(wave[phase>>27]*4*env)/(127*1000);
    dac_oneshot_output_voltage(dac,(uint8_t)v);phase+=step;
    uint32_t elapsed=micros()-start,target=(i+1)*50;
    if(elapsed<target) delayMicroseconds(target-elapsed);
  }
  // Ramp the DC level down before releasing the pin.
  for(int v=128;v>=0;v-=4){dac_oneshot_output_voltage(dac,v);delayMicroseconds(60);}
  dac_oneshot_del_channel(dac);pinMode(26,OUTPUT);digitalWrite(26,LOW);
}

// The decoder and DAC run independently of screen drawing and touch polling.
class MusicEngine {
  CydDacOutput output;
  AudioFileSource *source=nullptr;
  AudioGenerator *decoder=nullptr;
  SemaphoreHandle_t mutex=nullptr;
  std::atomic<bool> ended{false};
  void lock(){if(mutex)xSemaphoreTake(mutex,portMAX_DELAY);}
  void unlock(){if(mutex)xSemaphoreGive(mutex);}
  void releaseLocked() {
    if(decoder){decoder->stop();delete decoder;decoder=nullptr;}
    output.stop();
    if(source){source->close();delete source;source=nullptr;}
  }
  static void workerEntry(void *arg){static_cast<MusicEngine*>(arg)->worker();}
  void worker(){
    for(;;){
      lock();
      bool active=playing.load() && decoder;
      if(active){
        output.allowFrame();
        bool ok=decoder->loop();
        if(!ok || output.failed){
          playing.store(false);ended.store(true);
        }
      }
      unlock();
      if(!active) vTaskDelay(pdMS_TO_TICKS(5) ? pdMS_TO_TICKS(5) : 1);
      else taskYIELD();
    }
  }
  bool startLocked(int i){
    releaseLocked();playing.store(false);paused=false;ended.store(false);error="";
    if(i<0 || i>=(int)tracks.size())return false;
    index=i;
    source=new(std::nothrow) AudioFileSourceSD(tracks[i].c_str());
    String p=tracks[i];p.toLowerCase();
    if(p.endsWith(".mp3")) decoder=new(std::nothrow) AudioGeneratorMP3();
    else decoder=new(std::nothrow) AudioGeneratorWAV();
    output.volume=volume;output.limit=gainLimit;
    if(!source || !source->isOpen() || !decoder || !decoder->begin(source,&output)){
      releaseLocked();error="Kan bestand niet afspelen";return false;
    }
    playing.store(true);return true;
  }
public:
  std::vector<String> tracks;
  int index=0,volume=30,gainLimit=8;
  std::atomic<bool> playing{false};
  bool paused=false;
  String error="";
  bool begin(){
    mutex=xSemaphoreCreateMutex();
    if(!mutex){error="Geen audio-geheugen";return false;}
    if(xTaskCreatePinnedToCore(workerEntry,"music",8192,this,3,nullptr,0)!=pdPASS){
      vSemaphoreDelete(mutex);mutex=nullptr;error="Audio taak niet gestart";return false;
    }
    return true;
  }
  bool isMusic(String p){p.toLowerCase();return p.endsWith(".mp3") || p.endsWith(".wav");}
  String title(){
    if(tracks.empty() || index<0 || index>=(int)tracks.size())return "";
    String s=tracks[index];return s.substring(s.lastIndexOf('/')+1);
  }
  void stopAll(){
    lock();playing.store(false);ended.store(false);paused=false;releaseLocked();unlock();
  }
  void playlist(const String &dir,const String &selected=""){
    stopAll();tracks.clear();index=0;error="";
    File d=SD.open(dir);
    if(!d || !d.isDirectory()){error="Map niet beschikbaar";return;}
    File f=d.openNextFile();
    while(f && tracks.size()<128){
      String n=f.name();n=n.substring(n.lastIndexOf('/')+1);
      if(!f.isDirectory() && isMusic(n))tracks.push_back(dir=="/"?"/"+n:dir+"/"+n);
      f.close();f=d.openNextFile();
    }
    if(f)f.close();d.close();
    if(selected.length() && std::find(tracks.begin(),tracks.end(),selected)==tracks.end()){
      if(tracks.size()>=128)tracks.pop_back();
      tracks.push_back(selected);
    }
    std::sort(tracks.begin(),tracks.end(),[](const String &a,const String &b){return a.compareTo(b)<0;});
    for(size_t i=0;i<tracks.size();i++)if(tracks[i]==selected)index=i;
    if(tracks.empty())error="Geen MP3 of WAV gevonden";
  }
  bool singleMp4(const String &path){
    if(!mutex){error="Audio taak niet gestart";return false;}
    lock();playing.store(false);ended.store(false);paused=false;releaseLocked();
    tracks.clear();tracks.push_back(path);index=0;error="";
    source=new(std::nothrow) Mp4Mp3Source();
    if(!source || !source->open(path.c_str())){
      releaseLocked();error="Geen MP3";unlock();return false;
    }
    decoder=new(std::nothrow) AudioGeneratorMP3();
    output.volume=volume;output.limit=gainLimit;
    if(!decoder || !decoder->begin(source,&output)){
      releaseLocked();error="Audio fout";unlock();return false;
    }
    playing.store(true);unlock();return true;
  }
  bool start(int i){
    if(!mutex){error="Audio taak niet gestart";return false;}
    lock();bool ok=startLocked(i);unlock();return ok;
  }
  void toggle(){
    if(playing.load()){
      lock();playing.store(false);ended.store(false);paused=true;output.stop();unlock();
    }else if(paused){
      lock();paused=false;playing.store(true);unlock();
    }else if(!tracks.empty())start(index);
  }
  void skip(int delta){
    if(tracks.empty())return;
    int n=tracks.size();start((index+delta+n)%n);
  }
  void setVolume(int v){
    lock();volume=constrain(v,0,100);output.volume=volume;unlock();
  }
  void setLimit(int v){
    lock();gainLimit=constrain(v,1,35);output.limit=gainLimit;unlock();
  }
  bool pump(){
    if(!ended.exchange(false))return false;
    lock();
    bool failed=output.failed;releaseLocked();paused=false;
    if(failed)error="Audio-uitgang niet beschikbaar";
    else if(index+1<(int)tracks.size())startLocked(index+1);
    unlock();return true;
  }
  int progress(){
    lock();int p=0;
    if(source && source->getSize())p=(uint64_t)source->getPos()*100/source->getSize();
    unlock();return p;
  }
};
