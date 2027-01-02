/* execution */

#include "incs.h"
#include <signal.h>
#include <stdint.h>
#ifndef WIN32
#include <sys/wait.h>
#endif
#include "0.h"

#include "k.h"
#include "kc.h"
#include "ko.h"
#include "kx.h"
#include "km.h"
#include "p.h"
#include "v.h"
#include "vd.h"
#include "vf.h"
#include "ks.h"
#include "mt.h"
#include "r.h"
#include "regex.h"
#include "vg.h"
#include "reactive.h"
#include "kr.h"
#ifdef KONA_GUI
#include "gui.h"
#endif

extern volatile sig_atomic_t interrupted;

#define KSET(x,y)  {K _y=y;cd(x);x=_y;}

Z K bv_ex(V *p,K k);
Z K eachParallel(V *p,K b);
I parallelTasks=0;
#ifdef DEBUG
I parallelJobs=0,parallelWorkerStarts=0,parallelTemplateBuilds=0,parallelTemplateHits=0;
I parallelWorkerPrepared=0,parallelWorkerEvaluated=0;
I parallelLazyDeferred=0,parallelLazyMaterialized=0;
I parallelLazyLayoutBuilds=0,parallelLazyLayoutHits=0;
I parallelSnapshotFailWorker=-1,parallelSnapshotFailAt=0;
#endif
Z KONA_TLS I parallelDepth=0;
Z KONA_TLS I parallelWorker=0;
Z void parallelWorkersTrim(I n);
Z void snapshotStorageFree(void);
Z void snapshotStorageTrim(I n);
I parallelSet(S s){
  S end;errno=0;I n=strtoll(s,&end,10);
  if(end==s || errno || n>INT_MAX || n<-INT_MAX)R 0;
  while(isspace((UC)*end))end++;
  if(*end)R 0;
#ifdef WIN32
  if(n<0)R 0;
#endif
  parallelWorkersTrim(MAX(0,n));parallelTasks=n;R 1;
}
K dv_ex(K a,V *p,K b);
Z K _ex0(V *v,K k,I r,int _f);
Z K vfKnown(V q,K g,I known);
Z K ex0(V *v,K k,I r);
Z K ex2(V *v,K k);
Z V ex_(V a,I r);
Z int cirValRef(K *p,K y);
K kdef(I n);

/* A step request names a live binding, not a cached function pointer.
 * Keep it armed until a fully supplied call actually enters that brace. */
Z S stepName=0,stepDirectory=0;
Z I stepActive=0;
Z I debugStepping(void){
#ifdef KONA_GUI
  if(gui_console_configured() && !gui_interactive())R 0;
#endif
  R stepName || stepActive;
}
/* Only the owning interactive console may suspend a live evaluator.
 * The C stack itself is the continuation: no side effects are replayed. */
typedef struct DebugFrame {struct DebugFrame *parent;K tree;K source;S directory;} DebugFrame;
Z KONA_TLS DebugFrame *debugFrame=0;
KONA_TLS I debugConsole=0,debugTrapDepth=0;
I debugLive(void){
  R debugConsole && fError==1 && !debugTrapDepth && !parallelDepth && !inThreadTask();
}

K debugArm(S name){
  K *slot=denameS(d_,name,0);
  if(!slot || !*slot || (*slot)->t!=7 || (*slot)->n!=3)R kerr("step target");
  stepName=sp(name);stepDirectory=d_;
  O("step armed: %s\n",name);R _n();
}
Z I debugEnter(K f){
  if(stepActive || !stepName || inThreadTask())R 0;
#ifdef KONA_GUI
  if(!debugStepping())R 0;
#endif
  K *slot=denameS(stepDirectory,stepName,0);
  if(!slot || !*slot || (*slot)->t!=7 || (*slot)->n!=3 || kVC(*slot)!=kVC(f))R 0;
  stepName=0;stepActive=1;
  O("step function: ");show(f);R 1;
}
Z I debugStatement(I position){
  if(!stepActive)R 1;
  O("statement %lld\n",(long long)position);
  if(debugStepWait())R 1;
  debugCancel("step abort");R 0;
}

KONA_TLS I fer=0;    // Flag Early Return
KONA_TLS I fer1=0;
KONA_TLS I fwh=0;    // Flag While
KONA_TLS I stk=0;    // Stack counter
KONA_TLS I stk1=0;   // Additional stack counter
KONA_TLS I prj=0;    // Projection flag
KONA_TLS I prj2=0;   // 2nd Projection flag
KONA_TLS K prnt=0;   // Parent of Subfunction
KONA_TLS I fsf=0;    // Flag for Subfunctions
KONA_TLS K grnt=0;   // GrandParent of Subfunction
KONA_TLS K cls=0;    // Closure: level 2 linkage
KONA_TLS K encf=0;   // Enclosing Function
KONA_TLS I encp=0;   // Enclosing Function Param
KONA_TLS I frg=0;    // Flag reset globals
KONA_TLS S fnc=0;    // Most recent function from Dispatch Table
KONA_TLS V fncp[128];// DT pointers of executed functions
KONA_TLS I fnci=0;   // indicator of next function pointer position
         KONA_TLS I fom=0;    // Flag overMonad (curried)
         KONA_TLS I fam=1;    // Flag amend: 1=OK to print response
	 KONA_TLS I nfam=0;   // Flag: nest fam

// Native context join: the left dictionary uses unmake/kcopy semantics,
// the right dictionary retains nonfunction values and clones functions.
// Allocate final storage once, preserving order, duplicate names and
// private entries; no temporary list or repeated kap growth.
Z K Djoin(K x,K y){
  K out=newK(5,x->n+y->n);U(out)
  DO(x->n,K entry=kcopy(DI(x,i));M(entry,out) kK(out)[i]=entry)
  DO(y->n,K ye=DI(y,i);K e=newK(0,3);M(e,out)
    kK(out)[x->n+i]=e;
    kK(e)[0]=ci(kK(ye)[0]);
    K v=kK(ye)[1];
    kK(e)[1]=v&&v->t==7?kclone(v):ci(v);
    if(v && !kK(e)[1]){cd(out);R 0;}
    kK(e)[2]=ci(kK(ye)[2]);)
  R out;
}

Z K DSjoin(K*x, K y) { // join dict / scalar (enlist first)
  (*x)->t=0; kap(x,&y); cd(y); (*x)->t=5;
  R *x;
}

Z K CTjoin(K *tree,S sym,K p){
  I pt=p->t;
  K x=newK(0,3); kK(x)[0]=Ks(sym);
  // kK(x)[1]=kclone(p); // KLONE: charfn stuff
  kK(x)[1]=(5==pt||0==pt)?kcopy(p):ci(p); // KLONE: charfn stuff
  kK(x)[2]=_n();
  R DSjoin(tree,x);
}

Z K cjoin(K x,K y) {
  VCHK(x);VCHK(y);
  P(3!=ABS(xt),TE)
  P((-3==xt)&&xn,TE)
  if(3==ABS(yt))R ci(y);
  P(yt,TE);
  if(!yn)R newK(-3,0);
  I zn=0;K v;
  DO(yn,v=kK(y)[i];if(-3!=v->t)R TE;zn+=v->n)
  zn+=yn?(yn-1)*xn:0;
  K z=newK(-3,zn);M(z);S p=kC(z);
  DO(yn-1,v=kK(y)[i];memcpy(p,kC(v),v->n);p+=v->n;if(xn)memcpy(p,kC(x),xn);p+=xn)
  v=kK(y)[yn-1];memcpy(p,kC(v),v->n);
  R z;
}

Z K csplit(K x,K y) {//scan 2x
  VCHK(x);VCHK(y);
  P(3!=xt,TE);
  P(3!=ABS(yt),TE);
  int delim=*kC(x);S s=kC(y);
  I p0,p1,zn=0,i=0;
  while(i<yn){
    I j=i,n=0;
    while(i<yn&&delim!=s[i]){i++;n++;}
    p0=j;p1=n;zn++;
    if(i<yn&&delim==s[i])i++;
  }
  if(yn&&delim==s[yn-1])zn++;
  if(!zn)R newK(0,0);
  else if(1==zn){
    if(yn==p1)R enlist(y);
    K z=newK(-3,p1);M(z);
    memcpy(kC(z),s+p0,p1);
    y=enlist(z);cd(z);
    R y;
  }
  I j=0;K z=newK(0,zn);M(z);
  DO(zn,
    p0=j;p1=0;
    while(j<yn&&delim!=s[j]){j++;p1++;}
    K d=newK(-3,p1);M(d,z);memcpy(kC(d),s+p0,p1);kK(z)[i]=d;
    if(j<yn&&delim==s[j])j++;)
  R z;
}

//TODO: for derived verbs like +/ you can add the sub-pieces in parallel
K overDyad(K a, V *p, K b) {
  VCHK(a);VCHK(b);
  V *o=p-1; K(*f)(K,K);

  K k=0; I i=0;
  if(a&&*o==offsetJoin&&!b->t&&!b->n)R 0<a->t?enlist(a):ci(a);
  if(b->t==0) while(i<b->n && !kK(b)[i]->t){++i;}
  if( *o!=offsetJoin || (*o==offsetJoin && i==b->n) ) { //only a partial fix for join-over (where all elts of b are lists)
    if(VA(*o) && (f=DT[(L)*o].alt_funcs.verb_over)) k=f(a,b); } //k==0 just means not handled.
                                                                //Errors are not set to come from alt_funcs
  P(k,k)

  K u=0,v=0;
  K y=a?v=join(u=enlist(a),b):b; //oom u (TODO: need to unroll to 'x f/y' and 'f/y' to optimize?)

  K z=0,g=0;
  if(yt  > 0){z=ci(y); GC;}
  if(*o==(V)0x2a && !a && yt==-1 && yn==0){z=Ki(1); GC;}
  if(yn == 0){if(VA(*o))z=LE; GC; } //Some verbs will handle this in alt_funcs
  K c=first(y),d;//mm/o
  //TODO: this reuse of g should be implemented in other adverbs
  if(0 >yt) DO(yn-1, d=c;
                     if(!g)g=newK(ABS(yt),1);
                     memcpy(g->k,((V)y->k)+(i+1)*bp(yt),bp(yt));
                     c=dv_ex(d,p-1,g);
                     if(2==rc(g)){cd(g);g=0;} cd(d);
                     if(!c) GC;) //TODO: oom err/mmo unwind above - oom-g
  if(0==yt) DO(yn-1, d=c;
                     c=dv_ex(d,p-1,kK(y)[i+1]); cd(d);
                     if(!c) GC;) //TODO: err/mmo unwind above
  z=c;
cleanup:
  if(g)cd(g);
  if(u)cd(u);
  if(v)cd(v);
  R z;
}

Z K scanDyad(K a, V *p, K b) //k4 has 1 +\ 2 3 yield 3 6 instead of 1 3 6
{
  VCHK(a);VCHK(b);
  V *o=p-1; K(*f)(K,K);

  K k=0;
  if(VA(*o) && (f=DT[(L)*o].alt_funcs.verb_scan))k=f(a,b); //k==0 just means not handled. Errors are not set to come from alt_funcs
  P(k,k)

  if(!a
     && !(*o<(V)DT_SIZE || 7==(*(K*)*o)->t)    //f is NOT a function
     && 3==(*(K*)*o)->t) R csplit(*(K*)*o,b);

  K u=0; K y=a?join(u=enlist(a),b):ci(b); cd(u); U(y)
  if(yt  > 0 || yn == 0) R y;

  K z=newK(0,yn),c,d; M(z,y)
  kK(z)[0] = first(y); M(kK(z)[0],z,y)

  K g;
  if( 0 >yt) DO(yn-1, d=kK(z)[i]; g=newK(ABS(yt),1); M(g,z,y) memcpy(g->k,((V)y->k)+(i+1)*bp(yt),bp(yt)); c=dv_ex(d,p-1,g); cd(g); M(c,z,y) kK(z)[i+1]=c)
  if( 0==yt) DO(yn-1, d=kK(z)[i]; c=dv_ex(d,p-1,kK(y)[i+1]); M(c,z,y) kK(z)[i+1]=c)
  cd(y);

  //This was to fix (there may be a better refactoring):  11+\1 -> 12 (1 K) but  11+\1 2 -> 11 12 14 (3 K)
  if(a&&atomI(b)) { y=z; M(z,u=Ki(1)) M(y,u,z=drop(u,z)) cd(y); cd(u); }

  R collapse(z);
}

Z K overMonad(K a, V *p, K b)
{
  VCHK(a);VCHK(b);
  K u=b,c=0;I flag=0;

  I useN=0,n=0,useB=0;
  if(a) {if(1==a->t){useN=1; n=*kI(a);} else if(7==a->t || 6==a->t){useB=1;}}
  P(n<0,IE)

  if(useN) //n f/x
  {
    I f=0;
    DO(n, c=dv_ex(0,p-1,u); if(b!=u)cd(u); if(f && b==c)cd(c); f=1; U(u=c))
    c=c?c:ci(b);
  }
  else if(useB) // b f/x
  {
    I t;
    do
    {
      K*aa=&a;
      K g=dv_ex(0,(V)&aa,u); U(g)
      t=(g->t==1 && *kI(g));
      cd(g);
      if(!t)break;
      c=dv_ex(0,p-1,u); if(b!=u)cd(u); U(u=c)
    }while(1);
    c=c?c:ci(b);
  }
  else{   // f/x
    V*o=p-1;
    if(*o<(V)DT_SIZE || 7==(*(K*)*o)->t){  //f is a function
      while(1){
        if(matchI(b,c) || (u!=b && matchI(u,c)))flag=1;
        if(flag)break;
        if(u!=b) cd(u);
        u=c?c:u;
        U(c=dv_ex(0,o,u))
        if(1==ABS(b->t) && 3==ABS(c->t)) flag=1; } cd(c); R u;}
    else{  //f is data
      a=*(K*)*o;if((3==a->t)||(-3==a->t&&!a->n))R cjoin(a,b);
      while(1){   // f/x
        if(matchI(b,c) || (u!=b && matchI(u,c)))flag=1;
        if(u!=b) cd(u);
        if(flag)break;
        u=c?c:u;
        U(c=dv_ex(0,o,u))
        if(1==ABS(b->t) && 3==ABS(c->t)) flag=1; } } }
  R c;
}

Z K scanMonad(K a, V *p, K b)
{
  VCHK(a);VCHK(b);
  K u=enlist(b),v,w,c=0,d;I flag=0;//TODO: optimize/memory manage enlists,firsts,reverses here
  U(u);

  I useN=0,n=0,useB=0;
  if(a) {if(1 == a->t){useN=1; n=*kI(a);}else if(7==a->t)useB=1;}
  P(n < 0,IE) //mmo

  if(useN) DO(n, U(d=last(u)) c=dv_ex(0,p-1,d); cd(d); U(c) U(v=enlist(c)) cd(c); u=join(w=u,v); cd(w); cd(v); U(u))
  else if(useB)
  {
    I t;
    do
    {
      U(d=last(u))
      K*aa=&a;
      K g=dv_ex(0,(V)&aa,d); U(g)
      t=(1==g->t && *kI(g));
      cd(g);
      if(!t){cd(d); break;}
      c=dv_ex(0,p-1,d); cd(d);
      U(c) U(v=enlist(c)) cd(c);
      u=join(w=u,v); cd(w); cd(v); U(u)
    }while(1);
  }
  else while(1) //mm/o + error checking   eg if(!c) ...
  {
    U(d=last(u));
    if(matchI(b,c) || matchI(c,d))flag=1;
    if(!flag && c)
    {
      u=join(v=u,w=enlist(c));
      cd(v);cd(w);cd(d);
      d=c;
    }
    if(interrupted){if(!parallelWorker&&!inThreadTask())interrupted=0;R BE;}
    if(flag){cd(c);cd(d);break;}
    c=dv_ex(0,p-1,d);cd(d);
    if(!c){cd(u); R c;}
  }
  R u;
}

Z K each2(K a, V *p, K b) {
  VCHK(a);VCHK(b);
  I bt=b->t, bn=b->n; K prnt0=0,grnt0=0;
  if(5 != bt && bt > 0) R dv_ex(0,p-1,b);
  else {
    if(5==bt){
      K d=newK(0,bn);U(d) DO(bn,kK(d)[i]=ci(kK(kK(b)[i])[1]));
      K r=each2(a,p,d); M(r,d) r=promote(r); M(r,d)
      K z=newK(5,bn); M(z,r,d)
      DO(bn,S s=*kS(kK(kK(b)[i])[0]);kK(z)[i]=newE(s,ci(kK(r)[i])));
      cd(r); cd(d);
      R z;
    }
    K z = newK(0,bn),d=0; U(z)
    K g; I f=*p==(V)offsetEach && (*(p-1)==(V)offsetOver || *(p-1)==(V)offsetScan) && *(p-2)<(V)DT_SIZE;
    if(0 >bt) DO(bn, g=newK(ABS(bt),1); M(g,z) memcpy(g->k,((V)b->k)+i*bp(bt),bp(bt));
      if(f)d=dv_ex(a,p-1,g); else d=dv_ex(0,p-1,g);
      cd(g); M(d,z) kK(z)[i]=d)
    if(0==bt){
      if(prnt)KSET(prnt0,ci(prnt));
      if(grnt)KSET(grnt0,ci(grnt));
      DO(bn,
        if(f)d=dv_ex(a,p-1,kK(b)[i]);
        else {
          if(prnt0)KSET(prnt,ci(prnt0)) if(grnt0)KSET(grnt,ci(grnt0))
          d=dv_ex(0,p-1,kK(b)[i]);}
        if(!d || !z){if(prnt0)KSET(prnt0,0) if(grnt0)KSET(grnt0,0)}
        if(grnt && !prnt)prnt=ci(grnt);
        M(d,z) kK(z)[i]=d)}
    z=demote(z); if(z->t==1)z->t=-1;
    if(prnt0)KSET(prnt0,0) if(grnt0)KSET(grnt0,0)
    R z;
  }
}

Z K eachright2(K a, V *p, K b)
{
  VCHK(a);VCHK(b);
  I bt=b->t, bn=b->n;
  if(bt > 0) R dv_ex(a,p-1,b);
  K z = newK(0,bn), d; U(z)
  K g;
  if(0 >bt) DO(bn, g=newK(ABS(bt),1); M(g,z) memcpy(g->k,((V)b->k)+i*bp(bt),bp(bt)); d=dv_ex(a,p-1,g); cd(g); M(d,z) kK(z)[i]=d)
  if(0==bt) DO(bn, d=dv_ex(a,p-1,kK(b)[i]); M(d,z) kK(z)[i]=d)
  R demote(z);
}

Z K eachleft2(K a, V *p, K b)
{
  VCHK(a);VCHK(b);
  if(!a) R VE;
  I at=a->t, an=a->n;
  if(at > 0) R dv_ex(a,p-1,b);
  K z = newK(0,an),d; U(z)
  K g;
  if(0 >at) DO(an, g=newK(ABS(at),1); M(g,z) memcpy(g->k,((V)a->k)+i*bp(at),bp(at)); d=dv_ex(g,p-1,b); cd(g); M(d,z) kK(z)[i]=d)
  if(0==at) DO(an, d=dv_ex(kK(a)[i],p-1,b); M(d,z) kK(z)[i]=d)
  R demote(z);
}

Z K eachpair2(K a, V *p, K b)  //2==k necessary?
{
  VCHK(a);VCHK(b);
  V *o=p-1; K(*f)(K,K);

  K k=0;
  if(VA(*o) && (f=DT[(L)*o].alt_funcs.verb_eachpair))k=f(a,b); //k==0 just means not handled. Errors are not set to come from alt_funcs
  P(k,k)

  I bt=b->t, bn=b->n;
  if(bt >  0) R dv_ex(a,p-1,b);
  if(bt <= 0)
  {
    if     (bn == 0 && !a) R LE;
    else if(bn == 0 &&  a) R newK(0,0);//TODO: memory manage/ optimize in join with null ptr ?
    else if(bn < 2) R newK(0,0);//TODO: this newK and the above.....does empty list type depend on input?
  }

  K z = newK(0,bn-1),d=0; U(z)
  K g,h;
  if(0 >bt)DO(bn-1, h=newK(ABS(bt),1); M(h,z) g=newK(ABS(bt),1); M(g,h,z) memcpy(h->k,((V)b->k)+(i)*bp(bt),bp(bt)); memcpy(g->k,((V)b->k)+(i+1)*bp(bt),bp(bt)); d=dv_ex(g,p-1,h); cd(g);cd(h);M(d,z) kK(z)[i]=d)
  if(0==bt)DO(bn-1, d=dv_ex(kK(b)[i+1],p-1,kK(b)[i]); M(d,z) kK(z)[i]=d)

  z=demote(z); U(z)

  if(a)
  {
    K u,v,f,d;
    f=first(b);M(f,z)
    d=dv_ex(a,p-1,f); M(d,f,z)
    u=enlist(d);
    M(u,d,f,z)
    v=join(u,z);
    cd(u);cd(z);cd(f);cd(d);
    R v;
  }

  R z;
}

// Unary each-parallel participates in the same parent/grandparent
// bookkeeping as ordinary each, even when no native brace activation runs.
Z I eachContext(V *p){
  if(*p==(V)offsetEach)R 1;
  if(*p!=(V)offsetEachpair)R 0;
  V *base=p-1;while(adverbClass(*base))base--;
  R valence(*base)==1;
}

//TODO: Try (?) and grow adverb results as vectors before devolving to 0-type
//TODO: consider merging dv_ex with vf_ex
Z K dv_exImpl(K a,V *p,K b);
K dv_ex(K a,V *p,K b){
  K z=dv_exImpl(a,p,b);
  if(!z && fer==2 && !signalError && !debugCancelled && debugLive())
    R debugErrorWait("adverb/application");
  R z;
}
Z K dv_exImpl(K a, V *p, K b)
{
  if(!p || !*p) R 0; //TODO: ???
  VCHK(a);VCHK(b);
  U(b)
  V *o = p-1;

  //Arity of V?A_1...A_n-1 for X V?A_1...A_n Y; 0 for X Y, X A Y
  I k=adverbClass(*p)?adverbClass(*o)?1:valence(*o):valence(*p); //also t7 basic

  V adverb=*p; //TODO: Implement adverb "Error Reports" error checking from manual

  //k>2 --- ??? bound for special verbs ?.@ , etc.  ??? k=2 ??? valence is weird here
  //!(adver...  ---- added to let f/[;;;] through
  //if(k>2 && !(adverbClass(*p) && !VA(*o)))k=2;
  if(k>2)k=2;

  if(2==k || (k==0 && (UI)adverb==offsetScan)) {
    if ((UI)adverb == offsetOver) R overDyad(a, p, b);
    if ((UI)adverb == offsetScan) R scanDyad(a, p, b);
    if ((UI)adverb == offsetEach) {
      if(!a) adverb = (V)offsetEachright;
      else if(a->t <= 0 && b->t <= 0 && a->n != b->n) R LE;
      else if(a->t > 0 && b->t > 0) R dv_ex(a,p-1,b);
      else if (a->t > 0) adverb = (V)offsetEachright;
      else if(b->t > 0) adverb = (V)offsetEachleft;
      else {       //a and b both lists/vectors of size an
        a=promote(a); b=promote(b); M(a,b)
        K z = newK(0,a->n); M(z,a,b)
        K k;
        DO(a->n, k=dv_ex(kK(a)[i],p-1,kK(b)[i]); M(k,z,a,b) kK(z)[i]=k)
        cd(a); cd(b);
        R demote(z); } } }
  else if(2 > k) {
    if ((UI)adverb == offsetOver) {
      if(!fom)  R overMonad(a, p, b);
      else      R overMonad(kK(b)[0],p,kK(b)[1]); }
    if ((UI)adverb == offsetScan) R scanMonad(a, p, b);
    if ((UI)adverb == offsetEach) R each2(a, p, b); }

  if((UI)adverb == offsetEachright) R eachright2(a, p, b);
  if((UI)adverb == offsetEachleft) R eachleft2(a, p, b);
  if((UI)adverb == offsetEachpair){
    V *base=o;
    while(adverbClass(*base))base--;
    if(valence(*base)==1){if(a)R VE;R eachParallel(p,b);}
    R eachpair2(a,p,b);
  }

  //this could be better ??
  I gn=0;
  if(valence(*p)>=2 && a && b) gn=2;
  else if(a) {  //issue #296
    V q[4]; q[0]=&a; q[1]=(V)1; q[2]=&b; q[3]=(V)0; K u=ex0(&q[0],0,2);
    q[0]=(V)*p; q[1]=(V)0; K v= ex0(&q[0],u,1); cd(u); R v; }
  else if(b) gn=1;

  K g=newK(0,gn);U(g);
  if(gn > 1) kK(g)[1]=b;
  if(gn > 0) kK(g)[0]=a?a:b;

  K tmp; I flag=0;
  if((UI)*p>DT_SIZE && b->n){
    V*p1=*p;
    if((UI)*p1>DT_SIZE){
      K p2=*p1;
      if(7!=p2->t && -1!=p2->t && 5!=p2->t) flag=1; } }
  if(flag) tmp=vf_ex(*p,b);
  else {
    if(stk>2e6) R kerr("stack"); stk++;
//        **** Next 2 lines removed to fix #432. They may be needed when returning to #244 and #247
//  if(encp && (encp!=2 || (strchr(kC(kK(encf)[CODE]),"z"[0]))) && encp!=3 && DT_SIZE<(UI)*p)tmp=vf_ex(&encf,g);
//  else
      tmp=vf_ex(*p,g);
    stk--; if(grnt && !prnt)prnt=ci(grnt); }

  memset(kK(g),0,g->n*sizeof(K)); cd(g); //Special privileges here...don't ci() members beforehand
  R tmp;
}

// An immutable stack program for expressions, application and control flow.
// Each instruction is an (opcode, operand) pair; positive opcodes are
// existing dispatch-table indices; negative opcodes load values or branch.
// No code pointer into a dictionary or parsed word survives compilation.
enum {IR_LOAD=-1, IR_CONST=-2, IR_JZ=-3, IR_JUMP=-4, IR_NIL=-5,
      IR_POP=-6, IR_BEGIN_STORE=-7, IR_STORE=-8, IR_MODIFY=-9, IR_GLOBAL=-10, IR_SELF=-11,
      IR_DO_ENTER=-12, IR_DO_NEXT=-13, IR_RETURN=-14, IR_ERROR_ENTER=-15, IR_ERROR_EXIT=-16, IR_AMEND=-17,
      IR_ADVERB1=-18, IR_ADVERB2=-19, IR_EACH_CHAIN=-20, IR_CALL_ADV1=-21, IR_APPLY=-23, IR_HOLE=-24, IR_LIST=-25, IR_PRIMITIVE=-26, IR_PATH=-27, IR_VERB=-28, IR_DERIVED=-29, IR_PREFIX=-30, IR_DERIVE=-31, IR_EMPTY_PATH=-32, IR_NATIVE=-33, IR_LITERAL_CALLABLE=-35, IR_PREP_INFIX=-36, IR_FINISH_INFIX=-37, IR_CAPTURE=-38, IR_TARGET_LOAD=-39, IR_CAPTURE_BREAK=-40, IR_NEXT=-41, IR_TOP_WORD=-42, IR_TOP_LITERAL=-43, IR_COMPOSE=-44, IR_COMPOSE_LONG=-45, IR_COMPOSE_WORD=-46, IR_NATIVE_STAGED=-47, IR_SEEDED_CHAIN=-48, IR_MAX=KR_IR_MAX, IR_CHAIN_MAX=6};
enum {IR_SELF_CALL=1,IR_DYNAMIC_CALL=2,IR_CALL_MASK=3,IR_LIST_ARGS=4,IR_WORD_CAPTURE=8,IR_GENERAL=16,IR_TOP_DATA=32,IR_LIVE_WRITES=64};
I KONA_IR=1;
typedef struct {
  I code[2*IR_MAX], n, nc, ng, arity;
  I roles[IR_MAX];
  S globals[IR_MAX], context;
  K constants[IR_MAX], tree;
  UC initialized[IR_MAX];
  I flags,noStore,globalStore,hasCalls,reachable,scans,underscores,hasListAdverb,hasStore,general,top;
} IRBuilder;

Z I irNumeric(K x){R x && (ABS(xt)==1 || ABS(xt)==2);}

Z I irEmit(IRBuilder *b,I op,I operand){
  if(b->n==IR_MAX)R 0;
  if(op==IR_BEGIN_STORE)b->hasStore=1;
  if(op>=DT_VERB_OFFSET && op<DT_SPECIAL_VERB_OFFSET && verbsChar((V)(L)op)=='_')b->underscores++;
  b->code[2*b->n]=op;b->code[2*b->n+1]=operand;b->n++;
  R 1;
}

// Do not compile overloaded verbs or any primitive which
// can invoke K code. Keep the existing primitive implementations unchanged.
Z I irVerb(V w,I arity){
  UI op=(UI)w;
  if(op>=DT_SIZE || op<DT_VERB_OFFSET || op>=DT_SPECIAL_VERB_OFFSET
     || DT[op].arity!=arity)R 0;
  C c=verbsChar(w);
  R c && stringHasChar(arity==1?"-*%|&~@#":"+-*%|&^!<>=~",c);
}

// Ordinary primitive descriptors are safe to dispatch through the
// native evaluator even if their semantics are not a direct fast path.
Z I irOrdinary(V w,I arity){
  UI op=(UI)w;
  R op>=DT_VERB_OFFSET && op<DT_SPECIAL_VERB_OFFSET && DT[op].arity==arity
    && w!=offsetColon;
}

// Structural array verbs are safe to dispatch directly. In particular,
// do not lower enumerate (!), which can run a shell command for strings,
// or overloaded @ . ? dyads that can call functions.
Z I irArrayVerb(V w,I arity){
  if(irVerb(w,arity))R 1;
  UI op=(UI)w;
  if(op>=DT_SPECIAL_VERB_OFFSET || op<DT_VERB_OFFSET || DT[op].arity!=arity)R 0;
  C c=verbsChar(w);
  R c && stringHasChar(arity==1?"+,<>=_":",#_",c);
}

// A single adverb on a whitelisted primitive. Prefix over/scan/eachpair
// use a dyadic primitive without a seed; prefix each uses a monad.
// Monadic over/scan can iterate a predicate/function and remain interpreted.
Z I irAdverb(V verb,V adv,I arity){
  if(adv==(V)offsetEachpair)R irArrayVerb(verb,2) || (arity==1 && irArrayVerb(verb,1));
  if(adv==(V)offsetOver || adv==(V)offsetScan)R irArrayVerb(verb,2);
  if(adv==(V)offsetEach)R irArrayVerb(verb,arity);
  if(adv==(V)offsetEachright || adv==(V)offsetEachleft)
    R arity==2 && irArrayVerb(verb,2);
  R 0;
}
Z I irEmitAdverb(IRBuilder *b,V verb,V adv,I arity){
  if(adv==(V)offsetScan || adv==(V)offsetEachleft)b->scans++;
  if(verbsChar(verb)=='_')b->underscores++;
  // Join-over consumes a general list natively (e.g. &,/x).
  // Admit list input for the existing call/store-free tier, just as
  // for each chains, without walking or scalarizing the array.
  if(arity==1 && verb==offsetJoin && adv==(V)offsetOver)b->hasListAdverb=1;
  R irEmit(b,arity==1?IR_ADVERB1:IR_ADVERB2,(I)(UI)verb*DT_SIZE+(I)(UI)adv);
}

// Pack a primitive and short chain into byte-sized native dispatch indices.
// Outer each applies native reduction/scan to subarrays. Also admit
// the primitive over-all idioms +//, *// and ,//; let dv_ex perform
// native convergence rather than imposing a new reduction semantics.
// Six indices fit in a K integer, even on a 32-bit host.
Z I irChainValid(V *w,I n){
  if(n<3 || n>IR_CHAIN_MAX || !irAdverb(w[0],w[1],1))R 0;
  if(n==3 && w[1]==(V)offsetOver && w[2]==(V)offsetOver &&
     stringHasChar("+*,",verbsChar(w[0])))R 1;
  for(I i=2;i<n;i++)if(w[i]!=(V)offsetEach)R 0;
  R 1;
}
// A seeded reduction/scan under outer each is an ordinary native
// dyadic adverb application. Unlike monadic each, it has no grnt
// transition. Keep arbitrary outer convergence/iteration on words.
Z I irSeededChainValid(V *w,I n){
  if(n<3 || n>IR_CHAIN_MAX ||
     (w[1]!=(V)offsetOver && w[1]!=(V)offsetScan) || !irAdverb(w[0],w[1],2))R 0;
  for(I i=2;i<n;i++)if(w[i]!=(V)offsetEach)R 0;
  R 1;
}
Z I irChainEncode(V *w,I n){
  I code=0;
  DO(n,if(!(UI)w[i] || (UI)w[i]>255)R 0;code=(code<<8)|(I)(UI)w[i])
  R code;
}
// Write the chain backwards into a fixed local array. The verifier
// validates it once; execution only unpacks immutable verified code.
Z I irChainDecode(I code,V *w){
  I start=IR_CHAIN_MAX;w[start]=0;
  while(code>0 && start){w[--start]=(V)(L)(code&255);code>>=8;}
  R code?-1:start;
}

Z I irExpr(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn);
Z I irSequence(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn);
Z I irValueExpr(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn);

// The native control evaluator calls ex1 for each condition/arm.
// Its single-word terminal and separator transitions also apply inside
// top-level controls. A brace function retains its existing lowering.
Z I irControlExpr(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn){
  I word=b->top && n==1,guard=word && bk(w[n]);
  if(guard && !irEmit(b,IR_ERROR_ENTER,0))R 0;
  if(!irValueExpr(b,fw,w,n,depth,allowReturn))R 0;
  if(word && !irEmit(b,IR_TOP_WORD,guard!=0))R 0;
  R !guard || irEmit(b,IR_ERROR_EXIT,0);
}

// Only paths which reach a join contribute definite assignments.
Z void irIntersect(UC *a,UC *b){DO(IR_MAX,a[i]&=b[i])}
Z I irConditional(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn){
  I exits[IR_MAX],ne=0,start=0,end,branch,live=0;
  UC next[IR_MAX],joined[IR_MAX];
  memset(joined,1,sizeof(joined));
  if(depth>=IR_MAX || n>IR_MAX)R 0;
  while(start<n){
    end=start;while(end<n && !bk(w[end]))end++;
    if(!irControlExpr(b,fw,w+start,end-start,depth+1,end==n?allowReturn:0))R 0;
    if(end==n)goto finished;
    branch=b->n;
    if(!irEmit(b,IR_JZ,0))R 0;
    memcpy(next,b->initialized,sizeof(next));
    start=end+1;end=start;
    while(end<n && !bk(w[end]))end++;
    if(!irControlExpr(b,fw,w+start,end-start,depth+1,allowReturn))R 0;
    if(b->reachable){
      irIntersect(joined,b->initialized);live=1;
      exits[ne++]=b->n;
      if(!irEmit(b,IR_JUMP,0))R 0;
    }
    memcpy(b->initialized,next,sizeof(next));b->reachable=1;
    b->code[2*branch+1]=b->n;
    if(end==n){if(!irEmit(b,IR_NIL,0))R 0;goto finished;}
    start=end+1;
    if(start==n)R 0;
  }
  R 0;
finished:
  if(b->reachable){irIntersect(joined,b->initialized);live=1;}
  b->reachable=live;
  memcpy(b->initialized,joined,sizeof(joined));
  DO(ne,b->code[2*exits[i]+1]=b->n)
  R 1;
}

// if/while test a scalar integer; do evaluates its count once. A loop
// may execute zero times, so body-only assignments cannot escape it.
// The DO counter occupies one private operand-stack slot per active loop.
Z I irControl(IRBuilder *b,K fw,V *w,I n,I depth,I kind,I allowReturn){
  I split=0,test=b->n,branch;
  UC next[IR_MAX];
  if(depth>=IR_MAX || n>IR_MAX)R 0;
  while(split<n && !bk(w[split]))split++;
  if(!split || split>=n-1)R 0;
  if(!irControlExpr(b,fw,w,split,depth+1,0))R 0;
  memcpy(next,b->initialized,sizeof(next));
  branch=b->n;
  if(!irEmit(b,kind==7?IR_DO_ENTER:IR_JZ,0))R 0;
  if(!irSequence(b,fw,w+split+1,n-split-1,depth+1,allowReturn))R 0;
  if(b->reachable){
    if(!irEmit(b,b->top?IR_NEXT:IR_POP,0))R 0;
    if(kind==6 && !irEmit(b,IR_JUMP,test))R 0;
    if(kind==7 && !irEmit(b,IR_DO_NEXT,branch+1))R 0;
  }
  b->code[2*branch+1]=b->n;
  memcpy(b->initialized,next,sizeof(next));b->reachable=1;
  R irEmit(b,IR_NIL,0);
}

