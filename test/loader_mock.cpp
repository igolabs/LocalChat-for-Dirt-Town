#include "modloader.h"
#include <cstdio>
#include <cstdarg>
#include <map>
#include <string>
#define X extern "C" __declspec(dllexport)
X void* g_frame=nullptr; X int g_press=0; X int g_mouse=0; X char g_toast[200]=""; X int g_session=1; X MLImGui g_im={}; static std::map<std::string,std::string> set{{"note when closed","true"},{"keep typing after sending","false"}};
static void Log(const char*m,const char*f,...){va_list a;va_start(a,f);printf("  log %s: ",m);vprintf(f,a);puts("");va_end(a);}
static int Sub(const char*,int e,void*f){if(e!=ML_FRAME)return 0;g_frame=f;return 1;}
static int KP(const char*,const char*){int p=g_press;g_press=0;return p;} static int KH(const char*,const char*){return 0;}
static int KN(const char*,const char*,char*o,int n){return snprintf(o,n,"F4");}
static int S(const char*,const char*k,char*o,int n){return snprintf(o,n,"%s",set[k].c_str());} static int SS(const char*,const char*k,const char*v){set[k]=v;printf("  saved %s = %s\n",k,v);return 1;}
static void T(const char*t){snprintf(g_toast,200,"%s",t);} static void FM(const char*,int o){g_mouse=o;} static int IG(MLImGui*o){*o=g_im;return 1;} static int Se(int*p){if(p)*p=0;return g_session;}
X const MLApi* ModLoaderApi(int){static MLApi a{};a.version=5;a.Log=Log;a.Subscribe=Sub;a.KeyPressed=KP;a.KeyHeld=KH;a.KeyName=KN;a.Setting=S;a.SetSetting=SS;a.Toast=T;a.FreeMouse=FM;a.ImGui=IG;a.Session=Se;return&a;}
