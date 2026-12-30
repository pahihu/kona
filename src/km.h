I rp2(I v);
#ifdef DEBUG
K _newE(S s,K k,S f,I ln);
K _newEntry(S s,S f,I ln);
#define newE(s,k)   _newE(s,k,__FILE__,__LINE__)
#define newEntry(s) _newEntry(s,__FILE__,__LINE__)
#define DBG(x)	x
#define KDBG(x)	if(KONA_DEBUG){x;}
#else
K newE(S s,K k);
K newEntry(S s);
#define DBG(x)
#define KDBG(x)
#endif
#ifdef DEBUG
K _Kv(S f,I ln);
K _Kn(S f,I ln);
K _Kd(S f,I ln);
K _Ks(S x,S f,I ln);
K _Kc(C x,S f,I ln);
K _Kf(F x,S f,I ln);
K _Ki(I x,S f,I ln);
#define Kv()	_Kv(__FILE__,__LINE__)
#define Kn()	_Kn(__FILE__,__LINE__)
#define Kd()	_Kd(__FILE__,__LINE__)
#define Ks(x)	_Ks(x,__FILE__,__LINE__)
#define Kc(x)	_Kc(x,__FILE__,__LINE__)
#define Kf(x)	_Kf(x,__FILE__,__LINE__)
#define Ki(x)	_Ki(x,__FILE__,__LINE__)
#else
K Kv();
K Kn();
K Kd();
K Ks(S x);
K Kc(C x);
K Kf(F x);
K Ki(I x);
#endif
void pdafree(PDA p);
C bottom(PDA p);
C pop(PDA p);
C peek(PDA p);
I appender(S *s,I *n,S t,I k);
I push(PDA p,C c);
PDA newPDA();
N newN();
K kap(K *a,V v);
K kapn(K *a,V v,I n);
K _n();
extern F testtime;
#ifdef DEBUG
K _newK(I t,I n,S f,I ln);
#define newK(t,n) _newK(t,n,__FILE__,__LINE__)
#else
K newK(I t,I n);
#endif
I bp(I t);
#ifdef DEBUG
K _cig(K a,S f,I ln);
#define ci(x)	_cig(x,__FILE__,__LINE__)
#else
K ci(K a);
#endif
I repool(V v,I r);
I lsz(I k);
I glsz(K x);
I sz(I t,I n);
#if defined(DEBUG)
extern V krec[NKREC];
extern I krecLN[NKREC];
extern S krecF[NKREC];
extern I kreci;
#endif
K show(K a);
extern I tests;
#ifdef DEBUG
K _cdg(K *pA,S f,I ln);
#define cd(x)	_cdg((K*)&(x),__FILE__,__LINE__)
#else
K cd(K a);
#endif
I OOM_CD(I g, ...);
I cl2(I v);
// One high bit marks objects explicitly published as immutable to workers.
// The lower byte remains the allocator lane, including the mapped sentinel.
#define K_SHARED_REF ((I)1<<62)
#if __GCC_ATOMIC_LLONG_LOCK_FREE == 2
static inline I kRefWord(K x){R parallelAlloc?__atomic_load_n(&x->_c,__ATOMIC_RELAXED):x->_c;}
#else
I kRefWord(K x);
#endif
#define rc(x) ((x)?(kRefWord(x)&~K_SHARED_REF)>>8:0)
// A published child can have rc==1 when its sole owning list is shared.
// The list can outlive the join and still have several owners. Keep the
// publication bit sticky until the object is replaced/freed; only the
// reference-count *updates* can become non-atomic after joining.
static inline I kReadOnly(K x){R x && (kRefWord(x)&K_SHARED_REF)!=0;}
static inline I kWritable(K x){R x && (kRefWord(x)&~(I)255)==256;}

void shareK(K x); // Only before workers launch; no mutation after publication.
I shareKRetain(K x,I n); // Parent-only bulk reservation of published references.
typedef struct KMapping KMapping;
KMapping *newKMapping(V base,I length);
I releaseKMapping(KMapping *m);
K mappedK(KMapping *m,K x);
I isMappedK(K x);
K mstat(void);
void trst();
void elapsed(S m);
extern I lszNode,lszPDA;
V kalloc(I k,I*r);
#define KP_MIN 5

// Parent starts/ends a batch; each worker enters/leaves exactly once.
extern I parallelAlloc;
void parallelPoolBegin(void);
void parallelPoolEnter(void);
void parallelPoolLeave(void);
void parallelPoolLeaveCached(void);
void parallelPoolRetire(void);
void parallelPoolEnd(void);
