#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <SD.h>
#include <Preferences.h>
#include <math.h>
#include <vector>

// ESP32-2432S028 2USB, ST7789 + resistive touch revision.
constexpr int TFT_SCK=14,TFT_MISO=12,TFT_MOSI=13,TFT_CS=15,TFT_DC=2;
constexpr int BL=21, TC=25, TI=32, TO=39, TCS=33, IRQ=36;
constexpr int SD_SCK=18,SD_MISO=19,SD_MOSI=23,SD_CS=5, AUDIO=26;
SPIClass lcdBus(HSPI), cardBus(VSPI);
Adafruit_ST7789 lcd(&lcdBus,TFT_CS,TFT_DC,-1);
Preferences prefs;
uint16_t bg, panel, fg, muted, accent;
int brightness=75;
bool dark=true, sounds=true, card=false;
int soundPreset=0, timeoutSeconds=0;
const int pitches[]={660,1100,1600};
const int timeouts[]={0,30,60,120};
unsigned long lastActivity=0;
bool dimmed=false;
int settingsPage=0;
enum Page { HOME, SETTINGS, FILES, PREVIEW, INFO, CAL };
Page page=HOME;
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

void palette() {
  bg=dark?0x10A4:0xE71C; panel=dark?0x2128:0xFFFF;
  fg=dark?0xFFFF:0x1082; muted=dark?0xAD55:0x526A;
  accent=dark?0x5E7F:0x035A;
}
void label(const String &s,int x,int y,int size,uint16_t color) {
  lcd.setTextSize(size); lcd.setTextColor(color); lcd.setCursor(x,y); lcd.print(s);
}
String clip(String s,int n) { if ((int)s.length()>n) return s.substring(0,n-2)+".."; return s; }
// Low-amplitude sine wave on the ESP32 DAC, with a short fade at each end.
const int8_t wave[32]={0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25,0,-25,-49,-71,-90,-106,-117,-125,-127,-125,-117,-106,-90,-71,-49,-25};
void softTone(int hz, int durationMs, int amplitude) {
  constexpr uint32_t sampleRate=20000;
  uint32_t phase=0, step=(uint32_t)(((uint64_t)hz<<32)/sampleRate);
  uint32_t start=micros();
  int samples=durationMs*20;
  for(int i=0;i<samples;i++) {
    int envelope=min(1000,min(i*12,(samples-1-i)*8));
    int value=128+(wave[phase>>27]*amplitude*envelope)/(127*1000);
    dacWrite(AUDIO,(uint8_t)constrain(value,0,255));
    phase+=step;
    uint32_t elapsed=micros()-start, target=(i+1)*50;
    if(elapsed<target) delayMicroseconds(target-elapsed);
  }
  dacWrite(AUDIO,128);
}
void sound() { if(sounds) softTone(pitches[soundPreset],28,10); }
void base(const String &title) {
  lcd.fillScreen(bg);
  label("LUMAOS",12,7,1,muted);
  label(title,12,23,2,fg);
  lcd.drawFastHLine(0,47,320,panel);
  lcd.fillRect(0,211,320,29,panel);
  label("< Back",12,220,1,fg); label("Home",139,220,1,accent);
}
void tile(int x,int y,int w,int h,const String &s) {
  lcd.fillRoundRect(x,y,w,h,9,panel); label(s,x+10,y+12,2,fg);
}
void icon(int x,int y,int kind) {
  if(kind==0) {
    lcd.drawCircle(x+12,y+12,9,accent); lcd.drawCircle(x+12,y+12,4,accent);
    for(int i=0;i<8;i++){float a=i*0.785398f; lcd.drawLine(x+12+9*cos(a),y+12+9*sin(a),x+12+12*cos(a),y+12+12*sin(a),accent);}
  } else {
    lcd.drawRoundRect(x,y+5,26,18,3,accent); lcd.drawFastHLine(x+3,y+3,11,accent);
  }
}
void home() {
  base("Startscherm");
  label("Tik op een app",12,56,1,muted);
  lcd.fillRoundRect(12,76,143,118,10,panel);
  lcd.fillRoundRect(165,76,143,118,10,panel);
  icon(25,90,0); icon(178,90,1);
  label("Instellingen",22,151,2,fg); label("Bestanden",175,151,2,fg);
}
void settings() {
  base("Instellingen");
  if(settingsPage==0) {
    const char* names[]={"Geluid","Helderheid","Thema","Touch kalibreren","Meer opties"};
    String vals[]={sounds?"Aan":"Uit",String(brightness)+"%",dark?"Donker":"Licht","Start",">"};
    for(int i=0;i<5;i++){
      int y=51+i*31;
      lcd.fillRoundRect(8,y,304,28,5,panel);
      label(names[i],17,y+7,2,fg);
      label(vals[i],226,y+9,1,accent);
    }
  } else {
    const char* names[]={"Toon kiezen","Geluid testen","Scherm uit na","Apparaatinfo","Vorige opties"};
    String vals[]={String(soundPreset+1), "Speel",timeoutSeconds?String(timeoutSeconds)+"s":"Nooit","Bekijk","<"};
    for(int i=0;i<5;i++){
      int y=51+i*31;
      lcd.fillRoundRect(8,y,304,28,5,panel);
      label(names[i],17,y+7,2,fg);
      label(vals[i],226,y+9,1,accent);
    }
  }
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
  label(clip(folder,43),10,53,1,muted);
  if(!card) { label("Geen SD - tik om te proberen",12,94,1,fg); return; }
  if(countEntries==0) label("Map is leeg",12,90,2,muted);
  for(int i=0;i<ROWS && fileOffset+i<countEntries;i++) {
    Entry &e=entries[i]; int y=67+i*26;
    lcd.fillRoundRect(8,y,304,24,4,panel);
    label(e.dir?"DIR":"FILE",15,y+8,1,accent);
    label(clip(e.name,37),48,y+6,1,fg);
  }
  if(fileOffset>0) label("< Vorige",12,199,1,accent);
  if(fileOffset+ROWS<countEntries) label("Volgende >",244,199,1,accent);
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
  base("Voorbeeld"); label(clip(basenameOnly(currentFile),45),10,52,1,muted);
  lcd.setTextSize(1); lcd.setTextColor(fg); lcd.setCursor(10,68);
  int col=0,row=0;
  for(unsigned i=0;i<previewText.length() && row<16;i++){
    char c=previewText[i]; if(c=='\n'){lcd.setCursor(10,68+(++row)*8); col=0; continue;}
    lcd.print(c); ++col;
  }
  if(!previewHistory.empty()) label("< Vorige",12,199,1,accent);
  if(previewMore) label("Volgende >",244,199,1,accent);
}
void info() {
  base("Apparaatinfo");
  label("LumaOS 0.2.0",14,65,2,fg);
  label("ESP32 / 320 x 240",14,94,2,muted);
  label(card?"SD: aangesloten":"SD: niet beschikbaar",14,125,2,fg);
  label("SD vernieuwen",14,172,2,accent);
}
void calibrationScreen() {
  lcd.fillScreen(bg); label("Touch kalibratie",12,12,2,fg);
  label("Tik op het kruis",12,36,1,muted);
  const int xs[]={25,295,25}, ys[]={60,60,215};
  int x=xs[calStep], y=ys[calStep];
  lcd.drawCircle(x,y,9,accent); lcd.drawFastHLine(x-12,y,25,accent); lcd.drawFastVLine(x,y-12,25,accent);
}
void draw() {
  palette();
  switch(page){case HOME:home();break;case SETTINGS:settings();break;case FILES:files();break;
    case PREVIEW:preview();break;case INFO:info();break;case CAL:calibrationScreen();break;}
}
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
    draw(); return;
  }
  if(y>=211) {
    if(x>=108 && x<=210) page=HOME;
    else if(x<105) {
      if(page==PREVIEW) page=FILES;
      else if(page==INFO) page=SETTINGS;
      else if(page==FILES && folder!="/") {
        int p=folder.lastIndexOf('/'); folder=p<=0?"/":folder.substring(0,p);fileOffset=0;scan();
      } else page=HOME;
    } else return;
    draw(); return;
  }
  if(page==HOME && y>=76 && y<=194) {
    if(x>=12 && x<=155) {page=SETTINGS;settingsPage=0;}
    else if(x>=165 && x<=308){page=FILES;folder="/";fileOffset=0;if(!card) mountCard();scan();}
  } else if(page==SETTINGS && y>=51 && y<206) {
    int row=(y-51)/31;
    if(settingsPage==0) {
      if(row==0){sounds=!sounds;prefs.putBool("sound",sounds);}
      if(row==1){brightness=brightness>=100?25:brightness+25;analogWrite(BL,brightness*255/100);prefs.putInt("bright",brightness);}
      if(row==2){dark=!dark;prefs.putBool("dark",dark);}
      if(row==3){page=CAL;calStep=0;}
      if(row==4) settingsPage=1;
    } else {
      if(row==0){soundPreset=(soundPreset+1)%3;prefs.putInt("pitch",soundPreset);}
      if(row==1) softTone(pitches[soundPreset],140,10);
      if(row==2){
        int i=0;while(i<3 && timeouts[i]!=timeoutSeconds) i++;
        timeoutSeconds=timeouts[(i+1)%4];prefs.putInt("timeout",timeoutSeconds);
      }
      if(row==3) page=INFO;
      if(row==4) settingsPage=0;
    }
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
        else if(isText(p)){currentFile=p;previewOffset=0;previewHistory.clear();loadPreview();page=PREVIEW;}
        else {currentFile=p;previewText="Geen tekstvoorbeeld voor dit bestand.";previewHistory.clear();previewMore=false;page=PREVIEW;}
      }
    }
  } else if(page==PREVIEW && y>=195 && y<211 && isText(currentFile)) {
    if(x<105 && !previewHistory.empty()) {previewOffset=previewHistory.back();previewHistory.pop_back();}
    else if(x>215 && previewMore) {previewHistory.push_back(previewOffset);previewOffset=nextPreview;}
    loadPreview();
  }
  draw();
}
void setup() {
  pinMode(BL,OUTPUT); pinMode(TCS,OUTPUT);digitalWrite(TCS,HIGH);
  pinMode(TC,OUTPUT);digitalWrite(TC,LOW);pinMode(TI,OUTPUT);pinMode(TO,INPUT);pinMode(IRQ,INPUT);
  dacWrite(AUDIO,128);
  prefs.begin("cydhome",false);
  dark=prefs.getBool("dark",true);sounds=prefs.getBool("sound",true);
  soundPreset=constrain(prefs.getInt("pitch",0),0,2);
  timeoutSeconds=prefs.getInt("timeout",0);
  brightness=prefs.getInt("bright",75); analogWrite(BL,brightness*255/100);
  calibrated=prefs.getBool("cal",false);
  ax=prefs.getFloat("ax");ay=prefs.getFloat("ay");ac=prefs.getFloat("ac");
  bx=prefs.getFloat("bx");by=prefs.getFloat("by");bc=prefs.getFloat("bc");
  lcdBus.begin(TFT_SCK,TFT_MISO,TFT_MOSI,TFT_CS); lcd.init(240,320);lcd.setRotation(1);lcd.invertDisplay(true);
  cardBus.begin(SD_SCK,SD_MISO,SD_MOSI,SD_CS);mountCard();
  if(!calibrated){page=CAL;calStep=0;} draw();
}
void loop() {
  Raw r; bool down=rawTouch(r);
  if(dimmed && down) {analogWrite(BL,brightness*255/100);dimmed=false;lastActivity=millis();lastDown=true;delay(12);return;}
  if(down) lastActivity=millis();
  if(!dimmed && timeoutSeconds>0 && millis()-lastActivity>(unsigned long)timeoutSeconds*1000UL){
    analogWrite(BL,0);dimmed=true;
  }
  if(down && !lastDown && millis()-lastTap>180) {
    lastTap=millis(); sound();
    int x=calibrated?(int)(ax*r.x+ay*r.y+ac):0;
    int y=calibrated?(int)(bx*r.x+by*r.y+bc):0;
    handle(constrain(x,0,319),constrain(y,0,239),r);
  }
  lastDown=down; delay(12);
}

