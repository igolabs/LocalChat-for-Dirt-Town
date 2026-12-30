#include "modloader.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "../src/core.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do{ if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);fflush(stdout);TerminateProcess(GetCurrentProcess(),1);} else printf("ok   %s\n",#x);}while(0)
extern "C"{ __declspec(dllimport) uint32_t SteamAPI_ISteamNetworkingSockets_ConnectP2P(void*,const void*,int,int,const void*); __declspec(dllimport) int SteamAPI_ISteamNetworkingSockets_AcceptConnection(void*,uint32_t); __declspec(dllimport) bool SteamAPI_ISteamNetworkingSockets_CloseConnection(void*,uint32_t,int,const char*,bool);
__declspec(dllimport) int SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection(void*,uint32_t,void**,int); __declspec(dllimport) void MockBreak(uint64_t);
__declspec(dllimport) void MockIn(uint64_t,const void*,int); __declspec(dllimport) int MockOut(uint64_t*,char*,int*);}
static std::string gameKeys; static HWND W; static int chars;
static LRESULT CALLBACK P(HWND h,UINT m,WPARAM w,LPARAM l){ if(m==WM_KEYDOWN)gameKeys+=(char)w; if(m==WM_KEYUP)gameKeys+="^",gameKeys+=(char)w; if(m==WM_CHAR)chars++; return DefWindowProcW(h,m,w,l);}
static int VW=1280,VH=720; static std::vector<uint32_t> fb;
static void Render(const char* file){ ImDrawData*d=ImGui::GetDrawData();
  for(ImTextureData*t:*d->Textures){ if(t->Status==ImTextureStatus_WantCreate||t->Status==ImTextureStatus_WantUpdates){t->SetTexID((ImTextureID)(intptr_t)t);t->SetStatus(ImTextureStatus_OK);} if(t->Status==ImTextureStatus_WantDestroy){t->SetTexID(ImTextureID_Invalid);t->SetStatus(ImTextureStatus_Destroyed);} }
  if(!file)return; fb.assign(VW*VH,0); for(int y=0;y<VH;y++)for(int x=0;x<VW;x++)fb[y*VW+x]=(0x60+y/14)|((0x78+y/16)<<8)|((0x88+(y/12))<<16);
  for(ImDrawList*L:d->CmdLists)for(auto&c:L->CmdBuffer){ if(c.UserCallback)continue; auto*t=(ImTextureData*)(intptr_t)c.GetTexID(); for(unsigned i=0;i<c.ElemCount;i+=3){ ImDrawVert v[3];for(int k=0;k<3;k++)v[k]=L->VtxBuffer[c.VtxOffset+L->IdxBuffer[c.IdxOffset+i+k]];
    float A=(v[1].pos.x-v[0].pos.x)*(v[2].pos.y-v[0].pos.y)-(v[1].pos.y-v[0].pos.y)*(v[2].pos.x-v[0].pos.x); if(A==0)continue;
    int x0=(int)ImMax(c.ClipRect.x,ImMin(v[0].pos.x,ImMin(v[1].pos.x,v[2].pos.x))),x1=(int)ImMin(ImMin(c.ClipRect.z,(float)VW),ImMax(v[0].pos.x,ImMax(v[1].pos.x,v[2].pos.x))+1);
    int y0=(int)ImMax(c.ClipRect.y,ImMin(v[0].pos.y,ImMin(v[1].pos.y,v[2].pos.y))),y1=(int)ImMin(ImMin(c.ClipRect.w,(float)VH),ImMax(v[0].pos.y,ImMax(v[1].pos.y,v[2].pos.y))+1);
    for(int y=ImMax(y0,0);y<y1;y++)for(int x=ImMax(x0,0);x<x1;x++){ float px=x+.5f,py=y+.5f; float e[3];bool in=true; for(int k=0;k<3;k++){auto&a=v[(k+1)%3].pos;auto&b=v[(k+2)%3].pos;float w=((b.x-a.x)*(py-a.y)-(b.y-a.y)*(px-a.x))/A;bool tl=A>0?((a.y==b.y&&b.x>a.x)||b.y<a.y):((a.y==b.y&&b.x<a.x)||b.y>a.y);if(w<0||(w==0&&!tl)){in=false;break;}e[k]=w;} if(!in)continue;
      float u=0,q=0,col[4]={0};for(int k=0;k<3;k++){u+=e[k]*v[k].uv.x;q+=e[k]*v[k].uv.y;for(int j=0;j<4;j++)col[j]+=e[k]*((v[k].col>>(8*j))&255);} int tx=ImClamp((int)(u*t->Width),0,t->Width-1),ty=ImClamp((int)(q*t->Height),0,t->Height-1); unsigned char*s=(unsigned char*)t->GetPixelsAt(tx,ty); float ta=(t->BytesPerPixel==4?s[3]:s[0])/255.f; float a=col[3]/255*ta; uint32_t&o=fb[y*VW+x];uint32_t r=0;for(int j=0;j<3;j++){float z=((o>>(8*j))&255)*(1-a)+col[j]*a;r|=(uint32_t)z<<(8*j);}o=r; }}}
  FILE*f=fopen(file,"wb");fprintf(f,"P6 %d %d 255\n",VW,VH);for(auto p:fb){fputc(p&255,f);fputc(p>>8&255,f);fputc(p>>16&255,f);}fclose(f);}