Z I irSlot(IRBuilder *b,V word){
  if(!b->tree)R -1;
  DO(b->tree->n,if(word==EVP(DI(b->tree,i)))R i)
  R -1;
}

// Resolve a path like denameS, but without creating entries, reporting
// errors or retaining pointers into the namespace. Missing or non-dictionary
// components make a program ineligible before any bytecode runs.
Z K *irPath(K *p,S name,K *ancestor,I *seen,K *owner){
  while(*name){
    if(p==ancestor && seen)*seen=1;
    if(*name=='.')name++;
    if(!*p || (*p)->t!=5)R 0;
    S end=name;while(*end && *end!='.')end++;
    K e=DE(*p,spn(name,end-name));
    if(!e)R 0;
    if(owner)*owner=e;
    name=end;
    if(*name=='.' && (!name[1] || name[1]=='.')){name++;p=EAP(e);}
    else p=EVP(e);
  }
  R p;
}

Z K *irGlobalPath(S context,S name,K *ancestor,I *seen,K *owner){
  K *p=&KTREE;
  if(*name!='.' && *name)p=irPath(p,context,ancestor,seen,owner);
  p=p?irPath(p,name,ancestor,seen,owner):0;
  if(p && workerContext && workerContext->lazy)parallelBindingExpose(*p);
  R p;
}
Z K *irGlobalSlot(S context,S name){R irGlobalPath(context,name,0,0,0);}

Z I irGlobalIndex(IRBuilder *b,K fw,V word){
  K names=kV(fw)[CACHE_IR];
  if(!names || names->t!=-4)R -1;
  DO(names->n,S name=kS(names)[i];
    if(irGlobalSlot(b->context,name)!=(K*)word)continue;
    DO2(b->ng,if(b->globals[j]==name)R j)
    if(b->ng==IR_MAX)R -1;
    b->roles[b->ng]=0;
    b->globals[b->ng]=name;
    R b->ng++)
  R -1;
}

// Argument lists are evaluated right to left, independent of the target.
// A missing bracket argument is a projection hole, not K nil.
// Parentheses use nil for empty items and collapse their resulting list.
Z I irArguments(IRBuilder *b,K args,I depth,I holes,I *argc){
  K c=kVC(args);if(!c || c->t!=-4)R 0;
  I n=0;while(n<c->n && kW(args)[n])n++;
  if(n==c->n || n>=IR_MAX)R 0;
  *argc=0;
  if(!n)R 1;
  I end=n;
  b->noStore++;
  for(;;){
    I start=end;while(start>0 && !bk(kW(args)[start-1]))start--;
    if(start==end){if(!irEmit(b,holes?IR_HOLE:IR_NIL,0))R 0;}
    else {
      if(!irValueExpr(b,args,kW(args)+start,end-start,depth+1,0))R 0;
      if(b->top && end-start==1 && !irEmit(b,IR_TOP_WORD,end!=n))R 0;
    }
    (*argc)++;
    if(!start)break;
    end=start-1;
  }
  b->noStore--;
  R *argc<IR_MAX;
}

Z I irOperand(IRBuilder *b,K fw,V word,I depth,I allowReturn,I guard);

Z I irNamedTarget(IRBuilder *b,K fw,V word){
  I slot=irSlot(b,word);
  if(slot>=0)R b->initialized[slot] && irEmit(b,IR_TARGET_LOAD,slot);
  I global=irGlobalIndex(b,fw,word);
  if(global<0)R 0;
  b->roles[global]|=2;
  R irEmit(b,IR_GLOBAL,global);
}

// A raw application target is evaluated by ex_, not single-word ex2.
// A brace literal in this position does not itself execute the latter's
// parent/grandparent transitions. Keep an unactivated template, then
// instantiate a fresh function for each evaluation, never a cached frame.
// Independent bodies (including explicit own locals) and the capture subset below
// are admitted for direct applications. The latter must still execute the
// native context bridge, not the standalone brace-value transition.
Z I irIndependentLiteral(K x){
  K source=kV(x)[CODE],params=kV(x)[PARAMS],locals=kV(x)[LOCALS];
  if(!source || source->t!=-3 || !source->n)R 0;
  // Only explicit declarations enter this wider subset. The parser
  // must already have recognized every local name.
  if(locals->n && *kC(source)!='[')R 0;
  S p=kC(source);
  if(*p=='['){p=strchr(p,']');if(!p)R 0;p++;}
  if(!*p)R 0;
  while(*p){
    if(isalpha((UC)*p)){
      S end=p+1;while(isalnum((UC)*end) || *end=='_')end++;
      S name=spn(p,end-p);
      if(!DE(params,name) && !DE(locals,name))R 0;
      p=end;
    }else{
      if(*p==':' && p[1]==':')R 0;
      if(!isdigit((UC)*p) && !isspace((UC)*p) &&
         !stringHasChar(locals->n?"+-*%|&^!<>=~#,()[];:":"+-*%|&^!<>=~#,()",*p))R 0;
      p++;
    }
  }
  R 1;
}

// A brace value uses the legacy single-word capture path, not
// raw target creation. Admit explicit parameters and a conservative
// source subset over definitely initialized outer names; the inner
// compiler independently decides whether the body can execute as IR.
// Implicit x/y/z enclosing-parameter linkage is deliberately excluded.
typedef struct IRCaptureNames {
  S names[IR_MAX];I n;
  const struct IRCaptureNames *parent;
} IRCaptureNames;

// This recognizer checks names only, not executable semantics. Nested
// explicit-parameter braces introduce a lexical name scope for the
// eligibility check; native braceValue/BreakContext still establish
// the actual (possibly different) runtime capture environment.
Z I irCaptureSource(IRBuilder *b,S *source,const IRCaptureNames *parent,I depth,I *captured){
  if(depth>=IR_MAX)R 0;
  S p=*source;
  IRCaptureNames names;names.n=0;names.parent=parent;
  if(*p++!='[')R 0;
  while(isspace((UC)*p))p++;
  while(*p!=']'){
    if(!isalpha((UC)*p) || names.n==IR_MAX)R 0;
    S start=p++;while(isalnum((UC)*p))p++;
    names.names[names.n++]=spn(start,p-start);
    while(isspace((UC)*p))p++;
    if(*p==']')break;
    if(*p++!=';')R 0;
    while(isspace((UC)*p))p++;
  }
  if(!*++p)R 0;
  while(*p && *p!='}'){
    if(*p=='{'){
      p++;
      if(!irCaptureSource(b,&p,&names,depth+1,captured) || *p++!='}')R 0;
      continue;
    }
    if(isalpha((UC)*p) || (*p=='.' && isalpha((UC)p[1]))){
      S end=p;I qualified=*end=='.';
      if(qualified)end++;
      while(isalnum((UC)*end))end++;
      while(*end=='.' && isalpha((UC)end[1])){
        qualified=1;end++;
        while(isalnum((UC)*end))end++;
      }
      S name=spn(p,end-p);I found=0;
      if(!qualified){
        for(const IRCaptureNames *scope=&names;scope && !found;scope=scope->parent)
          DO(scope->n,if(scope->names[i]==name){found=1;break;})
        if(!found){
          if(name==IFP[0] || name==IFP[1] || name==IFP[2])R 0;
          K entry=DE(b->tree,name);
          if(entry){
            I slot=irSlot(b,EVP(entry));
            if(slot<0 || !b->initialized[slot])R 0;
            *captured=1;found=1;
          }
        }
        // Control names are grammar tokens, never captured bindings.
        S next=end;while(isspace((UC)*next))next++;
        if(!found && *next=='[' &&
           (name==sp("if") || name==sp("while") || name==sp("do")))found=1;
      }
      // This is only template eligibility, not classification of a
      // parsed operand. The actual frame and parsed global-name metadata
      // determine whether the body may publish a program.
      if(!found && !irGlobalSlot(b->context,name))R 0;
      p=end;
    }else{
      if(!isdigit((UC)*p) && !isspace((UC)*p) && !stringHasChar("+-*%|&^!<>=~#,()[];:/'\\",*p))R 0;
      p++;
    }
  }
  *source=p;R 1;
}
Z I irCaptureLiteral(IRBuilder *b,K x){
  if(!b->tree)R 0;
  K source=kV(x)[CODE];
  if(!source || source->t!=-3 || !source->n || kK(x)[LOCALS]->n)R 0;
  S p=kC(source);I captured=0;
  R irCaptureSource(b,&p,0,0,&captured) && !*p && captured;
}

// The parent lowers the literal creation, not the literal source.
// Account for its embedded scan characters separately; the inner
// compiler independently validates the actual scan/adverb forms.
Z void irLiteralScans(IRBuilder *b,K x){
  for(S p=kC(kVC(x));*p;p++)if(*p=='\\')b->scans++;
}

// A one-shot source entry borrows its parser-owned brace object, just
// as ex_ does. The parsed words outlive execution; escaped values own
// references. Do not copy the literal or cache a top-level template.
Z I irTopLiteral(IRBuilder *b,K entry){
  K x=EV(entry);
  if(!b->top || !x || x->t!=7 || x->n!=3 || !kVC(x) || kVC(x)->t!=-3 ||
     *kS(kK(entry)[0])==sp("_f") || kV(x)[CONJ] ||
     kV(x)[CACHE_TREE] || kV(x)[CACHE_WD] || b->nc==IR_MAX)R 0;
  irLiteralScans(b,x);
  b->constants[b->nc]=x;b->general=1;
  R irEmit(b,IR_TOP_LITERAL,b->nc++);
}

// A materialized word evaluated by ex_, before any single-word
// terminal/separator context transition. A raw verb is not a noun.
// Brace bodies can load their initialized frame or late-bound global;
// only a one-shot entry may borrow a raw parser-owned brace literal.
Z I irRawValue(IRBuilder *b,K fw,V word,I depth,I allowReturn,I guard){
  if((UI)word<=DT_SIZE || depth>=IR_MAX)R 0;
  I slot=irSlot(b,word);
  if(slot>=0)R b->initialized[slot] && irEmit(b,IR_TARGET_LOAD,slot);
  I index=irGlobalIndex(b,fw,word);
  if(index>=0){b->roles[index]|=16;R irEmit(b,IR_GLOBAL,index);}
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){
    K x=EV(DI(locals,i));
    if(x && xt==7 && xn==3)R b->top && irTopLiteral(b,DI(locals,i));
    break;
  })
  R irOperand(b,fw,word,depth,allowReturn,guard);
}

// A verb-ending ex1 piece is a native type-7 word function. Short
// pieces keep their packed dispatch indices. Longer pieces have verified
// inline word records (never K objects or parser pointers in bytecode).
// 255 denotes an evaluated noun, not a native dispatch index.
#define IR_COMPOSE_NOUN 255
Z I irComposeWord(UI word){
  if(word==IR_COMPOSE_NOUN)R 1;
  V w=(V)word;
  R w!=offsetColon && (adverbClass(w) ||
     (word>=DT_VERB_OFFSET && word<DT_SPECIAL_VERB_OFFSET));
}
Z I irComposeCode(I code,V *words,I *nouns){
  I start=irChainDecode(code,words);
  if(start<0 || start>=IR_CHAIN_MAX-1)R -1;
  *nouns=0;
  for(I i=start;i<IR_CHAIN_MAX;i++){
    UI word=(UI)words[i];
    if(!irComposeWord(word))R -1;
    if(word==IR_COMPOSE_NOUN)(*nouns)++;
  }
  if((UI)words[IR_CHAIN_MAX-1]==IR_COMPOSE_NOUN)R -1;
  R start;
}
Z I irComposeLong(I *code,I available,I n,I *nouns){
  if(n<=IR_CHAIN_MAX || n>=IR_MAX || available<n)R 0;
  *nouns=0;
  DO(n,I word=code[2*i+1];
    if(code[2*i]!=IR_COMPOSE_WORD || word<=0 || word>IR_COMPOSE_NOUN ||
       !irComposeWord((UI)word))R 0;
    if(word==IR_COMPOSE_NOUN)(*nouns)++;
  )
  R code[2*n-1]!=IR_COMPOSE_NOUN;
}
Z I irCompose(IRBuilder *b,K fw,V *w,I n,I depth){
  V words[IR_MAX];
  if(n<2 || n>=IR_MAX || adverbClass(*w) || !VA(w[n-1]))R 0;
  DO(n,if((UI)w[i]>DT_SIZE)words[i]=(V)(L)IR_COMPOSE_NOUN;
    else {if(!VA(w[i]) || (UI)w[i]>=IR_COMPOSE_NOUN || !irComposeWord((UI)w[i]))R 0;words[i]=w[i];})
  I code=n<=IR_CHAIN_MAX?irChainEncode(words,n):0;
  if(n<=IR_CHAIN_MAX && !code)R 0;
  b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
  for(I i=n-1;i>=0;i--){
    if((UI)w[i]>DT_SIZE){if(!irRawValue(b,fw,w[i],depth+1,0,0))R 0;}
    else {
      if(w[i]==(V)offsetScan || w[i]==(V)offsetEachleft)b->scans++;
      if(verbsChar(w[i])=='_')b->underscores++;
    }
  }
  if(code)R irEmit(b,IR_COMPOSE,code);
  if(!irEmit(b,IR_COMPOSE_LONG,n))R 0;
  DO(n,if(!irEmit(b,IR_COMPOSE_WORD,(I)(UI)words[i]))R 0;)
  R 1;
}

// Only ex1 constructs verb-ending compositions. Do not treat raw
// verb pieces in an ex2 operand as an ordinary primitive value.
Z I irValueExpr(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn){
  if(b->top && n>=1 && depth<IR_MAX){
    if(n==1 && (UI)*w<=DT_SIZE){
      I op=(I)(UI)*w;
      if(op<DT_VERB_OFFSET || op>=DT_SPECIAL_VERB_OFFSET || *w==offsetColon)R 0;
      if(verbsChar(*w)=='_')b->underscores++;
      b->general=1;R irEmit(b,IR_VERB,op);
    }
    if(n==1 && (UI)*w>DT_SIZE)
      R irRawValue(b,fw,*w,depth,allowReturn,bk(w[n]));
  }
  if(n>1 && n<IR_MAX && depth<IR_MAX && VA(w[n-1])){
    // Assignment has its own ex1 RHS; do not capture its destination.
    I colon=0,derived=1;DO(n,if(w[i]==offsetColon)colon=1)
    for(I i=1;i<n;i++)if(!adverbClass(w[i]))derived=0;
    // Keep the existing brace-body specialization for short derived
    // targets (including independent/capturing raw literal templates).
    if(!colon && (b->top || !derived || n>IR_CHAIN_MAX))
      R irCompose(b,fw,w,n,depth);
  }
  R irExpr(b,fw,w,n,depth,allowReturn);
}

Z I irCaptureOperand(IRBuilder *b,K fw,V word,I guard){
  if(b->n==IR_MAX)R 0;
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){
    K x=EV(DI(locals,i));
    if(!x || x->t!=7 || x->n!=3 || kV(x)[CONJ] ||
       kV(x)[CACHE_TREE] || kV(x)[CACHE_WD] ||
       (!irCaptureLiteral(b,x) && !(guard==0 && kK(x)[LOCALS]->n && irIndependentLiteral(x))) || b->nc==IR_MAX)R 0;
    irLiteralScans(b,x);
    b->constants[b->nc]=x;b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
    R irEmit(b,guard?IR_CAPTURE_BREAK:IR_CAPTURE,b->nc++);
  })
  R 0;
}

enum {IR_TARGET_BRACKET,IR_TARGET_PREFIX,IR_TARGET_INFIX,IR_TARGET_RAW_BRACKET,IR_TARGET_RAW_PREFIX};
Z I irTarget(IRBuilder *b,K fw,V word,I depth,I mode,I captureArity){
  I slot=irSlot(b,word),global=slot<0?irGlobalIndex(b,fw,word):-1;
  if(slot>=0 || global>=0)R irNamedTarget(b,fw,word);
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){
    K e=DI(locals,i);K x=EV(e);
    if(x && xt==7 && xn==3){
      if(b->top)R irTopLiteral(b,e);
      if(*kS(kK(e)[0])==sp("_f") || kV(x)[CONJ] ||
         kV(x)[CACHE_TREE] || kV(x)[CACHE_WD] || (!irIndependentLiteral(x) &&
          !((mode==IR_TARGET_RAW_BRACKET || mode==IR_TARGET_RAW_PREFIX) && captureArity>0
            && captureArity==kK(x)[PARAMS]->n && irCaptureLiteral(b,x))) || b->nc==IR_MAX)R 0;
      irLiteralScans(b,x);
      b->constants[b->nc]=x;
      b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
      R irEmit(b,IR_LITERAL_CALLABLE,b->nc++);
    }
    // A computed word list may evaluate to a callable or an indexable
    // value. Its normal operand lowering owns the result on the stack.
    if(mode==IR_TARGET_BRACKET || mode==IR_TARGET_RAW_BRACKET ||
       ((mode==IR_TARGET_PREFIX || mode==IR_TARGET_RAW_PREFIX || mode==IR_TARGET_INFIX) && x && xt==7 && xn==0))
      R irOperand(b,fw,word,depth,0,0);
    R 0;
  })
  R 0;
}

// General bracket application: arguments first, then target. The target
// can be a binding, a computed value or a primitive. _f retains its
// dedicated fast activation for full-arity recursion.
Z I irBracket(IRBuilder *b,K fw,K x,I depth){
  K c=kVC(x),args=kV(x)[CONJ];
  if(!c || c->t!=-4 || c->n<2 || !*kW(x) || !args || args->t!=7 || args->n!=0)R 0;
  V callee=*kW(x);I len=1;
  while(len<c->n && adverbClass(kW(x)[len]))len++;
  if(len>=c->n || kW(x)[len] || len>IR_CHAIN_MAX)R 0;
  I argc=0,start=b->n;
  if(!irArguments(b,args,depth,1,&argc))R 0;
  // A raw capturing projection has native conjunction/parent linkage
  // which cannot be replaced by an evaluated-target application.
  I full=argc;
  for(I i=start;i<b->n;i++)if(b->code[2*i]==IR_HOLE){full=0;break;}
  if(len>1){
    I code=0;
    for(I i=1;i<len;i++)if(kW(x)[i]==(V)offsetScan || kW(x)[i]==(V)offsetEachleft)b->scans++;
    if((UI)callee<DT_SIZE){
      if((UI)callee<DT_VERB_OFFSET || (UI)callee>=DT_SPECIAL_VERB_OFFSET)R 0;
      if(verbsChar(callee)=='_')b->underscores++;
      code=irChainEncode(kW(x),len);
      if(!code || !irEmit(b,IR_DERIVED,code))R 0;
    }else{
      I slot=irSlot(b,callee),global=slot<0?irGlobalIndex(b,fw,callee):-1;
      if(slot>=0 || global>=0){if(!irNamedTarget(b,fw,callee))R 0;}
      else if(!irTarget(b,x,callee,depth+1,IR_TARGET_BRACKET,0))R 0;
      code=irChainEncode(kW(x)+1,len-1);
      if(!code || !irEmit(b,IR_DERIVE,code))R 0;
    }
    b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
    R irEmit(b,IR_APPLY,argc);
  }
  if((UI)callee<DT_SIZE){
    I op=(I)(UI)callee;
    if(op<DT_VERB_OFFSET || op>=DT_SPECIAL_VERB_OFFSET)R 0;
    if(verbsChar(callee)=='_')b->underscores++;
    b->hasCalls|=IR_DYNAMIC_CALL;b->general=1;
    R irEmit(b,IR_PRIMITIVE,op*IR_MAX+argc);
  }
  I local=irSlot(b,callee);
  K locals=kV(fw)[LOCALS];
  if(local<0)DO(locals->n,if(callee==EVP(DI(locals,i)) && *kS(kK(DI(locals,i))[0])==sp("_f")){
    if(!argc || argc!=b->arity)R 0;
    for(I i=0;i<b->n;i++)if(b->code[2*i]==IR_HOLE)R 0;
    b->hasCalls|=IR_SELF_CALL;
    R irEmit(b,IR_SELF,argc);
  })
  // The parser relocates computed targets into the wrapper's own locals.
  // Never retain an address from either temporary dictionary.
  if(local>=0){
    if(!b->initialized[local] || !irEmit(b,IR_TARGET_LOAD,local))R 0;
  }else{
    I global=irGlobalIndex(b,fw,callee);
    if(global>=0){b->roles[global]|=2;if(!irEmit(b,IR_GLOBAL,global))R 0;}
    else if(!irTarget(b,x,callee,depth+1,IR_TARGET_RAW_BRACKET,full))R 0;
  }
  b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
  R irEmit(b,IR_APPLY,argc);
}

Z I irOperand(IRBuilder *b,K fw,V word,I depth,I allowReturn,I guard){
  if(depth>=IR_MAX)R 0;
  if((UI)word<=DT_SIZE){
    if(b->top)R 0; // A raw operand can be a composition.
    I op=(I)(UI)word;
    if(op<DT_VERB_OFFSET || op>=DT_SPECIAL_VERB_OFFSET)R 0;
    if(verbsChar(word)=='_')b->underscores++;
    b->general=1;
    R irEmit(b,IR_VERB,op);
  }
  I slot=irSlot(b,word);
  if(slot>=0)R b->initialized[slot] && irEmit(b,IR_LOAD,slot);
  // Only an entry owned by this word list can be a literal. Global
  // references are not constants, even if they currently contain numbers.
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){
    K x=*EVP(DI(locals,i));
    if(x && x->t>=-4 && x->t<=6){
      if(!irNumeric(x))b->general=1;
      if(b->nc==IR_MAX)R 0;
      b->constants[b->nc]=x;
      R irEmit(b,IR_CONST,b->nc++);
    }
    if(x && xt==7 && xn==0 && kV(x)[CONJ])R irBracket(b,fw,x,depth);
    // A parenthesized single expression uses a nested waiting word list.
    if(x && xt==7 && (xn==0 || (xn>=4 && xn<=7)) && !kV(x)[CONJ]){
      K c=kVC(x);I n=0;
      if(!c || c->t!=-4)R 0;
      while(n<c->n && kW(x)[n])n++;
      if(n==c->n)R 0;
      if(xn>=4){
        // ex2's single-word case discards the result on fer==2
        // when followed by a statement separator (not the final word).
        if(guard && !irEmit(b,IR_ERROR_ENTER,0))R 0;
        I ok=xn==4?irConditional(b,x,kW(x),n,depth+1,allowReturn):
                    irControl(b,x,kW(x),n,depth+1,xn,allowReturn);
        if(!ok)R 0;
        R !guard || !b->reachable || irEmit(b,IR_ERROR_EXIT,0);
      }
      // Parenthesized lists share right-to-left argument evaluation;
      // assignment and return inside elements remain conservative.
      I argc=0;
      if(!irArguments(b,x,depth,0,&argc))R 0;
      if(argc==1)R 1;
      b->general=1;
      R irEmit(b,IR_LIST,argc);
    }
    R 0;
  })
  I global=irGlobalIndex(b,fw,word);
  if(global<0)R 0;
  b->roles[global]|=1;
  R irEmit(b,IR_GLOBAL,global);
}

// Juxtaposition and prefix adverbs use the native word application
// entry, which sets up parent/closure context differently from brackets.
// The immutable operand contains only adverb indices (zero = no adverbs).
Z I irPrefix(IRBuilder *b,K fw,V *w,I n,I depth){
  I len=1;while(len<n && adverbClass(w[len]))len++;
  if(len>=n || len>IR_CHAIN_MAX || (len==1 && n!=2))R 0;
  if(len==1 && (UI)w[1]<=DT_SIZE)R 0;
  if(!irExpr(b,fw,w+len,n-len,depth+1,0) || !irTarget(b,fw,*w,depth+1,len==1?IR_TARGET_RAW_PREFIX:IR_TARGET_PREFIX,len==1?1:0))R 0;
  I code=len>1?irChainEncode(w+1,len-1):0;
  if(len>1 && !code)R 0;
  for(I i=1;i<len;i++)if(w[i]==(V)offsetScan || w[i]==(V)offsetEachleft)b->scans++;
  b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
  R irEmit(b,IR_PREFIX,code);
}

// The specialized callable-adverb bridge uses already loaded direct
// operands. Computed left operands need the staged path below.
Z I irDirectCandidate(IRBuilder *b,K fw,V word){
  I slot=irSlot(b,word);
  if(slot>=0)R b->initialized[slot];
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i)))R irNumeric(*EVP(DI(locals,i))))
  R irGlobalIndex(b,fw,word)>=0;
}

Z I irDirectOperand(IRBuilder *b,K fw,V word){
  I slot=irSlot(b,word);
  if(slot>=0)R b->initialized[slot] && irEmit(b,IR_LOAD,slot);
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){
    K x=*EVP(DI(locals,i));
    if(!irNumeric(x) || b->nc==IR_MAX)R 0;
    b->constants[b->nc]=x;R irEmit(b,IR_CONST,b->nc++);
  })
  I global=irGlobalIndex(b,fw,word);
  if(global<0)R 0;
  b->roles[global]|=1;R irEmit(b,IR_GLOBAL,global);
}

// Select the numeric brace specialization only when all of its
// compile-time restrictions hold. Other materialized targets (primitive
// descriptors, compositions, derived functions or parser-created nil
// destinations) use the general native application bridge.
Z I irCallableAdverbCandidate(IRBuilder *b,K fw,V *w,I n){
  if(n!=3 || !adverbClass(w[1]))R 0;
  if(adverbClass(w[1])!=1 && w[1]!=(V)offsetEachpair)R 0;
  I index=irGlobalIndex(b,fw,w[0]);
  if(index<0)R 0;
  K *slot=irGlobalSlot(b->context,b->globals[index]);
  if(!slot || !*slot || (*slot)->t!=7 || (*slot)->n!=3)R 0;
  R irDirectCandidate(b,fw,w[2]);
}
Z I irCallableAdverb(IRBuilder *b,K fw,V *w,I n){
  // A direct monadic named brace call retains the numeric specialization.
  if(n!=3 || !adverbClass(w[1]) || (UI)w[0]<=DT_SIZE)R 0;
  if(adverbClass(w[1])!=1 && w[1]!=(V)offsetEachpair)R 0;
  I index=irGlobalIndex(b,fw,w[0]);
  if(index<0)R 0;
  K *slot=irGlobalSlot(b->context,b->globals[index]);
  if(!slot || !*slot || (*slot)->t!=7 || (*slot)->n!=3)R 0;
  if(!irDirectOperand(b,fw,w[2]))R 0;
  b->roles[index]|=4;b->hasCalls|=IR_DYNAMIC_CALL;
  if(w[1]==(V)offsetScan || w[1]==(V)offsetEachleft)b->scans++;
  R irEmit(b,IR_CALL_ADV1,index*DT_SIZE+(I)(UI)w[1]);
}

Z I irStagedLeftOp(I op){
  R op>0 || op==IR_LOAD || op==IR_TARGET_LOAD || op==IR_GLOBAL || op==IR_CONST || op==IR_NIL || op==IR_LIST
    || op==IR_APPLY || op==IR_PRIMITIVE || op==IR_PREFIX || op==IR_NATIVE || op==IR_NATIVE_STAGED
    || op==IR_HOLE || op==IR_VERB || op==IR_DERIVED || op==IR_DERIVE
    || op==IR_LITERAL_CALLABLE || op==IR_TOP_LITERAL || op==IR_COMPOSE || op==IR_COMPOSE_LONG || op==IR_COMPOSE_WORD || op==IR_ADVERB1 || op==IR_ADVERB2
    || op==IR_CALL_ADV1 || op==IR_EACH_CHAIN || op==IR_SEEDED_CHAIN
    || op==IR_PREP_INFIX || op==IR_FINISH_INFIX || op==IR_JZ || op==IR_JUMP || op==IR_TOP_WORD;
}

Z I irNativeRight(IRBuilder *b,K fw,V *w,I n,I depth);

// Stage the right word's native transition, then the evaluated target,
// then the left noun. In particular a computed target can call code
// which observes the parent link, and a left argument may be callable.
Z I irInfix(IRBuilder *b,K fw,V *w,I n,I depth){
  I len=2;while(len<n && adverbClass(w[len]))len++;
  if(len<3 || len>=n || len>IR_CHAIN_MAX+1)R 0;
  if(!irNativeRight(b,fw,w+len,n-len,depth+1) ||
     !irTarget(b,fw,w[1],depth+1,IR_TARGET_INFIX,0) ||
     !irEmit(b,IR_PREP_INFIX,0))R 0;
  I start=b->n;
  b->noStore++;
  if(!irRawValue(b,fw,*w,depth+1,0,0))R 0;
  b->noStore--;
  // Calls may change the parent link. FINISH observes the new context.
  // Decline stores, loops and returns within the staged left operand.
  for(I i=start;i<b->n;i++)if(!irStagedLeftOp(b->code[2*i]))R 0;
  I code=irChainEncode(w+2,len-2);if(!code)R 0;
  for(I i=2;i<len;i++)if(w[i]==(V)offsetScan || w[i]==(V)offsetEachleft)b->scans++;
  b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
  R irEmit(b,IR_FINISH_INFIX,code);
}

// The legacy adverb linkage inspects the parent's parsed words to
// decide whether to join its frame. Preserve that one bit of shape
// information in immutable code, not the borrowed word pointers.
Z I irWordCapture(K fw){
  K locals=fw?kV(fw)[LOCALS]:0;
  if(!locals || !locals->n)R 0;
  K x=kK(DI(locals,0))[1];
  R !x || x->t!=7 || !kV(x)[CONJ];
}

// An indexed amendment uses the same argument-list lowering as a
// bracket application, but holes are nil (all items) rather than
// projection slots. Evaluate the entire path BEFORE the RHS, as ex2
// does. Global destinations retain the direct-name restriction.
Z I irIndexedStore(IRBuilder *b,K fw,V *w,I n,I depth,I verb,I rhs){
  if(b->noStore || (UI)*w<=DT_SIZE)R 0;
  K locals=kV(fw)[LOCALS],x=0;
  DO(locals->n,if(*w==EVP(DI(locals,i))){x=*EVP(DI(locals,i));break;})
  if(!x || x->t!=7 || x->n!=0)R 0;
  K ac=kV(x)[CONJ],c=kVC(x);
  if(!c || c->t!=-4 || c->n<2 || !*kW(x) || kW(x)[1] || !ac || ac->t!=7 || ac->n!=0)R 0;
  I slot=irSlot(b,*kW(x));
  if(slot<0){
    I global=irGlobalIndex(b,fw,*kW(x));
    if(global<0)R 0;
    slot=IR_MAX+global;b->globalStore=1;b->roles[global]|=1;
  }else if(!b->initialized[slot])R 0;
  I argc=0;
  if(!irArguments(b,ac,depth,0,&argc))R 0;
  b->general=1;
  // dot_tetradic_2 can invoke native application for general data.
  // Keep the frame entries pinned across the entire operation.
  b->hasCalls|=IR_DYNAMIC_CALL;
  // Empty indexed brackets enumerate dictionary keys before RHS; an
  // empty path on a vector is whole-value amendment.
  if(!irEmit(b,argc?IR_PATH:IR_EMPTY_PATH,argc?argc:slot) || !irEmit(b,IR_BEGIN_STORE,0))R 0;
  if(DT[verb].arity!=1){
    if(!irValueExpr(b,fw,w+rhs,n-rhs,depth+1,0))R 0;
    if(b->top && n==rhs+1 && !irEmit(b,IR_TOP_WORD,bk(w[n])!=0))R 0;
  }
  R irEmit(b,IR_AMEND,slot*DT_SIZE+verb);
}

// The right operand of ex2, unlike a raw left word, performs the
// native single-word terminal/separator transition. Do this before
// evaluating the left operand, not during a reconstructed ex2 call.
Z I irNativeRight(IRBuilder *b,K fw,V *w,I n,I depth){
  if(n!=1)R irExpr(b,fw,w,n,depth,0);
  R irRawValue(b,fw,*w,depth,0,bk(w[n])!=0) && irEmit(b,IR_TOP_WORD,bk(w[n])!=0);
}
Z I irNativeExpr(IRBuilder *b,K fw,V *w,I n,I depth,I arity){
  V verb=w[arity-1];
  b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
  if(verbsChar(verb)=='_')b->underscores++;
  if(!irNativeRight(b,fw,w+arity,n-arity,depth+1))R 0;
  if(arity==2 && !irRawValue(b,fw,*w,depth+1,0,0))R 0;
  R irEmit(b,IR_NATIVE_STAGED,(I)(UI)verb);
}
// Preserve the top-level fast array path unless a direct word can be callable.
Z I irTopCallableWord(IRBuilder *b,K fw,V word){
  if((UI)word<=DT_SIZE)R 0;
  I index=irGlobalIndex(b,fw,word);
  if(index>=0){
    K *slot=irGlobalSlot(b->context,b->globals[index]);
    R (slot && *slot && (*slot)->t==7) || ((b->roles[index]&8) && b->general);
  }
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){K x=EV(DI(locals,i));R x && xt==7 && xn==3;})
  R 0;
}

// These structural verbs accept callable values as data. For an
// argument that can materialize a callable, stage the context, then
// use the direct native kernel for ordinary data or dv_ex for callables.
Z I irCallableDataVerb(IRBuilder *b,V word,I arity){
  C c=verbsChar(word);
  R c && stringHasChar(arity==1?"#,@":b->top?",#~":",#",c);
}
Z I irMaybeCallableWord(IRBuilder *b,K fw,V word){
  if((UI)word<=DT_SIZE)R 0;
  if(irSlot(b,word)>=0 || irGlobalIndex(b,fw,word)>=0)R 1;
  K locals=kV(fw)[LOCALS];
  DO(locals->n,if(word==EVP(DI(locals,i))){K x=EV(DI(locals,i));R x && xt==7;})
  R 0;
}

