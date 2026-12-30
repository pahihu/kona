/* memory management */

#if defined(__linux__)
#define _GNU_SOURCE 1
#endif

#include "incs.h"
#include "reactive.h"
#include <stdint.h>

#include "k.h"
#include "kc.h"
#include "km.h"


//Notes on memory manager: seems like atoms (and small lists?) are not released
//by K4 (see Skelton's remark: only contiguous arrays greater than 32MB are
//returned to OS). Also: " Why do you think it is memory fragmentation? The
//allocator in kdb+ is designed specifically to avoid that by using fixed size
//buckets."
//
//Setting the minimum pool lane size to the width of a cache line can be a good idea
//This increases the number of bytes in order to improve cache performance
//See: https://github.com/ruby/ruby/pull/495
//As of 2014.01.04 cache line size is often 64 bytes (or 2^6 giving KP_MIN==6)
//There doesn't appear to be a programmatic/compiler way to determine this
//Linux: cat /proc/cpuinfo | grep cache_alignment
//OSX: sysctl -a | grep cache
//Simple tests on Kona confirmed 6 is an improvement over 5
// KP_MIN  //2^x, must be at least ceil(lg(sizeof(V)))
#define KP_MAPPED 255 // reserved lane: file-backed object, never pooled
#define KP_MAX 26 //2^x, 26->64MB  //TODO: base on available memory at startup (fixed percent? is 64M/2G a good percent?)
Z V KP[KP_MAX+1]; //KPOOL
I PG; //pagesize:  size_t page_size = (size_t) sysconf (_SC_PAGESIZE);
F mUsed=0.0, mAlloc=0.0, mMap=0.0, mMax=0.0;
// A block belongs to the free list of the thread that releases it, not to
// its allocating thread. Live worker results can therefore outlive a worker.
I parallelAlloc=0;
Z pthread_mutex_t parallelMemory=PTHREAD_MUTEX_INITIALIZER;
Z KONA_TLS I parallelMemoryDepth=0, poolWorker=0;
Z KONA_TLS V workerKP[KP_MAX+1];
Z KONA_TLS I workerFree[KP_MAX+1];
// Retain only raw free blocks, not K objects, across persistent jobs.
// At most 256 KiB in each eligible size class (3.5 MiB total at KP_MIN=5).
#define WORKER_CACHE_BYTES (256*1024)
Z KONA_TLS F workerUsed,workerAlloc,workerMap,workerPeak;
Z F batchBase,batchPeak;

Z void poolLock(void){
  if(!parallelMemoryDepth++)pthread_mutex_lock(&parallelMemory);
}
Z void poolUnlock(void){
  if(!--parallelMemoryDepth)pthread_mutex_unlock(&parallelMemory);
}
// DEBUG's global allocation tracker and address bounds still need the old
// recursive gate. Release builds only lock for refill, merge and mappings.
#ifdef DEBUG
Z void parallelMemEnter(void){if(parallelAlloc)poolLock();}
Z void parallelMemLeave(void){if(parallelAlloc)poolUnlock();}
#else
#define parallelMemEnter() ((void)0)
#define parallelMemLeave() ((void)0)
#endif
Z V *currentPool(void){R parallelAlloc&&poolWorker?workerKP:KP;}
Z void memAccount(F used,F allocated,F mapped){
  if(parallelAlloc&&poolWorker){
    workerUsed+=used;workerAlloc+=allocated;workerMap+=mapped;
    if(workerUsed>workerPeak)workerPeak=workerUsed;
  }else{
    mUsed+=used;mAlloc+=allocated;mMap+=mapped;
    if(mUsed>mMax)mMax=mUsed;
  }
}
void parallelPoolBegin(void){
  batchBase=mUsed;batchPeak=0;parallelAlloc=1;
}
void parallelPoolEnter(void){
  poolWorker=1;workerUsed=workerAlloc=workerMap=workerPeak=0;
}
// Detach excess blocks from the private lists before taking the central
// lock. With a warm bounded cache, no free-list traversal or refill is
// necessary for the steady-state job.
Z void workerPoolMerge(I retain,I account){
  V heads[KP_MAX+1]={0},tails[KP_MAX+1]={0};
  DO(KP_MAX+1,
    I keep=retain?(WORKER_CACHE_BYTES>>i):0;
    if(workerFree[i]<=keep)continue;
    V *slot=workerKP+i;
    DO2(keep,slot=(V*)*slot;)
    V p=*slot;*slot=0;heads[i]=p;workerFree[i]=keep;
    if(p){while(*(V*)p)p=*(V*)p;tails[i]=p;})
  poolLock();
  DO(KP_MAX+1,if(tails[i]){*(V*)tails[i]=KP[i];KP[i]=heads[i];})
  if(account){mUsed+=workerUsed;mAlloc+=workerAlloc;mMap+=workerMap;batchPeak+=workerPeak;}
  poolUnlock();
}
void parallelPoolLeave(void){workerPoolMerge(0,1);poolWorker=0;}
void parallelPoolLeaveCached(void){workerPoolMerge(1,1);poolWorker=0;}
// Called on the retiring persistent thread, after all job accounting was
// merged. The parent joins this thread before using the central pool.
void parallelPoolRetire(void){workerPoolMerge(0,0);}
void parallelPoolEnd(void){
  // Exact live/reserved/mapped totals after join. Peak is an upper bound
  // (workers' individual peaks need not occur at the same instant).
  if(batchBase+batchPeak>mMax)mMax=batchBase+batchPeak;
  parallelAlloc=0;
}

