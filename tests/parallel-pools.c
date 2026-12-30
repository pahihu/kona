/* Standalone stress test linked against the optimized, unlocked allocator. */
#include "incs.h"
#include "k.h"
#include "kc.h"
#include "km.h"
#include "ks.h"
#include "vg.h"
#include "vc.h"
#include "parallel-pools.h"
extern I kinit(void);
int main(int argc,S *argv)
{
  kinit();
  I ok=testsParallelPools();
  printf("Release allocator and symbol concurrency stress: %s\n",ok?"PASS":"FAIL");
  return !ok;
}