// K evaluates expressions right to left, not with arithmetic precedence.
// The right operand is pushed first, the left operand second.
Z I irExpr(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn){
  if(n<1 || n>IR_MAX || depth>=IR_MAX)R 0;
  // Static derived-function values (e.g. +/ or +/') are first-class
  // objects. Keep the existing native descriptor format in CODE.
  if(n>1 && n<=IR_CHAIN_MAX && (UI)*w>=DT_VERB_OFFSET && (UI)*w<DT_SPECIAL_VERB_OFFSET){
    I i=1;while(i<n && adverbClass(w[i]))i++;
    if(i==n){
      I code=irChainEncode(w,n);if(!code)R 0;
      DO2(n-1,if(w[j+1]==(V)offsetScan || w[j+1]==(V)offsetEachleft)b->scans++)
      if(verbsChar(*w)=='_')b->underscores++;
      b->general=1;R irEmit(b,IR_DERIVED,code);
    }
  }
  // A named or computed callable followed only by adverbs is a value,
  // not a call. Capture the evaluated target now; later rebinding of a
  // global must not change this derived function's underlying object.
  if(n>1 && n<=IR_CHAIN_MAX && (UI)*w>DT_SIZE){
    I i=1;while(i<n && adverbClass(w[i]))i++;
    if(i==n){
      if(!irTarget(b,fw,*w,depth+1,IR_TARGET_BRACKET,0))R 0;
      I code=irChainEncode(w+1,n-1);if(!code)R 0;
      for(I j=1;j<n;j++)if(w[j]==(V)offsetScan || w[j]==(V)offsetEachleft)b->scans++;
      b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
      R irEmit(b,IR_DERIVE,code);
    }
  }
  if(n==1)R irOperand(b,fw,*w,depth,allowReturn,bk(w[n]));
  if(*w==offsetColon || ((UI)*w<DT_SIZE && (UI)*w>=DT_SPECIAL_VERB_OFFSET
                         && DT[(UI)*w].arity==1 && !strcmp(DT[(UI)*w].text,":"))){
    // Return is lowered only at a statement boundary, never within
    // an assignment RHS, primitive operand or argument expression.
    if(!allowReturn || b->noStore || !irExpr(b,fw,w+1,n-1,depth+1,0)
       || !irEmit(b,IR_RETURN,0))R 0;
    b->reachable=0;
    R 1;
  }
  if(n>=3 && w[1]==offsetColon){
    I slot=irSlot(b,*w);
    if(b->noStore)R 0;
    if(slot<0){
      I global=irGlobalIndex(b,fw,*w);
      if(global<0)R irIndexedStore(b,fw,w,n,depth,(I)(UI)offsetColon,2);
      slot=IR_MAX+global;b->globalStore=1;b->roles[global]|=b->top?8:1;
    }
    if(!irEmit(b,IR_BEGIN_STORE,0))R 0;
    // The assignment RHS is evaluated by ex1, including its single-word
    // terminal/separator behavior. Restrict new capture values to direct
    // local assignments; nested argument/return contexts remain on words.
    if(!(depth==0 && slot<IR_MAX && n==3 && irCaptureOperand(b,fw,w[2],bk(w[n])))
       && !irValueExpr(b,fw,w+2,n-2,depth+1,0))R 0;
    if(b->top && n==3 && !irEmit(b,IR_TOP_WORD,bk(w[n])!=0))R 0;
    if(!irEmit(b,IR_STORE,slot))R 0;
    if(slot<IR_MAX)b->initialized[slot]=1;
    R 1;
  }
  if(n>=3 && w[2]==offsetColon && (irOrdinary(w[1],1) || irOrdinary(w[1],2))){
    I slot=irSlot(b,*w),op=(I)(UI)w[1],arity=DT[op].arity;
    if(b->noStore || (arity==1?n!=3:n<4))R 0;
    if(slot<0){
      I global=irGlobalIndex(b,fw,*w);
      if(global<0)R irIndexedStore(b,fw,w,n,depth,op,3);
      slot=IR_MAX+global;b->globalStore=1;b->roles[global]|=1;
    }else if(!b->initialized[slot])R 0;
    if(irVerb(w[1],2)){
      R irEmit(b,IR_BEGIN_STORE,0) && irExpr(b,fw,w+3,n-3,depth+1,0)
        && (!b->top || n!=4 || irEmit(b,IR_TOP_WORD,bk(w[n])!=0))
        && irEmit(b,IR_MODIFY,slot*DT_SIZE+op);
    }
    // A nonindexed amendment has an empty path even for a dictionary.
    b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
    if(!irEmit(b,IR_PATH,0) || !irEmit(b,IR_BEGIN_STORE,0))R 0;
    if(arity==2){
      if(!irValueExpr(b,fw,w+3,n-3,depth+1,0))R 0;
      if(b->top && n==4 && !irEmit(b,IR_TOP_WORD,bk(w[n])!=0))R 0;
    }
    if(verbsChar(w[1])=='_')b->underscores++;
    R irEmit(b,IR_AMEND,slot*DT_SIZE+op);
  }
  if(n>=4 && (irArrayVerb(w[0],1) || irArrayVerb(w[0],2)) && adverbClass(w[1]) && adverbClass(w[2])){
    I len=1;while(len<n && adverbClass(w[len]))len++;
    if(len>=n || !irChainValid(w,len))R 0;
    I code=irChainEncode(w,len);if(!code)R 0;
    if(w[1]==(V)offsetScan)b->scans++;
    if(verbsChar(w[0])=='_')b->underscores++;
    b->hasListAdverb=1;
    R irExpr(b,fw,w+len,n-len,depth+1,0) && irEmit(b,IR_EACH_CHAIN,code);
  }
  if(n>=3 && irAdverb(w[0],w[1],1))
    R irExpr(b,fw,w+2,n-2,depth+1,0) && irEmitAdverb(b,w[0],w[1],1);
  // ex2 only considers an infix application when its first word is
  // not a raw verb. In particular &,/x is &(,/x), not a dyadic
  // ,/ whose left operand is the primitive &:; the latter would
  // materialize a callable as a noun and silently build projections.
  // The same distinction applies to named adverbs and ordinary dyads.
  if(n>=5 && (UI)*w>DT_SIZE && adverbClass(w[2]) && adverbClass(w[3]) &&
     (w[2]==(V)offsetOver || w[2]==(V)offsetScan) && irArrayVerb(w[1],2)){
    I len=2;while(len<n && adverbClass(w[len]))len++;
    if(len>=n || !irSeededChainValid(w+1,len-1))R 0;
    I code=irChainEncode(w+1,len-1);if(!code)R 0;
    if(w[2]==(V)offsetScan)b->scans++;
    if(verbsChar(w[1])=='_')b->underscores++;
    b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
    // The raw primitive target has no dyadic context of its own.
    // Stage the RHS's single-word transition before loading the left.
    R irNativeRight(b,fw,w+len,n-len,depth+1) &&
      irRawValue(b,fw,*w,depth+1,0,0) && irEmit(b,IR_SEEDED_CHAIN,code);
  }
  if(n>=4 && (UI)*w>DT_SIZE && irAdverb(w[1],w[2],2))
    R irExpr(b,fw,w+3,n-3,depth+1,0) && irOperand(b,fw,*w,depth,0,0)
      && irEmitAdverb(b,w[1],w[2],2);
  if((UI)w[0]>DT_SIZE && adverbClass(w[1])){
    // Keep the proven direct named-adverb specialization. General prefix
    // calls evaluate the complete RHS before resolving the target.
    if(irCallableAdverbCandidate(b,fw,w,n))R irCallableAdverb(b,fw,w,n);
    R irPrefix(b,fw,w,n,depth);
  }
  if(n>=4 && (UI)*w>DT_SIZE && (UI)w[1]>DT_SIZE && adverbClass(w[2])){
    // Evaluate the target and both operands in native order, even for
    // a named brace. Parameter values can change type on warm calls.
    R irInfix(b,fw,w,n,depth);
  }
  if(irOrdinary(*w,1) && (!irArrayVerb(*w,1) ||
       (irCallableDataVerb(b,*w,1) && (n>2 || irMaybeCallableWord(b,fw,w[1]))) ||
       (b->top && n==2 && irTopCallableWord(b,fw,w[1]))))
    R irNativeExpr(b,fw,w,n,depth,1);
  if(n>=3 && irOrdinary(w[1],2) && (UI)*w>DT_SIZE &&
       (!irArrayVerb(w[1],2) ||
        (irCallableDataVerb(b,w[1],2) && (n>3 || irMaybeCallableWord(b,fw,*w) || irMaybeCallableWord(b,fw,w[2]))) ||
        (b->top && (irTopCallableWord(b,fw,*w) ||
         (n==3 && irTopCallableWord(b,fw,w[2]))))))
    R irNativeExpr(b,fw,w,n,depth,2);
  if(irArrayVerb(*w,1))
    R irExpr(b,fw,w+1,n-1,depth+1,0) && irEmit(b,(I)(UI)*w,0);
  if(n>=3 && (UI)*w>DT_SIZE && irArrayVerb(w[1],2))
    R irExpr(b,fw,w+2,n-2,depth+1,0) && irOperand(b,fw,*w,depth,0,0)
      && irEmit(b,(I)(UI)w[1],0);
  if(irOrdinary(*w,1)){
    b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
    if(verbsChar(*w)=='_')b->underscores++;
    R irExpr(b,fw,w+1,n-1,depth+1,0) && irEmit(b,IR_NATIVE,(I)(UI)*w);
  }
  if(n>=3 && (UI)*w>DT_SIZE && irOrdinary(w[1],2)){
    b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
    if(verbsChar(w[1])=='_')b->underscores++;
    R irExpr(b,fw,w+2,n-2,depth+1,0) && irOperand(b,fw,*w,depth,0,0)
      && irEmit(b,IR_NATIVE,(I)(UI)w[1]);
  }
  if(n==2 && (UI)w[0]>DT_SIZE)R irPrefix(b,fw,w,n,depth);
  R 0;
}

// A function body is a left-to-right sequence of right-to-left
// expressions. Discard each non-final result, including empty statements.
Z I irSequence(IRBuilder *b,K fw,V *w,I n,I depth,I allowReturn){
  I start=0,end;
  if(n>IR_MAX || depth>=IR_MAX)R 0;
  for(;;){
    end=start;while(end<n && !bk(w[end]))end++;
    I word=b->top && end-start==1;
    I guard=word && end!=n;
    if(guard && !irEmit(b,IR_ERROR_ENTER,0))R 0;
    if(end==start){if(!irEmit(b,IR_NIL,0))R 0;}
    else if(!(depth==0 && end-start==1 && irCaptureOperand(b,fw,w[start],end!=n))
            && !irValueExpr(b,fw,w+start,end-start,depth,allowReturn))R 0;
    if(word && !irEmit(b,IR_TOP_WORD,end!=n))R 0;
    if(guard && !irEmit(b,IR_ERROR_EXIT,0))R 0;
    if(!b->reachable || end==n)R 1;
    if(!irEmit(b,IR_NEXT,b->top && depth==0))R 0;
    start=end+1;
  }
}

// Verify operand, assignment, error-scope and prepared-target state at every reachable
// instruction, including back edges. A return may leave active do
// counters behind; the executor releases every remaining operand.
// prepared is the innermost PREP instruction index plus one. Its
// incoming state supplies both the protected height and the outer link;
// this persistent chain avoids a variable-size verifier state at joins.
typedef struct {I sp,stores,scopes,prepared;} IRState;
Z I irReach(I target,IRState state,I n,IRState *states,I *queue,I *end){
  if(target<0 || target>n || state.sp<0 || state.sp>IR_MAX
     || state.stores<0 || state.stores>IR_MAX || state.scopes<0 || state.scopes>IR_MAX
     || state.prepared<0 || state.prepared>n)R 0;
  IRState *old=states+target;
  if(old->sp>=0)R old->sp==state.sp && old->stores==state.stores && old->scopes==state.scopes && old->prepared==state.prepared;
  *old=state;queue[(*end)++]=target;
  R 1;
}
Z I irVerify(IRBuilder *b){
  IRState states[IR_MAX+1],initial={0,0,0,0};
  I queue[IR_MAX+1],end=0;
  DO(IR_MAX+1,states[i].sp=-1)
  if(!irReach(0,initial,b->n,states,queue,&end))R 0;
  for(I i=0;i<end;i++){
    I pc=queue[i],need=0,delta=0,next=pc+1;
    IRState state=states[pc];
    if(pc==b->n){if(state.sp!=1 || state.stores || state.scopes || state.prepared)R 0;continue;}
    I op=b->code[2*pc],arg=b->code[2*pc+1];
    I protected=state.prepared?states[state.prepared-1].sp:0;
    if(state.sp<protected)R 0;
    if(protected && op!=IR_FINISH_INFIX && !irStagedLeftOp(op))R 0;
    SW(op){
      CSR(IR_LOAD,) CSR(IR_TARGET_LOAD,) CSR(IR_GLOBAL,) CSR(IR_CONST,) CSR(IR_HOLE,) CS(IR_NIL,delta=1)
      CSR(IR_CAPTURE_BREAK,) CSR(IR_CAPTURE,) CS(IR_LITERAL_CALLABLE,if(arg<0 || arg>=b->nc || b->constants[arg]->t!=7 || b->constants[arg]->n!=3)R 0;delta=1)
      CS(IR_COMPOSE,{V w[IR_CHAIN_MAX+1];if(irComposeCode(arg,w,&need)<0)R 0;delta=1-need;})
      CS(IR_COMPOSE_LONG,if(!irComposeLong(b->code+2*(pc+1),b->n-pc-1,arg,&need))R 0;delta=1-need;next+=arg)
      CS(IR_COMPOSE_WORD,R 0)
      CS(IR_TOP_LITERAL,if(!b->top || arg<0 || arg>=b->nc || b->constants[arg]->t!=7 || b->constants[arg]->n!=3)R 0;delta=1)
      CS(IR_VERB,if(arg<DT_VERB_OFFSET || arg>=DT_SPECIAL_VERB_OFFSET)R 0;delta=1)
      CS(IR_DERIVED,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(arg,w);
        if(start<0 || start>=IR_CHAIN_MAX-1 || (UI)w[start]<DT_VERB_OFFSET || (UI)w[start]>=DT_SPECIAL_VERB_OFFSET)R 0;
        for(I j=start+1;j<IR_CHAIN_MAX;j++)if(!adverbClass(w[j]))R 0;delta=1;})
      CS(IR_BEGIN_STORE,state.stores++)
      CS(IR_ERROR_ENTER,state.scopes++)
      CS(IR_ERROR_EXIT,state.scopes--)
      CSR(IR_STORE,) CS(IR_MODIFY,need=1;state.stores--)
      CS(IR_AMEND,need=DT[arg%DT_SIZE].arity==1?1:2;delta=1-need;state.stores--)
      CS(IR_EMPTY_PATH,if(arg<0 || arg>=2*IR_MAX)R 0;delta=1)
      CSR(IR_NATIVE_STAGED,) CS(IR_NATIVE,if(!irOrdinary((V)(L)arg,1) && !irOrdinary((V)(L)arg,2))R 0;need=DT[arg].arity;delta=1-need)
      CS(IR_DERIVE,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(arg,w);if(start<1 || start>=IR_CHAIN_MAX)R 0;
        for(I j=start;j<IR_CHAIN_MAX;j++)if(!adverbClass(w[j]))R 0;need=1;})
      CSR(IR_ADVERB1,) CS(IR_ADVERB2,
        need=op==IR_ADVERB1?1:2;delta=1-need;
        if(arg<0 || !irAdverb((V)(L)(arg/DT_SIZE),(V)(L)(arg%DT_SIZE),need))R 0;)
      CS(IR_CALL_ADV1,
        need=1;
        if(arg<0 || arg/DT_SIZE>=b->ng || !adverbClass((V)(L)(arg%DT_SIZE)))R 0;)
      CS(IR_EACH_CHAIN,V w[IR_CHAIN_MAX+1];I start=irChainDecode(arg,w);need=1;
        if(start<0 || !irChainValid(w+start,IR_CHAIN_MAX-start))R 0;)
      CS(IR_SEEDED_CHAIN,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(arg,w);need=2;delta=-1;
        if(start<0 || !irSeededChainValid(w+start,IR_CHAIN_MAX-start))R 0;})
      CS(IR_TOP_WORD,if(arg<0 || arg>1)R 0;need=1)
      CSR(IR_NEXT,) CS(IR_POP,need=1;delta=-1)
      CS(IR_SELF,if(arg<1 || arg!=b->arity)R 0;need=arg;delta=1-need)
      CS(IR_APPLY,if(arg<0 || arg>=IR_MAX)R 0;need=arg+1;delta=-arg)
      CS(IR_PREP_INFIX,if(arg)R 0;need=2;state.prepared=pc+1)
      CSR(IR_FINISH_INFIX,) CS(IR_PREFIX,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(arg,w);
        if(start<1 || (op!=IR_PREFIX && start==IR_CHAIN_MAX))R 0;
        for(I j=start;j<IR_CHAIN_MAX;j++)if(!adverbClass(w[j]))R 0;
        if(op==IR_FINISH_INFIX){
          if(!protected || state.sp!=protected+1)R 0;
          state.prepared=states[state.prepared-1].prepared;
          // Even FINISH must not consume an outer suspended operand.
          protected=state.prepared?states[state.prepared-1].sp:0;
        }
        need=op==IR_PREFIX?2:3;delta=1-need;})
      CS(IR_PRIMITIVE,if(arg/IR_MAX<DT_VERB_OFFSET || arg/IR_MAX>=DT_SPECIAL_VERB_OFFSET )R 0;
        need=arg%IR_MAX;delta=1-need)
      CSR(IR_LIST,) CS(IR_PATH,if(arg<0 || arg>=IR_MAX)R 0;need=arg;delta=1-need)
      CS(IR_RETURN,if(state.sp<1 || state.stores)R 0;continue;)
      CS(IR_JUMP,if((protected && arg<=pc) || !irReach(arg,state,b->n,states,queue,&end))R 0;continue;)
      CSR(IR_JZ,) CSR(IR_DO_ENTER,) CS(IR_DO_NEXT,
        if(state.sp<=protected || (protected && arg<=pc))R 0;
        IRState branch=state;branch.sp-=op!=IR_DO_NEXT;
        if(!irReach(arg,branch,b->n,states,queue,&end))R 0;
        delta=op==IR_DO_ENTER?0:-1;)
      CD: if(op<=0 || op>=DT_SIZE)R 0;
        need=DT[op].arity;if(need!=1 && need!=2)R 0;delta=1-need;
    }
    if(state.sp<need || (protected && state.sp-need<protected))R 0;
    state.sp+=delta;
    if(!irReach(next,state,b->n,states,queue,&end))R 0;
  }
  R 1;
}

Z I irFrame(K f,K tree){
  K p=kV(f)[PARAMS],s=kV(f)[LOCALS];
  if(!tree || tree->t!=5 || tree->n!=p->n+s->n || tree->n>IR_MAX)R 0;
  DO(tree->n,
     K e=DI(tree,i);K expected=i<p->n?DI(p,i):DI(s,i-p->n);
     if(*kS(kK(e)[0])!=*kS(kK(expected)[0]))R 0)
  R 1;
}

// A captured function's CACHE_IR is a two-element layout memo:
// [layout; program]. The actual environment is the owning native
// CACHE_TREE; the layout contains only interned symbols, never pointers
// into the expandable dictionary. Native context changes may replace or
// extend that dictionary; a different layout must use the word evaluator.
Z K irCaptureCache(K f){
  K cache=kV(f)[CACHE_IR];
  R cache && cache->t==0 && cache->n==2?cache:0;
}
Z I irCaptureShape(K f,K tree){
  K p=kV(f)[PARAMS],s=kV(f)[LOCALS];
  if(!tree || tree->t!=5 || s->n || tree->n<=p->n || tree->n>IR_MAX)R 0;
  DO(p->n,if(*kS(kK(DI(tree,i))[0])!=*kS(kK(DI(p,i))[0]))R 0)
  R 1;
}
Z I irCaptureLayoutMatches(K cache,K tree){
  if(!cache)R 0;
  K layout=kK(cache)[0];
  if(!layout || layout->t!=-4 || layout->n!=tree->n)R 0;
  DO(tree->n,if(kS(layout)[i]!=*kS(kK(DI(tree,i))[0]))R 0)
  R 1;
}
Z I irCaptureFrame(K f,K tree){
  R irCaptureShape(f,tree) && irCaptureLayoutMatches(irCaptureCache(f),tree);
}
Z I irExecutableFrame(K f,K tree){
  R irCaptureCache(f)?irCaptureFrame(f,tree):irFrame(f,tree);
}
Z I irAttachCapture(K f,K template){
  K tree=kV(f)[CACHE_TREE];
  if(kV(f)[CACHE_IR] || !irCaptureShape(f,tree))R 1;
  // Share one immutable layout/program memo per template. An instance
  // with a different native capture shape receives its own memo. The
  // actual captured dictionary and values are never stored in either.
  K memo=irCaptureCache(template);
  if(irCaptureLayoutMatches(memo,tree)){kV(f)[CACHE_IR]=ci(memo);R 1;}
  K cache=newK(0,2),layout=newK(-4,tree->n);M(cache,layout)
  DO(tree->n,kS(layout)[i]=*kS(kK(DI(tree,i))[0]))
  kK(cache)[0]=layout;
  kV(f)[CACHE_IR]=cache;
  if(!kV(template)[CACHE_IR])kV(template)[CACHE_IR]=ci(cache);
  R 1;
}

Z I irBuild(K f,K fw,K tree,S source,I top,IRBuilder *b){
  // The parser materializes system names such as _t into LOCALS; those
  // must not be frozen as literals. Leave these bodies on the word path.
  K c=fw?kVC(fw):0;
  if(!top)source=kC(kVC(f));
  if(!c || c->t!=-4)R 0;
  I scans=0;for(S u=source;*u;u++)if(*u=='\\')scans++;
  I underscores=0;
  for(S u=source;*u;u++)if(*u=='_'){
    if(u[1]=='f' && !isalnum((UC)u[2]) && u[2]!='_')continue;
    if(isalnum((UC)u[1]) || u[1]=='_')R 0;
    underscores++;
  }
  I n=0;while(n<c->n && kW(fw)[n])n++;
  if(n==c->n)R 0;
  b->n=b->nc=b->ng=b->noStore=b->globalStore=b->hasCalls=b->scans=b->underscores=b->hasListAdverb=b->hasStore=b->general=0;b->reachable=1;b->tree=tree;b->context=kV(f)[CONTeXT];b->top=top;
  memset(b->initialized,0,sizeof(b->initialized));
  K params=kV(f)[PARAMS];b->arity=top?0:params->n;
  memset(b->initialized,1,b->arity);
  I captured=!top && irCaptureFrame(f,tree);
  // Captured availability is a runtime property. A shared layout must
  // not specialize to one instance's values (including NULL entries).
  if(captured)memset(b->initialized+params->n,1,tree->n-params->n);
  // A raw backslash must actually have lowered to scan or each-left;
  // never compile a debugger/system backslash or an unrecognized form.
  // Likewise standalone underscores must become floor/drop/cut; names
  // such as _t must never be treated as captured numeric literals.
  I topData=0;
  if(top){
    // Lower and verify the whole source entry, including calls inside
    // controls. The native application bridge handles projections and
    // derived descriptors and parser-owned brace values.
    if(!n || !irSequence(b,fw,kW(fw),n,0,0) || b->n<2)R 0;
    if(b->n==2 && b->code[2]==IR_TOP_WORD &&
       (b->code[0]==IR_CONST || b->code[0]==IR_GLOBAL || b->code[0]==IR_NIL))R 0;
    for(I i=0;i<b->n;i++){
      I op=b->code[2*i],arg=b->code[2*i+1];
      if(op>0 || op==IR_CONST || op==IR_GLOBAL || op==IR_NIL || op==IR_LIST ||
         op==IR_ADVERB1 || op==IR_ADVERB2 || op==IR_EACH_CHAIN || op==IR_SEEDED_CHAIN ||
         op==IR_TOP_WORD || op==IR_BEGIN_STORE || op==IR_NEXT || op==IR_POP ||
         op==IR_PATH || op==IR_EMPTY_PATH || op==IR_ERROR_ENTER || op==IR_ERROR_EXIT ||
         op==IR_JZ || op==IR_JUMP || op==IR_DO_ENTER || op==IR_DO_NEXT ||
         op==IR_HOLE || op==IR_VERB || op==IR_DERIVED || op==IR_DERIVE ||
         op==IR_TOP_LITERAL || op==IR_COMPOSE || op==IR_COMPOSE_LONG || op==IR_COMPOSE_WORD || op==IR_NATIVE || op==IR_NATIVE_STAGED ||
         op==IR_CALL_ADV1 || op==IR_PREFIX ||
         op==IR_PREP_INFIX || op==IR_FINISH_INFIX)continue;
      if(op==IR_STORE){if(arg<IR_MAX)R 0;continue;}
      if(op==IR_AMEND || op==IR_MODIFY){
        I slot=arg/DT_SIZE;V verb=(V)(L)(arg%DT_SIZE);
        if(slot<IR_MAX || (verb!=offsetColon && !irOrdinary(verb,1) && !irOrdinary(verb,2)))R 0;
        continue;
      }
      if(op==IR_APPLY)continue;
      if(op==IR_PRIMITIVE){
        I verb=arg/IR_MAX,argc=arg%IR_MAX;
        if(!irOrdinary((V)(L)verb,DT[verb].arity) || argc>valence((V)(L)verb))R 0;
        continue;
      }
      R 0;
    }
    topData=1;

  }else if(!irSequence(b,fw,kW(fw),n,0,1))R 0;
  if(b->scans!=scans || b->underscores!=underscores || !irVerify(b))R 0;
  // Captured layouts use the same verified path and native callable
  // bridges as plain frames. The activation pins each entry across
  // calls, while the memo owns only exact ordered slot names. Global
  // reads use the defining context and ordinary name/role metadata.
  // Numeric global augmentation shares the ordinary binding resolver.
  // Leave other global writes and new inner declarations conservative.
  if(captured){
    if(b->globalStore){
      for(I i=0;i<b->n;i++){
        I op=b->code[2*i],slot=b->code[2*i+1];
        if(op==IR_AMEND || op==IR_MODIFY)slot/=DT_SIZE;
        else if(op!=IR_STORE)continue;
        if(slot>=IR_MAX && op!=IR_MODIFY)R 0;
      }
      // A late type change could enter native amendment. Do not retain
      // any borrowed namespace slots across that operation.
      b->hasCalls|=IR_DYNAMIC_CALL;
    }
    for(I i=0;i<b->n;i++){
      I op=b->code[2*i];
      if(op>0 || op==IR_LOAD || op==IR_TARGET_LOAD || op==IR_CONST || op==IR_GLOBAL ||
         op==IR_NIL || op==IR_POP || op==IR_NEXT || op==IR_BEGIN_STORE || op==IR_STORE ||
         op==IR_MODIFY || op==IR_APPLY || op==IR_LIST || op==IR_HOLE ||
         op==IR_AMEND || op==IR_PATH || op==IR_EMPTY_PATH ||
         op==IR_PREFIX || op==IR_PRIMITIVE || op==IR_DERIVE || op==IR_DERIVED ||
         op==IR_VERB || op==IR_NATIVE_STAGED || op==IR_TOP_WORD ||
         op==IR_COMPOSE || op==IR_COMPOSE_LONG || op==IR_COMPOSE_WORD ||
         op==IR_CAPTURE || op==IR_CAPTURE_BREAK || op==IR_LITERAL_CALLABLE ||
         op==IR_PREP_INFIX || op==IR_FINISH_INFIX || op==IR_SEEDED_CHAIN ||
         op==IR_JZ || op==IR_JUMP || op==IR_DO_ENTER || op==IR_DO_NEXT || op==IR_RETURN ||
         op==IR_ERROR_ENTER || op==IR_ERROR_EXIT || op==IR_CALL_ADV1 ||
         op==IR_ADVERB1 || op==IR_ADVERB2 || op==IR_EACH_CHAIN)continue;
      R 0;
    }
  }
  // Compare actual parser-resolved ancestor slots, not the
  // spelling of relative, absolute or attribute paths. Sibling and
  // independent bindings are safe even with calls. Reject a source entry
  // that explicitly accesses and overwrites overlapping paths; runtime
  // accesses always resolve the live namespace again after calls.
  I liveWrites=0;
  if(b->globalStore){
    I qualified=0;
    DO(b->ng,if(strchr(b->globals[i],'.'))qualified=1)
    if(qualified){
      liveWrites=1;b->general=1;b->hasCalls|=IR_DYNAMIC_CALL;
      for(I i=0;i<b->n;i++){
        I op=b->code[2*i],slot=b->code[2*i+1];
        if(op==IR_AMEND || op==IR_MODIFY)slot/=DT_SIZE;
        else if(op!=IR_STORE)continue;
        if(slot<IR_MAX)continue;
        if(slot>=IR_MAX+b->ng)R 0;
        S name=b->globals[slot-IR_MAX];
        K *dest=irGlobalSlot(b->context,name);
        if(!dest || dest==&KTREE)R 0;
        DO(b->ng,S other=b->globals[i];K *ref=irGlobalSlot(b->context,other);
          I seen=0;
          if(!ref)R 0;
          if(ref==dest)continue;
          irGlobalPath(b->context,other,dest,&seen,0);
          irGlobalPath(b->context,name,ref,&seen,0);
          if(seen)R 0;
        )
      }
    }
  }
  if(top)b->hasCalls|=IR_DYNAMIC_CALL;
  b->flags=b->hasCalls | (b->general?IR_GENERAL:0) | (b->hasListAdverb && !b->hasCalls && !b->hasStore?IR_LIST_ARGS:0) | (irWordCapture(fw)?IR_WORD_CAPTURE:0) | (topData?IR_TOP_DATA:0) | (liveWrites?IR_LIVE_WRITES:0);
  R 1;
}

// A captured layout is immutable. Summarize entry requirements once,
// so a warm call checks slots, not the entire instruction stream.
enum {IR_SLOT_READ=1,IR_SLOT_TARGET=2,IR_SLOT_WRITE=4,IR_SLOT_PATH=8};
Z I irCaptureRoles(IRBuilder *b,I *roles,I n){
  DO(b->n,
     I op=b->code[2*i];I slot=b->code[2*i+1];I role=0;
     if(op==IR_MODIFY || op==IR_AMEND)slot/=DT_SIZE;
     SW(op){
       CS(IR_LOAD,role=IR_SLOT_READ)
       CS(IR_TARGET_LOAD,role=IR_SLOT_TARGET)
       CSR(IR_STORE,) CS(IR_MODIFY,role=IR_SLOT_WRITE)
       CSR(IR_EMPTY_PATH,) CS(IR_AMEND,role=IR_SLOT_PATH)
     }
     if(role){
       // Global augmentation uses the separate global-role vector.
       if(op==IR_MODIFY && slot>=IR_MAX && slot<IR_MAX+b->ng)continue;
       if(slot<0 || slot>=n)R 0;
       roles[slot]|=role;
     })
  R 1;
}
Z K irCompile(K f,K fw,K tree){
  IRBuilder b; if(!irBuild(f,fw,tree,0,0,&b))R _n();
  K ir=newK(0,4);U(ir)
  I slots=irCaptureFrame(f,tree)?tree->n:0;
  K ops=newK(-1,2*b.n),constants=newK(0,b.nc),globals=newK(-4,b.ng),roles=newK(-1,b.ng+1+slots);M(ir,ops,constants,globals,roles)
  if(slots){
    memset(kI(roles)+b.ng+1,0,slots*sizeof(I));
    if(!irCaptureRoles(&b,kI(roles)+b.ng+1,slots)){
      cd(ir);cd(ops);cd(constants);cd(globals);cd(roles);R _n();
    }
  }
  memcpy(kI(ops),b.code,2*b.n*sizeof(I));
  DO(b.nc,K x=b.constants[i];K value=xt==7?kclone(x):ci(x);
     kK(constants)[i]=value;
     if(!value){cd(ir);cd(ops);cd(constants);cd(globals);cd(roles);R 0;}
     if(xt==7 && irIndependentLiteral(x)){
       // A one-element owning memo cell is shared by all clones. It
       // contains only a published program (or nil), never an activation.
       K memo=newK(0,1);
       if(!memo){cd(ir);cd(ops);cd(constants);cd(globals);cd(roles);R 0;}
       KSET(kV(value)[CACHE_IR],memo);
     })
  memcpy(kS(globals),b.globals,b.ng*sizeof(S));
  memcpy(kI(roles),b.roles,b.ng*sizeof(I));kI(roles)[b.ng]=b.flags;
  kK(ir)[0]=ops;kK(ir)[1]=constants;kK(ir)[2]=globals;kK(ir)[3]=roles;
  R ir;
}

// A top-level program borrows constants from the live parsed words and
// uses the verified builder arrays directly. Cached brace programs retain
// their owning K representation; both execute the very same instruction
// stream. No temporary program/pool/list allocations for a source entry.
typedef struct {
  I *code,*roles,n,ng,flags;
  K *constants;
  S *names;
} IRProgram;
Z IRProgram irView(K ir){
  K names=kK(ir)[2],roles=kK(ir)[3],ops=kK(ir)[0];
  IRProgram p={kI(ops),kI(roles),ops->n,names->n,kI(roles)[names->n],kK(kK(ir)[1]),kS(names)};
  R p;
}
Z I irBindingsReady(IRProgram *p,K f,K **globals){
  DO(p->ng,K *slot=irGlobalSlot(kV(f)[CONTeXT],p->names[i]);
     if(!slot || !*slot)R 0;
     I role=p->roles[i];
     if(p->flags&IR_TOP_DATA){
       K value=*slot;
       if((role&4) && (value->t!=7 || value->n!=3))R 0;
       // Roles: direct data=1, application=2, named adverb=4,
       // simple store=8, ex1 callable value=16.
       if(value->t==7 && (!(role&(2|4|8|16)) || (role&1) || value->n<1 || value->n>3))R 0;
       globals[i]=0;continue;
     }
     if((role&8) && (*slot)->t!=6 && !irNumeric(*slot))R 0;
     if((role&1) && !irNumeric(*slot) && (!(p->flags&IR_GENERAL) || (*slot)->t==7))R 0;
     if((role&(2|16)) && ((*slot)->t==7 && ((*slot)->n<1 || (*slot)->n>3)))R 0;
     if((role&4) && ((*slot)->t!=7 || (*slot)->n!=3))R 0;
     globals[i]=(p->flags&IR_CALL_MASK)?0:slot)
  R 1;
}
Z I irGlobalsReady(K ir,K f,K **globals){
  IRProgram p=irView(ir);R irBindingsReady(&p,f,globals);
}

Z I irReady(K ir,K f,K tree,K **globals){
  if(reactiveEnabled || !KONA_IR || !ir || ir->t!=0 || ir->n!=4 || !irExecutableFrame(f,tree) || fsf || encp || cls || fer
     || debugLive() || debugStepping() || fCheck || KONA_DEBUG || KONA_APL_DYAD || !strcmp(fBreak,"s"))R 0;
  K p=kV(f)[PARAMS];
  // Pure primitive chains and join-over may consume materialized nested arrays.
  // Check only the top-level type; native kernels own element validation.
  I lists=kI(kK(ir)[3])[kK(ir)[2]->n]&IR_LIST_ARGS;
  I general=kI(kK(ir)[3])[kK(ir)[2]->n]&IR_GENERAL;
  if(irCaptureCache(f)){
    // Only the captured slots actually read by the program require a
    // value. Unused outer locals may have been uninitialized at capture.
    K roles=kK(ir)[3];I offset=kK(ir)[2]->n+1;
    if(roles->n!=offset+tree->n)R 0;
    DO(tree->n,
      I role=kI(roles)[offset+i];if(!role)continue;
      K value=EV(DI(tree,i));
      if(irNumeric(value))continue;
      if(!value || (role&IR_SLOT_WRITE))R 0;
      if((role&IR_SLOT_TARGET) && value->t==7 && (value->n<1 || value->n>3))R 0;
      if((role&IR_SLOT_READ) && !((general && value->t!=7) || (lists && value->t==0)))R 0;
      if((role&IR_SLOT_PATH) && value->t>6)R 0;
    )
  }
  DO(p->n,K x=*EVP(DI(tree,i));if(!irNumeric(x) && !(lists && x && x->t==0)
    && !(general && x && (x->t!=7 || (x->n>=1 && x->n<=3))))R 0)
  R irGlobalsReady(ir,f,globals);
}

typedef struct IRActivation {K f,ir;I evictedWords;struct IRActivation *prev;} IRActivation;
Z KONA_TLS IRActivation *irActive=0;
Z KONA_TLS I irCalls=0;

Z I irIsActive(K f){
  for(IRActivation *a=irActive;a;a=a->prev)if(a->f==f)R 1;
  R 0;
}

// An active compiled parent logically has parsed words even when its
// disposable cache was evicted. Only the legacy adverb context tests
// use these helpers; no pointer to an evicted word list is fabricated.
Z IRActivation *irEvictedWords(K f){
  for(IRActivation *a=irActive;a;a=a->prev)if(a->f==f)R a->evictedWords?a:0;
  R 0;
}
// Explicit native invalidation differs from entering IR with a disposed
// cache: after a capture transition the parent must really look cold.
Z void irInvalidateWords(K f){
  KSET(kV(f)[CACHE_WD],0);
  for(IRActivation *a=irActive;a;a=a->prev)if(a->f==f){a->evictedWords=0;break;}
}
Z I irParentWords(K f){
  R RDK(kV(f)[CACHE_WD]) || irEvictedWords(f);
}
Z I irParentCapture(K f){
  K fw=RDK(kV(f)[CACHE_WD]);
  if(fw)R irWordCapture(fw);
  IRActivation *a=irEvictedWords(f);
  R a && (kI(kK(a->ir)[3])[kK(a->ir)[2]->n]&IR_WORD_CAPTURE);
}

// Native call linkage may replace a callee's frame with a joined
// dictionary. A cached word list borrows addresses of the old entries;
// even a body starting with two raw verbs (e.g. +/x) can read them on
// its next invocation. Invalidate before dropping the old dictionary.
// Immutable IR retains slot indices and checks the new layout on entry.
Z void replaceCallTree(K f,K tree){
  if(kV(f)[CACHE_TREE]!=tree)irInvalidateWords(f);
  KSET(kV(f)[CACHE_TREE],tree);
}

// Common dyadic target/left preparation, in the same order as ex2.
// Neither this helper nor bytecode borrows a pointer into a joined tree.
Z void dyadicContext(K value){
  if(value>(K)DT_SIZE && value->t==7 && value->n==3){
    VCHK(value);
    if(prnt && kV(prnt)[CACHE_TREE] && irParentWords(prnt) && !kK(value)[LOCALS]->n){
      if(kK(prnt)[CACHE_TREE]->n){
        replaceCallTree(value,Djoin(kV(value)[PARAMS],kV(prnt)[CACHE_TREE]));
        fsf=1;
      }else if(kV(prnt)[CONJ]){
        replaceCallTree(value,Djoin(kV(value)[PARAMS],kV(prnt)[CACHE_TREE]));
      }
    }
    KSET(prnt,ci(value))
  }
}