// #define GMALLOC

#ifdef DEBUG
// #define MEMDEBUG
// #define CICD
V mMinM=(V)-1;
V mMaxM=(V) 0;
I mMaxL=0;
#define TRAPP {fflush(stdout);*(volatile I*)0=1;}
#else
#define TRAPP
#endif

#ifdef CICD
#define CDBG(x)	KDBG(x)
#else
#define CDBG(x)
#endif

#ifdef MEMDEBUG
#define MEMDBG(x) x
#else
#define MEMDBG(x)
#endif

#if UINTPTR_MAX >= 0xffffffffffffffff //64 bit
#define MAX_OBJECT_LENGTH (((unsigned long long)1) << 45) //for catching obviously incorrect allocations
#else 
#define MAX_OBJECT_LENGTH (II - 1) //for catching obviously incorrect allocations
#endif
Z I kexpander(K *p,I n);
Z K kapn_(K *a,V v,I n);
Z V amem(I k,I r);
V kalloc(I k,I*r);
Z V unpool(I r);

V alloc(size_t sz) {
  V r=malloc(sz);if(!r){fputs("out of memory\n",stderr);exit(1);}
  R r; }

#ifdef __Kona32__
size_t MagicP=((size_t)0xDEADBEEF); // XXX when MagicP is 0 then only 6 failures
size_t FreeP =((size_t)0x8BADF00D);
#else
size_t MagicP=((size_t)0xDEADBEEFCAFEBABE);
size_t FreeP =((size_t)0x8BADF00D8BADF00D);
#endif
//                       1234567890
//	0	O
//	1	I L
//	2	Z
//	3	B
//	4	H
//	5	S
//	6	G
//	7	T
//	8	ATE
//	9	G

#ifdef DEBUG
#define CMR(p) if((p)&&((p)<mMinM||(p)>=mMaxM))TRAPP
Z void CKP(){
  if(PG&4095)TRAPP;
  V *pool=currentPool();
  DO(KP_MIN,if(pool[i])TRAPP)
  DO(KP_MAX+1,CMR(pool[i]))
}
K ReadK(K x,S f,I ln) {
  if(FreeP==(size_t)x)O("\n%s:%lld reading garbage",f,ln);
  R x;
}
K CheckK(K x)
{
  // O("CheckK: %p\n",x);
  U(x);
  if(FreeP==(size_t)x)R x;
  if(x->_c<256)TRAPP; // refcnt mismatch
  if(rc(x)<0)TRAPP; // negative refcnt
  if(isMappedK(x))R x; // file-backed objects have no allocator trailer
  if(glsz(x)>mMaxL)TRAPP; // lane size greater than max lane size
  size_t m;I k=sz(xt,xn);memcpy(&m,(V)x+k,sizeof(size_t));
  if(m!=MagicP)TRAPP; // MagicP mismatch
  if(!xt || 5==xt)DO(xn,CheckK(x->k[i])); // recurse on list/dict
  R x;
}
#ifdef MEMDEBUG
Z void UnmarkK(K x)
{
  I k=sz(xt,xn);
  memset((V)x+k,0,sizeof(size_t));
}
Z void MarkK(K x)
{
  I k=sz(xt,xn);
  memcpy((V)x+k,&MagicP,sizeof(size_t));
}
#endif
#else
#define CKP(x)
#define CMR(p)
#endif

