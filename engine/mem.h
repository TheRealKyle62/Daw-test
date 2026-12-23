// Small free-list allocator over WebAssembly linear memory.
#pragma once
#include "fmath.h"
extern "C" unsigned char __heap_base;
struct Hdr{ usize size; Hdr* next; usize pad[2]; };
static Hdr* freeList=0; static usize heapTop=0;
static void* xalloc(usize n){ // zeroed, 16-byte aligned
  n=(n+31)&~(usize)15; Hdr **p=&freeList,**best=0; for(;*p;p=&(*p)->next) if((*p)->size>=n&&(!best||(*p)->size<(*best)->size)) best=p;
  if(best&&(*best)->size<=n*2+64){ Hdr*h=*best; *best=h->next; memset(h+1,0,h->size); return h+1; }
  if(!heapTop) heapTop=((usize)&__heap_base+15)&~(usize)15;
  if(n>0x7fffff00u) __builtin_trap(); usize need=heapTop+sizeof(Hdr)+n, have=__builtin_wasm_memory_size(0)*65536ul;
  if(need>have){ usize pages=(need-have+65535)/65536; pages=pages<64?64:pages; if(__builtin_wasm_memory_grow(0,pages)==(usize)-1) __builtin_trap(); /* out of memory: stop with an error the host reports, never write through a null pointer */ }
  Hdr*h=(Hdr*)heapTop; heapTop=need; h->size=n; memset(h+1,0,n); return h+1; }
static void xfree(void*p){ if(!p)return; Hdr*h=(Hdr*)p-1; h->next=freeList; freeList=h; }
void* operator new(usize n){return xalloc(n);} void* operator new[](usize n){return xalloc(n);}
void operator delete(void*p)noexcept{xfree(p);} void operator delete[](void*p)noexcept{xfree(p);}
void operator delete(void*p,usize)noexcept{xfree(p);} void operator delete[](void*p,usize)noexcept{xfree(p);}
template<class T> INL T* arr(int n){return (T*)xalloc(sizeof(T)*(usize)n);}