// Copy a native capture environment in one pass. The former sequence
// unmade both dictionaries (kcopy), joined the lists, and made a new
// dictionary, retaining the already copied values. Copy the entries
// directly into the final dictionary instead. kcopy preserves the
// existing deep-list/dictionary and function-clone semantics, including
// the legacy rule that cloned functions lose their captured tree.
Z K braceEnvironment(K params,K captured){
  I prefix=params?params->n:0;
  K tree=newK(5,prefix+captured->n);U(tree)
  DO(tree->n,
     K entry=i<prefix?DI(params,i):DI(captured,i-prefix);
     K copy=kcopy(entry);if(!copy){cd(tree);R 0;}
     kK(tree)[i]=copy)
  R tree;
}

// Consumes the value returned by single-word evaluation. A capture
// owns a private dictionary of parameter entries and captured values;
// it never borrows the active frame or any parsed-word entry address.
// Both the interpreter and IR use this exact legacy context transition.
Z K braceValueContext(K z){
  if(z>(K)DT_SIZE && z->t==7 && z->n==3){
    if(prnt && kV(z)[PARAMS] && kV(prnt)[CACHE_TREE] &&
       !kV(z)[CACHE_TREE] && !kK(z)[LOCALS]->n){
      if(encp==0 || encp==1){
        K environment=braceEnvironment(encp?0:kV(z)[PARAMS],kV(prnt)[CACHE_TREE]);
        M(environment,z)
        kV(z)[CACHE_TREE]=environment;
      }
      irInvalidateWords(prnt);
    }
    if(prnt && kV(prnt)[CODE] && kK(prnt)[CODE]->t==-3 &&
       kC(kK(prnt)[CODE])[0]=='{' && kC(kK(prnt)[CODE])[kK(prnt)[CODE]->n-1]=='}' &&
       strchr(kC(kK(prnt)[CODE]),'y')){
      KSET(encf,ci(prnt));
    }
    if(encp!=2 || !prnt){if(prnt)KSET(grnt,prnt) prnt=ci(z);}
    else {cd(z);R prnt;}
  }
  R z;
}

// A single word followed by a separator has different native linkage:
// the join shares/copies values according to Djoin, and may leave prnt
// unchanged. Keep this distinct from the terminal snapshot transition.
Z K braceBreakContext(K z){
  if(fer==2 && !fCheck)R cd(z),(K)0;
  if(prnt && z && z->t==7){
    if(kV(prnt)[PARAMS] && !kK(prnt)[PARAMS]->n && kV(z)[LOCALS] && !kK(z)[LOCALS]->n
       && kV(prnt)[LOCALS] && kK(prnt)[LOCALS]->n){
      replaceCallTree(z,kclone(kK(prnt)[CACHE_TREE]));
      KSET(prnt,ci(z));
    }else if(kV(prnt)[LOCALS] && kK(prnt)[LOCALS]->n && kV(z)[PARAMS] && kK(z)[PARAMS]->n){
      if(kV(prnt)[CACHE_TREE]){replaceCallTree(z,Djoin(kV(z)[PARAMS],kV(prnt)[CACHE_TREE]));}
      else replaceCallTree(z,kclone(kV(z)[PARAMS]));
    }
  }
  R z;
}

// All IR literal constants are private, unactivated templates with
// complete declarations. Capturing instances can retain those immutable
// declarations just like independent instances, without inheriting a
// template's layout memo until the actual native environment is known.
// General kclone continues to drop capture state as before.
Z K irInstantiate(K template,I raw){
  K z=newK(7,TYPE_SEVEN_SIZE);U(z)
  z->n=3;
  kV(z)[CONTeXT]=kV(template)[CONTeXT];
  kV(z)[DEPTH]=kV(template)[DEPTH];
  kV(z)[CODE]=ci(kV(template)[CODE]);
  kV(z)[PARAMS]=ci(kV(template)[PARAMS]);
  kV(z)[LOCALS]=ci(kV(template)[LOCALS]);
  K memo=kV(template)[CACHE_IR];
  if(memo && memo->t==0 && memo->n==1)kV(z)[CACHE_IR]=ci(memo);
  else if(raw)kV(z)[CACHE_IR]=ci(template);
  R z;
}

// A raw capturing instance temporarily owns its unactivated template
// in CACHE_IR. No layout is assumed before native application linkage.
// Consume this reference exactly once, after vf_ex has established the
// actual dictionary. A projection/clone must drop the pending reference
// along with the native capture state (see kclone).
Z K irPendingCapture(K f){
  K pending=kV(f)[CACHE_IR];
  R pending && pending->t==7 && pending->n==3?pending:0;
}
#ifdef DEBUG
KONA_TLS I irRawWarmHits=0,irWordDirectHits=0,irNumericWordHits=0,irBraceDirectHits=0;
#endif

// Normal functions store the program directly; independent instances
// share a one-slot memo and captured instances a two-slot layout memo.
// The evaluator mutex covers publication.
Z K *irProgramSlot(K f){
  K *slot=(K*)kV(f)+CACHE_IR;
  K cache=*slot;
  if(cache && cache->t==0){
    if(cache->n==1)R kK(cache);
    if(cache->n==2)R kK(cache)+1;
  }
  R slot;
}

Z K irFreshTree(K f){
  K p=kV(f)[PARAMS],s=kV(f)[LOCALS];
  K tree=newK(5,p->n+s->n);U(tree)
  DO(tree->n,if(!(kK(tree)[i]=newK(0,3))){cd(tree);R 0;})
  DO(tree->n,DO2(3,kK(DI(tree,i))[j]=ci(kK((i<p->n?DI(p,i):DI(s,i-p->n)))[j])))
  R tree;
}

// Common application bridge for evaluated K objects. A recursive call
// must not merge arguments into the currently executing function's
// cached tree. Clones share immutable bytecode, not activation slots.
Z K irInvoke(K f,K args,I self){
  if(irCalls>=128)R kerr("stack");
  I active=irIsActive(f);
  K target=self || active?kclone(f):ci(f);U(target)
  if(self)KSET(kV(target)[CONJ],0);
  // A named recursive call to a function with an existing plain frame
  // would not take the legacy "uncached subfunction" capture branch.
  // Give its clone a fresh plain frame, rather than inheriting the
  // caller's locals merely because cloning drops CACHE_TREE.
  if(active && !self && irFrame(f,kV(f)[CACHE_TREE])){
    K tree=irFreshTree(target);M(tree,target)
    kV(target)[CACHE_TREE]=tree;
  }
  // Reuse the bracket evaluator, not a bespoke valence/projection
  // implementation. The one-word expression is private to this call.
  V w[2]={&target,0};
  I oldstk=stk,oldstk1=stk1;
  irCalls++;
  K z;
  // A materialized word function ending in an ordinary verb has no
  // brace-value context transition or bracket-adverb special case.
  // With complete argument positions, _ex0 merely wraps then unwraps
  // the target before invoking vf_ex. Leave holes, adverbs, overloaded
  // verbs and enclosing-function linkage on the full native bridge.
  I direct=0,brace=0,arity=0;
  if(!self && !active && KONA_IR && target->t==7 &&
     !encp && !encf && !cls && !fsf && !fer && !fer1 && !prj && !prj2 &&
     !fCheck && !KONA_DEBUG && !KONA_APL_DYAD && args->t==0 && args->n){
    K code=kVC(target);
    if(target->n==1 && code && code->t==-4 && code->n>=2){
      V last=kW(target)[code->n-2];
      if(irArrayVerb(last,1) || irArrayVerb(last,2)){
        direct=1;DO(args->n,if(!kK(args)[i])direct=0)
      }
    }else if(target->n==3 && kV(target)[CACHE_TREE]){
      // Warm, materialized brace values need the single-word context
      // transition, but not the _ex0 singleton list and collapse.
      K program=*irProgramSlot(target);
      if(program && program->t==0 && program->n==4){
        arity=valence(&target);
        if(arity==args->n){
          brace=1;DO(args->n,if(!kK(args)[i])brace=0)
        }
      }
    }
  }
  #ifdef DEBUG
  if(brace)irBraceDirectHits++;
  if(direct)irWordDirectHits++;
  #endif
  if(brace){
    // Identical ownership and enclosing-function selection to _ex0's
    // complete single-word brace branch, without the temporary list.
    K value=braceValueContext(ci(target));
    z=value?(encf?vf_ex(&encf,args):vfKnown(&value,args,arity)):0;
    if(encp!=3)cd(value);
  }else z=direct?vf_ex(&target,args):_ex0(w,args,1,0);
  irCalls--;
  stk=oldstk;stk1=oldstk1;
  cd(target);
  R z;
}

// A narrow native numeric tier for fully applied word descriptors and
// raw primitive brackets.
// Validate the ENTIRE shape before any kernel executes. No cached
// binding pointers, no new projection representation, no element loops.
// Return 1 even on a kernel error: the caller must never replay it.
Z I irNumericDyad(V w){
  R irVerb(w,2) && stringHasChar("+-*%|&<>=~",verbsChar(w));
}
Z I irNumericMonad(V w){
  R irVerb(w,1) && stringHasChar("-*%~#|",verbsChar(w));
}
Z I irNumericContext(void){
  R !encp && !encf && !cls && !fsf && !fer && !fer1 && !prj && !prj2 &&
    !fCheck && !KONA_DEBUG && !KONA_APL_DYAD && irCalls<128 &&
    stk<=2e6 && !(grnt && !prnt);
}
Z K irNumericApply(V w,K a,K b){
  if(interrupted){if(!parallelWorker&&!inThreadTask())interrupted=0;R BE;}
  if(!b)R ((K(*)(K))DT[(L)w].func)(a);
  fnc=DT[(L)w].text;
  if(fnci<127)fncp[fnci++]=w;
  R ((K(*)(K,K))DT[(L)w].func)(a,b);
}
Z I irNumericWord(K target,V primitive,I argc,K a,K b,K *result){
  if(!irNumeric(a) || (argc==2 && !irNumeric(b)) || !irNumericContext())R 0;
  if(!target){
    if(!(argc==1?irNumericMonad(primitive):irNumericDyad(primitive)))R 0;
    *result=irNumericApply(primitive,a,b);
  }else{
    if(target->t!=7 || target->n!=1)R 0;
    K code=kVC(target),conj=kV(target)[CONJ];
    if(!code || code->t!=-4 || code->n<2 || code->n>IR_MAX ||
       kW(target)[code->n-1])R 0;
    V *w=kW(target);
    if(conj){
      // Exactly one missing position in an ordinary dyadic primitive.
      if(argc!=1 || code->n!=2 || !irNumericDyad(w[0]) || conj->t!=0 || conj->n!=2)R 0;
      K left=kK(conj)[0],right=kK(conj)[1];
      if((!left)==(!right) || !irNumeric(left?left:right))R 0;
      *result=irNumericApply(w[0],left?left:a,right?right:a);
    }else if(argc==2){
      if(code->n!=2 || !irNumericDyad(w[0]))R 0;
      *result=irNumericApply(w[0],a,b);
    }else{
      // Mixed monads and bound numeric dyads. Validate all words
      // before executing anything; ex2 evaluates from right to left.
      I n=code->n-1;
      for(I i=0;i<n;){
        if(irNumericMonad(w[i])){i++;continue;}
        if(i+1>=n || (UI)w[i]<=DT_SIZE || !irNumeric(*(K*)w[i]) || !irNumericDyad(w[i+1]))R 0;
        i+=2;
      }
      K z=ci(a);
      for(I i=n-1;i>=0;i--){
        K next;
        if(irNumericMonad(w[i]))next=irNumericApply(w[i],z,0);
        else {next=irNumericApply(w[i],*(K*)w[i-1],z);i--;}
        cd(z);z=next;
        if(!z || fer>0)break;
      }
      *result=z;
    }
  }
  #ifdef DEBUG
  if(target)irWordDirectHits++;
  irNumericWordHits++;
  #endif
  R 1;
}

Z K *irRunGlobal(IRProgram *p,K f,K **globals,I index){
  if((reactiveEnabled && !parallelWorker) || (p->flags&IR_CALL_MASK))R irGlobalSlot(kV(f)[CONTeXT],p->names[index]);
  R globals[index];
}

// A native amendment can itself invoke K code. Pin only the selected
// entry for that operation, not the namespace dictionary (which would
// change its copy-on-write semantics). Resolve again at every later use.
Z K *irAmendGlobal(IRProgram *p,K f,K **globals,I index,K *owner){
  if(!reactiveEnabled && !(p->flags&IR_CALL_MASK))R irRunGlobal(p,f,globals,index);
  K entry=0;K *slot=irGlobalPath(kV(f)[CONTeXT],p->names[index],0,0,&entry);
  if(slot && entry)*owner=ci(entry);
  R slot;
}

Z K irExecute(IRProgram *p,K ir,K f,K **frame,K **globals,K *stack);
Z K irRun(K ir,K f,K **frame,K **globals,K *stack){
  IRProgram p=irView(ir);R irExecute(&p,ir,f,frame,globals,stack);
}

typedef struct {K values[IR_MAX],stack[IR_MAX];K *frame[IR_MAX],*globals[IR_MAX];} IRSelfFrame;

// Self-only programs have no call which can inspect a caller's legacy
// environment. Run them with a private vector of owning frame slots;
// no K function clone, dictionary allocation, or word parsing is needed.
Z K irSelf(K ir,K f,K args){
  #ifdef DEBUG
  if(irCalls>=5){kerr("stack");R _n();}
  #else
  if(irCalls>=500){kerr("stack");R _n();}
  #endif
  K p=kV(f)[PARAMS],s=kV(f)[LOCALS];
  K names=kK(ir)[2];
  if(kI(kK(ir)[3])[names->n]&IR_DYNAMIC_CALL || args->n!=p->n)R irInvoke(f,args,1);
  DO(args->n,if(!irNumeric(kK(args)[i]))R irInvoke(f,args,1))
  // Recursion may be deep on a small Windows thread stack. Heap frames
  // keep the large fixed-size slot, global and operand arrays off it.
  IRSelfFrame *a=malloc(sizeof(*a));if(!a)R ME;
  if(!irGlobalsReady(ir,f,a->globals)){free(a);R irInvoke(f,args,1);}
  I n=p->n+s->n;
  DO(n,a->values[i]=i<p->n?ci(kK(args)[i]):_n();a->frame[i]=&a->values[i])
  irCalls++;
  K z=irRun(ir,f,a->frame,a->globals,a->stack);
  irCalls--;
  DO(n,cd(a->values[i]))
  free(a);
  R z;
}

// Transfer the owning operands in source order. The NULL projection
// placeholders are deliberately preserved. Allocation failure leaves
// the stack intact for common cleanup.
Z K irTakeArgs(K *stack,I *sp,I argc){
  K args=newK(0,argc);U(args)
  DO(argc,kK(args)[i]=stack[--*sp])
  R args;
}

// Consumes the owned RHS (NULL for monadic amendment); path is borrowed.
// The destination is resolved after RHS evaluation, never held in IR.
Z K amendEvaluated(K *slot,K path,K verb,K rhs){
  if(cirValRef(slot,rhs)){K copy=kclone(rhs);cd(rhs);rhs=copy;if(!rhs)R 0;}
  if(rhs && (rhs->t==0 || rhs->t==5) && rc(rhs)>1 && !(rhs->t==0 && kReadOnly(rhs))){
    K copy=kcopy(rhs);cd(rhs);rhs=copy;if(!rhs)R 0;
  }
  K h=dot_tetradic_2(slot,path,verb,rhs);
  cd(rhs);R h && (!reactiveEnabled || fer!=2)?of(h,path):0;
}

// Empty indexed path is distinct from a nonindexed binding amendment.
Z K emptyAmendPath(K target){
  if(target && target->t==5){
    K keys=enumerate(target);U(keys)
    K path=enlist(keys);cd(keys);R path;
  }
  R newK(0,0);
}

// Consumes the owned path and RHS, sharing the native amendment bridge
// between indexed operations and a nonnumeric whole-binding update.
Z K irAmend(K *slot,K indices,I verb,K rhs){
  K c=Kv(),code=newK(-4,2);
  if(!c || !code){cd(c);cd(code);cd(rhs);cd(indices);R 0;}
  kV(c)[CODE]=code;kW(c)[0]=(V)(L)verb;kW(c)[1]=0;
  K z=amendEvaluated(slot,indices,c,rhs);
  cd(c);cd(indices);R z;
}

Z K irExecute(IRProgram *p,K ir,K f,K **frame,K **globals,K *stack){
  K z=0,a,b;
  I sp=0,assigning=0,errorScopes=0,outerStores=0;K *constants=p->constants;
  I topData=p->flags&IR_TOP_DATA,captured=ir && irCaptureCache(f);
  for(I pc=0;pc<p->n;pc+=2){
    I op=p->code[pc],arg=p->code[pc+1];
    if(interrupted){if(!parallelWorker&&!inThreadTask())interrupted=0;BE;goto cleanup;}
    if(op==IR_LOAD || op==IR_TARGET_LOAD){
      if(!*frame[arg]){VLE;goto cleanup;}
      stack[sp++]=ci(*frame[arg]);continue;
    }
    if(op==IR_GLOBAL){
      K *slot=irRunGlobal(p,f,globals,arg);
      if(!slot || !*slot){VLE;goto cleanup;}
      if(reactiveEnabled && !parallelWorker && !reactiveRead(slot))goto cleanup;
      stack[sp++]=ci(*slot);continue;
    }
    if(op==IR_SELF){
      K args=irTakeArgs(stack,&sp,arg);if(!args)goto cleanup;
      z=irSelf(ir,f,args);cd(args);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_COMPOSE || op==IR_COMPOSE_LONG){
      V words[IR_CHAIN_MAX+1];I nouns=0,start=0,n=arg;
      I *payload=p->code+pc+2;
      if(op==IR_COMPOSE){start=irComposeCode(arg,words,&nouns);n=IR_CHAIN_MAX-start;}
      else {DO(n,if(payload[2*i+1]==IR_COMPOSE_NOUN)nouns++);pc+=2*n;}
      I base=sp-nouns,next=base;
      K verb=Kv(),code=newK(-4,n+1);
      if(!verb || !code){cd(verb);cd(code);goto cleanup;}
      kV(verb)[CODE]=code;kW(verb)[n]=0;
      K locals=kV(verb)[LOCALS];
      if(nouns){
        locals=newK(5,nouns);if(!locals){cd(verb);goto cleanup;}
        memset(kK(locals),0,nouns*sizeof(K));
        KSET(kV(verb)[LOCALS],locals);
      }
      for(I j=n-1;j>=0;j--){
        V word=op==IR_COMPOSE?words[start+j]:(V)(L)payload[2*j+1];
        if((UI)word==IR_COMPOSE_NOUN){
          K entry=newK(0,3);
          if(!entry){cd(verb);goto cleanup;}
          kK(entry)[0]=Ks(LS);kK(entry)[1]=ci(stack[next++]);kK(entry)[2]=_n();
          if(!kK(entry)[0]){cd(entry);cd(verb);goto cleanup;}
          kK(locals)[next-base-1]=entry;
          word=EVP(entry);
        }
        kW(verb)[j]=word;
      }
      while(sp>base)cd(stack[--sp]);
      stack[sp++]=verb;continue;
    }
    if(op==IR_VERB || op==IR_DERIVED){
      V words[IR_CHAIN_MAX+1];I start=IR_CHAIN_MAX-1;
      if(op==IR_DERIVED)start=irChainDecode(arg,words);
      else {words[start]=(V)(L)arg;words[IR_CHAIN_MAX]=0;}
      K verb=Kv(),code=newK(-4,IR_CHAIN_MAX-start+1);
      if(!verb || !code){cd(verb);cd(code);goto cleanup;}
      kV(verb)[CODE]=code;
      memcpy(kW(verb),words+start,code->n*sizeof(V));
      stack[sp++]=verb;continue;
    }
    if(op==IR_DERIVE){
      K target=stack[--sp];
      V words[IR_CHAIN_MAX+1];I start=irChainDecode(arg,words),n=IR_CHAIN_MAX-start;
      K verb=Kv(),code=newK(-4,n+2);
      if(!target || !verb || !code){cd(target);cd(verb);cd(code);goto cleanup;}
      kV(verb)[CODE]=code;
      // Exactly the owning local-entry representation created by ex1.
      K entry=newK(0,3);
      if(!entry){cd(target);cd(verb);goto cleanup;}
      kK(entry)[0]=Ks(LS);kK(entry)[1]=target;kK(entry)[2]=_n();
      if(!kK(entry)[0]){cd(entry);cd(verb);goto cleanup;}
      if(!kap((K*)kV(verb)+LOCALS,&entry)){cd(entry);cd(verb);goto cleanup;}
      kW(verb)[0]=EVP(entry);cd(entry);
      memcpy(kW(verb)+1,words+start,(n+1)*sizeof(V));
      stack[sp++]=verb;continue;
    }
    if(op==IR_EMPTY_PATH){
      K *slot=arg<IR_MAX?frame[arg]:irRunGlobal(p,f,globals,arg-IR_MAX);
      if(!slot || !*slot){VLE;goto cleanup;}
      if(reactiveEnabled && !parallelWorker && !reactiveRead(slot))goto cleanup;
      K path=emptyAmendPath(*slot);if(!path)goto cleanup;
      stack[sp++]=path;continue;
    }
    if(op==IR_NATIVE || op==IR_NATIVE_STAGED){
      V verb=(V)(L)arg;I arity=DT[arg].arity;
      a=arity==2?stack[--sp]:0;b=stack[--sp];
      if(parallelWorker){
        z=arity==2?((K(*)(K,K))DT[arg].func)(a,b):((K(*)(K))DT[arg].func)(b);
        cd(a);cd(b);
        if(!z || fer>0)goto cleanup;
        stack[sp++]=z;z=0;continue;
      }
      V words[4]={&a,verb,&b,0};
      I oldstk=stk,oldstk1=stk1;
      if(op==IR_NATIVE_STAGED && irArrayVerb(verb,arity) && b && b->t!=7 && (!a || a->t!=7)){
        // Same native fast path as a positive opcode. Context staging
        // is a no-op on materialized data; no temporary argument list.
        if(arity==2){
          fnc=DT[arg].text;if(fnci<127)fncp[fnci++]=verb;
          z=((K(*)(K,K))DT[arg].func)(a,b);
        }else z=((K(*)(K))DT[arg].func)(b);
      }else if(op==IR_NATIVE_STAGED){
        if(arity==2)dyadicContext(a);
        // Match ex2's special dot application of a derived each.
        if(verb==offsetDot && a && a->t==7 && a->n==1 &&
           kVC(a)->n>2 && kW(a)[1]==(V)offsetEach)
          z=bv_ex(kW(a)+kVC(a)->n-2,b);
        else z=dv_ex(a,words+1,b);
      }else z=ex2(words+(arity==1),0);
      stk=oldstk;stk1=oldstk1;
      cd(a);cd(b);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_HOLE){stack[sp++]=0;continue;}
    if(op==IR_LIST || op==IR_PATH){
      K args=irTakeArgs(stack,&sp,arg);if(!args)goto cleanup;
      K value=op==IR_LIST?collapse(args):args;
      if(!value)goto cleanup;
      stack[sp++]=value;continue;
    }
    if(op==IR_PREP_INFIX){
      dyadicContext(stack[sp-1]);continue;
    }
    if(op==IR_FINISH_INFIX){
      K left=stack[--sp],target=stack[--sp],rhs=stack[--sp];
      V words[IR_CHAIN_MAX+1];I start=irChainDecode(arg,words);
      words[start-1]=&target;
      I oldstk=stk,oldstk1=stk1;
      dyadicContext(left);
      z=dv_ex(left,words+IR_CHAIN_MAX-1,rhs);stk=oldstk;stk1=oldstk1;
      cd(left);cd(target);cd(rhs);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_PREFIX){
      K target=stack[--sp],rhs=stack[--sp];
      V chain[IR_CHAIN_MAX+1],words[IR_CHAIN_MAX+3];
      I start=irChainDecode(arg,chain),n=IR_CHAIN_MAX-start;
      words[0]=&target;
      memcpy(words+1,chain+start,n*sizeof(V));
      words[n+1]=&rhs;words[n+2]=0;
      I oldstk=stk,oldstk1=stk1;
      z=ex2(words,0);stk=oldstk;stk1=oldstk1;
      cd(target);cd(rhs);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_APPLY || op==IR_PRIMITIVE){
      K target=op==IR_APPLY?stack[--sp]:0;
      I argc=op==IR_APPLY?arg:arg%IR_MAX;
      // of(vector;enlist index) is exactly at_verb(vector;index).
      // Avoid allocating/collapsing the singleton argument list, but
      // retain the same native kernel and all its index-shape semantics.
      if(target && (target->t==-1 || target->t==-2) && argc==1 &&
         stack[sp-1] && !encf && !encp){
        K index=stack[--sp];
        z=at_verb(target,index);cd(index);cd(target);
        if(!z || fer>0)goto cleanup;
        stack[sp++]=z;z=0;continue;
      }
      // Complete numeric primitive applications, projections and
      // compositions use the native kernels without an argument list.
      if((argc==1 || argc==2) && (target || op==IR_PRIMITIVE) &&
         irNumericWord(target,(V)(L)(arg/IR_MAX),argc,stack[sp-1],
                       argc==2?stack[sp-2]:0,&z)){
        DO(argc,cd(stack[--sp]))cd(target);
        if(!z || fer>0)goto cleanup;
        stack[sp++]=z;z=0;continue;
      }
      K args=argc?irTakeArgs(stack,&sp,argc):_n();if(!args){cd(target);goto cleanup;}
      if(op==IR_PRIMITIVE){
        V words[2]={(V)(L)(arg/IR_MAX),0};
        I oldstk=stk,oldstk1=stk1;
        z=_ex0(words,args,1,0);stk=oldstk;stk1=oldstk1;
      }else if(target){
        I holes=0;DO(argc,if(!kK(args)[i])holes=1)
        if(argc && irNumeric(target) && !holes && !encf && !encp)z=of(target,args);
        else z=irInvoke(target,args,0);
      }else VLE;
      cd(target);cd(args);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_LITERAL_CALLABLE || op==IR_CAPTURE || op==IR_CAPTURE_BREAK){
      K template=constants[arg],literal=irInstantiate(template,op==IR_LITERAL_CALLABLE);if(!literal)goto cleanup;
      if(op==IR_CAPTURE || op==IR_CAPTURE_BREAK){
        // ex2's single-word case owns the captured dictionary snapshot
        // in CACHE_TREE and performs the native parent transitions.
        z=op==IR_CAPTURE?braceValueContext(literal):braceBreakContext(literal);
        if(!z || fer>0)goto cleanup;
        if(z==literal && !irAttachCapture(z,template)){cd(z);z=0;goto cleanup;}
        literal=z;z=0;
      }
      stack[sp++]=literal;continue;
    }
    if(op==IR_CONST || op==IR_TOP_LITERAL){stack[sp++]=ci(constants[arg]);continue;}
    if(op==IR_NIL){stack[sp++]=_n();continue;}
    if(op==IR_TOP_WORD){
      K value=stack[--sp];
      z=arg?braceBreakContext(value):braceValueContext(value);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_POP || op==IR_NEXT){
      if(!parallelWorker){
        if(op==IR_NEXT && arg){encp=0;KSET(encf,0);KSET(grnt,0)}
        if(op==IR_NEXT && grnt && (!prnt || 2==rc(prnt)))KSET(prnt,ci(grnt));
      }
      cd(stack[--sp]);
      continue;
    }
    if(op==IR_BEGIN_STORE){assigning++;continue;}
    if(op==IR_ERROR_ENTER){if(!errorScopes++)outerStores=assigning;continue;}
    if(op==IR_ERROR_EXIT){errorScopes--;continue;}
    if(op==IR_STORE){
      K *slot=arg<IR_MAX?frame[arg]:irRunGlobal(p,f,globals,arg-IR_MAX);
      if(!slot || !*slot){VLE;goto cleanup;}
      a=stack[sp-1];
      if((arg>=IR_MAX && (reactiveEnabled || a->t==5)) || ((topData || ((p->flags&IR_LIVE_WRITES) && arg>=IR_MAX)) && !irNumeric(a) && a->t!=6)){
        K owner=0,path=newK(0,0);if(!path)goto cleanup;
        if(arg>=IR_MAX)slot=irAmendGlobal(p,f,globals,arg-IR_MAX,&owner);
        if(!slot || !*slot){cd(path);cd(owner);VLE;goto cleanup;}
        z=irAmend(slot,path,(I)(UI)offsetColon,stack[--sp]);cd(owner);assigning--;
        if(!z || fer>0)goto cleanup;
        stack[sp++]=z;z=0;continue;
      }
      // The slot and the assignment expression each own a reference.
      // General lists/dicts follow the legacy assignment copy convention.
      K value=(a->t==0 || a->t==5) && rc(a)>1 && !(a->t==0 && kReadOnly(a))?kcopy(a):ci(a);
      if(!value)goto cleanup;
      KSET(*slot,value);
      if(value!=a){cd(a);stack[sp-1]=ci(value);}
      fnc=DT[(L)offsetColon].text;
      if(fnci<127)fncp[fnci++]=offsetColon;
      assigning--;
      continue;
    }
    if(op==IR_MODIFY){
      I index=arg/DT_SIZE,verb=arg%DT_SIZE;
      K *slot=index<IR_MAX?frame[index]:irRunGlobal(p,f,globals,index-IR_MAX);
      if(!slot || !*slot){VLE;goto cleanup;}
      // A sequence can change the type of its destination after entry.
      // Do not restart the statement: use the native empty-path amend
      // with the already evaluated RHS. Numeric loops retain the fast path.
      if((index>=IR_MAX && reactiveEnabled) || ((topData || captured || ((p->flags&IR_LIVE_WRITES) && index>=IR_MAX)) &&
         (!irNumeric(*slot) || !irNumeric(stack[sp-1])))){
        K owner=0,path=newK(0,0);if(!path)goto cleanup;
        if(index>=IR_MAX)slot=irAmendGlobal(p,f,globals,index-IR_MAX,&owner);
        if(!slot || !*slot){cd(path);cd(owner);VLE;goto cleanup;}
        z=irAmend(slot,path,verb,stack[--sp]);cd(owner);assigning--;
        if(!z || fer>0)goto cleanup;
        stack[sp++]=z;z=0;continue;
      }
      // Preserve dot_ref's copy-on-write amendment rule, including when
      // the RHS itself retained another reference to the old value.
      if((*slot)->t!=6 && !kWritable(*slot)){K copy=amendCopy(*slot);if(!copy)goto cleanup;KSET(*slot,copy);}
      a=*slot;b=stack[sp-1];
      fnc=DT[verb].text;
      // The interpreted amendment records the operator in dot_tetradic_2
      // and again when invoking the dyadic primitive in vf_ex.
      DO(2,if(fnci<127)fncp[fnci++]=(V)(L)verb)
      z=((K(*)(K,K))DT[verb].func)(a,b);
      if(z){KSET(*slot,z);z=0;}
      // For a failed augmented assignment, dot_ref leaves the previous
      // slot value in place. dot_tetradic_2 returns that value with fer
      // still set, and the surrounding expression stops at that point.
      cd(b);stack[sp-1]=ci(*slot);assigning--;
      if(fer>0){z=stack[--sp];goto cleanup;}
      continue;
    }
    if(op==IR_AMEND){
      I index=arg/DT_SIZE,verb=arg%DT_SIZE;
      K owner=0;
      K *slot=index<IR_MAX?frame[index]:irAmendGlobal(p,f,globals,index-IR_MAX,&owner);
      if(!slot || !*slot){cd(owner);VLE;goto cleanup;}
      I monad=DT[verb].arity==1;
      K rhs=monad?0:stack[--sp],indices=stack[--sp];
      z=irAmend(slot,indices,verb,rhs);cd(owner);assigning--;
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_JUMP){pc=2*arg-2;continue;}
    if(op==IR_RETURN){z=stack[--sp];goto cleanup;}
    if(op==IR_DO_NEXT){
      // A file program must not mutate a constant or an arbitrary K object
      // by branching into a counted loop with a forged counter.
      K counter=stack[sp-1];
      if(!counter || counter->t!=1 || counter->n!=1 || rc(counter)!=1 ||
         !kWritable(counter) || *kI(counter)<=0){TE;goto cleanup;}
      if(--*kI(counter)>0)pc=2*arg-2;
      else cd(stack[--sp]);
      continue;
    }
    if(op==IR_JZ || op==IR_DO_ENTER){
      a=delist(stack[--sp]);
      if(ABS(a->t)!=1 || a->n!=1){cd(a);TE;goto cleanup;}
      I yes=*kI(a);cd(a);
      if(op==IR_DO_ENTER){
        if(yes<=0)pc=2*arg-2;
        else {a=newK(1,1);if(!a)goto cleanup;*kI(a)=yes;stack[sp++]=a;}
      }else if(!yes)pc=2*arg-2;
      continue;
    }
    if(op==IR_CALL_ADV1){
      b=stack[--sp];
      K *slot=irRunGlobal(p,f,globals,arg/DT_SIZE);
      if(!slot || !*slot){cd(b);VLE;goto cleanup;}
      // Preserve monadic native linkage and own the target across calls.
      if(reactiveEnabled && !reactiveRead(slot)){cd(b);goto cleanup;}
      K target=ci(*slot);
      V adv=(V)(L)(arg%DT_SIZE);
      V words[4]={&target,adv,&b,0};
      I oldstk=stk,oldstk1=stk1;
      z=ex2(words,0);
      stk=oldstk;stk1=oldstk1;
      cd(target);cd(b);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_SEEDED_CHAIN){
      V words[IR_CHAIN_MAX+1];irChainDecode(arg,words);
      a=stack[--sp];b=stack[--sp];
      I oldstk=stk,oldstk1=stk1;
      dyadicContext(a);
      z=dv_ex(a,words+IR_CHAIN_MAX-1,b);
      stk=oldstk;stk1=oldstk1;
      cd(a);cd(b);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_EACH_CHAIN){
      V words[IR_CHAIN_MAX+1];irChainDecode(arg,words);
      b=stack[--sp];
      I each=eachContext(words+IR_CHAIN_MAX-1);
      if(each && !grnt)grnt=ci(prnt);
      z=dv_ex(0,words+IR_CHAIN_MAX-1,b);
      if(each && prnt==grnt)KSET(grnt,0)
      cd(b);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    if(op==IR_ADVERB1 || op==IR_ADVERB2){
      V words[3]={(V)(L)(arg/DT_SIZE),(V)(L)(arg%DT_SIZE),0};
      a=op==IR_ADVERB2?stack[--sp]:0;b=stack[--sp];
      // Same primitive/adverb dispatch and each-context handling as ex2.
      I each=!parallelWorker && op==IR_ADVERB1 && eachContext(words+1);
      if(parallelWorker){
        // Preflight admits only numeric native reductions with an alternate
        // kernel, never the general word evaluator from a worker thread.
        K(*reduce)(K,K)=DT[arg/DT_SIZE].alt_funcs.verb_over;
        z=reduce(0,b);
      }else{
        if(each && !grnt)grnt=ci(prnt);
        z=dv_ex(a,words+1,b);
      }
      if(!parallelWorker && each && prnt==grnt)KSET(grnt,0)
      cd(a);cd(b);
      if(!z || fer>0)goto cleanup;
      stack[sp++]=z;z=0;continue;
    }
    a=stack[--sp];
    if(DT[op].arity==2){
      b=stack[--sp];fnc=DT[op].text;
      if(fnci<127)fncp[fnci++]=(V)(L)op;
      z=((K(*)(K,K))DT[op].func)(a,b);cd(b);
    }else z=((K(*)(K))DT[op].func)(a);
    cd(a);
    if(!z || fer>0)goto cleanup;
    stack[sp++]=z;z=0;
  }
  z=stack[--sp];
cleanup:
  while(sp)cd(stack[--sp]);
  // The legacy assignment evaluator returns nil (with fer still set)
  // when its RHS fails; an ordinary expression returns NULL instead.
  if(fer==2 && errorScopes && !outerStores){cd(z);R 0;}
  if(assigning && fer>0){cd(z);R _n();}
  R z;
}

// Each-parallel: contiguous chunks, one result per input item. Worker
// results are placed into their original positions before demotion.
// Prefer verified numeric kernels; otherwise run the word evaluator in a
// private namespace/activation snapshot, sharing only immutable code data.
typedef struct {
  K program, bound, globals[IR_MAX];
  I slots, boundLeft;
  V primitive, reduce;
} ParallelPlan;
typedef struct {
  KWorkerContext context;
  K input, parent, grandparent, closure, enclosing;
  V *words;I wordCount;size_t wordCapacity;
  I enclosingParam,subfunction,projection,projection2,overMonad;
  uI seed;
} ParallelSnapshot;
typedef struct {
  ParallelPlan *plan;
  V *p;
  K input, output;
  I start, end;
  C error[256];
  struct BindingChunk *binding;
  I prepare;
#ifdef DEBUG
  I prepared,evaluated,lazyDeferred,lazyMaterialized;
#endif
#ifndef WIN32
  FILE *file;
  pid_t pid;
#endif
} ParallelJob;

// One coordinator (the evaluation gate) publishes a whole batch. A
// worker owns a stable record, even when the pointer array grows.
// Separate wakeups avoid waking surplus parked threads for small batches.
typedef struct {
  pthread_t thread;
  pthread_cond_t wake;
  ParallelJob *job;
  void *(*run)(void *);
  I stop;
} ParallelWorker;
Z ParallelWorker **parallelWorkers=0;
Z I parallelWorkerCount=0,parallelRemaining=0,parallelClosing=0;
Z pthread_mutex_t parallelControl=PTHREAD_MUTEX_INITIALIZER;
Z pthread_mutex_t parallelLock=PTHREAD_MUTEX_INITIALIZER;
Z pthread_cond_t parallelDone=PTHREAD_COND_INITIALIZER;
Z pthread_cond_t parallelPrepared=PTHREAD_COND_INITIALIZER;
Z I parallelPreparing=0,parallelPrepFailed=0;

// General jobs allocate/initialize their private views concurrently, but
// none may evaluate K until every view is ready. Allocation failure cannot
// cause a partially executed batch or a retry in the parent.
Z I parallelReady(I ok){
  pthread_mutex_lock(&parallelLock);
  if(!ok)parallelPrepFailed=1;
  if(!--parallelPreparing)pthread_cond_broadcast(&parallelPrepared);
  else while(parallelPreparing)pthread_cond_wait(&parallelPrepared,&parallelLock);
  I ready=!parallelPrepFailed;
  pthread_mutex_unlock(&parallelLock);
  R ready;
}

Z void *parallelWorkerLoop(void *arg){
  ParallelWorker *w=arg;
  pthread_mutex_lock(&parallelLock);
  for(;;){
    while(!w->job && !w->stop)pthread_cond_wait(&w->wake,&parallelLock);
    if(w->stop)break;
    ParallelJob *job=w->job;
    void *(*run)(void *)=w->run;
    pthread_mutex_unlock(&parallelLock);
    run(job);
    pthread_mutex_lock(&parallelLock);
    w->job=0;w->run=0;
    if(!--parallelRemaining)pthread_cond_signal(&parallelDone);
  }
  pthread_mutex_unlock(&parallelLock);
  parallelPoolRetire();
  R 0;
}

// Called with parallelControl held, only between batches. Parked workers
// have finished all K cleanup and returned their allocator lanes.
Z void parallelWorkersTrimLocked(I n){
  if(n>=parallelWorkerCount)R;
  pthread_mutex_lock(&parallelLock);
  for(I i=n;i<parallelWorkerCount;i++){
    ParallelWorker *w=parallelWorkers[i];w->stop=1;pthread_cond_signal(&w->wake);
  }
  pthread_mutex_unlock(&parallelLock);
  for(I i=n;i<parallelWorkerCount;i++){
    ParallelWorker *w=parallelWorkers[i];
    if(pthread_join(w->thread,0))abort();
    pthread_cond_destroy(&w->wake);free(w);
  }
  parallelWorkerCount=n;
  if(!n){free(parallelWorkers);parallelWorkers=0;}
}
Z void parallelWorkersTrim(I n){
  pthread_mutex_lock(&parallelControl);
  parallelWorkersTrimLocked(n);
  if(!n)snapshotStorageFree();else snapshotStorageTrim(n);
  pthread_mutex_unlock(&parallelControl);
}
void parallelWorkersShutdown(void){
  pthread_mutex_lock(&parallelControl);
  parallelClosing=1;parallelWorkersTrimLocked(0);snapshotStorageFree();
  pthread_mutex_unlock(&parallelControl);
}
// Allocate all required worker records before publishing any jobs; a
// creation failure can leave idle capacity, but never a partially run batch.
Z I parallelWorkersGrow(I n){
  if(n<=parallelWorkerCount)R 1;
  if((uI)n>SIZE_MAX/sizeof(*parallelWorkers))R 0;
  ParallelWorker **a=realloc(parallelWorkers,(size_t)n*sizeof(*a));
  if(!a)R 0;
  parallelWorkers=a;
  while(parallelWorkerCount<n){
    ParallelWorker *w=calloc(1,sizeof(*w));
    if(!w)R 0;
    if(pthread_cond_init(&w->wake,0)){free(w);R 0;}
    if(pthread_create(&w->thread,0,parallelWorkerLoop,w)){
      pthread_cond_destroy(&w->wake);free(w);R 0;
    }
    parallelWorkers[parallelWorkerCount++]=w;
#ifdef DEBUG
    parallelWorkerStarts++;
#endif
  }
  R 1;
}
Z I parallelWorkersRun(ParallelJob *jobs,I n,void *(*run)(void *),I general){
  pthread_mutex_lock(&parallelControl);
  if(parallelClosing || !parallelWorkersGrow(n)){
    pthread_mutex_unlock(&parallelControl);R 0;
  }
  parallelPoolBegin();
  pthread_mutex_lock(&parallelLock);
  parallelRemaining=n;parallelPreparing=general?n:0;parallelPrepFailed=0;
  DO(n,ParallelWorker *w=parallelWorkers[i];w->job=jobs+i;w->run=run;pthread_cond_signal(&w->wake);)
  while(parallelRemaining)pthread_cond_wait(&parallelDone,&parallelLock);
  pthread_mutex_unlock(&parallelLock);
  parallelPoolEnd();
  pthread_mutex_unlock(&parallelControl);
  R n;
}

// Reestablish the initial evaluator state of a fresh thread at each job.
// No parser pointers, error state or lexical references survive a batch.
Z void parallelResetExecution(I general){
  fer=fer1=fwh=stk=stk1=prj=prj2=fsf=encp=frg=fom=nfam=fnci=0;
  fam=1;fnc=0;errmsg[0]=0;signalError=debugCancelled=0;
  memset(fncp,0,sizeof(fncp));
  irActive=0;irCalls=0;
#ifdef DEBUG
  irRawWarmHits=irWordDirectHits=irNumericWordHits=irBraceDirectHits=irTopHits=0;
#endif
  if(general){parallelResetParser();parallelResetHash();re_reset();}
}

// The coordinator alone classifies/publicizes parent data and performs
// source-slot lookup. Workers read immutable recipes, allocate their own
// shells in private pool lanes, and wire only their own slot addresses.
typedef struct { V key,value;I owned,busy,offset; } SnapshotEntry;
typedef struct {
  SnapshotEntry *table;size_t capacity,count;
  I failed;
} SnapshotMap;
Z size_t snapshotHash(V key,size_t mask){
  uintptr_t a=(uintptr_t)key;a>>=3;
  a^=a>>16;a*=0x9e3779b1U;a^=a>>16;
  R a&mask;
}
Z SnapshotEntry *snapshotFind(SnapshotMap *m,V key){
  if(!m || !m->capacity)R 0;
  size_t i=snapshotHash(key,m->capacity-1);
  while(m->table[i].key && m->table[i].key!=key)i=(i+1)&(m->capacity-1);
  R m->table+i;
}
Z I snapshotPut(SnapshotMap *m,V key,V value,I owned,I busy){
  if(!m->capacity || m->count>=m->capacity/2){
    size_t n=m->capacity?m->capacity*2:256;
    if(n<m->capacity || n>SIZE_MAX/sizeof(SnapshotEntry)){m->failed=1;R 0;}
    SnapshotEntry *old=m->table,*tab=calloc(n,sizeof(*tab));
    if(!tab){m->failed=1;R 0;}
    size_t oldn=m->capacity;m->table=tab;m->capacity=n;
    for(size_t i=0;i<oldn;i++)if(old[i].key)*snapshotFind(m,old[i].key)=old[i];
    free(old);
  }
  SnapshotEntry *e=snapshotFind(m,key);
  if(!e->key)m->count++;
  *e=(SnapshotEntry){key,value,owned,busy,-1};R 1;
}
Z void snapshotMapClear(SnapshotMap *m){
  for(size_t i=0;i<m->capacity;i++)if(m->table[i].owned){K z=m->table[i].value;cd(z);}
  if(m->capacity)memset(m->table,0,m->capacity*sizeof(*m->table));
  m->count=0;m->failed=0;
}
Z void snapshotMapFree(SnapshotMap *m){
  snapshotMapClear(m);free(m->table);memset(m,0,sizeof(*m));
}

// Classification is parent-only, including all transient input and
// borrowed-slot graphs. Mark every shared descendant before dispatch.
Z I snapshotPublishable(SnapshotMap *pub,K x,I depth){
  if(!x || depth>128 || isMappedK(x) || xt<-4 || xt>6 || xt==5)R 0;
  if(xt==6)R 1;
  SnapshotEntry *e=snapshotFind(pub,x);
  if(e && e->key)R !e->busy && e->value!=0;
  if(!snapshotPut(pub,x,0,0,1))R 0;
  I plain=1;
  if(xt==0)DO(xn,if(!snapshotPublishable(pub,kK(x)[i],depth+1)){plain=0;break;})
  e=snapshotFind(pub,x);e->busy=0;e->value=plain?(V)1:0;
  if(plain)shareK(x);
  R plain;
}
// The publication map owns the sampled vector until the last worker has
// finished. The returned reference is borrowed, not an additional owner.
Z K snapshotMappedCopy(SnapshotMap *pub,K x){
  SnapshotEntry *e=snapshotFind(pub,x);
  if(e && e->key)R (K)e->value;
  K z=newK(xt,xn);
  if(!z){pub->failed=1;R 0;}
  memcpy(z->k,x->k,xn*bp(xt));shareK(z);
  if(!snapshotPut(pub,x,z,1,0)){cd(z);R 0;}
  R z;
}

typedef struct { I node;K value; } BindingRef; // node >= 0: private, else shared
typedef struct { I t,n,kind;size_t first,count;K source;size_t raw;V context,depth;I lazyEnd,lazyTarget; } BindingNode;
enum { BIND_NORMAL, BIND_WORDS, BIND_FOREIGN };
enum { BROOT_TREE, BROOT_GSET, BROOT_IDX, BROOT_ARGS, BROOT_WHO,
       BROOT_PORT, BROOT_CLIENT, BROOT_PARENT, BROOT_GRANDPARENT,
       BROOT_CLOSURE, BROOT_ENCLOSING, BROOT_COUNT };
// A graph's node indices are based at zero (common) or common.nodes
// (chunk). Its edges can refer to either range. Only the common layout
// is versioned across batches; each chunk reuses raw recipe capacity.
typedef struct {
  BindingNode *node;BindingRef *edge;
  C *raw;size_t rawBytes,rawCap;
  size_t base,nodes,edges,nodeCap,edgeCap,oldNodes,oldEdges;
  I changed,valid;
  SnapshotMap *map,*common;
} BindingGraph;
enum { BWORD_PENDING=-1, BWORD_TREE=-2, BWORD_ANCHOR=-3 };
// dest==-1 is the outer adverb word array; otherwise a private code node.
// Raw dispatch indices and &NIL are copied directly, never relocated.
typedef struct { I dest,offset,target,index;V source; } BindingFix;
typedef struct { K entry;I first,end; } BindingLazySlot;
typedef struct { I entry,first,end,dir; } BindingLazyCandidate;
typedef struct { I node,entry,parent,blocked,active; } BindingLazyDirectory;
typedef struct BindingChunk {
  BindingGraph graph;
  BindingRef *input,*anchors;
  size_t inputCap,anchorCap,inputs,anchorCount;
  BindingFix *fix;size_t fixes,fixCap;
  K *copies;size_t copyCap;
  ParallelSnapshot snapshot;
  BindingLazySlot *lazy;size_t lazyCap,lazyCount,lazyPending;
  K **lazyDirectories;size_t lazyDirectoryCap,lazyDirectoryCount;
  I lazyFailed, lazyFailAt;
#ifdef DEBUG
  I lazyMade,lazyDeferred;
#endif
} BindingChunk;
typedef struct {
  BindingGraph graph;
  SnapshotMap map,overlay,published;
  BindingRef root[BROOT_COUNT];
  BindingChunk *chunks;size_t chunkCap,chunkSlots;
  BindingFix *fix;size_t fixes,fixCap;
  K inputVector;V *outer,*outerWords;size_t outerCap;I words;
  V treeSlot;
  I *incoming,*lazyEntries,*lazyDirectoryEntries;
  size_t incomingCap,lazyEntryCap,lazyDirectoryEntryCap;
  UC *pins;size_t pinCap;
  BindingLazyCandidate *candidate;size_t candidateCap,candidates;
  BindingLazyDirectory *directory;size_t directoryCap,directories;
  size_t lazyCount,lazyDirectoryCount;
  uI lazyVersion;I lazyValid;
  uI version;
} BindingTemplate;
Z BindingTemplate bindingTemplate;
Z V bindingGrow(V buf,size_t *cap,size_t count,size_t size){
  size_t n=*cap?*cap:64;
  while(n<count){if(n>SIZE_MAX/2)R 0;n*=2;}
  if(n>SIZE_MAX/size)R 0;
  V p=realloc(buf,n*size);if(!p)R 0;
  *cap=n;R p;
}
#define BIND_RESERVE(buf,cap,count) ((size_t)(count)<=(cap) || \
  ((storage=bindingGrow(buf,&(cap),count,sizeof(*(buf)))) && ((buf)=storage,1)))