I OOM_CD(I g, ...) //out-of-memory count-decrement 
{ va_list a; V v,o=(V)-1;
  va_start(a,g);while(o!=(v=va_arg(a,V)))if(!v)g=1; va_end(a);
  P(!g,1)//OK
  va_start(a,g);while(o!=(v=va_arg(a,V)))cd(v); va_end(a);
  R 0;
}
// Publishing is a parent-only operation. A shared object's last release
// belongs exclusively to the thread observing the zero count. No access
// to the header is allowed after a nonfinal release.
void shareK(K x){
  if(x && xt!=6)x->_c|=K_SHARED_REF;
}
#if __GCC_ATOMIC_LLONG_LOCK_FREE != 2
I kRefWord(K x){
  if(!parallelAlloc)R x->_c;
  poolLock();I c=x->_c;poolUnlock();R c;
}
#endif
Z I changeRef(K x,I delta){
  if(!parallelAlloc)R x->_c+=delta;
#if __GCC_ATOMIC_LLONG_LOCK_FREE == 2
  I c=__atomic_load_n(&x->_c,__ATOMIC_RELAXED);
  if(c&K_SHARED_REF)R __atomic_add_fetch(&x->_c,delta,delta<0?__ATOMIC_ACQ_REL:__ATOMIC_RELAXED);
  R x->_c=c+delta; // private object: no other thread can access it
#else
  // Targets without lock-free 64-bit atomics use the existing recursive
  // pool lock. No libatomic dependency or torn encoded counter.
  poolLock();I c=x->_c+=delta;poolUnlock();R c;
#endif
}
// Reserve one owning reference per future worker for an already
// published value, before atomic reference updates become necessary.
// Do not use this for mutable objects or once a batch is running.
I shareKRetain(K x,I n){
  if(!x || xt==6)R 1;
  if(parallelAlloc || !kReadOnly(x) || n<0 || n>((K_SHARED_REF-1)>>8)-rc(x))R 0;
  changeRef(x,n*256);R 1;
}
Z K ic(K x){changeRef(x,256);R x;}
Z I dc(K x){R changeRef(x,-256);}
I glsz(K x){R 255&kRefWord(x);}
Z K slsz(K x,I r){x->_c&=~(uI)255;x->_c|=r;MEMDBG(if(r>mMaxL)mMaxL=r;)R x;}
// One private view can back several vectors. Hold one reference for
// the reader and one for each mapped K object, independently of ci()/cd().
struct KMapping { V base; I length,refs; KMapping *next; };
Z KMapping *mappings;
I isMappedK(K x){R x && KP_MAPPED==glsz(x);}
KMapping *newKMapping(V base,I length)
{
  KMapping *m=malloc(sizeof(*m)); if(!m){ME;R 0;}
  m->base=base; m->length=length; m->refs=1;
  if(parallelAlloc)poolLock();
  m->next=mappings; mappings=m;
  memAccount(length,0,length);
  if(parallelAlloc)poolUnlock();
  R m;
}
Z I releaseKMappingInner(KMapping *m)
{
  if(--m->refs)R 0;
  KMapping **p=&mappings; while(*p!=m)p=&(*p)->next;
  *p=m->next;
  I r=munmap(m->base,m->length);
  memAccount(-m->length,0,-m->length);
  free(m);
  R r;
}
I releaseKMapping(KMapping *m){
  if(parallelAlloc)poolLock();
  I r=releaseKMappingInner(m);
  if(parallelAlloc)poolUnlock();
  R r;
}
K mappedK(KMapping *m,K x)
{
  if(parallelAlloc)poolLock();
  x->_c=256|KP_MAPPED; m->refs++;
  // String appends overwrite the on-disk terminator. Keep this view's
  // terminator private too (it may be on a different page than the header).
  if(-3==xt)((volatile C*)kC(x))[xn]=0;
#ifdef DEBUG
  if(kreci<NKREC){krec[kreci]=x;krecLN[kreci]=__LINE__;krecF[kreci++]=__FILE__;}
#endif
  if(parallelAlloc)poolUnlock();
  R x;
}
Z I releaseMappedK(K x)
{
  uintptr_t a=(uintptr_t)x;I r=-1;
  if(parallelAlloc)poolLock();
  for(KMapping *m=mappings;m;m=m->next)
    if(a>=(uintptr_t)m->base && a-(uintptr_t)m->base<(uI)m->length){
      r=releaseKMappingInner(m);break;
    }
  if(parallelAlloc)poolUnlock();
  R r;
}
Z I mCDL=0;
Z void H(I n){O("\n");DO(2*n,O(" "))}
#define STAT(x)
//Arthur says he doesn't use malloc or free. Andrei Moutchkine claims smallest unit is vm page (his truss says no malloc + add pages one at a time).
//Arthur not using malloc is probably true. No strdup & related functions in binary's strings. Note: Skelton references "different allocator" not in \w report
//This source would be improved by getting ridding of remaing malloc/calloc/realloc
#ifdef DEBUG
Z K cdInner(K *pX,S f,I ln){K x=*pX;
#else
Z K cdInner(K x){
#endif
  CKP();
  #ifdef DEBUG
  if(x && rc(x) <=0 ) { er(Tried to cd() already freed item) dd(tests) 
    // dd((L)x) dd(rc(x)) dd(x->t) dd(x->n) show(x);
    fprintf(stderr,"x=%p\n",x);
    fprintf(stderr,"x->c=%lld\n",rc(x));
    fprintf(stderr,"x->t=%lld\n",xt);
    fprintf(stderr,"x->n=%lld\n",xn);
    R x;
  }
  #endif 

  P(!x,0)
  P(6==xt,0)
  MEMDBG(CheckK(x);)
  I remaining=dc(x);
  CDBG(H(mCDL);O("%s:%lld cd(%lld,%p,%lld)",f,ln,xt,x,rc(x));)

  if((remaining&~K_SHARED_REF)>255) R x;
  if(reactiveRecordCount && !workerContext && xt==0 && xn==3)reactiveForget(x);

  SW(xt)
  {
    CSR(5,)
    CS(0, 
      CDBG(mCDL++;H(mCDL-1);O("--- BEGIN CD %p ---",x);)
      STAT(trst()); DO(xn, cd(x->k[xn-i-1])); STAT(elapsed("cd"))
      CDBG(--mCDL;H(mCDL);O("--- END CD %p ---",x);)
      ) //repool in reverse, attempt to maintain order
  }

  #ifdef DEBUG
  DO(kreci, if(x==krec[i]){krec[i]=0; break; })
  #endif 

  SW(xt)
  {
    CS(7, 
      CDBG(mCDL++;H(mCDL-1);O("--- BEGIN CD %p ---",x);)
      DO(-2+TYPE_SEVEN_SIZE,cd(((V*)x->k)[2+i]))
      CDBG(--mCDL;H(mCDL);O("--- END CD %p ---",x);)
      ) //-4 special trick: don't recurse on V members. assumes sizeof S==K==V.  (don't free CONTeXT or DEPTH)
  }

  #ifdef DEBUG
  if(0)R 0; //for viewing K that have been over-freed
  #endif
  I r=glsz(x);
  if(KP_MAPPED==r){if(releaseMappedK(x))R UE;}
  else if(r>KP_MAX){
    I k=sz(xt,xn);
    I res=munmap(x,k); if(res)R UE;
    memAccount(-k,-k,0);
    CKP();
  }
  else repool(x,r);
  MEMDBG(*pX = FreeP;) // clear if reached 0
  R 0;
}

#ifdef DEBUG
K _cdg(K *pX,S f,I ln)
{parallelMemEnter();K z=cdInner(pX,f,ln);parallelMemLeave();R z;}
#else
K cd(K x)
{parallelMemEnter();K z=cdInner(x);parallelMemLeave();R z;}
#endif
#ifdef DEBUG
Z K ciInner(K x,S f,I ln)
#else
Z K ciInner(K x)
#endif
{
  CKP();

  P(!x,0)
  P(6==xt,x)
  MEMDBG(CheckK(x);)
  ic(x);
  CDBG(O("\n%s:%lld ci(%lld,%p,%lld)",f,ln,xt,x,rc(x));)

  #if 0
  SW(xt)
  {
    CSR(5,)
    CS(0, DO(xn, ci(kK(x)[i])))
  }
  #endif

  R x;
}

#ifdef DEBUG
K _cig(K x,S f,I ln)
{parallelMemEnter();K z=ciInner(x,f,ln);parallelMemLeave();R z;}
#else
K ci(K x)
{parallelMemEnter();K z=ciInner(x);parallelMemLeave();R z;}
#endif

I bp(I t) {if(-5==t)R sizeof(I);SW(ABS(t)){CSR(1, R sizeof(I)) CSR(2, R sizeof(F)) CSR(3, R sizeof(C)) CD: R sizeof(V); } } //Default 0/+-4/5/6/7  (assumes sizeof(K)==sizeof(S)==...)
I sz(I t,I n){R 3*sizeof(I)+(7==t?TYPE_SEVEN_SIZE:n)*bp(t)+(3==ABS(t));} //not recursive. assert sz() > 0:  Everything gets valid block for simplified munmap/(free)

Z I nearPG(I i){ I k=((size_t)i)&(PG-1);R k?i+PG-k:i;}//up 0,8,...,8,16,16,...

//This is an untested idea for avoiding all that goes on in backing out of memory allocations when an error occurs inside a function before everything is done:
//If you control the memory allocator one possibility is to work in "claimed" (sbreak) but "free" space and build the K data structure there.
//Doing ci() or something similar on it marks the space "used". on error you do nothing and the space remains "free" (mutex)

//Keyword "backingstore" in old k mailing list archives - extra KSWAP beyond regular swap space

#ifdef DEBUG
Z K newKInner(I t, I n,S f,I ln)
#else
Z K newKInner(I t, I n)
#endif
{ 
  K z;
  CKP();
  if(n>0 && n>MAX_OBJECT_LENGTH)R ME;//coarse (ignores bytes per type). but sz can overflow
  I k=sz(t,n),r;
  MEMDBG(k+=sizeof(size_t);)
  U(z=kalloc(k,&r))
  //^^ relies on MAP_ANON being zero-filled for 0==t || 5==t (cd() the half-complete), 3==ABS(t) kC(z)[n]=0 (+-3 types emulate c-string)
  ic(slsz(z,r)); z->t=t; z->n=n;
  #ifdef DEBUG
  if(kreci<NKREC){krec[kreci]=z;krecLN[kreci]=ln;krecF[kreci++]=f;};
  CDBG(O("\n%s:%lld newK=%p [%lld,%lld,%lld]",f,ln,z,z->t,z->n,rc(z));)
  #endif
  MEMDBG(MarkK(z);)
  R z;
}

#ifdef DEBUG
K _newK(I t,I n,S f,I ln)
{parallelMemEnter();K z=newKInner(t,n,f,ln);parallelMemLeave();R z;}
#else
K newK(I t,I n)
{parallelMemEnter();K z=newKInner(t,n);parallelMemLeave();R z;}
#endif

#ifdef GMALLOC
Z V ma(I k)
{
  V a=malloc(k);
  R memset(a,0,k);
}
Z V UNPOOL(I lane){ R ma(1<<lane);}
#else
#define UNPOOL(x) unpool(x)
#endif

Z V kallocI(I k,I r)
{
  CKP();
#ifdef GMALLOC
  R ma(k);
#else
  if(r>KP_MAX)R amem(k,r);// allocate for objects of sz > 2^KP_MAX
  R unpool(r);
#endif
}

V kalloc(I k,I*r) //bytes. assumes k>0
{
  parallelMemEnter();
  CKP();
  *r=lsz(k);V z=kallocI(k,*r);parallelMemLeave();R z;
}

Z V amem(I k,I r) {
  K z;I kpg=k<PG?PG:k;
  if(MAP_FAILED==(z=mmap(0,k,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0)))R ME;
  memAccount(r>KP_MAX?k:0,kpg,0);
#ifdef DEBUG
  if((V)z<mMinM)mMinM=z;
  if((V)z+kpg>mMaxM)mMaxM=z+kpg;
#endif
  CKP();
  R z;
}

Z V unpool(I r)
{
  V*z;
  CKP();
  V*L=currentPool()+r;
  CMR(*L);
  I k= ((I)1)<<r;
  if(!*L && parallelAlloc && poolWorker){
    // Reuse a bounded batch of central free blocks before mapping more.
    // Large lanes transfer one block at a time.
    I count=MAX(1,MIN(32,PG/k));
    poolLock();
    while(count-- && KP[r]){
      V p=KP[r];KP[r]=*(V*)p;*(V*)p=*L;*L=p;workerFree[r]++;
    }
    poolUnlock();
  }
  if(!*L)
  {
    U(z=amem(k,r))
    if(k<PG)
    { 
      V y=z;
      while(y<(V)z+PG+-k){
        *(V*)y=y+k;
        CMR(y+k);
        y+=k;}
    }//Low lanes subdivide pages. no divide op
    CKP();
    *L=z;
    if(parallelAlloc&&poolWorker)workerFree[r]+=MAX(1,PG/k);
    CKP();
  }
  CKP();
  z=*L;*L=*z;*z=0;
  if(parallelAlloc&&poolWorker)workerFree[r]--;
  CKP();
  memAccount(k,0,0);
  R z;
}

I cl2(I v) //optimized 64-bit ceil(log_2(I)) 
{
    if(!v)R -1;// no bits set
    I e = 0;
    if(v & (v - 1ULL))e=1; //round up if not a power of two
    #if UINTPTR_MAX >= 0xffffffffffffffff
      if(v & 0xFFFFFFFF00000000ULL){e+=32;v>>=32;} //64-bit or more only
    #endif
    if(v & 0x00000000FFFF0000ULL){e+=16;v>>=16;}
    //short CL2_LUT[1<<16]; DO(1<<16,if(i) CL2_LUT[i]=log2(i));
    //to use lookup table: e+=CL2_LUT[v] and comment out below. 
    if(v & 0x000000000000FF00ULL){e+=8; v>>=8; }
    if(v & 0x00000000000000F0ULL){e+=4; v>>=4; }
    if(v & 0x000000000000000CULL){e+=2; v>>=2; }
    if(v & 0x0000000000000002ULL){e+=1; v>>=1; }
    R e;
}

I lsz(I k){R k<=((I)1)<<KP_MIN?KP_MIN:cl2(k);} //pool lane from size. Ignore everywhere lanes < KP_MIN. MAX() was eliminated as an optimization
Z I repoolInner(V v,I r)//assert r < KP_MAX
{
#ifdef GMALLOC
  free(v); R 0;
#else
  I k=((I)1)<<r;
  CKP();
#ifdef DEBUG
  CMR(v);
  CMR(v+k);
#endif
  memset(v,0,k);
  CKP();
#ifdef DEBUG
  CMR(currentPool()[r]);
#endif
  V *pool=currentPool();
  *(V*)v=pool[r];
  CKP();
  pool[r]=v;
  if(parallelAlloc&&poolWorker)workerFree[r]++;
  CKP();
  memAccount(-k,0,0);
  R 0;
#endif
}
I repool(V v,I r){parallelMemEnter();I z=repoolInner(v,r);parallelMemLeave();R z;}
Z I kexpander(K*p,I n) //expand only.
{
  // File views and published objects cannot be expanded in place. Copy
  // to a private heap object; the caller retains the old reference until
  // after consuming append data (which may point into the old object).
  if(isMappedK(*p) || kReadOnly(*p)){
    K a=*p; I r;
    P(n<a->n||n>(II-3*(I)sizeof(I)-1)/bp(a->t),0)
    I d=sz(a->t,n);
    MEMDBG(d+=sizeof(size_t);)
    P((uI)d>SIZE_MAX,0)
    K x=kalloc(d,&r); U(x)
    // Never memcpy the atomic refcount word from a published object.
    x->t=a->t;x->n=a->n;
    memcpy(x->k,a->k,sz(a->t,a->n)-3*sizeof(I));
    x->_c=256;slsz(x,r);
    if(a->t==0 || a->t==5)DO(a->n,ci(kK(x)[i]))
    MEMDBG(MarkK(x);)
    *p=x; R 1;
  }
#ifdef GMALLOC
  K a=*p;
  I c=sz(a->t,a->n),d=sz(a->t,n);
  V v=ma(d);
  memcpy(v,a,c);
  free(a);
  *p = v; slsz(*p,lsz(d));
  R 1;
#else
  CKP();
  K a=*p;I r = glsz(a);
  if(r>KP_MAX) //Large anonymous mmapped structure - (simulate mremap)
  {
    I d=sz(a->t,n);
    MEMDBG(d+=sizeof(size_t);)
    if(d<=(1<<r))R 1;
#if 0
    V v;I c=sz(a->t,a->n),d=sz(a->t,n),e=nearPG(c),f=d-e;
    if(f<=0) R 1;
#if defined(__linux__)
    V*w=mremap(a,c,d,MREMAP_MAYMOVE);
    if(MAP_FAILED!=w) {
      mAlloc+=d-c;mUsed+=d-c;if(mUsed>mMax)mMax=mUsed; *p=(K)w;R 1;}
#else  
    F m=f/(F)PG; I n=m, g=1; if(m>n) n++;
    DO(n, if(-1==msync((V)a+e+PG*i,1,MS_ASYNC)) {if(errno!=ENOMEM) {g=0; break;}}
          else {g=0; break;})
    if(g) if(MAP_FAILED!=mmap((V)a+e,f,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON|MAP_FIXED,-1,0)){mAlloc+=f;mUsed+=f;if(mUsed>mMax)mMax=mUsed;R 1;}  //Add pages to end
#endif
#endif
    r=lsz(d); V v;U(v=amem(1<<r,r)) // double mem
    I c=sz(a->t,a->n);
    memcpy(v,a,c); *p=v; slsz(*p,r);
    CKP();
    I res=munmap(a,c); 
    if(res) { show(kerr("munmap")); R 0; }
    CKP();
    memAccount(-c,-c,0);
    R 1; //Couldn't add pages, copy to new space
  }
  I d=sz(a->t,n);
  MEMDBG(d+=sizeof(size_t);)
  //Standard pool object
  if(d<=(1<<r))R 1;
  I s=lsz(d);
  K x=kallocI(1<<s,s); U(x) // double mem
  I c=sz(a->t,a->n);
  memcpy(x,a,c);
  CKP();
  *p=x; slsz(*p,s);
  repool(a,r);
  R 1;
#endif
}

Z K kap1_(K *a,V v)//at<=0
{
  K k=*a,old=(isMappedK(k)||kReadOnly(k))?k:0;
  I t=k->t,m=k->n,p=m+1;
  MEMDBG(CheckK(k);)
  if(!kexpander(&k,p))R 0;
  if(k!=*a)
  {
    #ifdef DEBUG
    if(!old)DO(kreci, if(*a==krec[i]){krec[i]=0; break; })
    if(kreci<NKREC){krec[kreci]=k;krecLN[kreci]=__LINE__;krecF[kreci++]=__FILE__;}
    #endif
    *a=k;
  }
  MEMDBG(UnmarkK(k);)
  k->n=p;
  MEMDBG(MarkK(k);)
  SW(-t)
  {
    CS(0, kK(k)[m]=ci(((K*)v)[0]));
    CS(1, kI(k)[m]=*(I*)v);
    CS(2, kF(k)[m]=*(F*)v);
    CS(3, kC(k)[m]=*(C*)v;kC(k)[p]=0);
    CS(4, kS(k)[m]=*(S*)v)
    CD:   R 0;
  }
  if(old)cd(old);
  CKP();
  R k;
}

Z K kapn_(K *a,V v,I n)
{
  if(!a||!n)R 0;
  K k=*a,old=(isMappedK(k)||kReadOnly(k))?k:0;
  MEMDBG(CheckK(k);)
  I t=k->t,m=k->n,p=m+n;
  if(6==t)
  {
    K z=newK(0,p);U(z)
    K *zv=kK(z);
    *zv++=_n(); DO(n, zv[i]=_n());
    CKP();
    cd(k);
    *a=z;
    R z;
  }
  if(!kexpander(&k,p))R 0;
  if(k!=*a)
  {
    #ifdef DEBUG
    if(!old)DO(kreci, if(*a==krec[i]){krec[i]=0; break; })
    if(kreci<NKREC){krec[kreci]=k;krecLN[kreci]=__LINE__;krecF[kreci++]=__FILE__;}
    #endif
    *a=k;
  }
  MEMDBG(UnmarkK(k);)
  k->n=p;
  MEMDBG(MarkK(k);)
  CKP();
  SW(ABS(t))
  {
    CSR(0,) CS(5, DO(n, kK(k)[i+m]=ci(((K*)v)[i])));
    CS(1, memcpy(kI(k)+m,v,n*sizeof(I)));
    CS(2, memcpy(kF(k)+m,v,n*sizeof(F)));
    CS(3, memcpy(kC(k)+m,v,n); kC(k)[p]=0);
    CS(4, memcpy(kS(k)+m,v,n*sizeof(S)))
    CD:   R 0;
  }
  CKP();
  if(t>0&&t<5&&p>1)k->t*=-1;
  if(old)cd(old);
  R *a;
}

extern K kapn(K *a,V v,I n){
  parallelMemEnter();
  MEMDBG(CheckK(*a);)
  K r=kapn_(a,v,n);
  MEMDBG(CheckK(r);)
  parallelMemLeave();R r;}

extern K kap(K*a,V v){ 
  if(!a)R 0;
  parallelMemEnter();
  MEMDBG(CheckK(*a);)
  K r=(0<(*a)->t)?kapn_(a,v,1):kap1_(a,v); 
  MEMDBG(CheckK(r);)
  parallelMemLeave();R r;}
//extern K kap(K*a,V v){R kapn_(a,v,1);}

I lszPDA,lszNode;
N newN(){parallelMemEnter();N z=UNPOOL(lszNode);parallelMemLeave();R z;}
PDA newPDA(){parallelMemEnter();PDA p=UNPOOL(lszPDA);parallelMemLeave();U(p) p->c=alloc(1); if(!p->c){ME;R 0;} R p;}
I push(PDA p, C c){R appender(&p->c,&p->n,&c,1);} 
C    peek(PDA p){I n=p->n; R n?p->c[n-1]:0;}
C     pop(PDA p){R p->n>0?p->c[--(p->n)]:0;}
C  bottom(PDA p){R p->n>0?p->c[0]:0;}
void pdafree(PDA p){free(p->c); repool(p,lszPDA);}

#ifdef DEBUG
K _Ki(I x,S f,I ln){K z=_newK(1,1,f,ln);*kI(z)=x;R z;}
K _Kf(F x,S f,I ln){K z=_newK(2,1,f,ln);*kF(z)=x;R z;}
K _Kc(C x,S f,I ln){K z=_newK(3,1,f,ln);*kC(z)=x;R z;}
K _Ks(S x,S f,I ln){U(x) K z=_newK(4,1,f,ln);*kS(z)=x;R z;}//KDB+ >= 2.4 tries interning [sp()]  by default when generating sym atoms 
K _Kd(    S f,I ln){R   _newK(5,0,f,ln);}
K _Kn(    S f,I ln){R   _newK(6,1,f,ln);}//Should n instead be 0? (Won't affect #:) in k3.2 yes  //In K3.2 _n->n is overridden for error messages. 
K _Kv(    S f,I ln){K z=_newK(7,TYPE_SEVEN_SIZE,f,ln);U(z) z->n=1;kV(z)[CONTeXT]=d_; M(z,kV(z)[PARAMS]=Kd(),kV(z)[LOCALS]=Kd()) R z;} //z->n == 0-wd 1-wordfunc 2-cfunc 3-charfunc 4-:[] 5-if[] 6-while[] 7-do[]
#else
K Ki(I x){K z=newK(1,1);*kI(z)=x;R z;}
K Kf(F x){K z=newK(2,1);*kF(z)=x;R z;}
K Kc(C x){K z=newK(3,1);*kC(z)=x;R z;}
K Ks(S x){U(x) K z=newK(4,1);*kS(z)=x;R z;}//KDB+ >= 2.4 tries interning [sp()]  by default when generating sym atoms 
K Kd(   ){R   newK(5,0);}
K Kn(   ){R   newK(6,1);}//Should n instead be 0? (Won't affect #:) in k3.2 yes  //In K3.2 _n->n is overridden for error messages. 
K Kv(   ){K z=newK(7,TYPE_SEVEN_SIZE);U(z) z->n=1;kV(z)[CONTeXT]=d_; M(z,kV(z)[PARAMS]=Kd(),kV(z)[LOCALS]=Kd()) R z;} //z->n == 0-wd 1-wordfunc 2-cfunc 3-charfunc 4-:[] 5-if[] 6-while[] 7-do[]
#endif

//Optimization: It's better if Kv() doesn't set PARAMS and LOCALS. Only charfuncs should set params

#ifdef DEBUG
K _newEntry(S s,S f,I ln){R _newE(s,_n(),f,ln);}//assumes s came from sp()
K _newE(S s, K k,S f,I ln) //oom
{
  K z=_newK(0,3,f,ln); U(z)
  kK(z)[0]=_Ks(s,f,ln); // be careful -- s must have come from sp()
  kK(z)[1]=k;
  kK(z)[2]=_n();
  M(z,kK(z)[0],kK(z)[2]) //May want to redesign this function (& newEntry) to ci(k==kK(z)[1])
  R z;
}
#else
K newEntry(S s){R newE(s,_n());}//assumes s came from sp()
K newE(S s, K k) //oom
{
  K z=newK(0,3); U(z)
  kK(z)[0]=Ks(s); // be careful -- s must have come from sp()
  kK(z)[1]=k;
  kK(z)[2]=_n();
  M(z,kK(z)[0],kK(z)[2]) //May want to redesign this function (& newEntry) to ci(k==kK(z)[1])
  R z;
}
#endif
I rp2(I v){v--;v|=v>>1;v|=v>>2;v|=v>>4;v|=v>>8;v|=v>>16;if(sizeof(V)>=8)v|=v>>32;v++;R MAX(1,v);}//round up to integer power of 2 (fails on upper 1/4 signed)

K mstat(){K ks=newK(-1,4);M(ks);I*s=kI(ks);if(parallelAlloc)poolLock();s[0]=mUsed+(poolWorker?workerUsed:0);s[1]=mAlloc+(poolWorker?workerAlloc:0);s[2]=mMap+(poolWorker?workerMap:0);s[3]=mMax;if(parallelAlloc)poolUnlock();R ks;}
