#include <windows.h>
#include <deque>
#include <string>
#include <cstdint>
#define X extern "C" __declspec(dllexport)
struct Id{int t,s;union{uint64_t id;char r[128];};}; struct Msg{void*d;int n;uint32_t c;Id p;};
static std::deque<std::pair<uint64_t,std::string>> in; 
struct Out{uint64_t to;int flags,ch;std::string b;}; static std::deque<Out> out; static uint32_t nc=100; static uint64_t accepted=0;
X uint32_t SteamAPI_ISteamNetworkingSockets_ConnectP2P(void*,const Id*,int,int,const void*){return ++nc;}
X int SteamAPI_ISteamNetworkingSockets_AcceptConnection(void*,uint32_t c){accepted=c;return 1;}
X bool SteamAPI_ISteamNetworkingSockets_CloseConnection(void*,uint32_t,int,const char*,bool){return true;}
X bool SteamAPI_ISteamNetworkingSockets_GetConnectionInfo(void*,uint32_t c,void*b){auto i=(Id*)b;i->t=16;i->s=8;i->id=c;return true;} // the test uses the id as the handle
X void* SteamAPI_SteamNetworkingMessages_SteamAPI_v002(){return(void*)1;} X void* SteamAPI_SteamUser_v023(){return(void*)1;} X void* SteamAPI_SteamFriends_v017(){return(void*)1;}
X uint64_t SteamAPI_ISteamUser_GetSteamID(void*){return 1;} X const char* SteamAPI_ISteamFriends_GetPersonaName(void*){return "Digger Dan";}
static uint64_t broken=0; X void MockBreak(uint64_t id){broken=id;} // a session that timed out: Steam refuses to send until asked to reopen it (flag 32)
X int SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection(void*,uint32_t,Msg**,int){return 0;}
X int SteamAPI_ISteamNetworkingMessages_SendMessageToUser(void*,const Id*to,const void*d,uint32_t n,int f,int ch){if(to->id==broken){if(!(f&32))return 3;broken=0;}out.push_back({to->id,f,ch,std::string((const char*)d,n)});return 1;}
X int SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel(void*,int,Msg**m,int max){int k=0;while(k<max&&!in.empty()){auto*x=new Msg{};x->n=(int)in.front().second.size();x->d=malloc(x->n);memcpy(x->d,in.front().second.data(),x->n);x->p.t=16;x->p.s=8;x->p.id=in.front().first;in.pop_front();m[k++]=x;}return k;}
X bool SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser(void*,const Id*){return true;}
X void SteamAPI_SteamNetworkingMessage_t_Release(Msg*m){free(m->d);delete m;}
X void MockIn(uint64_t f,const void*d,int n){in.push_back({f,std::string((const char*)d,n)});}
X int MockOut(uint64_t*to,char*b,int*fl){if(out.empty())return 0;auto o=out.front();out.pop_front();*to=o.to;*fl=o.flags;memcpy(b,o.b.data(),o.b.size());return(int)o.b.size();}
