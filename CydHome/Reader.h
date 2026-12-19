#pragma once
#include <Arduino.h>
#include <SD.h>
#include <vector>
#include <functional>
#include <memory>
#include <algorithm>
#include <esp32/rom/miniz.h>

class EpubReader {
  struct Item {String name; uint32_t offset, packed, size; uint16_t method, flags;};
  String path;
  std::vector<Item> files;
  std::vector<int> spine;
  static uint16_t u16(const uint8_t *p){return p[0]|(p[1]<<8);}
  static uint32_t u32(const uint8_t *p){return (uint32_t)u16(p)|((uint32_t)u16(p+2)<<16);}
  int find(const String &name) const {
    for(size_t i=0;i<files.size();i++) if(files[i].name==name) return i;
    return -1;
  }
  static int hex(char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
  }
  static String resolve(const String &base,String ref){
    int hash=ref.indexOf('#');if(hash>=0)ref=ref.substring(0,hash);
    String decoded;
    for(unsigned i=0;i<ref.length();i++){
      if(ref[i]=='%' && i+2<ref.length() && hex(ref[i+1])>=0 && hex(ref[i+2])>=0){
        decoded+=(char)(hex(ref[i+1])*16+hex(ref[i+2]));i+=2;
      }else decoded+=ref[i];
    }
    decoded.replace("&amp;","&");
    String full=base+decoded, result;
    std::vector<String> parts;
    int from=0;
    while(from<(int)full.length()){
      int end=full.indexOf('/',from);if(end<0)end=full.length();
      String p=full.substring(from,end);
      if(p==".." && !parts.empty())parts.pop_back();
      else if(p.length() && p!="." && p!="..")parts.push_back(p);
      from=end+1;
    }
    for(auto &p:parts){if(result.length())result+='/';result+=p;}
    return result;
  }
  bool indexZip(){
    File f=SD.open(path);if(!f)return false;
    uint32_t size=f.size(); if(size<22)return false;
    uint8_t block[515], eoc[22];
    uint32_t low=size>65557?size-65557:0, end=size, epos=0;bool found=false;
    while(end>low && !found){
      uint32_t start=end>low+512?end-512:low;
      size_t n=min((uint32_t)515,size-start);
      if(!f.seek(start) || f.read(block,n)!=n)return false;
      for(int i=(int)min(n,(size_t)512)-1;i>=0;i--){
        if(i+4<=(int)n && u32(block+i)==0x06054b50 && start+i+22<=size){
          if(f.seek(start+i) && f.read(eoc,22)==22 && start+i+22+u16(eoc+20)==size){
            epos=start+i;found=true;break;
          }
        }
      }
      end=start;
    }
    if(!found || u16(eoc+4)!=0 || u16(eoc+6)!=0)return false;
    uint16_t count=u16(eoc+10);uint32_t pos=u32(eoc+16);
    if(count>1024 || pos>=epos)return false;
    for(int i=0;i<count;i++){
      uint8_t h[46];
      if(!f.seek(pos)||f.read(h,46)!=46||u32(h)!=0x02014b50)return false;
      uint16_t nl=u16(h+28),el=u16(h+30),cl=u16(h+32);
      uint32_t next=pos+46+nl+el+cl;
      if(next>epos || next<=pos)return false;
      if(nl && nl<=512){
        String name;name.reserve(nl);
        for(int j=0;j<nl;j++){int c=f.read();if(c<0)return false;name+=(char)c;}
        files.push_back({name,u32(h+42),u32(h+20),u32(h+24),u16(h+10),u16(h+8)});
      }
      pos=next;
    }
    return true;
  }
  template<class Sink> bool extract(int index,Sink sink){
    if(index<0 || index>=(int)files.size())return false;
    Item &it=files[index];
    if((it.flags&1) || (it.method!=0 && it.method!=8) || it.size>32UL*1024*1024)return false;
    File f=SD.open(path);uint8_t h[30];
    if(!f || !f.seek(it.offset)||f.read(h,30)!=30||u32(h)!=0x04034b50)return false;
    uint32_t pos=it.offset+30+u16(h+26)+u16(h+28);
    if(pos>f.size() || it.packed>f.size()-pos || !f.seek(pos))return false;
    uint8_t in[1024];
    if(it.method==0){
      uint32_t left=it.packed;
      while(left){size_t n=min(left,(uint32_t)sizeof(in));if(f.read(in,n)!=n)return false;
        if(!sink(in,n))return true;left-=n;yield();}
      return true;
    }
    auto ring=(uint8_t*)malloc(TINFL_LZ_DICT_SIZE);
    auto dec=(tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
    if(!ring || !dec){free(ring);free(dec);return false;}
    tinfl_init(dec);
    size_t inPos=0,inLen=0,outPos=0;uint32_t left=it.packed;bool ok=false;
    while(true){
      if(inPos==inLen && left){
        inLen=min(left,(uint32_t)sizeof(in));inPos=0;
        if(f.read(in,inLen)!=inLen)break;
        left-=inLen;
      }
      size_t ni=inLen-inPos,no=TINFL_LZ_DICT_SIZE-outPos;
      tinfl_status st=tinfl_decompress(dec,in+inPos,&ni,ring,ring+outPos,&no,left?TINFL_FLAG_HAS_MORE_INPUT:0);
      inPos+=ni;
      if(no && !sink(ring+outPos,no)){ok=true;break;}
      outPos=(outPos+no)&(TINFL_LZ_DICT_SIZE-1);
      if(st==TINFL_STATUS_DONE){ok=true;break;}
      if(st<0 || (!ni && !no))break;
      yield();
    }
    free(dec);free(ring);return ok;
  }
  String readSmall(int index,uint32_t limit){
    String s;
    if(index<0 || files[index].size>limit)return s;
    s.reserve(files[index].size+1);
    bool ok=extract(index,[&](const uint8_t *p,size_t n){
      if(s.length()+n>limit)return false;
      for(size_t i=0;i<n;i++)s+=(char)p[i];
      return true;
    });
    if(!ok)s="";
    return s;
  }
  static String attr(const String &tag,const String &key){
    int p=0;
    while((p=tag.indexOf(key,p))>=0){
      int e=p+key.length();
      if(p>0 && !isspace((unsigned char)tag[p-1])){p=e;continue;}
      while(e<(int)tag.length() && isspace((unsigned char)tag[e]))e++;
      if(e>=(int)tag.length() || tag[e]!='='){p=e+1;continue;}
      e++;while(e<(int)tag.length() && isspace((unsigned char)tag[e]))e++;
      if(e>=(int)tag.length() || (tag[e]!='\'' && tag[e]!='"'))return "";
      char q=tag[e++];int end=tag.indexOf(q,e);return end<0?"":tag.substring(e,end);
    }
    return "";
  }
  static std::vector<String> tags(const String &xml,const char *name){
    std::vector<String> out;int p=0;
    while((p=xml.indexOf('<',p))>=0){
      int end=xml.indexOf('>',p+1);if(end<0)break;
      int e=p+1;while(e<end && !isspace((unsigned char)xml[e]) && xml[e]!='/')e++;
      if(xml.substring(p+1,e)==name)out.push_back(xml.substring(e,end));
      p=end+1;
    }
    return out;
  }
  class HtmlText {
    std::function<bool(char)> sink;
    String tag,entity,skip;
    bool inTag=false,inEntity=false,space=false,br=false,ok=true;
    int utfLeft=0,code=0;
    void put(char c){
      if(!ok || skip.length())return;
      if(c=='\n' || c=='\r'){br=true;space=false;return;}
      if(c==' ' || c=='\t'){space=true;return;}
      if(br){ok=sink('\n');br=false;space=false;}
      else if(space){ok=sink(' ');space=false;}
      if(ok)ok=sink(c);
    }
    void unicode(int c){
      if(c>=32 && c<127){put((char)c);return;}
      if(c==160){put(' ');return;}
      // Explicit Latin-1 mapping avoids depending on the display font.
      if(c>=0xC0 && c<=0xC5){put('A');return;}
      if(c>=0xE0 && c<=0xE5){put('a');return;}
      if(c>=0xC8 && c<=0xCB){put('E');return;}
      if(c>=0xE8 && c<=0xEB){put('e');return;}
      if(c>=0xCC && c<=0xCF){put('I');return;}
      if(c>=0xEC && c<=0xEF){put('i');return;}
      if(c>=0xD2 && c<=0xD6){put('O');return;}
      if(c>=0xF2 && c<=0xF6){put('o');return;}
      if(c>=0xD9 && c<=0xDC){put('U');return;}
      if(c>=0xF9 && c<=0xFC){put('u');return;}
      if(c==0xC7||c==0xE7){put(c==0xC7?'C':'c');return;}
      if(c==0xD1||c==0xF1){put(c==0xD1?'N':'n');return;}
      if(c==0x2018||c==0x2019){put('\'');return;}
      if(c==0x201C||c==0x201D){put('"');return;}
      if(c==0x2013||c==0x2014){put('-');return;}
      if(c==0x2026){put('.');put('.');put('.');return;}
      put('?');
    }
    void finishEntity(){
      if(entity=="amp")put('&');else if(entity=="lt")put('<');else if(entity=="gt")put('>');
      else if(entity=="quot")put('"');else if(entity=="apos")put('\'');else if(entity=="nbsp")put(' ');
      else if(entity.startsWith("#")){
        int c=entity.startsWith("#x")?strtol(entity.c_str()+2,nullptr,16):atoi(entity.c_str()+1);
        if(c>0)unicode(c);
      }else put('?');
      entity="";
    }
    void finishTag(){
      tag.trim();tag.toLowerCase();
      int p=tag.startsWith("/")?1:0;while(p<(int)tag.length() && !isspace((unsigned char)tag[p]) && tag[p]!='/')p++;
      String name=tag.substring(0,p);
      if(!skip.length() && (name=="head" || name=="script" || name=="style")){skip=name;}
      else if(name.startsWith("/")){
        String close=name.substring(1);
        if(skip==close)skip="";
      }else if(!skip.length() && (name=="p" || name=="br" || name=="div" || name=="li" ||
        name=="h1" || name=="h2" || name=="h3" || name=="h4" || name=="blockquote"))put('\n');
      if(name=="/p" || name=="/div" || name=="/li" || name=="/h1" || name=="/h2" || name=="/h3")put('\n');
      tag="";
    }
  public:
    HtmlText(std::function<bool(char)> fn):sink(fn){}
    bool feed(const uint8_t *p,size_t n){
      for(size_t i=0;i<n && ok;i++){
        unsigned c=p[i];
        if(inTag){if(c=='>'){inTag=false;finishTag();}else if(tag.length()<256)tag+=(char)c;continue;}
        if(c=='<'){inTag=true;tag="";continue;}
        if(skip.length())continue;
        if(inEntity){
          if(c==';'){inEntity=false;finishEntity();}
          else if(entity.length()<16)entity+=(char)c;
          else {inEntity=false;entity="";put(' ');}
          continue;
        }
        if(c=='&'){inEntity=true;entity="";continue;}
        if(utfLeft){if((c&0xC0)==0x80){code=(code<<6)|(c&63);if(--utfLeft==0)unicode(code);}else utfLeft=0;continue;}
        if(c<128)put((char)c);
        else if((c&0xE0)==0xC0){code=c&31;utfLeft=1;}
        else if((c&0xF0)==0xE0){code=c&15;utfLeft=2;}
        else if((c&0xF8)==0xF0){code=c&7;utfLeft=3;}
      }
      return ok;
    }
  };
public:
  String error;
  String text;
  int chapter=0;
  uint32_t offset=0,nextOffset=0;
  bool more=false;
  int count() const{return spine.size();}
  bool open(const String &book){
    path=book;files.clear();spine.clear();error="";text="";
    if(!indexZip()){error="Ongeldig EPUB-archief";return false;}
    String container=readSmall(find("META-INF/container.xml"),16384);
    auto roots=tags(container,"rootfile");
    if(roots.empty()){error="EPUB-inhoud ontbreekt";return false;}
    String opf=resolve("",attr(roots[0],"full-path"));
    String package=readSmall(find(opf),65536);
    if(!package.length()){error="Boekinhoud niet leesbaar";return false;}
    int slash=opf.lastIndexOf('/');String base=slash<0?"":opf.substring(0,slash+1);
    auto items=tags(package,"item"), refs=tags(package,"itemref");
    for(auto &ref:refs){
      if(attr(ref,"linear")=="no")continue;
      String id=attr(ref,"idref");
      for(auto &item:items)if(attr(item,"id")==id){
        int i=find(resolve(base,attr(item,"href")));
        if(i>=0)spine.push_back(i);
        break;
      }
    }
    if(spine.empty()){error="Geen leesbare hoofdstukken";return false;}
    return true;
  }
  bool render(int ch,uint32_t start,int cols,int rows){
    text="";more=false;chapter=ch;offset=start;nextOffset=start;error="";
    if(ch<0 || ch>=count())return false;
    uint32_t pos=0;int col=0,row=0;
    text.reserve(cols*rows+rows+8);
    HtmlText html([&](char c){
      if(pos<start){pos++;return true;}
      if(row>=rows){more=true;return false;}
      pos++;
      if(c=='\n'){
        if(col){text+='\n';row++;col=0;}
      }else{
        if(c==' ' && col==0)return true;
        text+=c;col++;
        if(col==cols){text+='\n';row++;col=0;}
      }
      nextOffset=pos;return true;
    });
    bool ok=extract(spine[ch],[&](const uint8_t *p,size_t n){return html.feed(p,n);});
    if(!ok){error="Hoofdstuk niet leesbaar";return false;}
    return true;
  }
};