Z void bindingGraphBegin(BindingGraph *g,size_t base,SnapshotMap *map,SnapshotMap *common){
  g->oldNodes=g->nodes;g->oldEdges=g->edges;g->nodes=g->edges=0;
  g->base=base;g->map=map;g->common=common;g->changed=!g->valid;
}
Z I bindingNode(BindingGraph *g,K x,I kind,size_t count){
  size_t i=g->nodes,first=g->edges;V storage;
  if(i>=INTPTR_MAX-g->base || count>SIZE_MAX-first ||
     !BIND_RESERVE(g->node,g->nodeCap,i+1) ||
     !BIND_RESERVE(g->edge,g->edgeCap,first+count)){
    g->map->failed=1;R -1;
  }
  BindingNode node={xt,xn,kind,first,count,x,0,0,0,0,0};
  if(g->changed || i>=g->oldNodes || g->node[i].t!=xt || g->node[i].n!=xn ||
     g->node[i].kind!=kind || g->node[i].first!=first || g->node[i].count!=count){
    g->changed=1;g->node[i]=node;
  }else {g->node[i].source=x;g->node[i].lazyEnd=g->node[i].lazyTarget=0;}
  g->nodes++;g->edges+=count;
  R (I)(g->base+i);
}
Z void bindingEdge(BindingGraph *g,size_t edge,BindingRef ref){
  if(g->changed || edge>=g->oldEdges || g->edge[edge].node!=ref.node){
    g->changed=1;g->edge[edge]=ref;
  }else g->edge[edge].value=ref.value;
}
Z SnapshotEntry *bindingFind(BindingGraph *g,V key){
  SnapshotEntry *e=snapshotFind(g->map,key);
  if(e && e->key)R e;
  e=snapshotFind(g->common,key);R e && e->key?e:0;
}
Z I bindingMap(BindingGraph *g,V key,I node,I offset,I busy){
  if(!snapshotPut(g->map,key,(V)(uintptr_t)(node+1),0,busy))R 0;
  snapshotFind(g->map,key)->offset=offset;R 1;
}
Z BindingRef bindingVisit(BindingGraph *g,SnapshotMap *pub,K x,I depth,I privateSlots){
  BindingRef nil={-1,0};
  if(!x || g->map->failed || pub->failed)R nil;
  if(depth>128){g->map->failed=1;R nil;}
  if(xt==6)R (BindingRef){-1,x};
  SnapshotEntry *e=bindingFind(g,x);
  if(e){
    if(e->busy){g->map->failed=1;R nil;}
    R (BindingRef){(I)(uintptr_t)e->value-1,0};
  }
  if(!privateSlots && xt>=-4 && xt<0 && isMappedK(x))R (BindingRef){-1,snapshotMappedCopy(pub,x)};
  if(!privateSlots && snapshotPublishable(pub,x,depth))R (BindingRef){-1,x};
  if(pub->failed)R nil;
  I t=xt,n=xn;
  if(t>7 || t<-5){g->map->failed=1;R nil;}
  I count=t==7?TYPE_SEVEN_SIZE:(t==0 || t==5?n:0);
  I node=bindingNode(g,x,BIND_NORMAL,count);
  if(node<0 || !bindingMap(g,x,node,-1,1))R nil;
  size_t first=g->node[node-g->base].first;
  if(t==0 || t==5){
    DO(n,if(!bindingMap(g,kV(x)+i,node,i,0))break;)
    DO(n,if(g->map->failed || pub->failed)break;
      BindingRef ref=bindingVisit(g,pub,kK(x)[i],depth+1,t==5);bindingEdge(g,first+i,ref);)
  }else if(t==7){
    for(I i=CODE;i<TYPE_SEVEN_SIZE;i++)if(!bindingMap(g,kV(x)+i,node,i,0))break;
    DO(CODE,bindingEdge(g,first+i,nil))
    K code=kV(x)[CODE],cache=kV(x)[CACHE_IR];BindingRef ref=nil;
    if(n==3 && code && code->t==-3 && !isMappedK(code)){
      shareK(code);ref.value=code;
    }else if(code && code->t==-4 && n!=3){
      ref.node=bindingNode(g,code,n==2?BIND_FOREIGN:BIND_WORDS,0);
    }else ref=bindingVisit(g,pub,code,depth+1,0);
    bindingEdge(g,first+CODE,ref);
    for(I i=LOCALS;i<TYPE_SEVEN_SIZE;i++){
      ref=nil;
      if(g->map->failed || pub->failed)break;
      if(i!=CACHE_WD){
        if(i==CACHE_IR && n==3 && cache && cache->t==0 && cache->n==4 && snapshotPublishable(pub,cache,0))
          ref.value=cache;
        else ref=bindingVisit(g,pub,kV(x)[i],depth+1,i==CACHE_IR || i==CONJ);
      }
      bindingEdge(g,first+i,ref);
    }
  }
  snapshotFind(g->map,x)->busy=0;
  R (BindingRef){node,0};
}
Z I bindingAddFix(BindingFix **fix,size_t *count,size_t *capacity,BindingFix f){
  V storage;
  if(!BIND_RESERVE(*fix,*capacity,*count+1))R 0;
  (*fix)[(*count)++]=f;R 1;
}
// Resolve common slots only once. An input may introduce a private slot
// for a previously unbound word, so defer missing entries until its
// chunk's graph has been visited.
Z I bindingResolveSlot(BindingGraph *g,V treeSlot,BindingFix *f){
  if(f->source==treeSlot){f->target=BWORD_TREE;f->index=0;}
  else{
    SnapshotEntry *e=bindingFind(g,f->source);
    if(!e)R 0;
    f->target=e->offset==-2?BWORD_ANCHOR:(I)(uintptr_t)e->value-1;
    f->index=e->offset==-2?(I)(uintptr_t)e->value-1:e->offset;
  }
  f->source=0;R 1;
}
Z I bindingCollect(BindingGraph *g,size_t start,BindingFix **fix,size_t *count,size_t *capacity,V treeSlot,I resolve){
  for(size_t i=start;i<g->nodes;i++){
    BindingNode *a=g->node+i;
    if(a->kind!=BIND_WORDS)continue;
    DO(a->n,V word=kV(a->source)[i];
      if((UI)word<=DT_SIZE || word==&NIL)continue;
      BindingFix f=((BindingFix){(I)(g->base+(a-g->node)),i,BWORD_PENDING,0,word});
      if(resolve)bindingResolveSlot(g,treeSlot,&f);
      if(!bindingAddFix(fix,count,capacity,f))R 0;)
  }
  R 1;
}
Z I bindingPrepare(BindingTemplate *b,I workers,V *p,K input){
  V storage;
  if(!BIND_RESERVE(b->chunks,b->chunkCap,workers))R 0;
  if((size_t)workers>b->chunkSlots){
    memset(b->chunks+b->chunkSlots,0,((size_t)workers-b->chunkSlots)*sizeof(*b->chunks));
    b->chunkSlots=workers;
  }
  BindingGraph *g=&b->graph;
  bindingGraphBegin(g,0,&b->map,0);
  K roots[BROOT_COUNT]={KTREE,KONA_GSET,KONA_IDX,KONA_ARGS,KONA_WHO,
    KONA_PORT,KONA_CLIENT,prnt,grnt,cls,encf};
  DO(BROOT_COUNT,BindingRef ref=bindingVisit(g,&b->published,roots[i],0,0);
    if(g->changed || b->root[i].node!=ref.node){g->changed=1;b->root[i]=ref;}
    else b->root[i].value=ref.value;)
  if(b->published.failed || b->map.failed){g->valid=0;R 0;}
  if(g->nodes!=g->oldNodes || g->edges!=g->oldEdges)g->changed=1;
  if(g->changed){b->version++;
#ifdef DEBUG
    parallelTemplateBuilds++;
#endif
  }else{
#ifdef DEBUG
    parallelTemplateHits++;
#endif
  }
  g->valid=1;
  b->treeSlot=&KTREE;
  b->outer=p-1;while(adverbClass(*b->outer))b->outer--;
  b->words=p-b->outer+1;
  if(input->t<0){
    b->inputVector=isMappedK(input)?snapshotMappedCopy(&b->published,input):input;
    if(!b->inputVector)R 0;
    shareK(b->inputVector);
  }
  R bindingCollect(g,0,&b->fix,&b->fixes,&b->fixCap,b->treeSlot,1);
}
Z I bindingChunkPrepare(BindingTemplate *b,BindingChunk *c,K input,I begin,I end,uI seed){
  BindingGraph *g=&c->graph;V storage;
  bindingGraphBegin(g,b->graph.nodes,&b->overlay,&b->map);
  if(input->t==0){
    if(!BIND_RESERVE(c->input,c->inputCap,end-begin))goto fail;
    for(I i=begin;i<end;i++){
      BindingRef ref=bindingVisit(g,&b->published,kK(input)[i],0,0);
      c->input[c->inputs++]=ref;
      if(g->map->failed || b->published.failed)goto fail;
    }
  }
  // Preserve the old fixup order: common code, input graph code,
  // outer words, then code discovered while resolving external slots.
  for(size_t i=0;i<b->fixes;i++)if(b->fix[i].target==BWORD_PENDING &&
      !bindingAddFix(&c->fix,&c->fixes,&c->fixCap,b->fix[i]))goto fail;
  if(!bindingCollect(g,0,&c->fix,&c->fixes,&c->fixCap,b->treeSlot,0))goto fail;
  DO(b->words,V word=b->outer[i];
    if((UI)word<=DT_SIZE || word==&NIL)continue;
    BindingFix f=((BindingFix){-1,i,BWORD_PENDING,0,word});
    if(!bindingAddFix(&c->fix,&c->fixes,&c->fixCap,f))goto fail;)
  for(size_t i=0;i<c->fixes;i++){
    BindingFix f=c->fix[i];
    if(!bindingResolveSlot(g,b->treeSlot,&f)){
      // Anchor an external borrowed slot for the lifetime of this chunk.
      // Other words borrowing the same slot must resolve to this entry.
      size_t first=g->nodes;
      BindingRef ref=bindingVisit(g,&b->published,*(K*)f.source,0,0);
      if(g->map->failed || b->published.failed ||
         !BIND_RESERVE(c->anchors,c->anchorCap,c->anchorCount+1) ||
         !bindingMap(g,f.source,c->anchorCount,-2,0))goto fail;
      f.target=BWORD_ANCHOR;f.index=c->anchorCount;f.source=0;
      c->anchors[c->anchorCount++]=ref;
      if(!bindingCollect(g,first,&c->fix,&c->fixes,&c->fixCap,b->treeSlot,0))goto fail;
    }
    c->fix[i]=f;
  }
  snapshotMapClear(&b->overlay);
  ParallelSnapshot *s=&c->snapshot;
  s->seed=seed;s->context.directory=d_;
  s->enclosingParam=encp;s->subfunction=fsf;s->projection=prj;s->projection2=prj2;s->overMonad=fom;
  R 1;
fail:
  snapshotMapClear(&b->overlay);R 0;
}

// Defer only exclusive, contiguous private brace graphs in namespaces. Count
// *all* references (including worker-specific inputs and borrowed words)
// before selecting candidates. A second owner or outside relocation pins
// the entire subtree. Namespace entry objects themselves remain eager:
// their original order, attributes and slot addresses never change.
Z void bindingIncoming(BindingTemplate *b,BindingRef r){
  if(r.node>=0 && (size_t)r.node<b->graph.nodes)b->incoming[r.node]++;
}
Z void bindingPin(BindingTemplate *b,BindingRef r){
  if(r.node>=0 && (size_t)r.node<b->graph.nodes)b->pins[r.node]=1;
}
Z I bindingPinnedFix(BindingTemplate *b,BindingFix f){
  if(f.target==BWORD_TREE)R 1;
  if(f.target>=0)bindingPin(b,(BindingRef){f.target,0});
  R 0;
}
Z I bindingExclusive(BindingTemplate *b,I node,I depth){
  if(depth>128 || node<0 || (size_t)node>=b->graph.nodes ||
     b->incoming[node]!=1)R -1;
  BindingNode *a=b->graph.node+node;
  if(a->kind!=BIND_NORMAL)R -1;
  I next=node+1;
  for(size_t j=0;j<a->count;j++){
    BindingRef r=b->graph.edge[a->first+j];
    if(r.node<0)continue;
    if(r.node!=next || (next=bindingExclusive(b,next,depth+1))<0)R -1;
  }
  R next;
}
Z I bindingEntry(BindingTemplate *b,I i){
  if(i<0 || (size_t)i>=b->graph.nodes || b->incoming[i]!=1)R 0;
  BindingNode *a=b->graph.node+i;
  R a->t==0 && a->n==3 && a->count==3;
}
// The common graph version covers private node shape, ownership edges
// and root indices. Cache only its structural candidates: raw word
// relocations, input and external anchors are live, per-batch pins.
Z void bindingLazyDirectory(BindingTemplate *b,I node,I owner,I parent){
  BindingGraph *g=&b->graph;
  if(node<0 || (size_t)node>=g->nodes || b->incoming[node]!=1 || g->node[node].t!=5)R;
  I dir=b->directories++;
  b->directory[dir]=(BindingLazyDirectory){node,owner,parent,0,0};
  BindingNode *d=g->node+node;
  DO(d->count,I entry=g->edge[d->first+i].node;
    if(!bindingEntry(b,entry))continue;
    BindingNode *e=g->node+entry;I value=g->edge[e->first+1].node;
    if(value<0)continue;
    BindingNode *v=g->node+value;
    if(v->t==5){bindingLazyDirectory(b,value,entry,dir);continue;}
    if(v->t!=7 || v->n!=3)continue;
    I end=bindingExclusive(b,value,0);
    if(end<0)continue;
    b->candidate[b->candidates++]=((BindingLazyCandidate){entry,value,end,dir});)
}
Z I bindingLazyLayout(BindingTemplate *b){
  if(b->lazyValid && b->lazyVersion==b->version){
#ifdef DEBUG
    parallelLazyLayoutHits++;
#endif
    R 1;
  }
  BindingGraph *g=&b->graph;V storage;
  b->lazyValid=0;b->candidates=b->directories=0;
  if(!BIND_RESERVE(b->incoming,b->incomingCap,g->nodes) ||
     !BIND_RESERVE(b->candidate,b->candidateCap,g->nodes) ||
     !BIND_RESERVE(b->directory,b->directoryCap,g->nodes))R 0;
  memset(b->incoming,0,g->nodes*sizeof(I));
  DO(BROOT_COUNT,bindingIncoming(b,b->root[i]))
  DO(g->edges,bindingIncoming(b,g->edge[i]))
  bindingLazyDirectory(b,b->root[BROOT_TREE].node,-1,-1);
  b->lazyVersion=b->version;b->lazyValid=1;
#ifdef DEBUG
  parallelLazyLayoutBuilds++;
#endif
  R 1;
}
Z void bindingPlanLazy(BindingTemplate *b,I workers){
  BindingGraph *g=&b->graph;V storage;
  b->lazyCount=b->lazyDirectoryCount=0;
  if(g->nodes<128 || !bindingLazyLayout(b) || !b->candidates ||
     !BIND_RESERVE(b->pins,b->pinCap,g->nodes) ||
     !BIND_RESERVE(b->lazyEntries,b->lazyEntryCap,b->candidates) ||
     !BIND_RESERVE(b->lazyDirectoryEntries,b->lazyDirectoryEntryCap,b->directories))R;
  memset(b->pins,0,g->nodes);
  DO(b->fixes,if(bindingPinnedFix(b,b->fix[i]))R;)
  DO(workers,BindingChunk *c=b->chunks+i;
    DO2(c->graph.edges,bindingPin(b,c->graph.edge[j]))
    DO2(c->inputs,bindingPin(b,c->input[j]))
    DO2(c->anchorCount,bindingPin(b,c->anchors[j]))
    DO2(c->fixes,if(bindingPinnedFix(b,c->fix[j]))R;))
  // Parent-first directory traversal propagates every outside pin down
  // its subtree. A borrowed raw slot can expose that whole directory.
  DO(b->directories,BindingLazyDirectory *d=b->directory+i;
    d->blocked=b->pins[d->node] || (d->entry>=0 && b->pins[d->entry]) ||
      (d->parent>=0 && b->directory[d->parent].blocked);
    d->active=0;)
  DO(b->candidates,BindingLazyCandidate *a=b->candidate+i;
    if(b->directory[a->dir].blocked || b->pins[a->entry] ||
       memchr(b->pins+a->first,1,a->end-a->first))continue;
    g->node[a->entry].lazyTarget=a->first+1;g->node[a->first].lazyEnd=a->end;
    b->lazyEntries[b->lazyCount++]=a->entry;
    b->directory[a->dir].active=1;)
  // Any ancestor may be exposed as an ordinary dictionary. Keep the
  // stable owning entry's slot (not the dictionary pointer: its storage
  // may move when a worker adds new names).
  for(size_t i=b->directories;i>0;){
    BindingLazyDirectory *d=b->directory+--i;
    if(!d->active || d->parent<0)continue;
    b->directory[d->parent].active=1;
    b->lazyDirectoryEntries[b->lazyDirectoryCount++]=d->entry;
  }
}
// Seal all parent-dependent metadata before dispatch. Workers never
// dereference a parent private object/slot, including raw code: copy only
// immutable payload bytes and leave borrowed word positions for relocation.
Z I bindingGraphSeal(BindingGraph *g){
  V storage;
  for(size_t i=0;i<g->nodes;i++){
    BindingNode *a=g->node+i;K x=a->source;
    if(a->t==7){
      a->context=kV(x)[CONTeXT];a->depth=kV(x)[DEPTH];
    }else if(a->t!=0 && a->t!=5){
      size_t width=bp(a->t);
      if(a->n<0 || (uI)a->n>(SIZE_MAX-g->rawBytes)/width)R 0;
      size_t bytes=a->n*width;a->raw=g->rawBytes;
      if(!BIND_RESERVE(g->raw,g->rawCap,g->rawBytes+bytes))R 0;
      if(a->kind==BIND_WORDS){
        DO(a->n,V word=kV(x)[i];
          if((UI)word>DT_SIZE && word!=&NIL)word=0;
          memcpy(g->raw+a->raw+i*sizeof(V),&word,sizeof(V));)
      }else if(bytes)memcpy(g->raw+a->raw,kV(x),bytes);
      g->rawBytes+=bytes;
    }
    a->source=0;
  }
  R 1;
}
Z I bindingSeal(BindingTemplate *b,I workers){
  V storage;
  if(!bindingGraphSeal(&b->graph) ||
     !BIND_RESERVE(b->outerWords,b->outerCap,b->words))R 0;
  DO(b->words,V word=b->outer[i];
    b->outerWords[i]=(UI)word<=DT_SIZE || word==&NIL?word:0;)
  DO(workers,if(!bindingGraphSeal(&b->chunks[i].graph))R 0;)
  DO(b->fixes,b->fix[i].source=0;)
  b->outer=0;b->treeSlot=0;
  snapshotMapClear(&b->map);snapshotMapClear(&b->overlay);
  R 1;
}