typedef void(*FrameFn)(uintptr_t); static FrameFn*frame; static chat::Chat bot[2]; static uint64_t T0=1000;
static bool g_dead=false;
static void Pump(){ uint64_t to;char b[2048];int fl;while(int n=MockOut(&to,b,&fl))if(to==777||to==888)bot[to==888].Receive(1,b,n,T0); }
static void Frame(int n=1,const char*file=nullptr){ for(int i=0;i<n;i++){MSG m;while(PeekMessageW(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);} auto&io=ImGui::GetIO();io.DisplaySize=ImVec2((float)VW,(float)VH);io.DeltaTime=1/60.f;ImGui::NewFrame(); if(!g_dead)(*frame)(1); ImGui::Render();Render(i==n-1?file:nullptr);if(!g_dead)Pump();}}
static void Down(int vk,bool rep=false){SendMessageW(W,WM_KEYDOWN,vk,rep?1<<30:1);} static void Up(int vk){SendMessageW(W,WM_KEYUP,vk,0xC0000001);}
static void Type(const char*s){for(;*s;s++){int vk=toupper(*s);Down(vk);SendMessageW(W,WM_CHAR,*s,1);Up(vk);Frame();}}
template<class T>T Get(HMODULE h,const char*n){return(T)(void*)GetProcAddress(h,n);}
int main(int argc,char**argv){ const std::string mode=argc>1?argv[1]:""; setvbuf(stdout,0,_IONBF,0);
  WNDCLASSW wc{};wc.lpfnWndProc=P;wc.lpszClassName=L"SDL_app";wc.hInstance=GetModuleHandleW(0);RegisterClassW(&wc);W=CreateWindowW(L"SDL_app",L"t",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,640,480,0,0,wc.hInstance,0);
  wchar_t p[MAX_PATH];GetModuleFileNameW(0,p,MAX_PATH);*(wcsrchr(p,'\\')+1)=0;std::wstring d=p;HMODULE v=LoadLibraryW((d+L"version.dll").c_str());CHECK(v&&GetProcAddress(v,"ModLoaderApi"));
  ImGui::CreateContext();auto&io=ImGui::GetIO();io.IniFilename=0;io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;ImGui::GetMainViewport()->PlatformHandleRaw=W;
  ImFont*r=io.Fonts->AddFontFromFileTTF("r.ttf",16),*b=io.Fonts->AddFontFromFileTTF("b.ttf",16); CHECK(r&&b);
  auto*im=Get<MLImGui*>(v,"g_im");im->context=ImGui::GetCurrentContext();ImGuiMemAllocFunc af;ImGuiMemFreeFunc ff;ImGui::GetAllocatorFunctions(&af,&ff,&im->user);im->alloc=af;im->free=ff;im->font_bold=im->font_black=im->font_mono_bold=b;im->font_regular=im->font_mono=r;im->scale=1;
  auto*press=Get<int*>(v,"g_press"),*mouse=Get<int*>(v,"g_mouse");auto*toast=Get<char*>(v,"g_toast");frame=Get<FrameFn*>(v,"g_frame");
  if(mode=="late") SteamAPI_ISteamNetworkingSockets_AcceptConnection(0,888); // joined before the mod was in
  HMODULE mod=LoadLibraryW((d+L"chat_window.dll").c_str());CHECK(mod);CHECK(*frame);
  for(int i=0;i<2;i++){bot[i].Me(i?888:777,i?"Rosa":"Sam",5);bot[i].send=[i](uint64_t to,const std::string&s,bool){if(to==1)MockIn(i?888:777,s.data(),(int)s.size());};bot[i].Links({1},T0);}
  if(mode=="late"){ void*m[4]; Frame(2);SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection(0,888,m,4);Frame(4);CHECK(bot[1].InChat()==1);puts("late start: passed");TerminateProcess(GetCurrentProcess(),0);}
  if(mode=="broken"){ MockBreak(888);SteamAPI_ISteamNetworkingSockets_AcceptConnection(0,888);Frame(4);Sleep(4300);Frame(4);CHECK(bot[1].InChat()==1);puts("slow first load: passed");TerminateProcess(GetCurrentProcess(),0);}
  Frame(3); Down('W');Up('W');CHECK(gameKeys=="W^W");gameKeys="";
  *press=1;Frame(3);CHECK(*mouse==1);Type("alone");Down(VK_RETURN);Up(VK_RETURN);Frame(3,"alone.ppm");CHECK(*mouse==1);
  for(int i=0;i<12;i++){Down(VK_BACK);Up(VK_BACK);Frame();} CHECK(gameKeys=="");
  // the game dials one player and accepts another
  struct{int t,s;uint64_t id;char r[120];}who{16,8,777}; uint32_t c=SteamAPI_ISteamNetworkingSockets_ConnectP2P(0,&who,0,0,0);SteamAPI_ISteamNetworkingSockets_AcceptConnection(0,888);
  Frame(4);CHECK(bot[0].InChat()==1&&bot[1].InChat()==1);
  Type("hello lads ww");Frame(2);CHECK(gameKeys==""&&chars==0);
  Down(VK_CONTROL);Down('A');Up('A');Up(VK_CONTROL);Frame(4); // with no real Ctrl state this is just an A press without text
  Down(VK_RETURN);Frame(4);CHECK(*mouse==0);Down(VK_RETURN,true);Up(VK_RETURN);Frame(2);CHECK(gameKeys=="");
  CHECK(bot[0].lines.back().text=="hello lads ww"&&bot[0].lines.back().name=="Digger Dan"&&bot[1].lines.back().text=="hello lads ww");
  Down('W');Up('W');CHECK(gameKeys=="W^W");gameKeys="";
  bot[0].Say("Bring the hooklift round to the quarry, the big pile is ready to go and I'm stuck in the mud again");Frame(3);
  CHECK(bot[1].lines.back().name=="Sam"); // passed on to the other guest
  bot[1].Say("on my way");Frame(4,"passive.ppm");
  *press=1;Frame(4);Type("cheers both");Frame(3,"typing.ppm");
  // a key held from before still gets its release; Esc keeps the draft
  Down(VK_ESCAPE);Up(VK_ESCAPE);Frame(3);CHECK(*mouse==0&&gameKeys=="");Down('S');*press=1;Frame(3);Down('S',true);Up('S');CHECK(gameKeys=="S^S");gameKeys="";Frame(2);
  // drag by the heading
  auto*win=ImGui::FindWindowByName("##dt_chat_window");CHECK(win);ImVec2 a=win->Pos;io.AddMousePosEvent(a.x+150,a.y+20);Frame(3);io.AddMouseButtonEvent(0,true);Frame(2);io.AddMousePosEvent(a.x+550,a.y+120);Frame(3);io.AddMouseButtonEvent(0,false);Frame(3,"moved.ppm");printf("moved %.0f %.0f\n",win->Pos.x-a.x,win->Pos.y-a.y);CHECK(fabsf(win->Pos.x-a.x-400)<2&&fabsf(win->Pos.y-a.y-100)<2);
  // resize by the corner
  ImVec2 s=win->Size,co(win->Pos.x+s.x-4,win->Pos.y+s.y-4);io.AddMousePosEvent(co.x,co.y);Frame(3);io.AddMouseButtonEvent(0,true);Frame(2);io.AddMousePosEvent(co.x+80,co.y+60);Frame(3);io.AddMouseButtonEvent(0,false);Frame(3);printf("size %.0f %.0f -> %.0f %.0f\n",s.x,s.y,win->Size.x,win->Size.y);CHECK(win->Size.x>s.x+70);
  // off the screen: it comes back
  io.AddMousePosEvent(win->Pos.x+100,win->Pos.y+20);Frame(2);io.AddMouseButtonEvent(0,true);Frame(2);io.AddMousePosEvent(1270,-300);Frame(3);io.AddMouseButtonEvent(0,false);Frame(3);CHECK(win->Pos.y>=0&&win->Pos.x+win->Size.x<=1281);
  // the X, a note while closed, F4 brings it back
  io.AddMousePosEvent(win->Pos.x+win->Size.x-20,win->Pos.y+19);Frame(3);io.AddMouseButtonEvent(0,true);Frame(2);io.AddMouseButtonEvent(0,false);Frame(3);CHECK(*mouse==0&&!win->Active);
  bot[0].Say("anyone there?");Frame(3);CHECK(!strcmp(toast,"Sam: anyone there?"));*press=1;Frame(4,"reopened.ppm");CHECK(win->Active&&*mouse==1);*press=1;Frame(3);CHECK(!win->Active&&*mouse==0);
  // no frames while typing: the keyboard goes back to the game
  *press=1;Frame(3);Sleep(1200);gameKeys="";Down('W');Up('W');CHECK(gameKeys=="W^W");Frame(1);
  SteamAPI_ISteamNetworkingSockets_CloseConnection(0,c,0,"",false);Frame(3);T0+=1;size_t n0=bot[0].lines.size();Type("bye");Down(VK_RETURN);Up(VK_RETURN);Frame(3);CHECK(bot[0].lines.size()==n0&&bot[1].lines.back().text.find("bye")!=std::string::npos);
  Get<void(*)()>(mod,"MLUnload")();g_dead=true;FreeLibrary(mod);gameKeys="";Down('Q');CHECK(gameKeys=="Q");SteamAPI_ISteamNetworkingSockets_AcceptConnection(0,5);
  puts("window: all passed");TerminateProcess(GetCurrentProcess(),0);}
