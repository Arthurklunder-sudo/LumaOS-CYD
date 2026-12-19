#pragma once
#include <Arduino.h>
#include <math.h>

class PocketCalculator {
  double held=0;
  char op=0;
  bool fresh=true, invalid=false;
  String value="0";
  void calculate(){
    if(!op)return;
    double n=value.toDouble();
    if(op=='+')held+=n;
    if(op=='-')held-=n;
    if(op=='*')held*=n;
    if(op=='/'){if(n==0){invalid=true;return;}held/=n;}
    if(!isfinite(held) || fabs(held)>99999999){invalid=true;return;}
    value=String(held,4);
    while(value.endsWith("0"))value.remove(value.length()-1);
    if(value.endsWith("."))value.remove(value.length()-1);
  }
public:
  const String &display() const {return value;}
  bool error() const {return invalid;}
  void key(char c){
    if(c=='C'){held=0;op=0;fresh=true;invalid=false;value="0";return;}
    if(invalid){key('C');}
    if(c>='0' && c<='9' || c=='.'){
      if(fresh){value="0";fresh=false;}
      if(c=='.' && value.indexOf('.')>=0)return;
      if(value=="0" && c!='.')value=String(c);
      else if(value.length()<10)value+=c;
    } else if(c=='='){
      if(op && !fresh){calculate();op=0;fresh=true;}
    } else if(c=='+' || c=='-' || c=='*' || c=='/'){
      if(op && !fresh)calculate();
      else if(!op)held=value.toDouble();
      op=c;fresh=true;
    }
  }
};

class KitchenTimer {
  uint32_t remaining=60000,deadline=0;
public:
  bool running=false,finished=false;
  uint32_t left() const {
    if(!running)return remaining;
    int32_t diff=(int32_t)(deadline-millis());
    return diff>0?(uint32_t)diff:0;
  }
  void adjust(int seconds){
    if(running)return;
    int64_t n=(int64_t)remaining+seconds*1000LL;
    remaining=n<0?0:n>3599000?3599000:(uint32_t)n;finished=false;
  }
  void toggle(){
    if(running){remaining=left();running=false;}
    else if(remaining){deadline=millis()+remaining;running=true;finished=false;}
  }
  void reset(){running=false;remaining=60000;finished=false;}
  bool tick(){if(running && !left()){running=false;remaining=0;finished=true;return true;}return false;}
};

class ReactionGame {
public:
  enum Phase {READY,WAITING,GO,RESULT,EARLY};
  Phase phase=READY;
  uint32_t mark=0,delayMs=0,result=0,best=0;
  void tap(){
    if(phase==WAITING){phase=EARLY;return;}
    if(phase==GO){result=millis()-mark;if(!best || result<best)best=result;phase=RESULT;return;}
    phase=WAITING;mark=millis();delayMs=random(1500,4501);
  }
  bool tick(){
    if(phase==WAITING && millis()-mark>=delayMs){phase=GO;mark=millis();return true;}
    return false;
  }
};