Z K bindingValue(K *copies,BindingRef ref){
  R ci(ref.node<0?ref.value:copies[ref.node]);
}
Z I bindingShellRange(BindingGraph *g,K *copies,I failAt,size_t first,size_t end,I lazy){
  for(size_t i=first;i<end;i++){
    if(g->node[i].lazyEnd && !lazy){i=g->node[i].lazyEnd-1;continue;}
    if(failAt>=0 && (size_t)failAt==g->base+i)R 0;
    BindingNode *a=g->node+i;K z=newK(a->t,a->t==7?TYPE_SEVEN_SIZE:a->n);
    if(!z)R 0;
    z->n=a->n;copies[g->base+i]=z;
  }
  R 1;
}
Z I bindingShells(BindingGraph *g,K *copies,I failAt){
  R bindingShellRange(g,copies,failAt,0,g->nodes,0);
}
// The common recipe is wired identically in every worker. Reserve its
// shared edge references in bulk while the parent is still exclusive;
// workers transfer those references into their own slots without atomic
// increments. A worker failing before wiring returns its whole share.
Z void bindingReturnShares(BindingGraph *g,size_t edges,I workers){
  for(size_t i=0;i<g->nodes;i++){
    BindingNode *a=g->node+i;
    if(a->first>=edges)break;
    if(a->lazyEnd){i=a->lazyEnd-1;continue;}
    for(size_t j=a->first;j<a->first+a->count && j<edges;j++){
      BindingRef r=g->edge[j];
      if(r.node<0 && r.value)DO(workers,K x=r.value;cd(x);)
    }
  }
}
Z I bindingReserveShares(BindingGraph *g,I workers){
  for(size_t i=0;i<g->nodes;i++){
    BindingNode *a=g->node+i;if(a->lazyEnd){i=a->lazyEnd-1;continue;}
    for(size_t j=a->first;j<a->first+a->count;j++){
      BindingRef r=g->edge[j];
      if(r.node<0 && !shareKRetain(r.value,workers)){
        bindingReturnShares(g,j,workers);R 0;
      }
    }
  }
  R 1;
}
Z K bindingEdgeValue(K *copies,BindingRef ref,I reserved){
  R reserved && ref.node<0?ref.value:bindingValue(copies,ref);
}
Z void bindingWireRange(BindingGraph *g,K *copies,I reserved,I sealed,size_t first,size_t end,I lazy){
  for(size_t i=first;i<end;i++){
    if(g->node[i].lazyEnd && !lazy){i=g->node[i].lazyEnd-1;continue;}
    BindingNode *a=g->node+i;K z=copies[g->base+i];
    if(a->t==7){
      kV(z)[CONTeXT]=sealed?a->context:kV(a->source)[CONTeXT];
      kV(z)[DEPTH]=sealed?a->depth:kV(a->source)[DEPTH];
      for(I j=CODE;j<TYPE_SEVEN_SIZE;j++)kK(z)[j]=bindingEdgeValue(copies,g->edge[a->first+j],reserved);
    }else if(a->t==0 || a->t==5){
      DO(a->n,kK(z)[i]=bindingEdgeValue(copies,g->edge[a->first+i],reserved))
    }else if(a->n)memcpy(kV(z),sealed?(V)(g->raw+a->raw):(V)kV(a->source),a->n*bp(a->t)); // payload only
  }
}
Z void bindingWire(BindingGraph *g,K *copies,I reserved,I sealed){
  bindingWireRange(g,copies,reserved,sealed,0,g->nodes,0);
}
// Missing local parameter values also use NULL; only a registered
// slot may be filled. Reuse an open-addressed index within the batch.
Z BindingLazySlot *bindingLazyFind(BindingChunk *c,K entry){
  size_t i=snapshotHash(entry,c->lazyCap-1);
  while(c->lazy[i].entry && c->lazy[i].entry!=entry)i=(i+1)&(c->lazyCap-1);
  R c->lazy+i;
}
Z void bindingMaterialize(BindingChunk *c,BindingLazySlot *slot){
  if(slot->first<0)R;
  BindingGraph *g=&bindingTemplate.graph;
  I first=slot->first,end=slot->end;K *copies=c->copies;
  I failAt=c->lazyFailAt==-4?MIN(first+1,end-1):-1;
  I ok=!c->lazyFailed && bindingShellRange(g,copies,failAt,first,end,1);
  if(ok){
    bindingWireRange(g,copies,0,1,first,end,1);
    kK(slot->entry)[1]=ci(copies[first]);
#ifdef DEBUG
    c->lazyMade++;
#endif
  }else{
    // Do not publish a half-wired graph or leave a NULL binding for a
    // legacy reader. The job fails even if K code traps the diagnostic.
    kK(slot->entry)[1]=_n();c->lazyFailed=1;
    kerr("parallel snapshot");
  }
  for(I i=first;i<end;i++){cd(copies[i]);copies[i]=0;}
  slot->first=-1;
  if(!--c->lazyPending)c->snapshot.context.lazy=0;
}
void parallelBindingValue(K entry){
  BindingChunk *c=workerContext->lazy;
  if(!c)R;
  BindingLazySlot *slot=bindingLazyFind(c,entry);
  if(slot->entry)bindingMaterialize(c,slot);
}
void parallelBindingExpose(K value){
  BindingChunk *c=workerContext->lazy;
  if(!c || !value || value->t!=5)R;
  I expose=value==c->snapshot.context.tree;
  if(!expose)DO(c->lazyDirectoryCount,if(value==*c->lazyDirectories[i]){expose=1;break;})
  if(expose)DO(c->lazyCap,if(c->lazy[i].entry)bindingMaterialize(c,c->lazy+i))
}
Z void bindingPatch(BindingChunk *c,BindingFix f){
  ParallelSnapshot *s=&c->snapshot;
  V *dest=f.dest<0?s->words:kV(c->copies[f.dest]);
  V slot=f.target==BWORD_TREE?(V)&s->context.tree:
    f.target==BWORD_ANCHOR?(V)EVP(DI(s->context.anchors,f.index)):
    f.index<0?(V)c->copies[f.target]:(V)(kV(c->copies[f.target])+f.index);
  dest[f.offset]=slot;
}
Z void snapshotReset(ParallelSnapshot *s){
  V *words=s->words;size_t capacity=s->wordCapacity;
  if(s->wordCount && words)memset(words,0,s->wordCount*sizeof(V));
  memset(s,0,sizeof(*s));s->words=words;s->wordCapacity=capacity;
}
Z void snapshotFree(ParallelSnapshot *s){
  cd(s->input);cd(s->parent);cd(s->grandparent);cd(s->closure);cd(s->enclosing);
  cd(s->context.tree);cd(s->context.gset);cd(s->context.idx);cd(s->context.anchors);
  cd(s->context.args);cd(s->context.who);cd(s->context.port);cd(s->context.client);
  DO(AE(s->context.builtins),if(s->context.builtins[i])cd(s->context.builtins[i]))
  snapshotReset(s);
}
// The legacy scalar constructors used by itemAtIndex assume allocation
// succeeds. In preparation, a failed scalar allocation must reach the
// readiness barrier as a failure rather than dereferencing a null K.
Z K bindingVectorItem(K x,I i){
  if(xt<-4 || xt>=0)R itemAtIndex(x,i);
  if(xt==-4 && !kS(x)[i])R 0;
  K z=newK(-xt,1);if(!z)R 0;
  size_t width=bp(xt);memcpy(z->k,(C*)x->k+i*width,width);
  R z;
}
Z I bindingInstantiate(BindingTemplate *b,BindingChunk *c,I begin,I end,I failAt,I reserved){
  ParallelSnapshot *s=&c->snapshot;V storage;
  size_t count=b->graph.nodes+c->graph.nodes;
  if(!BIND_RESERVE(c->copies,c->copyCap,count)){
    if(reserved)bindingReturnShares(&b->graph,b->graph.edges,1);
    R 0;
  }
  if(count)memset(c->copies,0,count*sizeof(K));
  K *copies=c->copies;I ok=0,sealed=reserved;
  if(!bindingShells(&b->graph,copies,failAt) || !bindingShells(&c->graph,copies,failAt))goto done;
  bindingWire(&b->graph,copies,reserved,sealed);reserved=0;
  bindingWire(&c->graph,copies,0,sealed);
#ifdef DEBUG
  if(failAt==-2)goto done;
#endif
  s->context.tree=bindingValue(copies,b->root[BROOT_TREE]);
  s->context.gset=bindingValue(copies,b->root[BROOT_GSET]);s->context.idx=bindingValue(copies,b->root[BROOT_IDX]);
  s->context.args=bindingValue(copies,b->root[BROOT_ARGS]);
  s->context.who=bindingValue(copies,b->root[BROOT_WHO]);s->context.port=bindingValue(copies,b->root[BROOT_PORT]);
  s->context.client=bindingValue(copies,b->root[BROOT_CLIENT]);
  s->parent=bindingValue(copies,b->root[BROOT_PARENT]);s->grandparent=bindingValue(copies,b->root[BROOT_GRANDPARENT]);
  s->closure=bindingValue(copies,b->root[BROOT_CLOSURE]);s->enclosing=bindingValue(copies,b->root[BROOT_ENCLOSING]);
  if(c->anchorCount){s->context.anchors=newK(5,c->anchorCount);if(!s->context.anchors)goto done;}
  DO(c->anchorCount,K e=newK(0,3);if(!e)goto done;
    kK(s->context.anchors)[i]=e;
    K name=newK(4,1);if(!name)goto done;
    *kS(name)=LS;kK(e)[0]=name;
    kK(e)[1]=bindingValue(copies,c->anchors[i]);kK(e)[2]=_n();)
  s->input=newK(0,end-begin);if(!s->input)goto done;
  for(I i=begin;i<end;i++){
    if(b->inputVector){if(!(kK(s->input)[i-begin]=bindingVectorItem(b->inputVector,i)))goto done;}
    else kK(s->input)[i-begin]=bindingValue(copies,c->input[i-begin]);
#ifdef DEBUG
    if(failAt==-3)goto done; // fail after the first input has been installed
#endif
  }
  if(!BIND_RESERVE(s->words,s->wordCapacity,b->words))goto done;
  s->wordCount=b->words;memcpy(s->words,sealed?b->outerWords:b->outer,b->words*sizeof(V));
  for(size_t i=0;i<b->fixes;i++)if(b->fix[i].target!=BWORD_PENDING)bindingPatch(c,b->fix[i]);
  for(size_t i=0;i<c->fixes;i++)bindingPatch(c,c->fix[i]);
  if(sealed && b->lazyCount){
    if(b->lazyCount>SIZE_MAX/2 || !BIND_RESERVE(c->lazy,c->lazyCap,2*b->lazyCount))goto done;
    memset(c->lazy,0,c->lazyCap*sizeof(*c->lazy));
    c->lazyCount=c->lazyPending=0;c->lazyFailed=0;c->lazyFailAt=failAt;
    if(!BIND_RESERVE(c->lazyDirectories,c->lazyDirectoryCap,b->lazyDirectoryCount))goto done;
    c->lazyDirectoryCount=b->lazyDirectoryCount;
    DO(b->lazyDirectoryCount,c->lazyDirectories[i]=kK(copies[b->lazyDirectoryEntries[i]])+1)
    DO(b->lazyCount,I entry=b->lazyEntries[i];I first=b->graph.node[entry].lazyTarget-1;
      BindingLazySlot *slot=bindingLazyFind(c,copies[entry]);
      *slot=((BindingLazySlot){copies[entry],first,b->graph.node[first].lazyEnd});
      c->lazyCount++;)
    c->lazyPending=c->lazyCount;s->context.lazy=c;
#ifdef DEBUG
    c->lazyMade=0;c->lazyDeferred=c->lazyCount;
#endif
  }
  ok=1;
done:
  // All shells are pinned by the temporary array until references and
  // relocations are installed. Even partial allocation is unwound here.
  DO(count,if(copies[i]){cd(copies[i]);copies[i]=0;})
  if(reserved)bindingReturnShares(&b->graph,b->graph.edges,1);
  R ok;
}
Z void bindingGraphClear(BindingGraph *g){
  DO(g->nodes,g->node[i].source=0;g->node[i].context=g->node[i].depth=0;)
  DO(g->edges,g->edge[i].value=0;)
  if(g->rawBytes)memset(g->raw,0,g->rawBytes);
  g->rawBytes=0;g->map=g->common=0;
}
Z void bindingGraphFree(BindingGraph *g){
  free(g->node);free(g->edge);free(g->raw);memset(g,0,sizeof(*g));
}
Z void bindingFinish(BindingTemplate *b,I keepSnapshots){
  bindingGraphClear(&b->graph);
  DO(BROOT_COUNT,b->root[i].value=0;)
  if(b->fixes)memset(b->fix,0,b->fixes*sizeof(*b->fix));
  if(b->outerWords && b->words<=b->outerCap)memset(b->outerWords,0,b->words*sizeof(V));
  b->lazyCount=b->lazyDirectoryCount=0;b->fixes=0;b->outer=0;b->inputVector=0;b->treeSlot=0;b->words=0;
  for(size_t i=0;i<b->chunkSlots;i++){
    BindingChunk *c=b->chunks+i;
    bindingGraphClear(&c->graph);
    if(c->inputs)memset(c->input,0,c->inputs*sizeof(*c->input));
    if(c->anchorCount)memset(c->anchors,0,c->anchorCount*sizeof(*c->anchors));
    if(c->fixes)memset(c->fix,0,c->fixes*sizeof(*c->fix));
    c->inputs=c->anchorCount=c->fixes=0;
    if(c->lazyCount)memset(c->lazy,0,c->lazyCap*sizeof(*c->lazy));
    if(c->lazyDirectoryCount)memset(c->lazyDirectories,0,c->lazyDirectoryCount*sizeof(K*));
    c->lazyCount=c->lazyPending=c->lazyDirectoryCount=0;c->lazyFailed=0;
    // Completed jobs already cleared their owning references. This also
    // resets scalar context metadata for unlaunched/preparation failures.
    if(!keepSnapshots)snapshotReset(&c->snapshot);
  }
  snapshotMapClear(&b->map);snapshotMapClear(&b->overlay);snapshotMapClear(&b->published);
}
Z void snapshotStorageTrim(I n){
  BindingTemplate *b=&bindingTemplate;
  for(size_t i=n;i<b->chunkSlots;i++){
    BindingChunk *c=b->chunks+i;
    bindingGraphFree(&c->graph);free(c->input);free(c->anchors);free(c->fix);
    free(c->copies);free(c->lazy);free(c->lazyDirectories);free(c->snapshot.words);memset(c,0,sizeof(*c));
  }
  if((size_t)n<b->chunkSlots)b->chunkSlots=n;
}
Z void snapshotStorageFree(void){
  BindingTemplate *b=&bindingTemplate;
  snapshotStorageTrim(0);free(b->chunks);
  snapshotMapFree(&b->map);snapshotMapFree(&b->overlay);snapshotMapFree(&b->published);
  bindingGraphFree(&b->graph);free(b->fix);free(b->outerWords);free(b->incoming);free(b->lazyEntries);free(b->lazyDirectoryEntries);
  free(b->pins);free(b->candidate);free(b->directory);memset(b,0,sizeof(*b));
}

// A result crossing back into the parent must not retain a borrowed slot
// into the worker namespace. Ordinary data can cross without serialization.
Z I parallelData(K x,I depth){
  if(!x || depth>128 || xt<-4 || xt>6)R 0;
  if(xt==0 || xt==5)DO(xn,if(!parallelData(kK(x)[i],depth+1))R 0)
  R 1;
}
Z void *parallelGeneralThread(void *arg){
  ParallelJob *j=arg;BindingChunk *c=j->binding;ParallelSnapshot *s=&c->snapshot;
  parallelPoolEnter();workerContext=&s->context;reactiveWorkerEnabled=0;parallelDepth=1;
  I ready=1;
#ifdef DEBUG
  c->lazyMade=c->lazyDeferred=0;
#endif
  if(j->prepare){
    I failAt=-1;
#ifdef DEBUG
    if(c-bindingTemplate.chunks==parallelSnapshotFailWorker)failAt=parallelSnapshotFailAt;
#endif
    I prepared=bindingInstantiate(&bindingTemplate,c,j->start,j->end,failAt,1);
#ifdef DEBUG
    j->prepared=prepared;
#endif
    if(!prepared && fer!=2)kerr("parallel snapshot");
    ready=parallelReady(prepared);
  }
  if(ready)init_genrand64(s->seed);
  for(I i=j->start;ready && i<j->end;i++){
    if(interrupted){BE;break;}
#ifdef DEBUG
    if(j->prepare)j->evaluated=1;
#endif
    KSET(prnt,ci(s->parent));KSET(grnt,ci(s->grandparent));
    KSET(cls,ci(s->closure));KSET(encf,ci(s->enclosing));
    encp=s->enclosingParam;fsf=s->subfunction;prj=s->projection;prj2=s->projection2;fom=s->overMonad;
    K a=kK(s->input)[i-j->start];
    K z=dv_ex(0,s->words+s->wordCount-2,a);
    if(c->lazyFailed){cd(z);kerr("parallel snapshot");break;}
    if(!z || fer==2 || !parallelData(z,0)){
      cd(z);if(fer!=2)kerr("parallel result");break;
    }
    kK(j->output)[i]=z;
  }
  if(fer==2)snprintf(j->error,sizeof(j->error),"%s",*errmsg?errmsg:"signal");
  KSET(prnt,0);KSET(grnt,0);KSET(cls,0);KSET(encf,0);
  // Release private caches and snapshots before returning the allocator lanes.
  parallelResetExecution(1);
#ifdef DEBUG
  j->lazyDeferred=c->lazyDeferred;j->lazyMaterialized=c->lazyMade;
#endif
  // The slot table borrows private entries. Clear it before dropping the
  // namespace; a parked worker retains only allocation capacity.
  if(c->lazyCount)memset(c->lazy,0,c->lazyCap*sizeof(*c->lazy));
  if(c->lazyDirectoryCount)memset(c->lazyDirectories,0,c->lazyDirectoryCount*sizeof(K*));
  c->lazyCount=c->lazyPending=c->lazyDirectoryCount=0;
  workerContext=0;snapshotFree(s);parallelDepth=0;
  if(j->prepare)parallelPoolLeaveCached();else parallelPoolLeave();
  R 0;
}

Z I parallelNumeric(K x){R x && ABS(xt)>=1 && ABS(xt)<=2;}
Z K parallelCopy(K x){
  K y=newK(xt,xn);U(y)
  memcpy(y->k,x->k,xn*bp(xt));R y;
}
Z I parallelMonad(V w){
  // These kernels accept and return numeric atoms/vectors and do not
  // invoke K, intern symbols, or modify any shared evaluator state.
  R irNumericMonad(w) || (irOrdinary(w,1) && verbsChar(w)=='_');
}
Z I parallelDyad(V w){R irNumericDyad(w) || (irOrdinary(w,2) && verbsChar(w)=='^');}
Z I parallelReduce(V w){
  R parallelDyad(w) && DT[(L)w].alt_funcs.verb_over!=0;
}
Z I parallelPlan(ParallelPlan *plan,V *p,K x){
  if(!irNumericContext())R 0;
  if(x->t==0){DO(x->n,if(!parallelNumeric(kK(x)[i]))R 0)}
  else if(!parallelNumeric(x))R 0;
  V w=p[-1];K f=0;
  if(parallelMonad(w)){plan->primitive=w;R 1;}
  if(w==(V)offsetOver && parallelReduce(p[-2])){plan->reduce=p[-2];R 1;}
  if((UI)w<=DT_SIZE)R 0;
  f=*(K*)w;
  if(!f || f->t!=7)R 0;
  K conj=kV(f)[CONJ];
  if(f->n==1){
    V *words=kW(f);
    if(conj){
      if(conj->t || conj->n!=2 || kVC(f)->n!=2 || !parallelDyad(words[0]))R 0;
      K left=kK(conj)[0],right=kK(conj)[1];
      if((!left)==(!right) || !parallelNumeric(left?left:right))R 0;
      plan->primitive=words[0];plan->bound=left?left:right;plan->boundLeft=left!=0;R 1;
    }
    if(kVC(f)->n==3 && (UI)words[0]>DT_SIZE && parallelDyad(words[1]) &&
       parallelNumeric(*(K*)words[0])){
      plan->primitive=words[1];plan->bound=*(K*)words[0];plan->boundLeft=1;R 1;
    }
    if(kVC(f)->n==2 && parallelMonad(words[0])){plan->primitive=words[0];R 1;}
    if(kVC(f)->n==3 && words[1]==(V)offsetOver && parallelReduce(words[0])){
      plan->reduce=words[0];R 1;
    }
    R 0;
  }
  if(f->n!=3 || conj || ((K)kV(f)[PARAMS])->n!=1 ||
     (kV(f)[CACHE_TREE] && !irFrame(f,kV(f)[CACHE_TREE])) || irCaptureCache(f))R 0;
  K locals=kV(f)[LOCALS];
  if(locals->n>=IR_MAX)R 0;
  plan->slots=locals->n+1;
  // Do not speculative-parse names, system forms or nested literals that
  // can alter the namespace or produce parse-time side effects. Permit
  // declared names and existing numeric globals, numbers and ordinary
  // numeric verb punctuation. Unknown identifiers never reach the parser.
  K code=kV(f)[CODE];S name=*kS(kK(DI(kV(f)[PARAMS],0))[0]);size_t nn=strlen(name);
  for(S u=kC(code);*u;){
    if(isalpha((UC)*u)){
      S v=u;while(isalnum((UC)*u)||*u=='_')u++;
      if((size_t)(u-v)==nn && !memcmp(v,name,nn))continue;
      S sym=spn(v,u-v);
      if(DE(locals,sym))continue;
      K *slot=irGlobalSlot(kV(f)[CONTeXT],sym);
      if(!slot || !parallelNumeric(*slot))R 0;
    }else if(*u=='_' && (isalnum((UC)u[1]) || u[1]=='_'))R 0;
    else if(isdigit((UC)*u) || isspace((UC)*u) || strchr("+-*%|&^<>=~#_/();:",*u))u++;
    else if(*u=='.' && ((u>kC(code) && isdigit((UC)u[-1])) || isdigit((UC)u[1])))u++;
    else R 0;
  }
  K ir=*irProgramSlot(f);
  if(ir && ir->t==0 && ir->n==4)ir=ci(ir);
  else{
    K tree=irFreshTree(f);U(tree)
    K copy=kclone(f);M(copy,tree)
    S savedLine=lineB;I savedFll=fll,savedFer=fer,savedIR=KONA_IR;
    I savedSignal=signalError,savedCancel=debugCancelled;C savedError[256];memcpy(savedError,errmsg,sizeof(savedError));
    // Name metadata is required even if ordinary bytecode dispatch is
    // disabled: this verified private program is the thread safety gate.
    KONA_IR=1;
    K fw=wd_(kC(code),code->n,&tree,copy);
    KONA_IR=savedIR;
    lineB=savedLine;fll=savedFll;fer=savedFer;memcpy(errmsg,savedError,sizeof(savedError));signalError=savedSignal;debugCancelled=savedCancel;
    ir=fw?irCompile(copy,fw,tree):0;
    cd(fw);cd(tree);cd(copy);
  }
  if(!ir || ir->t!=0){cd(ir);R 0;}
  IRProgram q=irView(ir);
  if(q.ng && reactiveHasActive()){cd(ir);R 0;}
  DO(q.ng,K *slot=irGlobalSlot(kV(f)[CONTeXT],q.names[i]);
    if(!slot || !parallelNumeric(*slot)){cd(ir);R 0;}
    plan->globals[i]=*slot)
  K constants=kK(ir)[1];
  DO(constants->n,if(!parallelNumeric(q.constants[i])){cd(ir);R 0;})
  for(I pc=0;pc<q.n;pc+=2){
    I op=q.code[pc],arg=q.code[pc+1];
    if((op==IR_LOAD || op==IR_STORE) && arg>=0 && arg<plan->slots)continue;
    if(op==IR_MODIFY && arg/DT_SIZE<plan->slots && parallelDyad((V)(L)(arg%DT_SIZE)))continue;
    if(op==IR_CONST || op==IR_RETURN || op==IR_GLOBAL || op==IR_BEGIN_STORE ||
       op==IR_ERROR_ENTER || op==IR_ERROR_EXIT || op==IR_POP || op==IR_NEXT)continue;
    if(op==IR_NATIVE_STAGED)op=arg;
    if(op==IR_ADVERB1 && arg%DT_SIZE==offsetOver && parallelReduce((V)(L)(arg/DT_SIZE)))continue;
    if(op>0 && (parallelMonad((V)(L)op) || parallelDyad((V)(L)op)))continue;
    cd(ir);R 0;
  }
  K *memo=irProgramSlot(f);
  if(KONA_IR && !*memo && (memo==(K*)kV(f)+CACHE_IR || !q.ng))*memo=ci(ir);
  plan->program=ir;R 1;
}

Z void *parallelThread(void *arg){
  ParallelJob *j=arg;ParallelPlan *plan=j->plan;
  parallelPoolEnter();parallelWorker=1;
  K constants[IR_MAX]={0},globals[IR_MAX]={0},stack[IR_MAX],bound=0;
  K *globalSlots[IR_MAX];
  IRProgram q={0};
  if(plan->bound && !(bound=parallelCopy(plan->bound)))goto done;
  if(plan->program){
    q=irView(plan->program);
    I n=kK(plan->program)[1]->n;
    DO(n,if(!(constants[i]=parallelCopy(q.constants[i])))goto done;)
    q.constants=constants;
    DO(q.ng,if(!(globals[i]=parallelCopy(plan->globals[i])))goto done;globalSlots[i]=globals+i)
    // All operations and binding roles have been audited; no instruction
    // may resolve into the live namespace from a worker.
    q.flags=0;
  }
  for(I i=j->start;i<j->end;i++){
    if(interrupted){BE;break;}
    K a, z;
    if(j->input->t==0)a=parallelCopy(kK(j->input)[i]);
    else a=itemAtIndex(j->input,i);
    if(!a)break;
    if(bound)z=((K(*)(K,K))DT[(L)plan->primitive].func)(plan->boundLeft?bound:a,plan->boundLeft?a:bound);
    else if(plan->primitive)z=((K(*)(K))DT[(L)plan->primitive].func)(a);
    else if(plan->reduce)z=((K(*)(K,K))DT[(L)plan->reduce].alt_funcs.verb_over)(0,a);
    else {
      K values[IR_MAX],*frame[IR_MAX];
      values[0]=a;
      DO(plan->slots,if(i)values[i]=_n();frame[i]=values+i)
      z=irExecute(&q,0,0,frame,globalSlots,stack);
      DO(plan->slots,cd(values[i]))
      a=0;
    }
    cd(a);
    if(!z || fer==2){cd(z);if(!fer)ME;break;}
    kK(j->output)[i]=z;
  }
done:
  if(plan->program){DO(kK(plan->program)[1]->n,cd(constants[i])) DO(q.ng,cd(globals[i]))}
  cd(bound);
  if(fer==2)snprintf(j->error,sizeof(j->error),"%s",*errmsg?errmsg:"signal");
  parallelResetExecution(0);parallelWorker=0;parallelPoolLeaveCached();R 0;
}

#ifndef WIN32
// Children inherit the calling context using fork's copy-on-write
// snapshot. Only ordinary data results are transported, not raw pointers,
// functions, mapped storage or changes to the child's namespace.
Z I parallelIO(int fd,V data,size_t n,I writing){
  char *p=data;
  while(n){
    ssize_t r=writing?write(fd,p,MIN(n,1<<20)):read(fd,p,MIN(n,1<<20));
    if(r<0 && errno==EINTR)continue;
    if(r<=0)R 0;
    p+=r;n-=r;
  }
  R 1;
}
Z void parallelChild(ParallelJob *j){
  parallelDepth++;
  K z=newK(0,j->end-j->start),prnt0=ci(prnt),grnt0=ci(grnt);
  if(z)for(I i=j->start;i<j->end;i++){
    if(interrupted){BE;break;}
    if(j->input->t==0){
      if(prnt0)KSET(prnt,ci(prnt0))
      if(grnt0)KSET(grnt,ci(grnt0))
    }
    K a=itemAtIndex(j->input,i);
    K r=a?dv_ex(0,j->p-1,a):0;cd(a);
    if(grnt && !prnt)prnt=ci(grnt);
    if(!r || fer==2){cd(r);if(!fer)ME;break;}
    kK(z)[i-j->start]=r;
  }
  cd(prnt0);cd(grnt0);
  if(fer!=2 && !parallelData(z,0))NE;
  int fd=fileno(j->file);I bytes=0;
  V buf=0;
  if(fer!=2 && z){
    bytes=rep(z,0);
    if(bytes<=0 || (uI)bytes>SIZE_MAX || !(buf=calloc(1,(size_t)bytes)))ME;
    else if(wrep(z,buf,0)!=bytes)NE;
  }
  if(fer==2){snprintf(j->error,sizeof(j->error),"%s",*errmsg?errmsg:"signal");bytes=0;}
  I ok=parallelIO(fd,j->error,sizeof(j->error),1) &&
       parallelIO(fd,&bytes,sizeof(bytes),1) &&
       (!bytes || parallelIO(fd,buf,(size_t)bytes,1));
  // No parent atexit handlers, stdio flushes or interpreter cleanup.
  _Exit(ok?0:1);
}
Z I parallelRead(ParallelJob *j){
  int fd=fileno(j->file);I bytes=0,used=0;
  struct stat st;
  if(lseek(fd,0,SEEK_SET)<0 || fstat(fd,&st) ||
     !parallelIO(fd,j->error,sizeof(j->error),0) ||
     !parallelIO(fd,&bytes,sizeof(bytes),0))R 0;
  j->error[sizeof(j->error)-1]=0;
  if(j->error[0])R 1;
  if(bytes<=0 || (uI)bytes>SIZE_MAX || st.st_size<(off_t)(sizeof(bytes)+sizeof(j->error)) ||
     (uI)bytes!=(uI)st.st_size-sizeof(bytes)-sizeof(j->error))R 0;
  V buf=malloc((size_t)bytes);U(buf)
  if(!parallelIO(fd,buf,(size_t)bytes,0)){free(buf);R 0;}
  K z=rrep(buf,buf+bytes,&used,0,0);free(buf);
  if(!z || used!=bytes || z->t || z->n!=j->end-j->start){cd(z);R 0;}
  DO(z->n,kK(j->output)[j->start+i]=ci(kK(z)[i]))
  cd(z);R 1;
}
#endif

Z K eachParallel(V *p,K b){
  if(!parallelTasks || parallelDepth || b->t>0 || !b->n ||
     debugStepping() || fCheck || KONA_DEBUG || !strcmp(fBreak,"s"))R each2(0,p,b);
  I n=MIN(ABS(parallelTasks),b->n);
  ParallelPlan plan={0};
  // General functions, captures and nonnumeric data use private interpreter
  // snapshots when threads are requested. Never replay a partial task.
  I general=parallelTasks>0 && !parallelPlan(&plan,p,b);
  if(general && fer==2)R 0;
  if(general && reactiveHasActive()){cd(plan.program);R kerr("parallel reactive binding");}
  K z=newK(0,b->n);
  ParallelJob *jobs=calloc((size_t)n,sizeof(*jobs));
  if(!z || !jobs){cd(z);cd(plan.program);free(jobs);R ME;}
  I begin=0,started=0,failed=0;
  C error[256]="";
  DO(n,ParallelJob *j=jobs+i;
    j->plan=&plan;j->p=p;j->input=b;j->output=z;j->start=begin;
    begin+=b->n/n+(i<b->n%n);j->end=begin)
  if(parallelTasks>0){
    I workerPrepare=0;
    if(general){
      uI seed=genrand64_int64();BindingTemplate *bindings=&bindingTemplate;
      if(!bindingPrepare(bindings,n,p,b)){
        bindingFinish(bindings,0);cd(z);cd(plan.program);free(jobs);
        if(fer!=2)kerr("parallel snapshot");
        R 0;
      }
      for(I i=0;i<n;i++){
        ParallelJob *j=jobs+i;
        j->binding=bindings->chunks+i;
        if(!bindingChunkPrepare(bindings,j->binding,b,j->start,j->end,seed+0x9e3779b97f4a7c15ULL*i)){
          bindingFinish(bindings,0);
          cd(z);cd(plan.program);free(jobs);
          if(fer!=2)kerr("parallel snapshot");
          R 0;
        }
      }
      // A readiness rendezvous and parallel refcount traffic are not
      // worthwhile for tiny snapshots. Keep the same indexed recipe but
      // instantiate small views on the coordinator before dispatch.
      size_t largest=bindings->graph.nodes;
      DO(n,size_t size=bindings->graph.nodes+jobs[i].binding->graph.nodes;
        size+=jobs[i].end-jobs[i].start;largest=MAX(largest,size);)
      workerPrepare=n>1 && largest>=512;
#ifdef DEBUG
      if(parallelSnapshotFailWorker>=0)workerPrepare=1;
      if(workerPrepare && (parallelSnapshotFailWorker<0 || parallelSnapshotFailAt<0))
#else
      if(workerPrepare)
#endif
        bindingPlanLazy(bindings,n);
      DO(n,jobs[i].prepare=workerPrepare;)
      if(workerPrepare){
        if(!bindingSeal(bindings,n) || !bindingReserveShares(&bindings->graph,n)){
          bindingFinish(bindings,0);cd(z);cd(plan.program);free(jobs);
          R kerr("parallel snapshot");
        }
      }else{
        for(I i=0;i<n;i++){
          ParallelJob *j=jobs+i;
          if(!bindingInstantiate(bindings,j->binding,j->start,j->end,-1,0)){
            DO(n,snapshotFree(&jobs[i].binding->snapshot))
            bindingFinish(bindings,0);cd(z);cd(plan.program);free(jobs);
            if(fer!=2)kerr("parallel snapshot");
            R 0;
          }
        }
        // The small-tier snapshots are complete; the shared recipe and
        // sampled-vector owner are no longer needed by their evaluators.
        bindingFinish(bindings,1);
      }
    }
    started=parallelWorkersRun(jobs,n,general?parallelGeneralThread:parallelThread,workerPrepare);
    if(started!=n){
      strcpy(error,"thread");
      if(workerPrepare)bindingReturnShares(&bindingTemplate.graph,bindingTemplate.graph.edges,n);
      else if(general)DO(n,snapshotFree(&jobs[i].binding->snapshot))
    }
    if(workerPrepare)bindingFinish(&bindingTemplate,0);
#ifdef DEBUG
    DO(started,parallelWorkerPrepared+=jobs[i].prepared;parallelWorkerEvaluated+=jobs[i].evaluated;
      parallelLazyDeferred+=jobs[i].lazyDeferred;parallelLazyMaterialized+=jobs[i].lazyMaterialized;)
#endif
    DO(started,if(!error[0] && jobs[i].error[0])strcpy(error,jobs[i].error))
  }
#ifndef WIN32
  else{
    // Do not fork an interpreter child with parked pool threads.
    parallelWorkersTrim(0);
    fflush(NULL);
    for(;started<n;started++){
      ParallelJob *j=jobs+started;
      if(!(j->file=tmpfile())){strcpy(error,"file");break;}
      pid_t pid=fork();
      if(!pid)parallelChild(j);
      if(pid<0){strcpy(error,"fork");break;}
      j->pid=pid;
    }
    if(started<n)DO(started,kill(jobs[i].pid,SIGKILL))
    // Poll waits so Ctrl-C can stop every child, including a long-running
    // kernel or a function which does not check the interpreter flag.
    I live=started;
    while(live){
      if(interrupted || failed){DO(started,if(jobs[i].pid>0)kill(jobs[i].pid,SIGKILL))}
      DO(started,ParallelJob *j=jobs+i;if(j->pid>0){
        int status;pid_t r=waitpid(j->pid,&status,WNOHANG);
        if(r<0 && errno==EINTR)continue;
        if(r){j->pid=0;live--;
          if(r<0 || !WIFEXITED(status) || WEXITSTATUS(status))failed=1;
          else if(!parallelRead(j) || j->error[0])failed=1;
        }
      })
      if(live)usleep(1000);
    }
    DO(n,if(jobs[i].file)fclose(jobs[i].file))
    DO(started,if(!error[0] && jobs[i].error[0])strcpy(error,jobs[i].error))
  }
#endif
#ifdef DEBUG
  parallelJobs+=started;
#endif
  cd(plan.program);free(jobs);
  if(interrupted){interrupted=0;cd(z);R BE;}
  if(error[0] || failed || started!=n){cd(z);R kerr(error[0]?error:"subtask");}
  DO(z->n,if(!kK(z)[i]){cd(z);R kerr("subtask");})
  z=demote(z);if(z && z->t==1)z->t=-1;
  R z;
}


Z K exFinish(K z,I ofam);
Z K exIR(K ir,K f,K tree,K **globals){
  I ofam=fam;nfam++;frg++;
  if(*kI(kK(ir)[0])==IR_BEGIN_STORE)fam=0;
  IRActivation active={f,ir,!kV(f)[CACHE_WD],irActive};
  irActive=&active;
  K *frame[IR_MAX];K stack[IR_MAX],entries[IR_MAX];
  I n=tree->n,calls=kI(kK(ir)[3])[kK(ir)[2]->n]&IR_CALL_MASK;
  // A native call can replace or grow a dictionary (including moving
  // its list storage). Own individual entries, not the expandable
  // container, across such a call; frame slots belong to those entries.
  if(!calls)ci(tree);
  DO(n,K entry=DI(tree,i);if(calls)entries[i]=ci(entry);frame[i]=EVP(entry))
  K z=irRun(ir,f,frame,globals,stack);
  if(calls){DO(n,cd(entries[i]))}else cd(tree);
  irActive=active.prev;
  frg--;
  if(!frg){encp=0;KSET(encf,0);KSET(grnt,0)}
  R exFinish(z,ofam);
}

//1. Use PARAMETER list (or XYZ tuple) to merge CONJ and ARGS-G into LOCAL-DICT-TREE
//2. Execute as normal, except
//   a. The LOCAL-DICT-TREE acts as the "KTREE"
//   b. Double-colon assignment :: adds to the dictionary in CONTeXT

//Note:  a:{c::1}       <--- even without executing c is set (_n) in context
//       a:{{d::1}}     <--- d set in context (_n, if executed then 1)
//       a:{e:1 {e::2}} <--- e not set

//  X1   local vars
//  X2   _f self-reference
//  X3   a::2 global assignment
//  X4   {[a;b;c]} args
//  X5   {x+y} implicit args
//  X6   execution {}[2]
//  X7   assigned variables wholly local: {b} (global/context) vs. {b:2} (local)
//  X8   projection {}[1;;3] --- 7-{1,2,3} types. Verb projections come for free
//   9   proper sub-functions (hint is the non-null f passed to wd_(). Inherit/copy active dict to kV()[LOCAL] )
//       Arthur: "subfunctions are just projections, eg  c:{[f;g]{f g x}} composition d:{[f;g]{[f;g;x]f g x}[f;g]} composition c[-:;%:] 3 ; d[-:;%:] 3
//  X10  {  :x  } early return
//  X11  Reusably compiled

