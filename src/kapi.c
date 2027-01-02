/* Public embedding API. Use the runtime's constructors and encoded ownership
 * operations, not the public layout's raw reference count. */
#include "incs.h"
#include "k.h"
#include "km.h"
#include "r.h"
#include "kn.h"
#include "vd.h"
#include "v.h"

extern K KONA_ARGS;
extern K embedEval(S,K);

K gi(I x) {R Ki(x);}
K gf(F x) {R Kf(x);}
K gc(C x) {R Kc(x);}
K gs(S x) {if(!x)R kerr("type");R Ks(x);}
K gn(void) {R _n();}
K gtn(I t,I n) {if(n<0 || (t!=5 && (t>0 || t<-4)))R kerr("type");R newK(t,n);}
K gpn(S s,I n) {if(n<0 || (!s && n))R kerr("length");K z=newK(-3,n);U(z) if(n)memcpy(kC(z),s,n);R z;}
K gp(S s) {if(!s)R kerr("type");R gpn(s,strlen(s));}

/* The caller transfers one owning reference per argument on success. */
K gnk(I n,...) {
  K z=gtn(0,n);U(z)
  va_list v;va_start(v,n);
  DO(n,kK(z)[i]=va_arg(v,K));
  va_end(v);R z;
}
K gsk(S s,K k) {
  if(!s || !k)R kerr("type");
  K z=newK(0,3);U(z)
  K a=Ks(sp(s));if(!a){cd(z);R 0;}
  kK(z)[0]=a;kK(z)[1]=k;kK(z)[2]=_n();R z;
}

I jd(I d) {K a=Ki(d);if(!a)R IN;K r=_jd(a);cd(a);if(!r)R IN;I j=*kI(r);cd(r);R j;}
I dj(I j) {K a=Ki(j);if(!a)R IN;K r=_dj(a);cd(a);if(!r)R IN;I d=*kI(r);cd(r);R d;}

/* One interpreter per process; the caller initializes before cross-thread
 * use. Re-entry on the owning thread is supported by the recursive lock. */
K ksk(S s,K args) {
  if(!s)R kerr("type");
  if(inThreadTask())R kerr("parallel side effect");
  if(!KTREE){kinit();KONA_ARGS=newK(0,0);if(!KONA_ARGS)R 0;}
  pthread_mutex_lock(&execute_mutex);
  K z=0,g=0;
  if(!*s){z=_n();goto done;}
  if(args){
    if(args->t==0)g=ci(args);
    else {g=newK(0,1);if(g)kK(g)[0]=ci(args);}
    if(!g)goto done;
  }
  z=embedEval(s,g);
done:
  cd(g);pthread_mutex_unlock(&execute_mutex);R z;
}

/* Register using the same callable representation as dyadic 2:. Publish
 * by ordinary symbol-target amendment (including reactive invalidation). */
I sfn(S name,K(*f)(),I n) {
  if(!KTREE || !name || !*name || !simpleString(name) || strstr(name,"..") || name[strlen(name)-1]=='.' || !f || n<0 || n>7 || inThreadTask()){kerr("domain");R -1;}
  pthread_mutex_lock(&execute_mutex);
  fer=fer1=0;kerr("undescribed");
  K z=Kv(),w=0,a=0,b=0,c=0,r=0;
  if(!z)goto done;
  w=newK(-4,3);if(!w)goto done;
  z->n=2;kV(z)[CODE]=w;kV(w)[0]=(V)(L)n;kV(w)[1]=(V)f;
  a=Ks(sp(name));b=newK(0,0);c=Kv();
  if(c){K code=newK(-4,2);if(!code){cd(c);c=0;}else {kV(c)[CODE]=code;kV(code)[0]=offsetColon;}}
  if(a && b && c)r=dot_tetradic(a,b,c,z);
done:
  {I ok=r && fer!=2?0:-1;cd(r);cd(a);cd(b);cd(c);cd(z);pthread_mutex_unlock(&execute_mutex);R ok;}
}

/* Host-managed socket callbacks. The embedding owner calls kpoll(); no
 * background evaluator thread is created and ordinary IPC remains separate. */
static struct {I fd;I(*fn)();} callbacks[FD_SETSIZE];
static I callbackCount;
I sdf(I s,I(*fn)()) {
  if(!KTREE || !s || s==IN || !fn || inThreadTask()){kerr("domain");R -1;}
  I fd=s<0?-s:s;
#ifndef WIN32
  if(fd>=FD_SETSIZE){kerr("domain");R -1;}
#endif
  DO(callbackCount,if(callbacks[i].fd==fd){callbacks[i].fn=fn;R 0;});
  if(callbackCount>=FD_SETSIZE){kerr("length");R -1;}
  callbacks[callbackCount].fd=fd;callbacks[callbackCount++].fn=fn;R 0;
}
I scd(I fd) {
  if(fd<0 || inThreadTask()){kerr("domain");R -1;}
  DO(callbackCount,if(callbacks[i].fd==fd){callbacks[i]=callbacks[--callbackCount];break;});
  if(net_close(fd)){kerr("file");R -1;}R 0;
}
I kpoll(I milliseconds) {
  if(!KTREE || milliseconds<0 || milliseconds>INT_MAX || inThreadTask()){kerr("domain");R -1;}
  if(!callbackCount)R 0;
  fd_set ready;FD_ZERO(&ready);I maxfd=0;
  DO(callbackCount,I fd=callbacks[i].fd;FD_SET(fd,&ready);if(fd>maxfd)maxfd=fd;);
  struct timeval tv;tv.tv_sec=milliseconds/1000;tv.tv_usec=1000*(milliseconds%1000);
  int n=select(
#ifdef WIN32
      0,
#else
      (int)(maxfd+1),
#endif
      &ready,0,0,&tv);if(n<0){kerr("select");R -1;}
  I count=0;I fds[FD_SETSIZE],nf=callbackCount;
  DO(nf,fds[i]=callbacks[i].fd);
  pthread_mutex_lock(&execute_mutex);
  DO(nf,if(FD_ISSET(fds[i],&ready)){I fd=fds[i];for(I j=0;j<callbackCount;j++)if(callbacks[j].fd==fd){I(*fn)()=callbacks[j].fn;fn(fd);count++;break;}});
  pthread_mutex_unlock(&execute_mutex);R count;
}
