#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SD.h>
#include <Preferences.h>
#include <math.h>
#include <vector>
#include <utility>
#include "Player.h"
#include "Reader.h"
#include "Extras.h"
#include "ScreenSprite.h"
#include "PocketApps.h"
#include "PhotoView.h"
#include "SmallVideo.h"

// ESP32-2432S028 2USB, ST7789 + resistive touch revision.
constexpr int TFT_SCK=14,TFT_MISO=12,TFT_MOSI=13,TFT_CS=15,TFT_DC=2;
constexpr int BL=21, TC=25, TI=32, TO=39, TCS=33, IRQ=36;
constexpr int SD_SCK=18,SD_MISO=19,SD_MOSI=23,SD_CS=5, AUDIO=26;
SPIClass lcdBus(HSPI), cardBus(VSPI);
Adafruit_ST7789 lcd(&lcdBus,TFT_CS,TFT_DC,-1);
ScreenSprite gfx;
Preferences prefs;
uint16_t bg, panel, fg, muted, accent;
int brightness=75;
bool dark=true, sounds=true, card=false, inverted=false;
int soundPreset=0, timeoutSeconds=0;
const int pitches[]={660,1100,1600};
const int timeouts[]={0,30,60,120};
unsigned long lastActivity=0;
bool dimmed=false;
int settingsPage=0;
enum Page { HOME, SETTINGS, FILES, PREVIEW, INFO, CAL, PLAYER, BOOKS, READER, WATCH, COLORS, SNAKE, MEMORY, CALCULATOR, TIMER, DICE, REACTION, GALLERY, VIDEOS, PHOTO, VIDEO };
Page page=HOME;
MusicEngine music;
EpubReader reader;
SnakeGame snake;
MemoryGame memoryGame;
Watch watch;
PocketCalculator calculator;
KitchenTimer kitchen;
ReactionGame reaction;
MediaList media;
PhotoView photo;
SmallVideo video;
bool videoHasAudio=false;
String videoAudioMessage;
int mediaOffset=0,mediaIndex=0;
String mediaPath,mediaError;
int diceValue=1; bool diceRolled=false;
int homePage=0, accentIndex=0, gainIndex=0, speedIndex=1;
const int gainLimits[]={8,15,25}, speeds[]={220,160,105};
String folderStatus="Maak";
int memoryTap=-1;
uint32_t memoryTapUntil=0, lastWatchDraw=0;
std::vector<String> bookFiles;
int bookOffset=0, readerSize=1;
String bookPath;
std::vector<std::pair<int,uint32_t>> readHistory;
unsigned long lastPlayerRefresh=0;
int calStep=0;
struct Raw { int x,y; };
Raw points[3];
bool rawTouch(Raw &r);
void handle(int x,int y,Raw r);
float ax=0,ay=0,ac=0,bx=0,by=0,bc=0;
bool calibrated=false;
String folder="/", currentFile="", previewText="";
std::vector<uint32_t> previewHistory;
uint32_t nextPreview=0;
bool previewMore=false;
int fileOffset=0;
uint32_t previewOffset=0;
constexpr int ROWS=5;
struct Entry { String name; bool dir; };
Entry entries[ROWS];
int countEntries=0;
bool lastDown=false;
unsigned long lastTap=0;

