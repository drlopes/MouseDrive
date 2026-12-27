// Stand-in RED4ext.dll + game: just enough to run the plugin's startup and one script call.
#include <cstdint>
#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <RED4ext/Detail/AddressHashes.hpp>
namespace H = RED4ext::Detail::AddressHashes;
static std::vector<std::string> calls; static uint64_t fnv(const char* s){uint64_t h=0xcbf29ce484222325;while(s&&*s){h^=(uint8_t)*s++;h*=0x100000001b3;}return h;}
static std::map<uint64_t,std::string> names;
static uint64_t* addName(uint64_t* o,const char* s){*o=fnv(s);names[*o]=s?s:"";return o;}
static void* registered; typedef void(*Cb)(); static std::vector<std::vector<char>> cbs;
static void* getType(void*,uint64_t n){calls.push_back("type "+names[n]);return (void*)(0x1000+n%1000);}
static void regFunc(void*,void* f){registered=f;}
static void addCb(void*,void* cb){ // callback object: 0x20 buffer, then handler {invoke, copy, move, destruct}
    std::vector<char> c(0x60); void** h=*(void***)((char*)cb+0x40); *(void**)(c.data()+0x40)=h; ((void(*)(void*,void*))h[2])(c.data(),cb); cbs.push_back(c);}
static void bad(){puts("UNEXPECTED SLOT");ExitProcess(9);}
static void* vtbl[64]; static void* rtti[1]={vtbl}; static void* rttiGet(){return rtti;}
static void* ctor(char* m,uint64_t full,uint64_t shortn,uint32_t fl){memset(m,0,0xF0);memcpy(m+8,&full,8);memcpy(m+16,&shortn,8);memcpy(m+0xA8,&fl,4);return m;}
static void alloc(void*,void** r,uint64_t n){r[0]=calloc(1,n);r[1]=(void*)n;}
static void* reallocf(void*,void** r,void** a,uint64_t n){r[0]=realloc(a[0],n);r[1]=(void*)n;return r;}
static void* reallocA(void*,void** r,void** a,uint64_t n,uint32_t){r[0]=realloc(a[0],n);r[1]=(void*)n;return r;}
static void growArray(char* a,uint32_t n,uint32_t size,...){*(void**)a=realloc(*(void**)a,(size_t)n*size);*(uint32_t*)(a+8)=n;}
static uint32_t nextIndex=5; static void* globals[4096]; static char vault[0x28000]; static void* fnVtbl[16];
static void updateInput(void*){} static void thirdPerson(void*,float){} static char firstPerson(void*,float,float,float,float,float,char){return 0;} static uint64_t retn0(){return 0;}
static std::vector<uint32_t> unknown;
extern "C" __declspec(dllexport) uintptr_t RED4ext_ResolveAddress(uint32_t h){
    #define R(n,v) if(h==(uint32_t)(n))return (uintptr_t)(v);
    R(H::CRTTISystem_Get,&rttiGet)R(H::CNamePool_AddCstr,&addName)R(H::CBaseFunction_ctor,&ctor)R(H::CGlobalFunction_vtbl,fnVtbl)R(H::CScriptNativeFunctionMap_NextFunctionIndex,&nextIndex)R(H::CScriptNativeFunctionMap_NativeGlobals,globals)R(H::Memory_Vault,vault)R(H::Memory_Vault_Alloc,&alloc)R(H::Memory_Vault_Realloc,&reallocf)R(H::Memory_Vault_ReallocAligned,&reallocA)R(H::DynArray_Realloc,&growArray)R(501486464u,&updateInput)R(2468354322u,&thirdPerson)R(2531201123u,&firstPerson)
    unknown.push_back(h); return (uintptr_t)&retn0;}
static bool attach(void*,void* t,void* d,void** o){printf("hook %p -> %p\n",t,d);*o=t;return t&&d;} static bool detach(void*,void*){return true;}
extern "C" __declspec(dllexport) int Rehearse(const wchar_t* dll){
    for(auto&v:vtbl)v=(void*)&bad; vtbl[0]=(void*)&getType; vtbl[0xA0/8]=(void*)&regFunc; vtbl[0xC0/8]=(void*)&addCb; vtbl[0xC8/8]=(void*)&addCb;
    static char storage[2][0x100]; int k=0; for(const char* n:{"PoolRTTIFunction","PoolRTTIProperty"}){uint32_t h=0x811c9dc5;for(const char*c=n;*c;c++){h^=(uint8_t)*c;h*=0x01000193;}char* node=vault+0xD180+8+0x50*k;*(void**)(node+0x10)=storage[k];*(uint32_t*)(node+0x48)=h;k++;}
    HMODULE m=LoadLibraryW(dll); if(!m){printf("load failed %lu\n",GetLastError());return 1;}
    char info[0x80]{}; ((void(*)(void*))GetProcAddress(m,"Query"))(info); printf("api %u, name %ls, author %ls, runtime %u.%u.%u.%u\n",((uint32_t(*)())GetProcAddress(m,"Supports"))(),*(wchar_t**)(info+16),*(wchar_t**)(info+24),*(uint16_t*)(info+48),*(uint16_t*)(info+50),*(uint16_t*)(info+52),*(uint16_t*)(info+54));
    void* hooking[2]={(void*)&attach,(void*)&detach}; void* sdk[5]={0,0,hooking,0,0};
    bool ok=((bool(*)(HMODULE,uint8_t,void*))GetProcAddress(m,"Main"))(m,0,sdk); printf("Main %d, callbacks %zu\n",ok,cbs.size());
    for(auto&c:cbs){void** h=*(void***)(c.data()+0x40);((void(*)(void*))h[0])(c.data());}
    if(!registered){puts("not registered");return 2;} char* f=(char*)registered; uint32_t idx=*(uint32_t*)(f+0xF0); printf("function %s, index %u (expected 260), native %d static %d, vtable %d\n",names[*(uint64_t*)(f+8)].c_str(),idx,*(uint32_t*)(f+0xA8)&1,(*(uint32_t*)(f+0xA8)>>1)&1,*(void**)f==fnVtbl);
    for(auto&s:calls)printf("  %s\n",s.c_str()); printf("handler present %d, unknown addresses used: %zu\n",globals[idx]!=0,unknown.size()); for(auto u:unknown)printf("  %u\n",u);
    return 0;}
