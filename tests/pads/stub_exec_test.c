// The GameInput stub of src/pads.cpp (kStub, 0.13.1), run for real on x64 Linux (gcc, ms_abi): masking, the combo
// guard (gkeep / orBits / orUntil, only while gUntil: #258), the menu keep, the zeroing. Keep the bytes in step with kStub.
//   gcc -O1 -o stub_exec_test stub_exec_test.c && ./stub_exec_test
unsigned char code[]={86,83,72,131,236,40,72,137,214,73,186,0,0,0,0,0,0,0,0,65,255,18,137,195,132,219,116,3,72,133,246,15,132,131,0,0,0,73,186,0,0,0,0,0,0,0,0,65,255,82,16,73,186,0,0,0,0,0,0,0,0,73,59,66,8,115,7,69,139,90,24,68,33,30,73,59,66,80,115,20,69,139,90,64,68,33,30,73,59,66,72,115,7,69,139,90,68,68,9,30,73,59,66,32,115,32,243,15,16,70,4,243,65,15,95,66,40,243,15,17,70,4,243,15,16,70,8,243,65,15,95,66,44,243,15,17,70,8,73,59,66,48,115,11,69,49,219,76,137,94,4,76,137,94,12,73,59,66,56,115,7,69,49,219,76,137,94,20,137,216,72,131,196,40,91,94,195};
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
typedef struct { uint32_t buttons; float lt, rt, lx, ly, rx, ry; } St;
typedef struct { void* orig; volatile uint64_t until; void* now; uint32_t keep, magic; volatile uint64_t injUntil; float injLT, injRT;
  volatile uint64_t zeroUntil, zeroRUntil; volatile uint32_t gkeep, orBits; volatile uint64_t orUntil, gUntil; } D;
static uint64_t T = 1000; static uint32_t RAW = 0;
__attribute__((ms_abi)) static int orig(void* self, St* o) { (void)self; if (!o) return 1; o->buttons = RAW; o->lt = 0.5f; o->rt = 0.25f; o->lx = 0.3f; return 1; }
__attribute__((ms_abi)) static uint64_t nowf(void) { return T; }
typedef __attribute__((ms_abi)) int (*Fn)(void*, St*);
int main(void) { setvbuf(stdout,0,_IONBF,0);
  D d; memset(&d, 0, sizeof d); d.orig = (void*)orig; d.now = (void*)nowf; d.keep = ~0u; d.gkeep = ~0u;
  unsigned char* m = mmap(0, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
  memcpy(m, code, sizeof code); void* dp = &d; memcpy(m+11,&dp,8); memcpy(m+39,&dp,8); memcpy(m+53,&dp,8);
  Fn f = (Fn)m; St s; int fails = 0;
#define CHK(c, msg) do { if (!(c)) { printf("FAIL %s (buttons %x)\n", msg, s.buttons); ++fails; } else printf("ok   %s\n", msg); } while (0)
  RAW = 0x800 | 0x4; memset(&s,0,sizeof s); CHK(f(0,&s) == 1 && s.buttons == 0x804 && s.lt == 0.5f, "pass-through");
  d.gkeep = ~0x900u; f(0,&s); CHK(s.buttons == 0x804, "gkeep without gUntil: nothing kept (the guard is off)");
  d.gUntil = 1250; f(0,&s); CHK(s.buttons == 0x4, "RB and Left kept (gkeep, while gUntil)");
  d.orBits = 0x800; d.orUntil = 1500; f(0,&s); CHK(s.buttons == 0x804, "RB handed on while orUntil");
  RAW = 0; f(0,&s); CHK(s.buttons == 0x800, "a replayed tap after the real release");
  T = 1600; d.gUntil = 1850; f(0,&s); CHK(s.buttons == 0, "replay lapses");
  RAW = 0x900; f(0,&s); CHK(s.buttons == 0, "RB and Left held, Kerosene still guarding: kept");
  T = 1850; f(0,&s); CHK(s.buttons == 0x900, "Kerosene's frames stopped (the pause menu): the guard lets go by itself (#258)");
  d.orBits = 0x800; d.orUntil = 3000; RAW = 0; f(0,&s); CHK(s.buttons == 0, "and a stale hand-on lapses with it");
  d.orUntil = 0; d.gUntil = 0; T = 1600;
  RAW = 0x104 | 0x10; d.until = 2000; d.keep = ~0x3CCu; f(0,&s); CHK(s.buttons == 0x10, "menu keep (A, Left out), then gkeep: X stays");
  d.zeroUntil = 2000; f(0,&s); CHK(s.lt == 0 && s.lx == 0, "zero triggers / left stick still");
  CHK(f(0,0) == 1, "null out pointer: just the original's result");
  printf("%d failed\n", fails); return fails;
}
