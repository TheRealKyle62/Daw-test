// Offline processing module: whole buffers in, whole buffers out. Runs in workers, never on the audio thread.
#include "time.h"
#include "pitch.h"
#include "restore.h"
#include "analyse.h"
extern "C" {
void* memcpy(void*d,const void*s,usize n){ asm volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.copy 0, 0"::"r"(d),"r"(s),"r"(n):"memory"); return d; }
void* memmove(void*d,const void*s,usize n){ asm volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.copy 0, 0"::"r"(d),"r"(s),"r"(n):"memory"); return d; }
void* memset(void*d,int c,usize n){ asm volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.fill 0"::"r"(d),"r"(c),"r"(n):"memory"); return d; }
}
EX(xmalloc) void* e_malloc(int n){return xalloc((usize)n);} EX(xmfree) void e_free(void*p){xfree(p);}