//For -7 (7-0) CONJ is unexecuted brackets. For 7-{1,2,3} it's 0-type with NULLs
//K3.2 Bug - {b:1_,/";a",/:$a:!x; "{[",b,"]a3}[" ,(1_,/";",/:$a ),"]" } 67890  --> Sometimes works, sometimes stack error, sometimes crash
Z K vfKnown(V q, K g,I known)
{
  VCHK(g);
  if (interrupted) {if(!parallelWorker&&!inThreadTask())interrupted=0; R BE;}

  //V w=(*(V*)q);

  if(!g)R 0; //??? R w converted to type7...or ?
  K z=0;I braceBoundary=0;
  U(g=promote(g))
  I gn=g->n;

  I k=sva(q);
  I n=-1,j=0;
  if(!k&&!(*(V*)q)){cd(g); R 0;}// (2="2") 2 err

  if(q>(V)DT_SIZE){ K h=(K)(*(V*)q);
    if(h->t==7 && h->n==1 && kK(h)[CODE] && (UI)kK(kK(h)[CODE])[0]>DT_SIZE){
      if(kK(h)[CODE]->n==3 && (*(K*)(kS(kK(h)[CODE])[0]))->t==0 ) { z=dot(*(K*)(kS(kK(h)[CODE])[0]),g); GC; }
      if((UI)kK(kK(h)[CODE])[1]==0x3a && g->t==0 ){ z=dot( *(K*)(kS(kK(h)[CODE])[0]), kK(g)[0] ); GC; } } }

  n=known>=0?known:valence(q); I ee=0;
  if(q>(V)DT_SIZE){
    // O("DBG: q>(V)DT_SIZE valence=%lld\n",n);
    K e=*(K*)q;
    // O("DBG: e={%lld,%lld}\n",e->t,e->n);
    if(e->t==7 && e->n==1 && (V)kS(kK(e)[CODE])[0]>(V)DT_SIZE && (*(K*)kS(kK(e)[CODE])[0])->t==7){
      if(!(n==1 && kW(e)[kVC(e)->n-2]==(V)offsetEachpair)){n=2;ee=1;}
    }}

  if(ee && !kV(g)[0] && kV(g)[1])fom=1;

  if( ((k || (*(K*)q)->t==7) && ( ((UI)q<DT_SIZE || (*(V*)q))  && gn>n && !(!n && 1>=gn)))
      || (ee && g->n>1 && kV(g)[0] && kV(g)[1]) ) {
    if(kK(g)[0]==NULL){VE; GC;}
    if(3!=kK(g)[0]->t || 1==(*(K*)q)->n || kK(g)[1]==NULL) {
      if(g->t==0 && gn==2 && kK(*(K*)q)[CODE]->t==-4
         && (V)kS(kK(*(K*)q)[CODE])[0]>(V)DT_SIZE
         && (*(K*)kS(kK(*(K*)q)[CODE])[0])->t==7 ) { //issue #277
        V w[2]; w[0]=(V)kS(kK(*(K*)q)[CODE])[0]; w[1]=(V)offsetOver;
        z=overMonad(kK(g)[0], &w[1], kK(g)[1]); GC; }
      else {VE; GC;} }
    else {g=enlist(collapse(g)); gn=g->n; cd(kK(g)[0]);} }

  I argc=0; DO(gn,if(kK(g)[i])argc++)

  K a=0,b=0,c=0,d=0;
  if(gn >0){a=kK(g)[0];VCHK(a);}
  if(gn >1){b=kK(g)[1];VCHK(b);}
  if(gn >2){c=kK(g)[2];VCHK(c);}
  if(gn >3){d=kK(g)[3];VCHK(d);}
  // O("DBG: gn=%lld\n",gn);

  //valence overloaded verbs
  if(gn > 2 && (q==offsetWhat || q==offsetSSR)){ z=(q==offsetWhat?what_triadic:_ssr)(a,b,c); GC; }
  if(gn > 2 && (q==offsetAt   || q==offsetDot )){ z= (q==offsetAt?at_tetradic:dot_tetradic)(a,b,c,d); GC;}
  //common verbs

  // O("DBG: k=%lld a=%p b=%p\n",k,a,b);

  if(2==k && a && b){ fnc=DT[(L)q].text;
    if(fnci<127){fncp[fnci]=q; fnci++;}
    if(cls && a->t==6) z=((K(*)(K,K))DT[(L)q].func)(cls,b);
    else z=((K(*)(K,K))DT[(L)q].func)(a,b);
    GC; }
  //? (+).1 -> err ; {[a;b]a+b} 1 -> err
  if(2==k && !a){VE; GC;} //Reachable? Projection?

  //Reachable: try "#'(1;1 2)" (the # is dyadic not monadic #:). We return projection (#[1;],#[1 2;]), K3.2 gives valence error
  if((2==k || q==offsetSSR) && !b)
  { K v = Kv(), kb = newK(-4,2); M(v,kb)
    kK(kb)[0]=q;
    kK(kb)[1]=0;
    kV(v)[CODE] = kb;
    z = vf_ex(&v,g); //Punt and let another call to vf_ex handle projecting. Probably could build the projected-verb here instead.
    cd(v);
    GC;
  } //old comment: Projection? '(1+)' -> 1+  Build 7-verb? (Refactor with 'c' from []+: ex and maybe another place?)

  //+:[a] ... +:[a;b] handled above (valence err)
  if(1==k && a) { z= ((K(*)(K))DT[(L)q].func)(a); GC;}
  if(1==k && !a) GC; //Reachable? Projection?
  //Functions  7-{1,2,3}
  K f = (K) (*(V*)q); I ft=f->t;

  if(ft != 7){z=g?dot(f,g):f; GC;}//TODO: check this for !a and for dict. ternary is superfluous since g nonzero?
  I t=f->n;
  if(t==2 && inThreadTask()){kerr("parallel side effect");GC;}
  if(-1==n)n=valence(f); //don't compute twice

  //Projecting simple verbs works. The ex 7-type wrapper will catch simple verbs and they will make it back here. (except in above 2==k && a && !b case?)
  K o=kV(f)[CODE]; K p=kV(f)[PARAMS]; K r=kV(f)[CONJ];
  I special = 1==t && !r && (offsetAt==*kW(f) || offsetDot==*kW(f) || offsetWhat==*kW(f)); //_ssr is not special (not overloaded)

  if(o->t!=-3){
    I ii=o->n-2; //not the terminating NULL, but the entry before
    V*u=(V*) kK(o)+ii;
    if(2==n && 1==adverbClass(*u) ) n=gn; //   / \ '  but maybe should exclude '
  }

  K qc0de=kK(*(K*)q)[CODE];
  if((7==qc0de->t || -4==qc0de->t) && 3==qc0de->n && offsetWhat==(V)kV(qc0de)[1]){
    z=what(*(K*)kV(kK(*(K*)q)[CODE])[0],*(K*)kV(g)); GC; }

  if(n && (argc<gn || (gn<n && (!special||gn<=1) ))) //Project. Move this ahead of verbs when finished
  {
    // KLONE: charfn stuff
    // O("\n%s:%d kclone(f)",__FILE__,__LINE__);
    z=kclone(f); //Is this an opportunity to capture an under-referenced function?
                 //Consider if it could be in use as part of assignment, etc.
    if(!z)GC;
    I ae=0; K*m=(K*)kV(z)+CONJ;
    if(special && gn!=4)n=2; // .'"98" cases. allows a:.[+] then a 2 3  (. is forced 2-adic & not .[;;;]) is this a kluge?
    K zc0de=kK(z)[CODE]; // O("\n%s:%d zc0de=%p [%lld,%lld,%lld]",__FILE__,__LINE__,zc0de,zc0de->t,zc0de->n,rc(zc0de));fflush(stdout);
    if((7==zc0de->t || -4==zc0de->t) && 3<zc0de->n && (V*)kK(zc0de)[1]==(V)offsetAt && (V*)kK(zc0de)[2]==(V)offsetEach){ae=1; n=1;}
    if(!*m) *m=newK(0,n);
    if(!*m){cd(z);GC;}
    K *q=kK(*m);
    DO((*m)->n, if(!q[i] && j<gn) q[i]=ci(kK(g)[j++]))
    // O("\n%s:%d ae=%lld",__FILE__,__LINE__,ae);
    if(ae) {
      V w[5]; w[0]=(V)kS(kK(z)[CODE])[0]; w[1]=(V)offsetAt; w[2]=(V)offsetEach; w[3]=(V)kK(kK(z)[CONJ]); w[4]=0;
      // O("\n%s:%d &w[0]=%p w[0]=%p",__FILE__,__LINE__,&w[0],w[0]);
      K zz= ex2(&w[0],0); cd(g); cd(z); R zz; }
    GC;
  }//K3.2 Projection {[a;b;c]}[;1][1;] returns self. Indicates different (7-0 style?) method

  V v;K tree;
  SW(t)
  {
    CS(1,//Executing a derived verb such as 1+2* or (+/)
      if(!r) {z=ex2(kW(f),g);GC;} //No CONJ
      K m=newK(0,r->n);           //CONJ
      if(!m)GC;
      K *q=kK(m);
      DO(m->n, q[i]=ci(kK(r)[i]); if(!q[i] && j<gn) q[i]=ci(kK(g)[j++]))
      if(prj){V*w=&kW(f)[1]; z=bv_ex(w,m);}
      else z=ex2(kW(f),m);
      cd(m);
    )
    CS(2, //Executing a dynamically loaded library function from 2:
      v=kW(f)[1];
      K a[7]; DO(7,a[i]=0)
      if(r)memcpy(a,kK(r),MIN(r->n,7)*sizeof(V)); //MIN(.,7) is superfluous
      DO(7,if(!a[i] && j<gn)a[i]=kK(g)[j++])
      /* A projection's valence is its remaining argument count, not the
       * native entry point's original arity. */
      SW((L)kW(f)[0])
      {
        CS(0,z=((K(*)())v)())
        CS(1,z=((K(*)(K))v)(a[0]))
        CS(2,z=((K(*)(K,K))v)(a[0],a[1]))
        CS(3,z=((K(*)(K,K,K))v)(a[0],a[1],a[2]))
        CS(4,z=((K(*)(K,K,K,K))v)(a[0],a[1],a[2],a[3]))
        CS(5,z=((K(*)(K,K,K,K,K))v)(a[0],a[1],a[2],a[3],a[4]))
        CS(6,z=((K(*)(K,K,K,K,K,K))v)(a[0],a[1],a[2],a[3],a[4],a[5]))
        CS(7,z=((K(*)(K,K,K,K,K,K,K))v)(a[0],a[1],a[2],a[3],a[4],a[5],a[6]))
      }
    )
    CS(3, //Executing a {} character function such as {1+1}, {x+y+z-1}, or {[a;b] a+b}
      braceBoundary=1;

      if(irIsActive(f)){
        if(irCalls>=128){kerr("stack");GC;}
        K copy=kclone(f);if(!copy)GC;
        if(irFrame(f,kV(f)[CACHE_TREE])){
          K t=irFreshTree(copy);if(!t){cd(copy);GC;}kV(copy)[CACHE_TREE]=t;
        }
        I oldstk=stk;I oldstk1=stk1;
        irCalls++;z=vf_ex(&copy,g);irCalls--;
        stk=oldstk;stk1=oldstk1;cd(copy);GC;
      }
      if(((L)kV(f)[DEPTH]) > 500){kerr("stack"); GC; }
      if(stk > 2e6){kerr("stack"); GC; }
      stk++;

      I j=0; K*e; K fw; I stepping=0;

      K otree=0;
      if(!(tree=kV(f)[CACHE_TREE])) {  //could merge this and and CACHE_WD check by duplicating the arg merge DO
        tree=irFreshTree(f);if(!tree){stk--;GC;}
        kV(f)[CACHE_TREE]=tree; }
      if(fsf && prnt && kV(prnt)[LOCALS] && kV(prnt)[CACHE_TREE]){
        KSET(kV(prnt)[CACHE_TREE],Djoin(kV(prnt)[LOCALS],kV(prnt)[CACHE_TREE]));
        otree=(tree=kV(prnt)[CACHE_TREE]); irInvalidateWords(prnt); }

      if(!r && gn==p->n && argc==gn){
        DO(p->n,e=EVP(DI(tree,i));KSET(*e,ci(kK(g)[i])))
      }else{
        DO(p->n,e=EVP(DI(tree,i)); cd(*e); *e=0; if(r && i<r->n) *e=ci(kK(r)[i]); if(!*e && j<g->n) *e=ci(kK(g)[j++]))
      } //merge in: CONJ with function args

      #ifdef DEBUG
      if(stk1>5) {kerr("stack");z=_n();goto clear_args;}
      #else
      if(stk1>1e3) {kerr("stack");z=_n();goto clear_args;}
      #endif
      K pending=irPendingCapture(f);
      #ifdef DEBUG
      I raw=pending!=0;
      #endif
      if(pending){
        kV(f)[CACHE_IR]=0; // transfer ownership to the local variable
        I ok=otree || !KONA_IR || irAttachCapture(f,pending);
        cd(pending);
        if(!ok)goto clear_args;
      }
      K *program=irProgramSlot(f);K ir=*program;K *globals[IR_MAX];
      I captured=irCaptureCache(f)!=0;
      I memo=program!=(K*)kV(f)+CACHE_IR;I shared=memo&&!captured;
      if(!otree && irReady(ir,f,tree,globals)){
        #ifdef DEBUG
        if(raw && captured)irRawWarmHits++;
        #endif
        ci(ir);stk1++;z=exIR(ir,f,tree,globals);stk1--;cd(ir);
        goto clear_args;
      }
      // A globals-bearing program can outlive replacement of a whole
      // namespace; a captured layout can outlive replacement of its
      // dictionary. On declined preflight, reparse rather than use
      // potentially dangling dictionary addresses in the old word list.
      if(reactiveEnabled || captured || (ir && ir->t==0 && kK(ir)[2]->n))KSET(kV(f)[CACHE_WD],0);
      fw=RDK(kV(f)[CACHE_WD]); I t=0;
      if(!fw || (t=(UI)kW(fw)[0]>DT_SIZE || (kVC(fw)->n>1 && (UI)kW(fw)[1]>DT_SIZE))) {
        if(t) KSET(kV(f)[CACHE_WD],0);
	// pahihu: do NOT clone here
        K fC=ci(kV(f)[CONJ]); K fCT=ci(kV(f)[CACHE_TREE]); KSET(kV(f)[CONJ],0); KSET(kV(f)[CACHE_TREE],0);
        K fc=ci(f);
        kV(fc)[DEPTH]++; fw=wd_(kC(o),o->n,&tree,fc); KSET(kV(f)[CACHE_WD],fw); kV(fc)[DEPTH]--;
	cd(fc);
	kV(f)[CONJ]=fC; kV(f)[CACHE_TREE]=fCT;
        }

      if(!fw)goto clear_args;
      if(KONA_IR && !reactiveEnabled && !ir && !otree && irExecutableFrame(f,tree) &&
         (!memo || (!fsf && !encp && !cls && !fer && !fCheck &&
                      !KONA_DEBUG && !KONA_APL_DYAD && strcmp(fBreak,"s")))){
        ir=irCompile(f,fw,tree);
        if(!ir)goto clear_args;
        // A shared program is only valid for independent instances.
        // Never publish a program resolving globals or capture-specific
        // slots into the literal's memo, even if a parser path surprised us.
        if(shared && ir->t==0 && kK(ir)[2]->n){cd(ir);ir=0;}
        else *program=ir;
      }
      if(!otree && irReady(ir,f,tree,globals)){
        ci(ir);stk1++;z=exIR(ir,f,tree,globals);stk1--;cd(ir);
        goto clear_args;
      }

      stepping=debugEnter(f);
      if(debugConsole && !parallelDepth && !inThreadTask()){
        DebugFrame frame;frame.parent=debugFrame;frame.tree=ci(tree);frame.source=ci(o);frame.directory=kV(f)[CONTeXT];
        debugFrame=&frame;
        ci(fw); stk1++; z=ex(fw); stk1--;
        debugFrame=frame.parent;cd(frame.tree);cd(frame.source);
      }else{ci(fw); stk1++; z=ex(fw); stk1--;}
clear_args:
      if(stepping)stepActive=0;
      // pahihu: tree may be released here, we do not hold a reference on it !!!
      // 'perm' test succeeds in TEST, caused DE in RELEASE
      tree=otree?(prnt?kV(prnt)[CACHE_TREE]:0):kV(f)[CACHE_TREE];
      //tree=otree?prnt?kV(prnt)[CACHE_TREE]:0:kV(f)[CACHE_TREE];
      if(tree)DO(p->n,e=EVP(DI(tree,i)); cd(*e); *e=0; )
      stk--;
    )
  }

  if(encp==2) { I ff=0;      // Access the parameters of an enclosing function
    if(z && z->t==7 && z->n==3 && kV(z)[CODE] && strchr(kC(kK(z)[CODE]),"z"[0]) && kV(z)[PARAMS] && kK(z)[PARAMS]->n) {
      ff=1; DO(kK(z)[PARAMS]->n, if(IFP[2]==*kS(kK(kK(kK(z)[PARAMS])[i])[0])){ff=0; break;} ) }
    if(ff) {
      CTjoin(&kK(z)[CACHE_TREE],IFP[2],kK(g)[0]);
      encp=3; } }
  if(encp==1) { I ff=0;
    if(z && z->t==7 && z->n==3 && kV(z)[CODE] && strchr(kC(kK(z)[CODE]),"y"[0]) && kV(z)[PARAMS] && kK(z)[PARAMS]->n) {
      ff=1; DO(kK(z)[PARAMS]->n, if(IFP[1]==*kS(kK(kK(kK(z)[PARAMS])[i])[0])){ff=0; break;} ) }
    if(ff) {
      CTjoin(&kK(z)[CACHE_TREE],IFP[1],kK(g)[0]);
      encp=2; } }
  if(encp==0) { I ff=0;
    if(z && z->t==7 && z->n==3 && kV(z)[CODE] && strchr(kC(kK(z)[CODE]),"x"[0]) && kV(z)[PARAMS] && kK(z)[PARAMS]->n) {
      ff=1; DO(kK(z)[PARAMS]->n, if(IFP[0]==*kS(kK(kK(kK(z)[PARAMS])[i])[0])){ff=0; break;} ) }
    if(ff) {
      CTjoin(&kK(z)[CACHE_TREE],IFP[0],kK(g)[0]);
      encp=1; } }

cleanup:
  if(debugLive() && fer==2){
    if(signalError && z){cd(z);z=0;}
    if(!z && !debugCancelled && (!signalError || braceBoundary)){
      S label=(UI)q<DT_SIZE?DT[(L)q].text:braceBoundary?"function":"application";
      z=debugErrorWait(label);
    }
  }
  cd(g);
  R z;
}

K vf_ex(V q,K g){R vfKnown(q,g,-1);}

//Could probably fold ex0 into this function
Z V ex_(V a, I r)//Expand wd()->7-0 types, expand and evaluate brackets
{
  K x,y=0,z,tmp;

  if(!a || VA(a) || bk(a)) R a;
  // O("\n%s:%d a=%p",__FILE__,__LINE__,a);fflush(stdout);
  if(reactiveEnabled && !reactiveRead(a))R 0;
  if(!(x=*(K*)a) || 7!=xt || (0<xn && xn<4)) R ci(x); //assert xn>=4 -> conditionals or similar

  r=xn<4?r:xn; //suggests maybe r should be stored on 7type itself

  if(kV(x)[CONJ])
  {
    if((tmp=*(K*)(kV(x)+CONJ))) if(offsetColon==*kW(tmp) && (UI)*(kW(tmp)+1)>DT_SIZE)fer=1;
    y=ex_(kV(x)+CONJ,2); //Use 0-type with NULLS if passing to function
    // XXX access last elt
#define LEN(x)	(x?x->n:-1)
    // if(!yt&&yn>1)O("DBG: %lld",LEN(kK(y)[yn-1]));
    U(y);
    if(y->t == 0 && y->n==0){cd(y); y=_n();}
    if(fer>0 && !fCheck) R y;
  }
  // O("DBG: ex_ y=%p\n",y);
  z=_ex0(kW(x),y,r,1);  //eval wd()
  // O("DBG: ex_ y=%p\n",y);
  // cd(y);

  R z;
}

/* Attribute source executes in the owner's directory, independently
 * of the referencing function's activation and parser state. */
K reactiveEval(K source,S directory){
  extern KONA_TLS I fdc;
  K parent=prnt,grand=grnt,enclosing=encf,closure=cls;
  I old[]={fer,fer1,fwh,stk,stk1,prj,prj2,fsf,encp,frg,fam,nfam,fom,fll,fbr,fbs,fdc};
  S dir=d_,a=lineA,b=lineB;
  prnt=grnt=encf=cls=0;
  fer=fer1=fwh=stk=stk1=prj=prj2=fsf=encp=frg=nfam=fom=fll=fbr=fbs=0;fam=1;fdc=0;
  d_=directory;
  K parsed=wd(kC(source),source->n);
  K result=0;
  if(fer!=2)result=ex(parsed);else cd(parsed);
  I error=fer==2 || !result;
  cd(prnt);cd(grnt);cd(encf);cd(cls);
  prnt=parent;grnt=grand;encf=enclosing;cls=closure;
  fer=error?2:old[0];fer1=old[1];fwh=old[2];stk=old[3];stk1=old[4];
  prj=old[5];prj2=old[6];fsf=old[7];encp=old[8];frg=old[9];fam=old[10];nfam=old[11];
  fom=old[12];fll=old[13];fbr=old[14];fbs=old[15];fdc=old[16];
  d_=dir;lineA=a;lineB=b;
  if(error){cd(result);R 0;}
  R result;
}

/* Embedded calls operate on the live namespace, but must not inherit the
 * caller's enclosing-function/projection state or leave stale evaluator flags
 * behind. Unlike debugger evaluation, updates are intentionally visible. */
K embedEval(S source,K arguments){
  extern KONA_TLS I fdc;
  K parent=prnt,grand=grnt,enclosing=encf,closure=cls;
  I old[]={fer,fer1,fwh,stk,stk1,prj,prj2,fsf,encp,frg,fam,nfam,fom,fll,fbr,fbs,fdc,fnci,signalError,debugCancelled};
  S a=lineA,b=lineB,fn=fnc;V calls[128];memcpy(calls,fncp,sizeof(calls));
  prnt=grnt=encf=cls=0;
  fer=fer1=fwh=stk=stk1=prj=prj2=fsf=encp=frg=nfam=fom=fll=fbr=fbs=fdc=fnci=0;fam=1;
  K z=X(source);
  if(z && arguments && fer!=2){
    K f=z;z=0;
    if(f->t==7)z=dot(f,arguments);else kerr("type");
    cd(f);
  }
  I error=fer==2 || !z;
  if(error){cd(z);z=0;}
  cd(prnt);cd(grnt);cd(encf);cd(cls);
  prnt=parent;grnt=grand;encf=enclosing;cls=closure;
  fer=error?2:(old[11]?old[0]:0);fer1=old[11]?old[1]:0;fwh=old[2];stk=old[3];stk1=old[4];
  prj=old[5];prj2=old[6];fsf=old[7];encp=old[8];frg=old[9];fam=old[10];nfam=old[11];
  fom=old[12];fll=old[13];fbr=old[14];fbs=old[15];fdc=old[16];fnci=old[17];
  if(!error){signalError=old[18];debugCancelled=old[19];}
  lineA=a;lineB=b;fnc=fn;memcpy(fncp,calls,sizeof(calls));R z;
}

/* Evaluate debugger expressions against a fresh snapshot.  Never let a
 * prompt assignment invalidate a suspended word list or activation.
 * Data returned by : owns its references independently of the snapshot. */
K debugEval(S source,I display){
  extern KONA_TLS I fdc;
  K root=KTREE,gs=KONA_GSET,ix=KONA_IDX;
  K parent=prnt,grand=grnt,enclosing=encf,closure=cls;
  I old[]={fer,fer1,fwh,stk,stk1,prj,prj2,fsf,encp,frg,fam,nfam,fom,fll,fbr,fbs,fdc,
           fnci,signalError,debugCancelled,KONA_IR,reactiveEnabled};
  V savedCalls[128];memcpy(savedCalls,fncp,sizeof(savedCalls));
  C savedError[256];memcpy(savedError,errmsg,sizeof(savedError));
  S dir=d_,a=lineA,b=lineB,primitive=fnc,breakMode=fBreak,armed=stepName;
  I stepping=stepActive,errorMode=fError,checking=fCheck,trapDepth=debugTrapDepth;
  DebugFrame *frame=debugFrame;
  K result=0,snapshot=kcopy(root);
  if(!snapshot){memcpy(errmsg,savedError,sizeof(savedError));fer=old[0];signalError=old[18];debugCancelled=old[19];R 0;}
  // No caller linkage crosses the snapshot boundary. Nested failures
  // during this command have their own live frames, and cancellation
  // or Signal may unwind only those frames, never the outer activation.
  debugFrame=0;fCheck=0;debugTrapDepth=0;
  KTREE=snapshot;KONA_GSET=_n();KONA_IDX=_n();reactiveEnabled=0;KONA_IR=0;
  prnt=grnt=encf=cls=0;
  fer=fer1=fwh=stk=stk1=prj=prj2=fsf=encp=frg=nfam=fom=fll=fbr=fbs=fdc=fnci=0;
  fam=1;fnc=lineA=lineB=0;stepName=0;stepActive=0;fBreak="n";
  kerr("undescribed");
  if(frame){
    d_=frame->directory;
    K *local=denameDirectory(&KTREE,d_,1);
    K tree=frame->tree;
    if(!local)goto restore;
    DO(tree->n,K entry=DI(tree,i);S name=*kS(kK(entry)[0]);
      if(!*name || !simpleString(name) || DE(tree,name)!=entry)continue;
      K *slot=denameD(local,name,1);
      if(!slot)goto restore;
      K value=EV(entry);K copy=value?kcopy(value):_n();if(!copy)goto restore;
      KSET(*slot,copy))
  }
  if(*source=='\\'){kerr("debug command");goto restore;}
  result=exTop(source,strlen(source));
  if(fer==2){cd(result);result=0;}
  // Parse errors and top-level Signals have no suspended primitive to
  // resume. Suspend the prompt command itself, after its evaluator has
  // unwound; a replacement then represents the whole command result.
  // Never replay it or reenter the outer frame. A cancellation is final
  // for this command and must not open another monitor.
  if(!result && fer==2 && !debugCancelled && debugLive()){
    // The parser/evaluator has already released its transient sources.
    lineA=source;lineB=0;
    result=debugErrorWait("prompt expression");
  }
  if(result && display){show(result);cd(result);result=_n();}
  else if(result && !parallelData(result,0)){cd(result);result=0;kerr("debug replacement type");}
restore:
  if(!result)oerr();
  cd(prnt);cd(grnt);cd(encf);cd(cls);
  cd(KONA_GSET);cd(KONA_IDX);cd(KTREE);
  KTREE=root;KONA_GSET=gs;KONA_IDX=ix;
  prnt=parent;grnt=grand;encf=enclosing;cls=closure;
  fer=old[0];fer1=old[1];fwh=old[2];stk=old[3];stk1=old[4];prj=old[5];prj2=old[6];
  fsf=old[7];encp=old[8];frg=old[9];fam=old[10];nfam=old[11];fom=old[12];fll=old[13];
  fbr=old[14];fbs=old[15];fdc=old[16];fnci=old[17];signalError=old[18];debugCancelled=old[19];
  KONA_IR=old[20];reactiveEnabled=old[21];d_=dir;lineA=a;lineB=b;fnc=primitive;
  fBreak=breakMode;fError=errorMode;stepName=armed;stepActive=stepping;
  debugFrame=frame;fCheck=checking;debugTrapDepth=trapDepth;
  memcpy(fncp,savedCalls,sizeof(savedCalls));memcpy(errmsg,savedError,sizeof(savedError));
  R result;
}
void debugLocation(S label){
  S source=debugFrame?kC(debugFrame->source):lineA;
  if(source)O("%s\n",source);
  if(label)O("at %s\n",label);
}
I debugHasCaller(void){R debugFrame!=0;}

K builtin_script(S s)
{
  // A lazily cached built-in is not a lexical child of its first caller.
  // Transfer ownership of the caller's closure state to local variables
  // while X() evaluates the function literal, then restore it on all paths.
  K parent=prnt, grandparent=grnt, enclosing=encf;
  I enclosingParam=encp, subfunction=fsf;
  prnt=grnt=encf=0;
  encp=fsf=0;
  K z=X(s);
  cd(prnt); cd(grnt); cd(encf);
  prnt=parent; grnt=grandparent; encf=enclosing;
  encp=enclosingParam; fsf=subfunction;
  R z;
}

#ifdef DEBUG
KONA_TLS I irTopHits=0;
#endif

// Explicit entry for a source line parsed in the current namespace.
// Internal ex(wd_(...)) (including dictionary evaluation and function
// word fallback) must not enter this path. Decline before any bytecode
// executes; NULL after execution is an error, never a fallback signal.
Z I irTopEligible(){
  R !reactiveEnabled && KONA_IR && !nfam && !frg && !irActive && !prnt && !grnt && !encf && !fsf && !encp && !cls && !fer
     && !debugLive() && !debugStepping() && !fCheck && !KONA_DEBUG && !KONA_APL_DYAD && strcmp(fBreak,"s");
}
/* Persistent script tier. The in-memory record is
 * [normalized source; parser names; create flags; suppress result; program].
 * On disk constants are tagged portable data or independent brace templates.
 * Verification converts them to ordinary native IR objects before any line
 * executes. Source is retained for preflight decline, never for replay. */
KONA_TLS I krParsing=0;
Z KONA_TLS K krNames=0,krCreates=0;

Z I krBareName(S s){
  if(!s || !isalpha((UC)*s))R 0;
  for(s++;*s;s++)if(!isalnum((UC)*s) && *s!='_')R 0;
  R 1;
}
I krNoteName(S name,I create){
  if(!krBareName(name) || !krNames || krNames->n>=1024)R 0;
  I flag=create!=0;
  R kap(&krNames,&name) && kap(&krCreates,&flag);
}
Z I krText(K x){R x && x->t==-3 && x->n<=KR_MAX_ENTRY && !memchr(kC(x),0,x->n);}
Z I krAtom(K x,I t){R x && x->t==t && x->n==1;}
Z I krNamesValid(K x,I max){
  if(!x || x->t!=-4 || x->n>max)R 0;
  DO(x->n,if(!krBareName(kS(x)[i]))R 0)
  R 1;
}
Z I krUnique(K x){
  DO(x->n,DO2(i,if(kS(x)[i]==kS(x)[j])R 0))
  R 1;
}
Z I krData(K x,I depth){
  if(!x || depth>16 || x->t < -4 || x->t>6 || x->t==5)R 0;
  if(!x->t)DO(x->n,if(!krData(kK(x)[i],depth+1))R 0)
  R 1;
}
Z I krSlotOK(I slot,I top,I slots,I ng){
  R slot>=0 && (slot<IR_MAX?(!top && slot<slots):(top && slot-IR_MAX<ng));
}
/* The ordinary compiler verifier assumes trusted operands. File IR has
 * an explicit narrower whitelist, plus bounds on every operand even in
 * unreachable code. In particular no holes or long inline composition payloads are admitted in schema v1. */
Z I krVerify(IRBuilder *b,I slots,I decodedData){
  if(b->n<1 || b->n>IR_MAX || b->nc>IR_MAX || b->ng>IR_MAX ||
     (b->flags&~(IR_CALL_MASK|IR_LIST_ARGS|IR_WORD_CAPTURE|IR_GENERAL|IR_TOP_DATA|IR_LIVE_WRITES)))R 0;
  if(b->top){if(!(b->flags&IR_TOP_DATA) || !(b->flags&IR_DYNAMIC_CALL))R 0;}
  else if(b->ng || (b->flags&(IR_TOP_DATA|IR_LIVE_WRITES|IR_SELF_CALL)))R 0;
  DO(b->ng,if(b->roles[i]<1 || (b->roles[i]&~(1|2|4|8|16)))R 0)
  DO(b->n,I op=b->code[2*i];I a=b->code[2*i+1];
    if(op>0){if(a || op>=DT_SIZE || (!irArrayVerb((V)(L)op,1) && !irArrayVerb((V)(L)op,2)))R 0;continue;}
    if(a<0)R 0;
    SW(op){
      CS(IR_CONST,if(a>=b->nc || (decodedData?b->constants[a]->t==7:!krData(b->constants[a],0)))R 0)
      CS(IR_TOP_LITERAL,if(!b->top || a>=b->nc || b->constants[a]->t!=7 || b->constants[a]->n!=3)R 0)
      CS(IR_GLOBAL,if(!b->top || a>=b->ng)R 0)
      CSR(IR_LOAD,) CSR(IR_TARGET_LOAD,) CS(IR_STORE,if(!krSlotOK(a,b->top,slots,b->ng) ||
        ((op==IR_LOAD || op==IR_TARGET_LOAD) && a>=IR_MAX))R 0)
      CS(IR_MODIFY,if(!krSlotOK(a/DT_SIZE,b->top,slots,b->ng) || !irVerb((V)(L)(a%DT_SIZE),2))R 0)
      CS(IR_AMEND,if(!krSlotOK(a/DT_SIZE,b->top,slots,b->ng) ||
        ((V)(L)(a%DT_SIZE)!=offsetColon && !irOrdinary((V)(L)(a%DT_SIZE),1) && !irOrdinary((V)(L)(a%DT_SIZE),2)))R 0)
      CS(IR_EMPTY_PATH,if(!krSlotOK(a,b->top,slots,b->ng))R 0)
      CSR(IR_LIST,) CSR(IR_PATH,) CS(IR_APPLY,if(a>=IR_MAX)R 0)
      CSR(IR_NATIVE,) CS(IR_NATIVE_STAGED,if(a>=DT_SIZE || (!irOrdinary((V)(L)a,1) && !irOrdinary((V)(L)a,2)))R 0)
      CS(IR_PRIMITIVE,{I verb=a/IR_MAX;I argc=a%IR_MAX;
        if(verb>=DT_SIZE || !irOrdinary((V)(L)verb,DT[verb].arity) || argc>valence((V)(L)verb))R 0;})
      CS(IR_VERB,if(a>=DT_SIZE || (!irOrdinary((V)(L)a,1) && !irOrdinary((V)(L)a,2)))R 0)
      CSR(IR_ADVERB1,) CS(IR_ADVERB2,if(a/DT_SIZE>=DT_SIZE || !irAdverb((V)(L)(a/DT_SIZE),(V)(L)(a%DT_SIZE),op==IR_ADVERB1?1:2))R 0)
      CS(IR_CALL_ADV1,if(!b->top || a/DT_SIZE>=b->ng ||
        !adverbClass((V)(L)(a%DT_SIZE)) || !(b->roles[a/DT_SIZE]&4))R 0)
      CS(IR_EACH_CHAIN,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(a,w);
        if(start<0 || !irChainValid(w+start,IR_CHAIN_MAX-start))R 0;})
      CS(IR_SEEDED_CHAIN,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(a,w);
        if(start<0 || !irSeededChainValid(w+start,IR_CHAIN_MAX-start))R 0;})
      CS(IR_COMPOSE,{V w[IR_CHAIN_MAX+1];I nouns;if(irComposeCode(a,w,&nouns)<0)R 0;})
      CS(IR_DERIVED,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(a,w);
        if(start<0 || start>=IR_CHAIN_MAX-1 || (UI)w[start]<DT_VERB_OFFSET ||
           (UI)w[start]>=DT_SPECIAL_VERB_OFFSET)R 0;
        for(I j=start+1;j<IR_CHAIN_MAX;j++)if(!adverbClass(w[j]))R 0;})
      CSR(IR_DERIVE,) CSR(IR_PREFIX,) CS(IR_FINISH_INFIX,{V w[IR_CHAIN_MAX+1];I start=irChainDecode(a,w);
        if(start<1 || (op!=IR_PREFIX && start==IR_CHAIN_MAX))R 0;
        for(I j=start;j<IR_CHAIN_MAX;j++)if(!adverbClass(w[j]))R 0;})
      CSR(IR_JZ,) CSR(IR_DO_ENTER,) CSR(IR_DO_NEXT,) CS(IR_JUMP,if(a>b->n)R 0)
      CSR(IR_NEXT,) CS(IR_TOP_WORD,if(a>1)R 0)
      CS(IR_RETURN,if(b->top || a)R 0)
      CSR(IR_NIL,) CSR(IR_POP,) CSR(IR_BEGIN_STORE,) CSR(IR_ERROR_ENTER,) CSR(IR_ERROR_EXIT,) CS(IR_PREP_INFIX,if(a)R 0)
      CD:R 0;
    })
  R irVerify(b);
}
Z K krDictNames(K d){
  K z=newK(-4,d->n);U(z)
  DO(d->n,kS(z)[i]=*kS(kK(DI(d,i))[0]))
  R z;
}
Z K krPackBuilder(IRBuilder *b,I slots);
Z K krPackFunction(K f){
  K p=kV(f)[PARAMS],l=kV(f)[LOCALS];
  if(p->n+l->n>IR_MAX || !irIndependentLiteral(f))R 0;
  K tree=irFreshTree(f);U(tree)
  K fw=wd_(kC(kVC(f)),kVC(f)->n,&tree,f);
  IRBuilder b;K program=0;
  if(fw && irBuild(f,fw,tree,0,0,&b) && !b.ng)program=krPackBuilder(&b,tree->n);
  cd(fw);cd(tree);if(!program)R 0;
  K result=newK(0,5),tag=Ki(1),params=krDictNames(kV(f)[PARAMS]),locals=krDictNames(kV(f)[LOCALS]);
  if(!result || !tag || !params || !locals){cd(result);cd(tag);cd(params);cd(locals);cd(program);R 0;}
  kK(result)[0]=tag;kK(result)[1]=ci(kVC(f));kK(result)[2]=params;kK(result)[3]=locals;kK(result)[4]=program;
  if(!krNamesValid(params,IR_MAX) || !krNamesValid(locals,IR_MAX) ||
     !krUnique(params) || !krUnique(locals)){cd(result);R 0;}
  DO(params->n,DO2(locals->n,if(kS(params)[i]==kS(locals)[j]){cd(result);R 0;}))
  R result;
}
Z K krPackBuilder(IRBuilder *b,I slots){
  if(!krVerify(b,slots,0))R 0;
  K ir=newK(0,4);U(ir)
  K ops=kK(ir)[0]=newK(-1,2*b->n),constants=kK(ir)[1]=newK(0,b->nc);
  K globals=kK(ir)[2]=newK(-4,b->ng),roles=kK(ir)[3]=newK(-1,b->ng+1);
  if(!ops || !constants || !globals || !roles){cd(ir);R 0;}
  memcpy(kI(ops),b->code,2*b->n*sizeof(I));
  memcpy(kS(globals),b->globals,b->ng*sizeof(S));
  memcpy(kI(roles),b->roles,b->ng*sizeof(I));kI(roles)[b->ng]=b->flags;
  DO(b->nc,K x=b->constants[i];K v=0;
    if(x->t==7){if(b->top)v=krPackFunction(x);}
    else if(krData(x,0)){
      v=newK(0,2);
      if(v){kK(v)[0]=Ki(0);kK(v)[1]=ci(x);if(!kK(v)[0]){cd(v);v=0;}}
    }
    if(!v){cd(ir);R 0;}kK(constants)[i]=v;)
  R ir;
}
/* Do not speculate about system values, qualified names, command strings
 * or explicit global assignment inside a brace. The original source
 * record is authoritative for forms outside this initial tier. */