uint16_t edge=0;
uint16_t blend565(uint16_t a,uint16_t b,int t) {
  int r=((a>>11)*(100-t)+(b>>11)*t)/100;
  int g=(((a>>5)&63)*(100-t)+((b>>5)&63)*t)/100;
  int bl=((a&31)*(100-t)+(b&31)*t)/100;
  return (r<<11)|(g<<5)|bl;
}
void palette() {
  bg=dark?0x1124:0xE71F; panel=dark?0x2149:0xFFDF;
  fg=dark?0xFFFF:0x1085; muted=dark?0xB6DA:0x4A6C;
  const uint16_t da[]={0x3D77,0x52B5,0xA45F,0x35D0,0xF48A,0xF2D7};
  const uint16_t la[]={0x035A,0x324E,0x683A,0x056B,0xA980,0xA226};
  accent=dark?da[accentIndex]:la[accentIndex]; edge=dark?0x426C:0xA55B;
}
void desktop() {
  // Layered, quiet Plasma-style wallpaper, drawn into the sprite.
  uint16_t top=dark?0x19D1:0xE73F, bottom=dark?0x0845:0xC6DF;
  for(int i=0;i<30;i++) gfx.fillRect(0,i*8,320,8,blend565(top,bottom,i*100/29));
  gfx.fillCircle(301,18,61,blend565(top,accent,12));
  gfx.fillCircle(312,6,49,blend565(top,accent,17));
  gfx.fillCircle(10,240,43,blend565(bottom,accent,13));
}
void label(const String &s,int x,int y,int size,uint16_t color) {
  gfx.setTextSize(size); gfx.setTextColor(color); gfx.setCursor(x,y); gfx.print(s);
}
String clip(String s,int n) { if ((int)s.length()>n) return s.substring(0,n-2)+".."; return s; }
void sound() { if(sounds && !music.playing) playUiTone(pitches[soundPreset],42); }
void fitLabel(String s,int x,int y,int w,int size,uint16_t color) {
  int n=w/(6*size);
  if((int)s.length()>n) s=n>2?s.substring(0,n-2)+"..":"";
  label(s,x,y,size,color);
}
void surface(int x,int y,int w,int h,int radius=9) {
  if(w<2 || h<2)return;
  radius=min(radius,min(w,h)/2);
  gfx.fillRoundRect(x,y+2,w,h,radius,blend565(bg,0,35));
  gfx.fillRoundRect(x,y,w,h,radius,panel);
  gfx.drawRoundRect(x,y,w,h,radius,edge);
  if(w>30 && h>25) gfx.drawFastHLine(x+radius,y+1,w-2*radius,blend565(panel,accent,32));
}
void base(const String &title) {
  desktop();
  surface(6,3,308,42,10);
  label("LUMA / PLASMA",16,8,1,muted);
  fitLabel(title,16,22,213,2,fg);
  gfx.fillRoundRect(3,210,314,29,10,panel);
  gfx.drawRoundRect(3,210,314,29,10,edge);
  gfx.fillRoundRect(7,213,90,23,7,blend565(panel,accent,14));
  gfx.drawRoundRect(7,213,90,23,7,edge);
  gfx.fillRoundRect(112,213,96,23,7,blend565(panel,accent,20));
  label("< Terug",24,221,1,fg);label("Home",148,221,1,fg);
  gfx.fillCircle(294,224,5,accent);
}
void tile(int x,int y,int w,int h,const String &s) {
  gfx.fillRoundRect(x,y,w,h,9,panel); label(s,x+10,y+12,2,fg);
}
void icon(int x,int y,int kind) {
  if(kind==0) {
    gfx.drawCircle(x+12,y+12,9,accent); gfx.drawCircle(x+12,y+12,4,accent);
    for(int i=0;i<8;i++){float a=i*0.785398f; gfx.drawLine(x+12+9*cos(a),y+12+9*sin(a),x+12+12*cos(a),y+12+12*sin(a),accent);}
  } else {
    gfx.drawRoundRect(x,y+5,26,18,3,accent); gfx.drawFastHLine(x+3,y+3,11,accent);
  }
}
void appGlyph(int x,int y,int i) {
  uint16_t c=accent;
  switch(i){
    case 0:
      for(int k=0;k<3;k++){gfx.drawFastHLine(x+3,y+5+k*8,22,c);gfx.fillCircle(x+8+k*6,y+5+k*8,3,fg);}break;
    case 1:
      gfx.fillRoundRect(x+2,y+7,26,17,3,c);gfx.fillRoundRect(x+4,y+4,11,8,2,c);break;
    case 2:
      gfx.fillCircle(x+7,y+22,4,c);gfx.fillCircle(x+20,y+18,4,c);
      gfx.drawFastVLine(x+10,y+5,17,c);gfx.drawFastVLine(x+23,y+2,16,c);
      gfx.drawLine(x+10,y+5,x+23,y+2,c);break;
    case 3:
      gfx.drawRoundRect(x+4,y+2,23,25,3,c);gfx.drawFastVLine(x+9,y+4,21,c);
      gfx.drawFastHLine(x+13,y+9,9,c);gfx.drawFastHLine(x+13,y+13,9,c);break;
    case 4:
      gfx.drawCircle(x+15,y+15,12,c);gfx.drawLine(x+15,y+15,x+15,y+7,c);
      gfx.drawLine(x+15,y+15,x+22,y+18,c);break;
    case 5:
      gfx.fillCircle(x+8,y+8,5,c);gfx.fillCircle(x+21,y+8,5,0xFBE0);gfx.fillCircle(x+15,y+21,5,0xF81F);break;
    case 6:
      for(int k=0;k<4;k++)gfx.fillRoundRect(x+2+k*6,y+12-(k%2)*5,8,8,3,c);break;
    case 7:
      for(int k=0;k<4;k++)gfx.fillRoundRect(x+3+(k%2)*13,y+3+(k/2)*13,11,11,3,c);break;
    case 8:
      gfx.drawRoundRect(x+4,y+2,23,26,3,c);gfx.fillRect(x+8,y+5,15,5,c);
      for(int k=0;k<6;k++)gfx.fillCircle(x+9+(k%3)*6,y+15+(k/3)*6,2,c);break;
    case 9:
      gfx.drawCircle(x+15,y+16,11,c);gfx.fillRect(x+11,y+1,8,3,c);
      gfx.drawLine(x+15,y+16,x+20,y+10,c);break;
    case 10:
      gfx.drawRoundRect(x+3,y+3,25,25,5,c);
      for(int k=0;k<5;k++){const int dx[]={8,22,15,8,22},dy[]={8,8,15,22,22};gfx.fillCircle(x+dx[k],y+dy[k],2,c);}break;
    case 11:
      gfx.drawCircle(x+15,y+15,12,c);gfx.drawCircle(x+15,y+15,7,c);gfx.fillCircle(x+15,y+15,3,c);break;
    case 12:
      gfx.drawRoundRect(x+2,y+4,27,23,4,c);gfx.fillCircle(x+21,y+10,3,c);
      gfx.fillTriangle(x+5,y+23,x+13,y+12,x+20,y+23,c);break;
    case 13:
      gfx.drawRoundRect(x+2,y+4,27,23,4,c);gfx.fillTriangle(x+12,y+9,x+12,y+22,x+22,y+15,c);break;
  }
}
void home() {
  base("Plasma desktop");
  surface(241,8,65,30,8);fitLabel(String(homePage+1)+"/4 >",249,19,51,1,accent);
  const char* names[]={"Instellingen","Bestanden","Muziek","E-reader","Stopwatch","Kleurstudio","Snake","Geheugen","Rekenmachine","Timer","Dobbelsteen","Reactiespel","Foto's","Video"};
  const char* hints[]={"Systeem","SD-kaart","Speler","EPUB","Tijd","Thema","Spel","Spel","Rekenen","Aftellen","Willekeurig","Snelheid","Galerij","MP4"};
  for(int j=0;j<4;j++){
    int i=homePage*4+j,x=8+(j%2)*156,y=55+(j/2)*72;
    if(i>=14)continue;
    surface(x,y,148,66,12);
    gfx.fillRoundRect(x+8,y+10,38,44,10,blend565(bg,accent,17));
    appGlyph(x+12,y+17,i);
    fitLabel(names[i],x+51,y+20,91,1,fg);
    fitLabel(hints[i],x+51,y+35,91,1,accent);
  }
}
void playerProgress() {
  int percent=constrain(music.progress(),0,100);
  gfx.fillRect(122,138,178,10,panel);
  gfx.fillRoundRect(122,125,181,10,5,bg);
  if(percent>0) gfx.fillRoundRect(122,125,max(4,181*percent/100),10,4,accent);
  fitLabel(String(percent)+"%",122,139,60,1,muted);
}
void player() {
  base("Muziek");
  surface(8,53,304,99);
  gfx.fillRoundRect(14,59,96,87,9,bg);
  gfx.fillCircle(60,102,34,accent);
  for(int r=9;r<32;r+=5) gfx.drawCircle(60,102,r,bg);
  gfx.fillCircle(60,102,7,panel);gfx.fillCircle(60,102,2,fg);
  String name=music.title();
  if(name.length()) {
    fitLabel(name.substring(0,min(28,(int)name.length())),122,68,178,1,fg);
    if(name.length()>28) fitLabel(name.substring(28),122,81,178,1,fg);
    fitLabel(String(music.playing?"Speelt":music.paused?"Gepauzeerd":"Geselecteerd")+" / "+String(music.volume)+"%",122,99,178,1,accent);
    playerProgress();
  } else {
    fitLabel(music.error.length()?music.error:"Kies een MP3 of WAV",122,74,178,1,fg);
    fitLabel("Via Bestanden",122,96,178,1,muted);
  }
  const char* captions[]={"Zachter","Vorige","", "Volgende","Harder"};
  for(int i=0;i<5;i++) {
    int x=8+i*61;
    surface(x,157,59,47,7);
    if(i==2) {
      if(music.playing){gfx.fillRect(x+23,163,5,15,accent);gfx.fillRect(x+32,163,5,15,accent);}
      else gfx.fillTriangle(x+25,163,x+25,179,x+39,171,accent);
    } else fitLabel(i==0?"-":i==4?"+":i==1?"|<":">>",x+19,162,30,2,accent);
    fitLabel(i==2?(music.playing?"Pauze":"Speel"):captions[i],x+5,186,49,1,fg);
  }
}
void settings() {
  base("Instellingen");
  const char* names[3][5]={
    {"Geluid","Helderheid","Thema","Touch kalibreren","Meer opties"},
    {"Toon kiezen","Geluid testen","Scherm uit na","Apparaatinfo","Schermkleuren"},
    {"Kleurinversie","SD-mappen maken","Muziekgrens","Spelsnelheid","Terug naar opties"}
  };
  String vals[3][5]={
    {sounds?"Aan":"Uit",String(brightness)+"%",dark?"Donker":"Licht","Start",">"},
    {String(soundPreset+1),"Speel",timeoutSeconds?String(timeoutSeconds)+"s":"Nooit","Bekijk",">"},
    {inverted?"Aan":"Uit",folderStatus,String(gainLimits[gainIndex])+"%",speedIndex==0?"Rustig":speedIndex==1?"Normaal":"Snel","<"}
  };
  for(int i=0;i<5;i++){
    int y=51+i*31;surface(8,y,304,27,7);
    gfx.fillRoundRect(14,y+5,17,17,5,blend565(panel,accent,25));
    gfx.fillCircle(22,y+13,3,accent);
    fitLabel(names[settingsPage][i],39,y+9,178,1,fg);
    gfx.fillRoundRect(222,y+4,82,19,6,blend565(panel,accent,15));
    fitLabel(vals[settingsPage][i],229,y+9,71,1,accent);
  }
}
void makeFolders(){
  if(!card){folderStatus="Geen SD";return;}
  const char* dirs[]={"/Music","/epub","/Documents","/Pictures","/Games","/Videos"};
  int ok=0;
  for(const char* d:dirs){
    if(!SD.exists(d))SD.mkdir(d);
    File f=SD.open(d);if(f && f.isDirectory())ok++;if(f)f.close();
  }
  folderStatus=String(ok)+"/6 klaar";
}
String fullPath(const String &name) { return folder=="/"?"/"+name:folder+"/"+name; }
String basenameOnly(String s) { int p=s.lastIndexOf('/'); return p>=0?s.substring(p+1):s; }
void scan() {
  countEntries=0;
  if(!card) return;
  File d=SD.open(folder);
  if(!d || !d.isDirectory()) { if(d) d.close(); return; }
  File f=d.openNextFile();
  while(f) {
    if(countEntries>=fileOffset && countEntries<fileOffset+ROWS)
      entries[countEntries-fileOffset]={basenameOnly(String(f.name())),f.isDirectory()};
    countEntries++;
    f.close(); f=d.openNextFile();
  }
  if(f) f.close(); d.close();
}
void files() {
  base("Bestanden");
  surface(8,50,304,15,5);
  fitLabel(folder,15,54,290,1,muted);
  if(!card) { surface(8,76,304,44);fitLabel("Geen SD - tik om te proberen",18,92,280,1,fg); return; }
  if(countEntries==0) {surface(8,76,304,44);fitLabel("Map is leeg",18,90,280,2,muted);}
  for(int i=0;i<ROWS && fileOffset+i<countEntries;i++) {
    Entry &e=entries[i]; int y=67+i*26;
    surface(8,y,304,24,4);
    label(e.dir?"MAP":music.isMusic(e.name)?"AUD":"FILE",15,y+8,1,accent);
    fitLabel(e.name,48,y+6,255,1,fg);
  }
  if(fileOffset>0) {gfx.drawRoundRect(8,196,74,14,4,muted);label("< Vorige",14,199,1,accent);}
  if(fileOffset+ROWS<countEntries) {gfx.drawRoundRect(235,196,77,14,4,muted);label("Volgende >",242,199,1,accent);}
}
bool isText(String s) {
  s.toLowerCase(); return s.endsWith(".txt")||s.endsWith(".csv")||s.endsWith(".json")||s.endsWith(".md")||s.endsWith(".log")||s.endsWith(".ini");
}
void loadPreview() {
  previewText=""; previewMore=false;
  File f=SD.open(currentFile);
  if(!f) { previewText="Kan bestand niet openen."; return; }
  f.seek(previewOffset);
  int row=0,col=0;
  while(f.available() && row<16) {
    int c=f.read();
    if(c=='\r') continue;
    if(c=='\n') { previewText+='\n'; row++;col=0; }
    else {
      previewText+=(char)((c>=32&&c<127)?c:' ');
      if(++col==49) {previewText+='\n';row++;col=0;}
    }
  }
  nextPreview=f.position(); previewMore=f.available(); f.close();
}
void preview() {
  base("Voorbeeld"); surface(8,50,304,16,5); fitLabel(basenameOnly(currentFile),15,54,290,1,muted);
  surface(8,67,304,128,5);
  gfx.setTextSize(1); gfx.setTextColor(fg); gfx.setCursor(10,68);
  int col=0,row=0;
  for(unsigned i=0;i<previewText.length() && row<16;i++){
    char c=previewText[i]; if(c=='\n'){gfx.setCursor(10,68+(++row)*8); col=0; continue;}
    gfx.print(c); ++col;
  }
  if(!previewHistory.empty()) {gfx.drawRoundRect(8,196,74,14,4,muted);label("< Vorige",14,199,1,accent);}
  if(previewMore) {gfx.drawRoundRect(235,196,77,14,4,muted);label("Volgende >",242,199,1,accent);}
}
void info() {
  base("Apparaatinfo");
  surface(8,53,304,150);
  label("LumaOS 0.3.0",14,65,2,fg);
  label("ESP32 / 320 x 240",14,94,2,muted);
  label(card?"SD: aangesloten":"SD: niet beschikbaar",14,125,2,fg);
  label("SD vernieuwen",14,172,2,accent);
}
void calibrationScreen() {
  gfx.fillScreen(bg); surface(8,3,304,44,8); label("Touch kalibratie",16,9,2,fg);
  label("Tik op het kruis",16,32,1,muted);
  const int xs[]={25,295,25}, ys[]={60,60,215};
  int x=xs[calStep], y=ys[calStep];
  gfx.drawCircle(x,y,9,accent); gfx.drawFastHLine(x-12,y,25,accent); gfx.drawFastVLine(x,y-12,25,accent);
}
String bookMessage;
bool isEpub(String s) {s.toLowerCase();return s.endsWith(".epub");}
void scanBooks() {
  bookFiles.clear();bookMessage="";bookOffset=0;
  if(!card){bookMessage="Geen SD-kaart";return;}
  File d=SD.open("/epub");
  if(!d || !d.isDirectory()){if(d)d.close();bookMessage="Map /epub ontbreekt";return;}
  File f=d.openNextFile();
  while(f && bookFiles.size()<256){
    String n=f.name();n=n.substring(n.lastIndexOf('/')+1);
    if(!f.isDirectory() && isEpub(n))bookFiles.push_back("/epub/"+n);
    f.close();f=d.openNextFile();
  }
  if(f)f.close();d.close();
  std::sort(bookFiles.begin(),bookFiles.end(),[](const String &a,const String &b){return a.compareTo(b)<0;});
  if(bookFiles.empty())bookMessage="Geen EPUB-bestanden";
}
int readCols(){return readerSize==2?23:46;}
int readRows(){return readerSize==2?7:10;}
void renderBook(int ch,uint32_t off,bool save) {
  if(reader.render(ch,off,readCols(),readRows()) && save) {
    prefs.putString("readBook",bookPath);prefs.putInt("readCh",ch);prefs.putUInt("readOff",off);
  }
}
void openBook(const String &p) {
  music.stopAll();bookPath=p;readHistory.clear();
  if(!reader.open(p)){String err=reader.error;scanBooks();bookMessage=err;page=BOOKS;return;}
  int ch=0;uint32_t off=0;
  if(prefs.getString("readBook","")==p) {
    ch=constrain(prefs.getInt("readCh",0),0,reader.count()-1);
    off=prefs.getUInt("readOff",0);
  }
  renderBook(ch,off,true);page=READER;
}
void nextBookPage() {
  if(reader.more) {
    if(readHistory.size()>=128) readHistory.erase(readHistory.begin());
    readHistory.push_back({reader.chapter,reader.offset});
    renderBook(reader.chapter,reader.nextOffset,true);
  } else if(reader.chapter+1<reader.count()) {
    readHistory.push_back({reader.chapter,reader.offset});
    renderBook(reader.chapter+1,0,true);
  }
}
void previousBookPage() {
  if(!readHistory.empty()) {
    auto p=readHistory.back();readHistory.pop_back();renderBook(p.first,p.second,true);return;
  }
  int ch=reader.chapter;uint32_t target=reader.offset;
  if(!target && ch==0)return;
  if(!target){ch--;target=UINT32_MAX;}
  uint32_t prev=0,off=0;
  for(int i=0;i<20000;i++) {
    if(!reader.render(ch,off,readCols(),readRows()))break;
    if(!reader.more || reader.nextOffset>=target || reader.nextOffset<=off){prev=off;break;}
    prev=off;off=reader.nextOffset;prev=off;
  }
  renderBook(ch,prev,true);
}
void books() {
  base("Boekenbibliotheek");
  surface(8,50,304,16,5);fitLabel("/epub",15,54,280,1,muted);
  if(bookMessage.length()){surface(8,76,304,44);fitLabel(bookMessage,18,92,280,1,fg);return;}
  for(int i=0;i<5 && bookOffset+i<(int)bookFiles.size();i++){
    int y=67+i*26;surface(8,y,304,24,4);
    label("EPUB",15,y+8,1,accent);
    String p=bookFiles[bookOffset+i];fitLabel(p.substring(p.lastIndexOf('/')+1),51,y+6,254,1,fg);
  }
  if(bookOffset>0){gfx.drawRoundRect(8,196,74,14,4,edge);label("< Vorige",14,199,1,accent);}
  if(bookOffset+5<(int)bookFiles.size()){gfx.drawRoundRect(235,196,77,14,4,edge);label("Volgende >",242,199,1,accent);}
}
void reading() {
  base("E-reader");
  surface(8,51,304,133,9);
  int size=readerSize, step=size==2?17:12, y=59;
  int start=0;
  while(start<(int)reader.text.length() && y+(size==2?16:8)<=183) {
    int end=reader.text.indexOf('\n',start);if(end<0)end=reader.text.length();
    fitLabel(reader.text.substring(start,end),16,y,288,size,fg);
    y+=step;start=end+1;
  }
  if(reader.error.length())fitLabel(reader.error,16,59,288,1,fg);
  const char* buttons[]={"< Vorige",readerSize==2?"Klein":"Groot","Volgende >"};
  for(int i=0;i<3;i++){
    int x=8+i*104;surface(x,188,96,20,5);fitLabel(buttons[i],x+7,194,82,1,accent);
  }
}
void watchDisplay(){
  gfx.fillRect(18,69,284,53,panel);
  uint32_t ms=watch.elapsed();
  char t[16];snprintf(t,sizeof(t),"%02lu:%02lu.%02lu",
    (unsigned long)(ms/60000%100),(unsigned long)(ms/1000%60),(unsigned long)(ms/10%100));
  label(t,88,80,3,fg);
}
void watchScreen(){
  base("Stopwatch");surface(8,54,304,72);
  watchDisplay();
  const char* b[]={watch.running?"Pauze":"Start","Ronde","Reset"};
  for(int i=0;i<3;i++){int x=8+i*104;surface(x,132,96,30,7);fitLabel(b[i],x+12,143,78,1,accent);}
  surface(8,168,304,36,7);
  if(watch.laps.empty())fitLabel("Nog geen rondes",18,181,280,1,muted);
  for(size_t i=0;i<watch.laps.size();i++){
    uint32_t ms=watch.laps[i];char t[20];
    snprintf(t,sizeof(t),"%lu: %lu.%02lu",(unsigned long)(i+1),(unsigned long)(ms/1000),(unsigned long)(ms/10%100));
    fitLabel(t,16+i*98,182,90,1,fg);
  }
}
void colorsScreen(){
  base("Kleurstudio");
  const uint16_t colors[]={0x3D77,0x52B5,0xA45F,0x35D0,0xF48A,0xF2D7};
  const char* names[]={"Oceaan","IJs","Violet","Munt","Amber","Roos"};
  for(int i=0;i<6;i++){
    int x=8+(i%3)*104,y=55+(i/3)*53;
    surface(x,y,96,47,8);gfx.fillCircle(x+17,y+22,9,colors[i]);
    if(i==accentIndex)gfx.drawCircle(x+17,y+22,12,accent);
    fitLabel(names[i],x+34,y+18,58,1,fg);
  }
  surface(8,165,304,39,8);fitLabel("Voorbeeld",18,179,98,1,muted);
  gfx.fillRoundRect(124,173,174,23,8,accent);
  fitLabel("Accentkleur",134,181,156,1,dark?bg:0xFFFF);
}
void snakeBoard(){
  const int ox=8,oy=54,cell=12;
  gfx.fillRoundRect(ox,oy,192,120,5,bg);
  for(int y=0;y<10;y++)for(int x=0;x<16;x++)
    if((x+y)%2==0)gfx.fillRect(ox+x*cell+1,oy+y*cell+1,10,10,panel);
  int f=snake.food;
  gfx.fillCircle(ox+(f%16)*cell+6,oy+(f/16)*cell+6,4,0xF986);
  for(int i=snake.len-1;i>=0;i--){
    int c=snake.cells[i];
    gfx.fillRoundRect(ox+(c%16)*cell+1,oy+(c/16)*cell+1,10,10,3,i==0?fg:accent);
  }
  surface(8,179,192,26,6);
  fitLabel(String("Score ")+snake.score+(snake.over?"  Game over":snake.running?"  Speelt":"  Pauze"),16,188,177,1,fg);
}
void snakeScreen(){
  base("Snake");snakeBoard();
  const int xs[]={244,210,244,278},ys[]={65,99,133,99};
  const char* labels[]={"^","<","v",">"};
  for(int i=0;i<4;i++){surface(xs[i],ys[i],32,32,7);fitLabel(labels[i],xs[i]+12,ys[i]+11,18,1,accent);}
  surface(210,181,100,24,6);fitLabel(snake.running?"Pauze":"Start",226,189,70,1,accent);
}
void memoryPads(){
  const uint16_t colors[]={0x3D77,0x35D0,0xF48A,0xA45F};
  for(int i=0;i<4;i++){
    int x=8+(i%2)*156,y=55+(i/2)*65;
    surface(x,y,148,59,10);
    bool lit=memoryGame.flash==i || (memoryTap==i && (int32_t)(memoryTapUntil-millis())>0);
    gfx.fillRoundRect(x+5,y+5,138,49,8,lit?colors[i]:blend565(panel,colors[i],35));
    fitLabel(String(i+1),x+66,y+22,22,1,lit?0xFFFF:fg);
  }
  surface(8,187,194,18,5);
  const char* status=memoryGame.state==MemoryGame::SHOW?"Kijk en onthoud":memoryGame.state==MemoryGame::AwaitTap?"Herhaal":memoryGame.state==MemoryGame::LOST?"Helaas, probeer opnieuw":memoryGame.state==MemoryGame::WON?"Gewonnen!":"Start het spel";
  fitLabel(status,15,192,180,1,fg);
}
void memoryScreen(){
  base("Geheugenspel");memoryPads();
  surface(210,187,102,18,5);fitLabel("Nieuw spel",220,192,85,1,accent);
}
void bigReadout(const String &v,const String &sub) {
  surface(8,54,304,54,10);
  fitLabel(sub,20,61,280,1,muted);
  fitLabel(v,20,76,280,2,fg);
}
void calcScreen(){
  base("Rekenmachine");
  surface(8,54,304,39,9);fitLabel(calculator.error()?"Fout":calculator.display(),18,65,218,2,fg);
  gfx.fillRoundRect(250,59,54,29,7,blend565(panel,accent,30));fitLabel("C",272,69,22,1,fg);
  const char keys[4][4]={{'7','8','9','/'},{'4','5','6','*'},{'1','2','3','-'},{'0','.','=','+'}};
  for(int r=0;r<4;r++)for(int c=0;c<4;c++){
    int x=8+c*77,y=98+r*27;char k=keys[r][c];
    surface(x,y,72,24,6);char t[2]={k,0};
    fitLabel(t,x+29,y+8,22,1,c==3?accent:fg);
  }
}
void timerScreen(){
  base("Afteltimer");uint32_t n=(kitchen.left()+999)/1000;
  char t[16];snprintf(t,sizeof(t),"%02lu:%02lu",(unsigned long)(n/60),(unsigned long)(n%60));
  bigReadout(t,kitchen.finished?"Klaar":kitchen.running?"Loopt":"Gepauzeerd");
  const char* b[]={"-1 min","+1 min","-10 s","+10 s",kitchen.running?"Pauze":"Start","Reset"};
  for(int i=0;i<6;i++){int x=8+(i%3)*104,y=116+(i/3)*43;surface(x,y,96,36,8);fitLabel(b[i],x+12,y+14,80,1,accent);}
}
void diceScreen(){
  base("Dobbelsteen");surface(8,54,304,116,12);
  int x=128,y=66;gfx.fillRoundRect(x,y,64,64,12,blend565(panel,accent,28));
  const int px[]={15,49,32,15,49,15,49},py[]={15,15,32,49,49,32,32};
  const int masks[]={0,4,17,21,27,31,123};
  for(int k=0;k<7;k++)if(masks[diceValue]&(1<<k))gfx.fillCircle(x+px[k],y+py[k],5,fg);
  fitLabel(diceRolled?String("Uitkomst: ")+diceValue:"Tik om te gooien",21,141,270,1,muted);
  surface(8,177,304,27,8);fitLabel("Gooi dobbelsteen",110,187,180,1,accent);
}
void reactionScreen(){
  base("Reactiespel");surface(8,54,304,120,12);
  uint16_t col=reaction.phase==ReactionGame::GO?0x25A5:reaction.phase==ReactionGame::WAITING?0xA340:panel;
  gfx.fillRoundRect(16,62,288,103,10,col);
  const char* msg=reaction.phase==ReactionGame::GO?"NU!":reaction.phase==ReactionGame::WAITING?"Wacht op groen":reaction.phase==ReactionGame::EARLY?"Te vroeg":reaction.phase==ReactionGame::RESULT?"Reactietijd":"Tik om te starten";
  fitLabel(msg,32,94,255,2,0xFFFF);
  if(reaction.phase==ReactionGame::RESULT)fitLabel(String(reaction.result)+" ms",32,133,230,1,0xFFFF);
  surface(8,180,304,24,7);
  fitLabel(reaction.best?String("Beste: ")+reaction.best+" ms":"Nog geen score",18,188,280,1,muted);
}
void openMediaList(bool isVideo){
  mediaOffset=0;if(card)media.scan(isVideo);else media.paths.clear();
  page=isVideo?VIDEOS:GALLERY;
}
void releaseMedia(){music.stopAll();videoHasAudio=false;videoAudioMessage="";photo.close();video.close();}
void selectMedia(const String &p,bool isVideo){
  music.stopAll();releaseMedia();mediaPath=p;mediaError="";
  auto it=std::find(media.paths.begin(),media.paths.end(),p);
  if(it==media.paths.end()){
    media.paths.clear();int slash=p.lastIndexOf('/');
    media.addDir(slash<=0?"/":p.substring(0,slash),isVideo);
    std::sort(media.paths.begin(),media.paths.end(),[](const String &a,const String &b){return a.compareTo(b)<0;});
    it=std::find(media.paths.begin(),media.paths.end(),p);
  }
  mediaIndex=it==media.paths.end()?0:(int)(it-media.paths.begin());
  if(isVideo){
    page=VIDEO;
    if(!video.open(p))mediaError=video.error;
    else {
      String wav=p.substring(0,p.lastIndexOf('.'))+".wav";
      if(SD.exists(wav)){
        videoHasAudio=music.single(wav);
        if(!videoHasAudio)videoAudioMessage="Geluid fout";
      }
      video.syncClock();
    }
  }
  else {page=PHOTO;if(!photo.open(p))mediaError="Foto niet leesbaar of te groot";}
}
void mediaListScreen(bool isVideo){
  base(isVideo?"Videobibliotheek":"Fotogalerij");
  surface(8,50,304,16,5);fitLabel(isVideo?"/Videos en SD-hoofdmap":"/Pictures en SD-hoofdmap",16,54,288,1,muted);
  if(!card || media.paths.empty()){
    surface(8,76,304,48,9);
    fitLabel(!card?"Plaats een SD-kaart":isVideo?"Geen MP4-bestanden":"Geen JPG, JPEG of BMP",19,94,280,1,fg);return;
  }
  for(int i=0;i<5 && mediaOffset+i<(int)media.paths.size();i++){
    int y=67+i*26;surface(8,y,304,24,5);
    fitLabel(isVideo?"MP4":"FOTO",16,y+8,34,1,accent);
    fitLabel(mediaName(media.paths[mediaOffset+i]),57,y+7,248,1,fg);
  }
  if(mediaOffset>0){surface(8,197,75,12,4);label("< Vorige",15,199,1,accent);}
  if(mediaOffset+5<(int)media.paths.size()){surface(236,197,76,12,4);label("Volgende >",241,199,1,accent);}
}
void photoScreen(){
  base("Foto bekijken");
  gfx.fillRoundRect(8,50,304,140,9,0x0841);
  if(photo.data()){
    int x=(320-photo.width())/2,y=52+(136-photo.height())/2;
    gfx.blit(x,y,photo.width(),photo.height(),photo.data());
  } else fitLabel(mediaError,20,110,280,1,fg);
  surface(8,192,60,16,5);fitLabel("< Vorige",14,196,50,1,accent);
  surface(73,192,174,16,5);fitLabel(mediaName(mediaPath),80,196,160,1,fg);
  surface(252,192,60,16,5);fitLabel("Volgende >",256,196,54,1,accent);
}
void videoScreen(){
  base("Videospeler");
  gfx.fillRoundRect(70,50,180,148,6,0x0841);
  if(video.pixels() && video.width()>0){
    gfx.blit((320-video.width())/2,52+(144-video.height())/2,video.width(),video.height(),video.pixels());
  } else fitLabel(mediaError.length()?mediaError:"Video laden",76,110,168,1,fg);
  surface(8,75,57,38,7);fitLabel(video.playing?"Pauze":"Speel",13,90,49,1,accent);
  surface(255,75,57,38,7);fitLabel("Opnieuw",260,90,49,1,accent);
  fitLabel(video.finished?"Klaar":video.playing?"Speelt":"Stil",12,122,52,1,muted);
  fitLabel(videoHasAudio?"Geluid":videoAudioMessage.length()?videoAudioMessage:"Stil",258,122,53,1,muted);
  surface(8,137,57,29,6);fitLabel("-",30,147,24,1,accent);
  surface(8,171,57,29,6);fitLabel("+",30,181,24,1,accent);
  fitLabel(String(music.volume)+"%",259,146,49,1,accent);
  if(mediaError.length()){surface(8,199,304,10,3);fitLabel(mediaError,14,200,290,1,fg);}
}

