#include "../src/core.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do{ if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);exit(1);} }while(0)
using namespace chat;
struct Net { std::map<uint64_t,Chat*> n; std::deque<std::tuple<uint64_t,uint64_t,std::string>> q; uint64_t t=1000; int sent=0;
  void add(uint64_t id,Chat& c,const char* nm){ n[id]=&c; c.Me(id,nm,1); c.send=[this,id](uint64_t to,const std::string&b,bool){ sent++; q.push_back({id,to,b}); }; }
  void run(){ while(!q.empty()){ auto [f,to,b]=q.front(); q.pop_front(); if(n.count(to)) n[to]->Receive(f,b.data(),b.size(),t);} } };
static int texts(Chat&c,const char*t){int k=0;for(auto&l:c.lines)k+=l.text==t&&!l.note;return k;}
int main(){
  for(int mesh=0;mesh<2;mesh++){ Net w; Chat h,a,b,c; w.add(1,h,"Host");w.add(2,a,"Ann");w.add(3,b,"Bob");w.add(4,c,"Cy");
    auto all=[&](Chat&x,uint64_t me){ std::vector<uint64_t> v; for(uint64_t i=1;i<5;i++) if(i!=me&&(mesh||me==1||i==1)) v.push_back(i); x.Links(v,w.t); };
    all(h,1);all(a,2);all(b,3);all(c,4); h.Tick(w.t);a.Tick(w.t);b.Tick(w.t);c.Tick(w.t);w.run();
    CHECK(h.InChat()==3); CHECK(a.InChat()==(mesh?3:1));
    CHECK(a.Say("hi all")); w.run(); CHECK(texts(h,"hi all")==1&&texts(b,"hi all")==1&&texts(c,"hi all")==1&&texts(a,"hi all")==1);
    CHECK(a.Say("hi all")); w.run(); CHECK(texts(c,"hi all")==2);
    CHECK(h.Say("from host")); w.run(); CHECK(texts(a,"from host")==1&&texts(c,"from host")==1);
    h.Links({3,4},w.t); w.t+=25000; b.Tick(w.t); CHECK(b.InChat()==0); }
  Net w; Chat h,a; w.add(1,h,"H");w.add(2,a,"A"); h.Links({2},1000); CHECK(!h.Say("x")); CHECK(h.Linked()==1&&h.InChat()==0);
  // a stranger, junk and hostile text
  Packet p; p.kind=kText;p.from=9;p.seq=1;p.name="Evil";p.text="no"; auto s=Pack(p); h.Receive(9,s.data(),s.size(),1000); CHECK(texts(h,"no")==0);
  srand(1); for(int i=0;i<200000;i++){ std::string j=Pack(p); int k=rand()%6; while(k--) j[rand()%j.size()]=(char)rand(); j.resize(rand()%(j.size()+1)); h.Receive(2,j.data(),j.size(),1000);}
  CHECK(Clean("a\x01\x1b[31m\nb\xff\xe2\x80\xae""c",14,400)=="a[31m bc"); CHECK(Clean("h\xc3\xa9llo \xf0\x9f\x98\x80",11,400)=="h\xc3\xa9llo \xf0\x9f\x98\x80"); CHECK(Clean("\xc3\xa9\xc3\xa9",4,3)=="\xc3\xa9");
  // a flood is cut
  Chat f; f.Me(1,"H",1); f.send=[](uint64_t,const std::string&,bool){}; f.Links({2},1000); for(int i=0;i<500;i++){p.from=2;p.seq=100+i;p.text="spam";auto z=Pack(p);f.Receive(2,z.data(),z.size(),2000);} CHECK(texts(f,"spam")==20);
  puts("core: all passed"); }