Z I krSafeSource(S s){
  if(!*s || *s=='\\' || strstr(s,":\\t") || strlen(s)>65536)R 0;
  for(S p=s;*p;p++){
    if((*p=='_' && (isalnum((UC)p[1]) || p[1]=='_')) ||
       (*p==':' && p[1]==':'))R 0;
    if(*p=='.' && !(isdigit((UC)p[1]) || (p>s && isdigit((UC)p[-1]))))R 0;
  }
  R 1;
}
K krCompileEntry(S source){
  K record=newK(0,5);U(record)
  K text=kK(record)[0]=newK(-3,strlen(source));M(text,record)
  memcpy(kC(text),source,text->n);
  DO(4,kK(record)[i+1]=_n())
  if(KONA_APL_DYAD || !krSafeSource(source))R record;
  K scratch=Kd(),names=newK(-4,0),creates=newK(-1,0);
  if(!scratch || !names || !creates){cd(scratch);cd(names);cd(creates);cd(record);R 0;}
  extern KONA_TLS I fdc;
  K savedTree=KTREE;S savedDir=d_,savedA=lineA,savedB=lineB;
  I old[]={fll,fbr,fbs,fdc,fer,fer1,KONA_IR,KONA_DEBUG,reactiveEnabled};
  I savedSignal=signalError,savedCancel=debugCancelled;C savedError[256];memcpy(savedError,errmsg,sizeof(savedError));
  KTREE=scratch;d_=sp(".k");fll=fbr=fbs=fdc=fer=fer1=KONA_DEBUG=0;KONA_IR=1;reactiveEnabled=0;
  krParsing=1;krNames=names;krCreates=creates;
  K a=wdTop(source,text->n),program=0;
  I silent=0;
  if(a && fer!=2 && a->t==7 && !a->n && !kV(a)[CONJ]){
    IRBuilder b;
    if(irBuild(a,a,0,source,1,&b)){
      K c=kVC(a);silent=c->n>2 && kV(c)[1]==offsetColon && kV(c)[2]!=offset3m;
      program=krPackBuilder(&b,0);
    }
  }
  cd(a);names=krNames;creates=krCreates;
  krParsing=0;krNames=krCreates=0;
  cd(KTREE);KTREE=savedTree;d_=savedDir;lineA=savedA;lineB=savedB;
  fll=old[0];fbr=old[1];fbs=old[2];fdc=old[3];fer=old[4];fer1=old[5];KONA_IR=old[6];KONA_DEBUG=old[7];reactiveEnabled=old[8];
  memcpy(errmsg,savedError,sizeof(savedError));signalError=savedSignal;debugCancelled=savedCancel;
  if(program){
    K globals=kK(program)[2];I valid=1;
    DO(globals->n,I found=0;DO2(names->n,if(kS(globals)[i]==kS(names)[j]){found=1;break;})
      if(!found){valid=0;break;})
    if(!valid){cd(program);program=0;}
  }
  if(program){
    K flag=Ki(silent);if(!flag){cd(program);cd(names);cd(creates);cd(record);R 0;}
    KSET(kK(record)[1],names);KSET(kK(record)[2],creates);KSET(kK(record)[3],flag);KSET(kK(record)[4],program);
  }else{cd(names);cd(creates);}
  R record;
}
/* Both file readers validate the same native program representation.
 * V2 constructs it directly; V1 unwraps its tagged constant lists first. */
Z I krVerifyProgram(K ir,I top,I slots,I arity){
  if(!ir || ir->t || ir->n!=4 || slots<0 || slots>IR_MAX || arity<0 || arity>slots)R 0;
  K ops=kK(ir)[0],pool=kK(ir)[1],names=kK(ir)[2],roles=kK(ir)[3];
  if(!ops || !pool || !roles || ops->t!=-1 || !ops->n || ops->n%2 || ops->n>2*IR_MAX ||
     pool->t || pool->n>IR_MAX || !krNamesValid(names,IR_MAX) || !krUnique(names) ||
     roles->t!=-1 || roles->n!=names->n+1)R 0;
  // The decoder has already checked each typed data tree at its unique
  // definition. In V2 a deeply nested constant may be referenced by many
  // programs, so do not walk the shared tree per instruction or reference.
  DO(pool->n,K x=kK(pool)[i];if(!x || (x->t==7?(!top || x->n!=3):
     (x->t < -4 || x->t>6 || x->t==5)))R 0)
  IRBuilder b={0};b.top=top;b.arity=arity;b.n=ops->n/2;b.nc=pool->n;b.ng=names->n;b.flags=kI(roles)[b.ng];
  memcpy(b.code,kI(ops),ops->n*sizeof(I));memcpy(b.constants,kK(pool),pool->n*sizeof(K));
  memcpy(b.roles,kI(roles),b.ng*sizeof(I));
  R krVerify(&b,slots,1);
}
Z I krFunctionNames(K body,K params,K locals){
  if(!krText(body) || !krNamesValid(params,IR_MAX) || !krNamesValid(locals,IR_MAX) ||
     !krUnique(params) || !krUnique(locals) || params->n+locals->n>IR_MAX)R 0;
  DO(params->n,DO2(locals->n,if(kS(params)[i]==kS(locals)[j])R 0))
  R 1;
}
/* All arguments borrowed. A fresh template owns its own declaration
 * dictionaries and memo; only immutable data constants can be pooled. */
K krMakeFunction(K body,K params,K locals,K ir){
  if(!krFunctionNames(body,params,locals) ||
     !krVerifyProgram(ir,0,params->n+locals->n,params->n))R 0;
  K f=Kv();U(f)
  f->n=3;kV(f)[CODE]=ci(body);
  DO(2,K names=i?locals:params;K *dict=(K*)kV(f)+(i?LOCALS:PARAMS);
    DO2(names->n,K e=newEntry(kS(names)[j]);if(!e || !kap(dict,&e)){cd(e);cd(f);R 0;}cd(e)))
  if(!irIndependentLiteral(f)){cd(f);R 0;}
  K memo=newK(0,1);M(memo,f)
  kK(memo)[0]=ci(ir);kV(f)[CACHE_IR]=memo;
  R f;
}
Z K krUnpackProgram(K packed,I top,I slots,I arity);
Z K krUnpackFunction(K packed){
  if(packed->t || packed->n!=5)R 0;
  K body=kK(packed)[1],params=kK(packed)[2],locals=kK(packed)[3];
  if(!krFunctionNames(body,params,locals))R 0;
  K ir=krUnpackProgram(kK(packed)[4],0,params->n+locals->n,params->n);U(ir)
  K f=krMakeFunction(body,params,locals,ir);cd(ir);R f;
}
Z K krUnpackProgram(K packed,I top,I slots,I arity){
  if(!packed || packed->t || packed->n!=4)R 0;
  K ops=kK(packed)[0],constants=kK(packed)[1],names=kK(packed)[2],roles=kK(packed)[3];
  if(constants->t || constants->n>IR_MAX)R 0;
  K native=newK(0,4);U(native)
  kK(native)[0]=ci(ops);kK(native)[2]=ci(names);kK(native)[3]=ci(roles);
  K pool=kK(native)[1]=newK(0,constants->n);M(pool,native)
  DO(constants->n,K c=kK(constants)[i];K x=0;
    if(c->t || c->n<2 || !krAtom(kK(c)[0],1)){cd(native);R 0;}
    I tag=*kI(kK(c)[0]);
    if(tag==0 && c->n==2 && krData(kK(c)[1],0))x=ci(kK(c)[1]);
    else if(tag==1 && top)x=krUnpackFunction(c);
    if(!x){cd(native);R 0;}kK(pool)[i]=x)
  if(!krVerifyProgram(native,top,slots,arity)){cd(native);R 0;}
  R native;
}
Z I krEntryFields(K record){
  if(!record || record->t || record->n!=5 || !krText(kK(record)[0]))R 0;
  K names=kK(record)[1],creates=kK(record)[2],silent=kK(record)[3],program=kK(record)[4];
  if(!names || !creates || !silent || !program)R 0;
  if(program->t==6)R names->t==6 && creates->t==6 && silent->t==6;
  if(!krNamesValid(names,1024) || creates->t!=-1 || creates->n!=names->n ||
     !krAtom(silent,1) || *kI(silent)<0 || *kI(silent)>1)R 0;
  DO(creates->n,if(kI(creates)[i]<0 || kI(creates)[i]>1)R 0)
  R 1;
}
Z I krEntryGlobals(K record){
  K names=kK(record)[1],ir=kK(record)[4];
  K globals=kK(ir)[2];
  DO(globals->n,I found=0;DO2(names->n,if(kS(globals)[i]==kS(names)[j]){found=1;break;})
    if(!found)R 0;)
  R 1;
}
I krValidateNativeEntry(K record){
  if(!krEntryFields(record))R 0;
  K ir=kK(record)[4];
  R ir->t==6 || (krVerifyProgram(ir,1,0,0) && krEntryGlobals(record));
}
I krValidateEntry(K record){
  if(!krEntryFields(record))R 0;
  K program=kK(record)[4];
  if(program->t==6)R 1;
  K native=krUnpackProgram(program,1,0,0);if(!native)R 0;
  KSET(kK(record)[4],native);
  R krEntryGlobals(record);
}
K krExecuteEntry(K record,S source){
  K ir=kK(record)[4];
  if(ir->t==6 || !irTopEligible())R exTop(source,strlen(source));
  K names=kK(record)[1],creates=kK(record)[2];I pending[1024]={0};
  // Dry-run the parser's name creation rules before touching the namespace.
  DO(names->n,S name=kS(names)[i];if(irGlobalSlot(d_,name))continue;
    I found=0;DO2(i,if(pending[j] && kS(names)[j]==name){found=1;break;})
    if(found)continue;
    if(!kI(creates)[i])R exTop(source,strlen(source));
    pending[i]=1)
  DO(names->n,if(pending[i] && !denameS(d_,kS(names)[i],1))R 0)
  K f=Kv();U(f)
  IRProgram p=irView(ir);K *globals[IR_MAX];
  if(!irBindingsReady(&p,f,globals)){cd(f);R exTop(source,strlen(source));}
  K pool=kK(ir)[1];DO(pool->n,K x=kK(pool)[i];if(x->t==7)kV(x)[CONTeXT]=d_;)
  lineA=source;
  I ofam=fam;nfam++;frg++;
  if(*kI(kK(record)[3]))fam=0;
  K stack[IR_MAX];
#ifdef DEBUG
  irTopHits++;
#endif
  K z=irExecute(&p,0,f,0,globals,stack);
  frg--;if(!frg){encp=0;KSET(encf,0);KSET(grnt,0)}
  cd(f);
  R exFinish(z,ofam);
}

K exTop(S source,I n){
  if(!nfam && !frg && !irActive && reactiveEnabled && !reactiveHasActive())reactiveEnabled=0;
  if(!irTopEligible() || !source || *source=='\\')R ex(wd(source,n));
  K a=wdTop(source,n);
  if(!irTopEligible() || !a || a->t!=7 || a->n || kV(a)[CONJ])R ex(a);
  K c=kVC(a);
  if(!c || c->t!=-4)R ex(a);
  IRBuilder b;
  if(!irBuild(a,a,0,source,1,&b))R ex(a);
  IRProgram p={b.code,b.roles,2*b.n,b.ng,b.flags,b.constants,b.globals};
  K *globals[IR_MAX];
  if(!irBindingsReady(&p,a,globals))R ex(a);
  I ofam=fam;nfam++;frg++;
  if(c->n>2 && kV(c)[1]==offsetColon && kV(c)[2]!=offset3m)fam=0;
  K stack[IR_MAX];
  #ifdef DEBUG
  irTopHits++;
  #endif
  K z=irExecute(&p,0,a,0,globals,stack);
  frg--;
  if(!frg){encp=0;KSET(encf,0);KSET(grnt,0)}
  cd(a);
  R exFinish(z,ofam);
}

K ex(K a) {   //Input is (usually, but not always) 7-0 type from wd()
  VCHK(a);
  U(a);
  I ofam=fam;nfam++;
  if(a->t==7 && kVC(a)>(K)DT_SIZE && 7==kVC(a)->t && 6==kVC(a)->n)fwh=1;
  if(a->t==7){
    K ac0de=kK(a)[CODE];
    if(ac0de->n>2 && kV(ac0de)[1]==offsetColon && kV(ac0de)[2]!=offset3m) fam=0;
  }
  K z=ex_(&a,0); cd(a); R exFinish(z,ofam);
}

Z K exFinish(K z,I ofam){
  if(fer==1)fer=fer1=0;
  fwh=stk=stk1=prj=prj2=fsf=0;
  KSET(prnt,0);
  if(--nfam)fam=ofam;
  R z;
}

Z K ex0(V*v,K k,I r)
{
  R _ex0(v,k,r,0);
}


#define CDk(x)	{if(_f)cd(k);x;}
Z K _ex0(V*v,K k,I r,int _f) //r: {0,1,2} -> {code, (code), [code]}
                     //Reverse execution/return multiple (paren not function or script) "list notation"  {4,5,6,7} -> {:,if,while,do}
{
  VCHK(k);
  I n=0, e=1, i,a,b,statement=0;
  while(v[n])if(bk(v[n++]))e++;
  b=e>1;

  K z=0, x;
  SW(r)
  {
    CS(0, for(i=-1;i<n;i++)                      //  c:9;a+b;c:1
            if(-1==i||bk(v[i])){
              cd(z); if(stepActive && !debugStatement(++statement))CDk(R 0); frg++; x=ex1(v+1+i,0,&i,n,1); frg--;
              if(!frg){encp=0;
                if(encf)KSET(encf,0)
                if(grnt)KSET(grnt,0)}
              U(x) z=bk(x)?_n():x;
              if(fer>0 && !fCheck)CDk(R z);
              if(grnt && (!prnt || 2==rc(prnt)))KSET(prnt,ci(grnt)) // XXX
            } )
    CS(4, for(i=-1;i<n;i++)
            if(-1==i||bk(v[i])){
              U(x=ex1(v+1+i,0,&i,n,1))
              if(fer>0 && !fCheck)CDk(R x);
              x=bk(x)?_n():x; while(++i<n&&!bk(v[i])); if(i==n)CDk(R x);
              z=delist(x); if(ABS(z->t)!=1 || z->n!=1){cd(z);CDk(R TE);}
              a=*kI(z); cd(z);
              if(a){x=ex1(v+i+1,0,&i,n,1); CDk(R x=bk(x)?_n():x);}
              else while(i<n&&!bk(v[i]))i++; }
            CDk(R _n()) )
    CSR(5,)
    CSR(6,)
    CS(7, do{I i=0; U(x=ex1(v,0,&i,0,1))
            if(fer>0)CDk(R x); x=bk(x)?_n():x; z=delist(x);
            if(ABS(z->t)!=1 || z->n!=1){cd(z);CDk(R TE);} a=*kI(z);cd(z); i=0;
            if(b){while(++i<n&&!bk(v[i])); if(i>=n)break;}
            SW(r){CSR(5,)
                  CS(6,if(a&&b){x=ex0(v+i+1,0,0); if(fer>0)CDk(R x); cd(x);})
                  CS(7,DO2(a, x=ex0(v+i+1,0,0); if(fer>0)CDk(R x); cd(x);))}}
          while(6==r && a);
          CDk(R _n()))
    CD: z=newK(0,n?e:0);
        if(n)for(i=n-1;i>=-1;i--)if(-1==i||bk(v[i])){
          // O("DBG: n=%lld\n",n);
          if(offsetColon==(v+1+i)[0] && (UI)(v+1+i)[1]>DT_SIZE)fer=1;
          x=ex1(v+1+i,0,&i,n,0);
          if(fer1 || ((fer>0 && (v[0]==(V)offsetColon || v[2]==(V)1)) && !fCheck)){cd(z); fer1=1; CDk(R x);}
          M(x,z) 
          K kk=bk(x)?2==r?0:_n():x;
          // O("DBG: e=%lld kk=%p\n",e,kk);
          kK(z)[--e]=kk;}  // (c:9;a+b;c:1) oom
          // kK(z)[--e]=bk(x)?2==r?0:_n():x;}  // (c:9;a+b;c:1) oom
        // if(!z->t&&z->n>1)O("DBG: n=%lld\n",LEN(kK(z)[z->n-1]));
  }

  //Note on brackets: [] is _n, not (). Expression [1;1] (0-type with two atoms) is different from [1 1] (integer vector)

  // if(!z->t&&z->n>1)O("DBG: n=%lld\n",LEN(kK(z)[z->n-1]));
  if(1==r)z=collapse(z);
  if(k)
  {
    I j=valence(&z);

    if(!j && 0==k->t) DO(k->n,if(!kK(k)[i])kK(k)[i]=_n()) //Fill in 0-type NULLs with _n

    if(z->t!=7 ||z->n!=1||(j<k->n && !(0==j && k->n==1))) {    //(0==j untested) project if necessary, reuse vf_ex.
      if(encf && DT_SIZE<(UI)&z)x=vf_ex(&encf,k);
      else x=vfKnown(&z,k,j);
      if(encp!=3)cd(z);
      CDk(R z=x);
    }
    else // checking if looks like f'[] or f/[] or ...
    {
      K p = kV(z)[CODE];
      I i=p->n-2; //not the terminating NULL, but the entry before
      V*q=(V*) kK(p)+i;
      if(*q==(V)offsetEachpair && j==1 && k->n==1 && kK(k)[0]){
        x=vfKnown(&z,k,j);cd(z);CDk(R x);
      }

      K t=0; I adv=adverbClass(*q);
      if(adv && k->n==1) t=first(k);
      if(adv && (k->n>1 || (t && t->n==1)) && !sva(*q))
      { if(k->n==1 && !prj2){
	  // === 181010AP resize, because of KP_MIN=5 ===
          if(6!=k->t){I v=0;kap(&k,&v);}
        }
        prj2=1;
        DO(k->n,if(!kK(k)[i])prj=1)
        // if(ext2)O("DBG: (2) prj=%lld\n",prj);
        if(!prj)    // could be the _n() <-> ;;; replacement above
        {
          x=bv_ex(q,k);
          cd(z);
          CDk(R x);
        }
      }
      cd(t);
      /////////////////////////
      if(z->t==7 && z->n==1 && kK(kK(z)[CODE])[0]==offsetSSR && k->t==0 && k->n==3 && ABS(kK(k)[2]->t)==-3)
         {kK(k)[2]=enlist(kK(k)[2]); cd(x);}
      x=vfKnown(&z,k,j); cd(z); z=x;
      /////////////////////////
    }
  }

  CDk(R z);
}

Z K bv_ex(V*p,K k) {
  VCHK(k);
  V q=*p; K x; I n=0;   //assert 0!=k->n    assert k==b->n (otherwise, projection/VE, which shouldn't reach here)

  //This may contribute to bv_ex subtriadic problems
  if(!adverbClass(*p) && valence(*p)<3){ if(k->n<2)R VE;  R dv_ex(kK(k)[0],p,kK(k)[1]); }

  if(offsetOver==(L)q) {
    DO(k->n-1, x=kK(k)[i+1]; if(!x->n)R ci(*kK(k)); if(!atomI(x)){if(n&&n!=x->n)R LE;else n=x->n)} //return x_0 if any empty list x_{i>0}
    n=MAX(1,n);//if nothing was a list set to 1
    K z=ci(*kK(k)); K g=newK(0,k->n); M(z,g);
    DO(n, *kK(g)=z; DO2(g->n-1, x=itemAtIndex(kK(k)[j+1],i); M(x,g) kK(g)[j+1]=x;)
          x=bv_ex(p-1,g); M(x,g) DO2(g->n, cd(kK(g)[j]); kK(g)[j]=0) //set to 0 in case OOM happens
          z=x)
    cd(g); R z; }

  if(offsetScan==(L)q) {
    DO(k->n-1, x=kK(k)[i+1]; if(!x)continue; if(!x->n)R ci(*kK(k)); if(!atomI(x)){if(n&&n!=x->n)R LE;else n=x->n)}
       //return x_0 if any empty list x_{i>0}
    if(!n) R bv_ex(p-1,k); //  {x+y+z}\[1;1;1] yields 1 but {x+y+z}\[1;1;1 1] yields (1 1;3 3;5 5)
    n=MAX(1,n);//if nothing was a list set to 1
    K z=newK(0,1); K g=newK(0,k->n); M(z,g); kK(z)[0]=ci(*kK(k));
    DO(n,*kK(g)=ci(kK(z)[z->n-1]); DO2(g->n-1, x=itemAtIndex(kK(k)[j+1],i); M(x,z,g) kK(g)[j+1]=x;)
         x=bv_ex(p-1,g); M(x,z,g) DO2(g->n, cd(kK(g)[j]); kK(g)[j]=0 ) //set to 0 in case OOM happens
         kap(&z,&x); cd(x);)
    cd(g); z=collapse(z); //unnecessary?
    R z; }

  if(offsetEach==(L)q) {
    DO(k->n, x=kK(k)[i];if(!x)continue; if(!x->n)R newK(0,0); if(!atomI(x)){if(n&&n!=x->n)R LE;else n=x->n)} //return () on any empty list
    I c=!n;//collapse needed
    n=MAX(1,n);//if nothing was a list set to 1
    K z=newK(0,n), g=newK(0,k->n); M(g,z)//break [;;...] into subpieces for f, store in g
    DO(n, K x; DO2(k->n, x=itemAtIndex(kK(k)[j],i); M(x,g,z)
          kK(g)[j]=x) x=bv_ex(p-1,g); M(x,z,g) kK(z)[i]=x; DO2(k->n, cd(kK(g)[j]); kK(g)[j]=0))//sic =0
    cd(g); if(c)z=collapse(z);else z=demote(z); R z; }

  if(offsetEachright==(L)q) { P(k->n!=2,VE) K a=kK(k)[0],b=kK(k)[1]; R eachright2(a,p,b); }
  if(offsetEachleft ==(L)q) { P(k->n!=2,VE) K a=kK(k)[0],b=kK(k)[1]; R eachleft2(a,p,b); }
  if(offsetEachpair ==(L)q){
    V *base=p-1;while(adverbClass(*base))base--;
    I arity=valence(*base);
    if(arity==1){if(k->n!=1)R VE;R eachParallel(p,kK(k)[0]);}
    if(k->n==1)R eachpair2(0,p,kK(k)[0]);
    if(k->n==2)R eachpair2(kK(k)[0],p,kK(k)[1]);
    R VE;
  }
  R vf_ex(*p,k); }

K ex1(V*w,K k,I*i,I n,I f)//convert verb pieces (eg 1+/) to seven-types, default to ex2 (full pieces in between semicolons/newlines)
{
  VCHK(k);
  if(offsetColon==w[0] && (UI)w[1]>DT_SIZE && (UI)w[2]>DT_SIZE && fwh==0)
    {fer=1; if(f)*i=n; else *i=-1; if(reactiveEnabled && !reactiveRead(w[1]))R 0; K tmp=*(K*)*(w+1); R ci(tmp); }
  //if(in(*w,adverbs)) R NYI;//Adverb at beginning of snippet eg '1 2 3 or ;':1 2 3; or 4;\1+1;4
  if(DT_ADVERB_OFFSET<=(L)*w && (L)*w<DT_VERB_OFFSET && offsetScan!=(L)*(w+1)) {
    if(offsetScan==(L)*w || offsetEach==(L)*w){
      if(!w[1] || bk(w[1]))R SYE;
      K x=ex2(w+1,k);U(x);
      if(fer>0){R x;}
      K z=offsetScan==(L)*w?tr_st(x):signalValue(x);
      cd(x);R z;
    }
    else R NYI;
  }

  I c=0; while(w[c] && !bk(w[c])){c++; if(offsetColon==w[c-1])break;} //must break or assignment is n^2  (a:b:c:1)

  if(!c || !VA(w[c-1]) || (c>1 && offsetColon==w[c-1] ) ) R ex2(w,k); //typical list for execution

  if(w[0]==offsetColon && (UI)w[1]>DT_SIZE){
    I d=0; while(w[d] && !bk(w[d])){d++;}
    K a=Kv(); a->n=0; K kb=newK(-4,d); M(a,kb) V*b=(V*)kK(kb); DO(d-1, b[i]=w[i+1];) b[d-1]=0; kV(a)[CODE]=kb;
    V x=ex_(&a,0); cd(a); if(w[-1]!=offsetColon)fer=1; R x; }

  //K3.2 crash bug: ."1",123456#"+"
  // build a 7type1 from the words if they end in a verb or adverb
  //Note: A returned +7type1 can never have a bk (; or \n) in it
  //? May be able to grab verb list by ignoring colon (: assignment) and whatever immediately precedes it ?  (K3.2  1+|+a:-+ is 1+|+-+ )
  //grab things like 1+/ from the middle of wordlists eg (;1+/;)
  K a = Kv(), kb = newK(-4,1+c); M(a,kb)
  V*b = (V*)kK(kb);
  b[c]=0; //sic (why sic?)
  DO(c, I j=c-i-1; //counting down
        b[j]=w[j];
        if(VA(b[j])) continue; //partially copy pasted from clone(). This pattern occurs here, in clone(), at the end of capture(), and in capture's BRACKET handler
        K r = ex_(w[j],1); //oom
        V q=newE(LS,r); //oom
        kap((K*) kV(a)+LOCALS,&q);//oom
        cd(q); //kap does ci
        q=EVP(q); //oom free z etc. kap needs checking
        b[j]=q;
  )
  kV(a)[CODE] = kb;
  if(fll>0 && 2==kb->n && kdefClass((I)kV(kb)[0])){K z=kdef((I)(kV(kb)[0])); cd(a); R z;}
  R a;
}


I cva(V p){P(!KONA_APL_DYAD,sva(p)); U(p);UI q=(UI)p;R q<DT_SIZE?DT[q].arity:valence(p);}

Z K ex2Impl(V*v,K k);
Z K ex2(V*v,K k){
  K z=ex2Impl(v,k);
  if(!z && fer==2 && !signalError && !debugCancelled && debugLive())
    R debugErrorWait("expression");
  R z;
}
Z K ex2Impl(V*v, K k)  //execute words --- all returns must be Ks. v: word list, k: conjunction?
{
  // O("\n%s:%d EX2(%p,%p)",__FILE__,__LINE__,v,k);fflush(stdout);
  VCHK(k);
  K t2,t3,e,u;
  I i=0;

  //TODO: is this messed up ......we can't index like this for (|-+) ?? what about 0-NULL []
  //ci(k) was R 0; ...  put this here for f/[x;y;z]
  if(!v || !*v)R k?(1==k->n)?ci(kK(k)[0]):ci(k):(K)(L)DT_END_OFFSET; //? '1 + _n' -> domain err, '1 +' -> 1+ . but '4: . ""' -> 6

  if(bk(*v)) R *v;  // ; case

  if(!v[1] && !k) R braceValueContext(ex_(*v,1));

  if(!v[1] && sva(*v)) R vf_ex(*v,k);     //TODO: (,/:) and (,\:) both valence 2
  //TODO: brackets may also appear as:     +/\/\[]    {x}/\/\[]    a/\/\[]    (!200)\\[10;20]

  if(bk(v[1])) R braceBreakContext(ex_(*v,1));

  if(!VA(*v) && (offsetColon == v[1] || (VA(v[1]) && offsetColon==v[2]) ) ) //Handle assignment
  {
    if(adverbClass(v[1]))R SYE;//Could potentially handle instead of erroring
    K a=0,b=0,c=0,d=0;
    K*w=*v;
    if(&NIL==w)R VLE; // pahihu: referencing y.a when type of y is not known
    U(a=*w);
    if(7==a->t && 0==a->n && (b=kV(a)[CONJ]) && 7==b->t && 0==b->n )
    {
      U(b=ex_(kV(a)+CONJ,((L)*kW(b)==1||(kVC(b)->n>1 && (L)*(kW(b)+1)==1))?1:2))
      w=*kW(a); if(reactiveEnabled && !reactiveRead(w)){cd(b);R 0;} //K temp=a;  //a=ci(*kW(a)); w=*kW(a); cd(temp);
      if(b->t==0 && b->n==0) {
        if(1e6<(UI)w) {
          K r=*(K*)w;
          if(r->t==5) { cd(b); U(b=emptyAmendPath(r)); } } }
      P(!*w,VLE); // pahihu d:.+(..); e:d; d.a[..]:.. should be RE
    }
    if(!b)U(b=newK(0,0))
    c=Kv(); //mmo  Optimization: could use A struct instead, with array[] for CODE
    K kc=newK(-4,2); //assumes NULL terminating entry
    M(b,c,kc);
    kV(c)[CODE]=kc;
    *kW(c) = v[1]; //it's v[1] regardless of colon position

    if(1!=sva(v[1])){d=ex1(v+(offsetColon==v[1]?2:3),k,0,0,1); }   // oom -- except it's ok for d to be 0 elsewhere
    d=bk(d)?0:d;

    if(fer>0) { cd(c); cd(d); cd(b); R fer==2 && (signalError || debugLive())?0:_n(); }

    if(KONA_DEBUG){
      O("-------------------\n");
      if(a){O("\na: %p ",a);showx(a);}else O("\na: NULL");
      if(*w){O("\nw: %p *w:%p",w,*w);showx(*w);}else O("\nw: NULL");
      if(b){O("\nb: %p ",b);showx(b);}else O("\nb: NULL");
      if(c){O("\nc: %p ",c);showx(c);}else O("\nc: NULL");
      if(d){O("\nd: %p ",d);showx(d);}else O("\nd: NULL");
    }

    K j=amendEvaluated(w,b,c,d);
    cd(c);cd(b);
    R j;
  }

  while(v[1] && adverbClass(v[2+i])) i++;
  //TODO: Catch 0-returned-errors here and below
  // O("DBG: v[0]=%p v[1]=%p sva(v[0])=%lld cva(v[1])==%lld\n",v[0],v[1],sva(v[0]),cva(v[1]));
  if(!sva(v[0]) && (i || 2==cva(v[1]))) {  //na+. or nv. case  (n noun, a adverb, + means regex one+ and . means regex anything )
    K t0;
    t2=ex2(v+2+i,k); if(fer>0 && (signalError || strcmp(errmsg,"undescribed"))) R t2;
       //these cannot be placed into single function call b/c order of eval is unspecified
    // O("DBG: t2=%p\n",t2);
    t3=ex_(v[1],1);
    if(!t3 && fer==2){cd(t2);R 0;}
    // O("DBG: t3=%p\n",t3);
    VCHK(t2);
    dyadicContext(t3);

    //if(v[1]!=t3) if(!VA(t3)) show(t3);//for use with below
    u=v[1]; //This u thing fixes repeated use of 7-1 subparen like f:|/0(0|+)\;f a;f b;
            //Not thread-safe. Adding ex_ result to LOCALS on 7-1 is probably better. See below
    v[1]=VA(t3)?t3:(V)&t3;
    // O("\n%s:%d v=%p *v=%p",__FILE__,__LINE__,v,*v);fflush(stdout);
    t0=ex_(*v,1); if(fer>0 && (signalError || strcmp(errmsg,"undescribed"))){v[1]=u;cd(t2); if(!VA(t3))cd(t3); R(t0);}
    dyadicContext(t0);
    if(!prnt && t0->t==7 && t0->n==3)prnt=ci(t0);
    if(*(v+1+i)==offsetDot && t0->t==7 && t0->n==1 && kK(kK(t0)[CODE])[1]==(V)offsetEach) {
      K p=kV(t0)[CODE]; I i=p->n-2;  V*q=(V*) kK(p)+i; e=bv_ex(q,t2); }
    else e= dv_ex(t0,v+1+i,t2);
    v[1]=u;
    
    cd(t0); cd(t2); if(!VA(t3)) cd(t3);
    R e; }

  //vn. case
  i=0; while(adverbClass(v[1+i])) i++; //ALT'Y: i=adverbClass(b)?i+1:0;
  t2=ex2(v+1+i,k); //oom. these cannot be placed into single function call b/c order of eval is unspecified
  if(!t2 && fer==2 && (signalError || debugLive()))R 0;
  t3=ex_(*v,1);
  if(!t3 && fer==2){cd(t2);R 0;}
  if(t3>(K)DT_SIZE && t3->t==7 && t3->n==3){
    if(t3==grnt){
      // A repeated parallel call can leave a cold parent descriptor:
      // only the worker entered the activation. There is no captured
      // parameter in an absent/empty frame, and a previous cls must
      // not be carried over as if there were one.
      K tree=prnt && prnt->t==7?kV(prnt)[CACHE_TREE]:0;
      K entry=tree && tree->t==5 && tree->n?DI(tree,0):0;
      KSET(cls,entry && entry->t==0 && entry->n>=2?ci(EV(entry)):0)
    }
    if(prnt){
      if(irParentWords(prnt) && !kK(t3)[LOCALS]->n){
        if(kK(prnt)[LOCALS]->n){
          if(RDK(kV(t3)[CACHE_WD]) && !kV(t3)[CACHE_TREE]){kK(t3)[CACHE_TREE]=kK(prnt)[CACHE_TREE]; ci(kK(t3)[CACHE_TREE]);}
          else if(kK(t3)[PARAMS]->n || grnt){
            replaceCallTree(t3,Djoin(kV(t3)[PARAMS],kV(prnt)[CACHE_TREE]));
            } }
        else{
          if(irParentCapture(prnt) && kV(prnt)[CACHE_TREE] && kK(prnt)[CACHE_TREE]->n) {
            replaceCallTree(t3,Djoin(kV(t3)[PARAMS],kV(prnt)[CACHE_TREE]));
            } } }
      else{
        if(kV(prnt)[CACHE_TREE] && 1==kK(prnt)[CACHE_TREE]->n && !irParentWords(prnt) && !kV(t3)[CACHE_TREE]){
	  kV(t3)[CACHE_TREE]=Djoin(kV(t3)[PARAMS],kV(prnt)[CACHE_TREE]);
          }
        else if(kV(t3)[PARAMS] && kK(t3)[PARAMS]->n && kV(prnt)[CACHE_TREE] && kK(prnt)[CACHE_TREE]->n==1){
          replaceCallTree(t3,Djoin(kV(t3)[PARAMS],kV(prnt)[CACHE_TREE]));
          } }
      if(grnt)cd(prnt); else grnt=prnt; // XXX
    }
    prnt=ci(t3); }

  u=*v; //Fixes a bug, see above. Not thread-safe. Adding to LOCALS probably better
  *v=VA(t3)?t3:(V)&t3;
  I each=eachContext(v+i);
  if(each && !grnt)grnt=ci(prnt);
  e=dv_ex(0,v+i,t2); *v=u;
  if(each && prnt==grnt)KSET(grnt,0)
  cd(t2); if(!VA(t3))cd(t3);
  // XXX if(!VA(t3) && (encp!=3 || (encp==3 && kV(t3)[CACHE_WD])))cd(t3);
  //the encp conditions address the 2 variations of issue #247, neither of which work in k2.8 or k3.2
  R e;
}

Z int cirValRef_(K *xr,K *yr);
Z int cirValRef(K *xr,K y){
  if(!y || (yt!=0 && yt!=5) || (UI)xr<DT_SIZE) R 0;
  if(xr&&(xr==&y))R 1;
  K x=*xr;
  if(x&&(x==y))R 1;
  DO(yn,P(cirValRef_(xr,&kK(y)[yn-i-1]),1);)
  R 0;
}

Z int cirValRef_(K *xr,K *yr){
  if(!xr)R 0;
  K x=*xr;
  if(!x)R 0;
  if(xr==yr)R 1;
  K y=*yr;
  if(x==y)R 1;
  DO(yn,if((yt==0 || yt==5)){P(cirValRef_(xr,&kK(y)[yn-i-1]),1);})
  R 0;
}