void paintScene() {
  palette();
  switch(page){case HOME:home();break;case SETTINGS:settings();break;case FILES:files();break;
    case WATCH:watchScreen();break;case COLORS:colorsScreen();break;case SNAKE:snakeScreen();break;case MEMORY:memoryScreen();break;case BOOKS:books();break;case READER:reading();break;case PLAYER:player();break;case PREVIEW:preview();break;case INFO:info();break;case CAL:calibrationScreen();break;
    case CALCULATOR:calcScreen();break;case TIMER:timerScreen();break;case DICE:diceScreen();break;case REACTION:reactionScreen();break;
    case GALLERY:mediaListScreen(false);break;case VIDEOS:mediaListScreen(true);break;
    case PHOTO:photoScreen();break;case VIDEO:videoScreen();break;}
}
// Paint complete, opaque bands before sending them to the LCD.
void drawRegion(int y,int h) {
  int end=min(240,y+h);y=max(0,y);
  if(gfx.bandHeight()==240){
    gfx.band(0,240);paintScene();
    if(end>y)lcd.drawRGBBitmap(0,y,gfx.data()+y*320,320,end-y);
    return;
  }
  while(y<end){
    int n=min(gfx.bandHeight(),end-y);
    gfx.band(y,n);paintScene();
    lcd.drawRGBBitmap(0,y,gfx.data(),320,n);y+=n;
  }
}
void draw(){drawRegion(0,240);}
int touchReadRaw(byte cmd) {
  digitalWrite(TCS,LOW);
  for(int i=7;i>=0;i--){
    digitalWrite(TI,(cmd>>i)&1); digitalWrite(TC,HIGH); delayMicroseconds(1); digitalWrite(TC,LOW);
  }
  int v=0;
  for(int i=0;i<16;i++){
    digitalWrite(TC,HIGH); delayMicroseconds(1);
    v=(v<<1)|digitalRead(TO); digitalWrite(TC,LOW);
  }
  digitalWrite(TCS,HIGH); return (v>>3)&4095;
}
bool rawTouch(Raw &r) {
  if(digitalRead(IRQ)!=LOW) return false;
  int xs[5],ys[5];
  for(int i=0;i<5;i++){xs[i]=touchReadRaw(0xD0); ys[i]=touchReadRaw(0x90);}
  for(int i=0;i<5;i++) for(int j=i+1;j<5;j++){
    if(xs[j]<xs[i]){int t=xs[i];xs[i]=xs[j];xs[j]=t;}
    if(ys[j]<ys[i]){int t=ys[i];ys[i]=ys[j];ys[j]=t;}
  }
  r={xs[2],ys[2]}; return r.x>50 && r.x<4050 && r.y>50 && r.y<4050;
}
void solveCal() {
  float x1=points[0].x,y1=points[0].y,x2=points[1].x,y2=points[1].y,x3=points[2].x,y3=points[2].y;
  float d=x1*(y2-y3)+x2*(y3-y1)+x3*(y1-y2);
  if(fabs(d)<10000){calibrated=false;prefs.putBool("cal",false);return;}
  ax=(25*(y2-y3)+295*(y3-y1)+25*(y1-y2))/d;
  ay=(25*(x3-x2)+295*(x1-x3)+25*(x2-x1))/d;
  ac=(25*(x2*y3-x3*y2)+295*(x3*y1-x1*y3)+25*(x1*y2-x2*y1))/d;
  bx=(60*(y2-y3)+60*(y3-y1)+215*(y1-y2))/d;
  by=(60*(x3-x2)+60*(x1-x3)+215*(x2-x1))/d;
  bc=(60*(x2*y3-x3*y2)+60*(x3*y1-x1*y3)+215*(x1*y2-x2*y1))/d;
  calibrated=true;
  prefs.putFloat("ax",ax);prefs.putFloat("ay",ay);prefs.putFloat("ac",ac);
  prefs.putFloat("bx",bx);prefs.putFloat("by",by);prefs.putFloat("bc",bc);prefs.putBool("cal",true);
}
void mountCard() { card=SD.begin(SD_CS,cardBus,10000000); }
void handle(int x,int y,Raw r) {
  if(page==CAL) {
    points[calStep++]=r;
    if(calStep==3){solveCal();page=calibrated?SETTINGS:CAL;calStep=0;}
    if(page==CAL)draw(); return;
  }
  if(page==HOME && y<47 && x>=238){homePage=(homePage+1)%4;draw();return;}
  if(page==HOME && y>=55 && y<193) {
    int col=x<156?0:1,row=y<121?0:1,app=homePage*4+row*2+col;
    if(app==0){page=SETTINGS;settingsPage=0;}
    if(app==1){page=FILES;folder="/";fileOffset=0;if(!card)mountCard();scan();}
    if(app==2){
      page=PLAYER;
      if(music.tracks.empty() && card){
        File d=SD.open("/Music");bool hasDir=d && d.isDirectory();if(d)d.close();
        music.playlist(hasDir?"/Music":"/");
      }
    }
    if(app==3){scanBooks();page=BOOKS;}
    if(app==4)page=WATCH;
    if(app==5)page=COLORS;
    if(app==6){snake.reset();page=SNAKE;}
    if(app==7){memoryGame.state=MemoryGame::IDLE;memoryGame.flash=-1;memoryTap=-1;page=MEMORY;}
    if(app==8)page=CALCULATOR;
    if(app==9)page=TIMER;
    if(app==10)page=DICE;
    if(app==11)page=REACTION;
    if(app==12){openMediaList(false);}
    if(app==13){openMediaList(true);}
  } else if(page==SETTINGS && y>=51 && y<206) {
    int row=(y-51)/31;
    if(settingsPage==0) {
      if(row==0){sounds=!sounds;prefs.putBool("sound",sounds);}
      if(row==1){brightness=brightness>=100?25:brightness+25;analogWrite(BL,brightness*255/100);prefs.putInt("bright",brightness);}
      if(row==2){dark=!dark;prefs.putBool("dark",dark);}
      if(row==3){page=CAL;calStep=0;}
      if(row==4)settingsPage=1;
    } else if(settingsPage==1) {
      if(row==0){soundPreset=(soundPreset+1)%3;prefs.putInt("pitch",soundPreset);}
      if(row==1 && !music.playing) playUiTone(pitches[soundPreset],140);
      if(row==2){
        int i=0;while(i<3 && timeouts[i]!=timeoutSeconds)i++;
        timeoutSeconds=timeouts[(i+1)%4];prefs.putInt("timeout",timeoutSeconds);
      }
      if(row==3)page=INFO;
      if(row==4)settingsPage=2;
    } else {
      if(row==0){inverted=!inverted;lcd.invertDisplay(inverted);prefs.putBool("invert",inverted);}
      if(row==1)makeFolders();
      if(row==2){gainIndex=(gainIndex+1)%3;music.setLimit(gainLimits[gainIndex]);prefs.putInt("gainIdx",gainIndex);}
      if(row==3){speedIndex=(speedIndex+1)%3;prefs.putInt("speedIdx",speedIndex);}
      if(row==4)settingsPage=1;
    }
  } else if((page==GALLERY || page==VIDEOS) && y>=67 && y<210){
    if(y>=197){
      if(x<105)mediaOffset=max(0,mediaOffset-5);
      else if(x>215 && mediaOffset+5<(int)media.paths.size())mediaOffset+=5;
    } else {
      int i=mediaOffset+(y-67)/26;
      if(i>=0 && i<(int)media.paths.size()){String p=media.paths[i];selectMedia(p,page==VIDEOS);}
    }
  } else if(page==PHOTO && y>=190 && y<209){
    int i=mediaIndex+(x<72?-1:x>248?1:0);
    if(i!=mediaIndex && i>=0 && i<(int)media.paths.size()){String p=media.paths[i];selectMedia(p,false);}
  } else if(page==VIDEO && y>=72 && y<201){
    if(x<70 && y>=137){
      music.setVolume(music.volume+(y>=171?10:-10));prefs.putInt("vol3",music.volume);
    } else if(y<117 && x<70){
      if(video.finished || mediaError.length()){String p=mediaPath;selectMedia(p,true);}
      else {
        video.pause();
        if(videoHasAudio && (music.playing || music.paused))music.toggle();
      }
    } else if(y<117 && x>250){String p=mediaPath;selectMedia(p,true);}
    if(video.error.length())mediaError=video.error;
  } else if(page==CALCULATOR && y>=59 && y<93 && x>=246){
    calculator.key('C');
  } else if(page==CALCULATOR && y>=98 && y<206){
    const char keys[4][4]={{'7','8','9','/'},{'4','5','6','*'},{'1','2','3','-'},{'0','.','=','+'}};
    int r=constrain((y-98)/27,0,3),c=constrain((x-8)/77,0,3);calculator.key(keys[r][c]);
  } else if(page==TIMER && y>=116 && y<204){
    int r=y>=159?1:0,c=constrain((x-8)/104,0,2),i=r*3+c;
    if(i==0)kitchen.adjust(-60);if(i==1)kitchen.adjust(60);
    if(i==2)kitchen.adjust(-10);if(i==3)kitchen.adjust(10);
    if(i==4)kitchen.toggle();if(i==5)kitchen.reset();
  } else if(page==DICE && y>=54 && y<205){
    diceValue=random(1,7);diceRolled=true;
  } else if(page==REACTION && y>=54 && y<205){
    reaction.tap();
  } else if(page==WATCH && y>=132 && y<163){
    if(x<105)watch.toggle();else if(x<210)watch.lap();else watch.reset();
  } else if(page==COLORS && y>=55 && y<155){
    int col=constrain((x-8)/104,0,2),row=constrain((y-55)/53,0,1);
    accentIndex=row*3+col;prefs.putInt("accentIdx",accentIndex);palette();
  } else if(page==SNAKE){
    if(y>=181 && x>=210) {if(snake.running)snake.running=false;else snake.start();}
    else if(x>=244 && x<276 && y>=65 && y<97)snake.turn(0);
    else if(x>=278 && x<310 && y>=99 && y<131)snake.turn(1);
    else if(x>=244 && x<276 && y>=133 && y<165)snake.turn(2);
    else if(x>=210 && x<242 && y>=99 && y<131)snake.turn(3);
  } else if(page==MEMORY){
    if(y>=187 && x>=210){memoryGame.start();memoryTap=-1;}
    else if(y>=55 && y<179){
      int pad=(y>=120?2:0)+(x>=156?1:0);
      if(memoryGame.state==MemoryGame::AwaitTap){
        memoryGame.tap(pad);memoryTap=pad;memoryTapUntil=millis()+180;
      }
    }
  } else if(page==BOOKS){
    if(y>=67 && y<197){
      int i=bookOffset+(y-67)/26;
      if(i>=0 && i<(int)bookFiles.size())openBook(bookFiles[i]);
    }else if(y>=196 && y<211){
      if(x<105)bookOffset=max(0,bookOffset-5);
      else if(x>215 && bookOffset+5<(int)bookFiles.size())bookOffset+=5;
    }
  } else if(page==READER && y>=188 && y<209){
    if(x<105)previousBookPage();
    else if(x<211){
      readerSize=readerSize==1?2:1;prefs.putInt("readSize",readerSize);
      readHistory.clear();renderBook(reader.chapter,reader.offset,true);
    }else nextBookPage();
  } else if(page==INFO && y>=155 && y<205) { SD.end();mountCard(); }
  else if(page==FILES) {
    if(!card){SD.end();mountCard();scan();}
    else if(y>=199 && y<211) {
      if(x<105) fileOffset=max(0,fileOffset-ROWS);
      else if(x>215 && fileOffset+ROWS<countEntries) fileOffset+=ROWS;
      scan();
    } else if(y>=67 && y<197) {
      int i=fileOffset+(y-67)/26;
      if(i<countEntries) {
        String p=fullPath(entries[i-fileOffset].name);
        if(entries[i-fileOffset].dir){folder=p;fileOffset=0;scan();}
        else if(photoFile(p)){selectMedia(p,false);}
        else if(videoFile(p)){selectMedia(p,true);}
        else if(isEpub(p)){openBook(p);}
        else if(music.isMusic(p)){music.playlist(folder,p);if(!music.tracks.empty()) music.start(music.index);page=PLAYER;}
        else if(isText(p)){currentFile=p;previewOffset=0;previewHistory.clear();loadPreview();page=PREVIEW;}
        else {currentFile=p;previewText="Geen tekstvoorbeeld voor dit bestand.";previewHistory.clear();previewMore=false;page=PREVIEW;}
      }
    }
  } else if(page==PLAYER && y>=157 && y<205) {
    if(x>=8 && x<67) music.setVolume(music.volume-10);
    else if(x>=69 && x<128) music.skip(-1);
    else if(x>=130 && x<189) music.toggle();
    else if(x>=191 && x<250) music.skip(1);
    else if(x>=252 && x<312) music.setVolume(music.volume+10);
    prefs.putInt("vol3",music.volume);
  } else if(page==PREVIEW && y>=195 && y<211 && isText(currentFile)) {
    if(x<105 && !previewHistory.empty()) {previewOffset=previewHistory.back();previewHistory.pop_back();}
    else if(x>215 && previewMore) {previewHistory.push_back(previewOffset);previewOffset=nextPreview;}
    loadPreview();
  }
  draw();
}
struct NavEntry {Page page;int settings;};
std::vector<NavEntry> navigation;
void dispatch(int x,int y,Raw r) {
  if(page!=CAL && y>=209){
    if((page==PHOTO || page==VIDEO) && x<=211)releaseMedia();
    if(x>=105 && x<=211){
      page=HOME;navigation.clear();
    } else if(x<105){
      if(page==SETTINGS && settingsPage>0)settingsPage--;
      else if(page==FILES && folder!="/"){
        int p=folder.lastIndexOf('/');folder=p<=0?"/":folder.substring(0,p);fileOffset=0;scan();
      } else if(page!=HOME){
        if(page==SNAKE)snake.running=false;
        if(page==MEMORY){memoryGame.state=MemoryGame::IDLE;memoryTap=-1;}
        if(!navigation.empty()){
          NavEntry n=navigation.back();navigation.pop_back();page=n.page;settingsPage=n.settings;
        } else page=HOME;
      }
    } else return;
    draw();return;
  }
  Page before=page;int oldSettings=settingsPage;
  handle(x,y,r);
  if(before==CAL){
    if(page==SETTINGS){
      if(!navigation.empty() && navigation.back().page==SETTINGS){settingsPage=navigation.back().settings;navigation.pop_back();}
      else page=HOME;
      draw();
    }
  } else if(page!=before){
    if(page==HOME)navigation.clear();
    else {
      if(navigation.size()>=16)navigation.erase(navigation.begin());
      navigation.push_back({before,oldSettings});
    }
  }
}
void setup() {
  pinMode(BL,OUTPUT); pinMode(TCS,OUTPUT);digitalWrite(TCS,HIGH);
  pinMode(TC,OUTPUT);digitalWrite(TC,LOW);pinMode(TI,OUTPUT);pinMode(TO,INPUT);pinMode(IRQ,INPUT);
  pinMode(AUDIO,OUTPUT);digitalWrite(AUDIO,LOW);
  prefs.begin("cydhome",false);
  music.begin();
  accentIndex=constrain(prefs.getInt("accentIdx",0),0,5);
  gainIndex=constrain(prefs.getInt("gainIdx",0),0,2);
  speedIndex=constrain(prefs.getInt("speedIdx",1),0,2);
  music.setLimit(gainLimits[gainIndex]);
  randomSeed(micros());
  dark=prefs.getBool("dark",true);sounds=prefs.getBool("sound",true);
  soundPreset=constrain(prefs.getInt("pitch",0),0,2);
  timeoutSeconds=prefs.getInt("timeout",0);
  music.setVolume(prefs.getInt("vol3",30));
  inverted=prefs.getBool("invert",false);readerSize=constrain(prefs.getInt("readSize",1),1,2);
  brightness=prefs.getInt("bright",75); analogWrite(BL,brightness*255/100);
  calibrated=prefs.getBool("cal",false);
  ax=prefs.getFloat("ax");ay=prefs.getFloat("ay");ac=prefs.getFloat("ac");
  bx=prefs.getFloat("bx");by=prefs.getFloat("by");bc=prefs.getFloat("bc");
  gfx.setTextWrap(false);
  lcdBus.begin(TFT_SCK,TFT_MISO,TFT_MOSI,TFT_CS); lcd.init(240,320);lcd.setRotation(1);lcd.invertDisplay(inverted);gfx.begin();
  cardBus.begin(SD_SCK,SD_MISO,SD_MOSI,SD_CS);mountCard();
  if(!calibrated){page=CAL;calStep=0;} draw();
}
void loop() {
  if(page==VIDEO && video.tick()){
    if(!video.playing && videoHasAudio){music.stopAll();videoHasAudio=false;}
    if(video.error.length())mediaError=video.error;
    drawRegion(49,160);
  }
  if(music.pump() && page==PLAYER) draw();
  if(page==PLAYER && millis()-lastPlayerRefresh>700) {
    lastPlayerRefresh=millis();if(music.title().length())drawRegion(120,30);
  }
  if(page==SNAKE && snake.tick(speeds[speedIndex]))drawRegion(52,154);
  if(page==MEMORY){
    bool changed=memoryGame.tick();
    if(memoryTap>=0 && (int32_t)(millis()-memoryTapUntil)>=0){memoryTap=-1;changed=true;}
    if(changed)drawRegion(54,152);
  }
  if(page==WATCH && millis()-lastWatchDraw>=150){lastWatchDraw=millis();drawRegion(68,55);}
  if(kitchen.tick() && page==TIMER){if(sounds && !music.playing)playUiTone(1100,100);draw();}
  static uint32_t lastTimerDraw=0;
  if(page==TIMER && kitchen.running && millis()-lastTimerDraw>=250){lastTimerDraw=millis();drawRegion(54,54);}
  if(reaction.tick() && page==REACTION)draw();
  Raw r;bool down=rawTouch(r);
  static int pressSamples=0,releaseSamples=0;
  static bool held=false;
  if(down){
    releaseSamples=0;
    if(pressSamples<2)pressSamples++;
    if(pressSamples>=2 && !held){
      held=true;lastActivity=millis();
      if(dimmed){analogWrite(BL,brightness*255/100);dimmed=false;}
      else {
        int x=calibrated?(int)(ax*r.x+ay*r.y+ac):0;
        int y=calibrated?(int)(bx*r.x+by*r.y+bc):0;
        dispatch(constrain(x,0,319),constrain(y,0,239),r);
        sound();
      }
    }
    lastActivity=millis();
  } else {
    pressSamples=0;
    if(releaseSamples<3)releaseSamples++;
    if(releaseSamples>=3)held=false;
  }
  if(!dimmed && timeoutSeconds>0 && millis()-lastActivity>(unsigned long)timeoutSeconds*1000UL){
    analogWrite(BL,0);dimmed=true;
  }
  delay(music.playing?1:8);
}
