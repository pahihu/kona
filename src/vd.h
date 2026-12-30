K KX(K x);
K dot_monadic(K x);
#ifdef DEBUG
K _dot_monadic(K x,S f,I ln);
#define DOT_monadic(x)	_dot_monadic(x,__FILE__,__LINE__)
#else
#define DOT_monadic(x)	dot_monadic(x)
#endif
K make(K a);
extern S d_;
extern I fbs;
K *denameS(S dir_string,S t,I create);
extern KONA_TLS C errmsg[256];
I isColonDyadic(K x);
K dot_tetradic(K a,K b,K c,K y);
K dot_tetradic_2(K *g,K b,K c,K y);
K DI(K d,I i);
K *EVP(K e);
K *lookupEVOrCreate(K *p,S k);
I atomI(K a);
K at_ref(K *p,K b,K c,K y);
I args(int n,S *v);
K specialAmendDot(K c,K args);
I countI(K a);
K vf_ex(V q,K g);
K dot(K a,K b);
K collapse(K x);
K promote(K a);
K _n();
K at(K x,K y);
K of(K a,K b);
K demote(K a);
K lookup(K a,S b);
K at_verb(K a,K b);
extern KONA_TLS S fnc;
extern KONA_TLS V fncp[128];
extern KONA_TLS I fnci;
extern KONA_TLS I fer;
extern K KONA_GSET;
extern K KONA_IDX;
