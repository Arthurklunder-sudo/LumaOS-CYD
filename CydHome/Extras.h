#pragma once
#include <Arduino.h>
#include <vector>

class SnakeGame {
public:
  static constexpr int W=16,H=10,MAX=W*H;
  int cells[MAX],len=3,dir=1,pending=1,food=0,score=0;
  bool running=false,over=false;
  uint32_t last=0;
  void placeFood(){
    if(len>=MAX){running=false;over=true;return;}
    int freeCount=0;
    for(int i=0;i<MAX;i++){
      bool used=false;for(int j=0;j<len;j++)if(cells[j]==i){used=true;break;}
      if(!used)freeCount++;
    }
    int pick=random(freeCount);
    for(int i=0;i<MAX;i++){
      bool used=false;for(int j=0;j<len;j++)if(cells[j]==i){used=true;break;}
      if(!used && pick--==0){food=i;return;}
    }
  }
  void reset(){
    len=3;dir=pending=1;score=0;over=false;running=false;
    cells[0]=5*W+7;cells[1]=5*W+6;cells[2]=5*W+5;placeFood();
  }
  void start(){if(over)reset();running=true;last=millis();}
  void turn(int d){if((d+2)%4!=dir)pending=d;}
  bool tick(int interval){
    if(!running || millis()-last<(uint32_t)interval)return false;
    last=millis();dir=pending;
    const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
    int x=cells[0]%W+dx[dir],y=cells[0]/W+dy[dir];
    if(x<0||x>=W||y<0||y>=H){running=false;over=true;return true;}
    int next=y*W+x;bool eat=next==food;
    for(int i=0;i<len-(eat?0:1);i++)if(cells[i]==next){running=false;over=true;return true;}
    int n=min(len+(eat?1:0),MAX);
    for(int i=n-1;i>0;i--)cells[i]=cells[i-1];
    cells[0]=next;len=n;
    if(eat){score++;placeFood();}
    return true;
  }
};

class MemoryGame {
public:
  enum State {IDLE,SHOW,AwaitTap,LOST,WON};
  State state=IDLE;
  int seq[12],length=0,position=0,flash=-1,step=0;
  uint32_t since=0;
  void addRound(){
    if(length>=12){state=WON;flash=-1;return;}
    seq[length++]=random(4);position=0;step=0;flash=-1;state=SHOW;since=millis();
  }
  void start(){length=0;addRound();}
  bool tick(){
    if(state!=SHOW)return false;
    uint32_t elapsed=millis()-since;
    if(flash<0 && elapsed>=180){
      if(step>=length){state=AwaitTap;position=0;return true;}
      flash=seq[step];since=millis();return true;
    }
    if(flash>=0 && elapsed>=450){flash=-1;step++;since=millis();return true;}
    return false;
  }
  void tap(int pad){
    if(state!=AwaitTap)return;
    if(seq[position]!=pad){state=LOST;flash=-1;return;}
    if(++position>=length)addRound();
  }
};

class Watch {
  uint32_t accumulated=0,started=0;
public:
  bool running=false;
  std::vector<uint32_t> laps;
  uint32_t elapsed(){return accumulated+(running?millis()-started:0);}
  void toggle(){
    if(running){accumulated=elapsed();running=false;}
    else {started=millis();running=true;}
  }
  void reset(){running=false;accumulated=0;laps.clear();}
  void lap(){if(running){if(laps.size()>=3)laps.erase(laps.begin());laps.push_back(elapsed());}}
};
