#include <stdint.h>
// Exercise allocator ownership transfer, symbol hash growth and marked
// symbol operations concurrently, without invoking the uncertified evaluator.
typedef struct { I id,ok; K input,result; S common; } PoolTest;
Z void *poolTestWorker(void *arg)
{
  PoolTest *j=arg;
  parallelPoolEnter();
  j->ok=1;fer=0;
  // Release a parent-allocated object on a worker; return a worker object
  // to the parent. Exercise different lanes, append and recursive release.
  cd(j->input);
  for(I i=0;i<5000;i++){
    C name[80];snprintf(name,sizeof(name),"parallelSymbol%lld_%05lld",j->id,i);
    S a=sp(name),b=sp("parallelSymbolShared"),c=sp("parallelSymbolOther");
    if(!a || sp(name)!=a || b!=j->common){j->ok=0;break;}
    if(i%31)continue;
    K x=newK(-4,4);kS(x)[0]=b;kS(x)[1]=c;kS(x)[2]=b;kS(x)[3]=a;
    K u=range(x),g=group(x),r=grade_up(x),v=Ks(b),e=equals(x,v);
    if(!u||u->n!=3||kS(u)[0]!=b||kS(u)[1]!=c||kS(u)[2]!=a||
       !g||g->n!=3||kK(g)[0]->n!=2||kI(kK(g)[0])[1]!=2||
       !r||r->n!=4||kI(r)[0]!=3||kI(r)[1]!=1||kI(r)[2]!=0||kI(r)[3]!=2||
       !e||e->n!=4||kI(e)[0]!=1||kI(e)[1]!=0||kI(e)[2]!=1||kI(e)[3]!=0)j->ok=0;
    cd(x);cd(u);cd(g);cd(r);cd(v);cd(e);
    K z=newK(-1,0);DO(257,I n=i;kap(&z,&n);)
    if(!z||z->n!=257||kI(z)[256]!=256)j->ok=0;
    cd(z);
  }
  j->result=newK(0,2);
  kK(j->result)[0]=Ki(j->id);kK(j->result)[1]=newK(-1,1024);
  parallelPoolLeave();
  R 0;
}
Z void *poolAccountingWorker(void *arg)
{
  K *slot=arg;
  parallelPoolEnter();
  cd(*slot);
  K z=newK(0,128);
  DO(z->n,kK(z)[i]=newK(-1,i+1))
  *slot=z;
  parallelPoolLeave();
  R 0;
}
Z I poolAccountingTest(void)
{
  K before=mstat();I used=kI(before)[0],mapped=kI(before)[2];cd(before);
  K values[4];pthread_t threads[4];I ok=1;
  for(I round=0;round<3;round++){
    DO(4,values[i]=newK(-1,128))
    I started=0;
    parallelPoolBegin();
    for(;started<4;started++)if(pthread_create(threads+started,0,poolAccountingWorker,values+started))break;
    DO(started,if(pthread_join(threads[i],0))abort();)
    parallelPoolEnd();
    DO(4,cd(values[i]))
    if(started!=4)ok=0;
    K after=mstat();
    if(kI(after)[0]!=used||kI(after)[2]!=mapped||kI(after)[3]<used)ok=0;
    cd(after);
  }
  R ok;
}
// Multiple simultaneous owners of one immutable object, including the
// last release on a worker and recursive release of a shared child.
Z void *sharedRefWorker(void *arg){
  K x=arg;
  parallelPoolEnter();
  for(I i=0;i<100000;i++){
    K a=ci(x),b=ci(kK(a)[0]);cd(b);cd(a);
  }
  cd(x);
  parallelPoolLeave();
  R 0;
}
Z I sharedRefTest(void){
  K before=mstat();I used=kI(before)[0];cd(before);
  K x=newK(0,1);kK(x)[0]=newK(-1,32);
  I rejected=!shareKRetain(x,1);
  if(!rejected)cd(x);
  shareK(kK(x)[0]);shareK(x);
  K values[4];pthread_t threads[4];I started=0;
  if(!shareKRetain(x,4)){cd(x);R 0;}
  I count=rc(x)==5;
  DO(4,values[i]=x)
  cd(x);
  parallelPoolBegin();
  for(;started<4;started++)if(pthread_create(threads+started,0,sharedRefWorker,values[started]))break;
  DO(started,if(pthread_join(threads[i],0))abort();)
  parallelPoolEnd();
  for(I i=started;i<4;i++)cd(values[i]);
  K after=mstat();I ok=kI(after)[0]==used;cd(after);
  R started==4&&ok&&rejected&&count;
}
// A published list can own its sole reference to a child. Borrowed
// child arguments must not be modified by unique-refcount fast paths.
// Appending a shared vector/list must copy and consume precisely one
// reference, even if the appended data aliases the old allocation.
extern K plus_scan(K,K);
typedef struct {K source;I ok;} CowTest;
Z void *sharedCowWorker(void *arg){
  CowTest *j=arg;
  parallelPoolEnter();
  K x=j->source,v=kK(x)[0];
  K r=reverse(v),s=plus_scan(0,v);
  j->ok=r && s && r!=v && s!=v && v->n==3 &&
    kI(r)[0]==3 && kI(r)[2]==1 && kI(s)[2]==6 &&
    kI(v)[0]==1 && kI(v)[1]==2 && kI(v)[2]==3;
  cd(r);cd(s);
  K c=ci(v);
  if(!kapn(&c,kI(v)+1,2) || c==v || c->n!=5 ||
     kI(c)[3]!=2 || kI(c)[4]!=3 || v->n!=3)j->ok=0;
  cd(c);
  c=ci(x);
  if(!kap(&c,kK(x)) || c==x || c->n!=2 ||
     kK(c)[0]!=v || kK(c)[1]!=v || x->n!=1)j->ok=0;
  cd(c);
  cd(x);
  parallelPoolLeave();
  R 0;
}
Z I sharedCowTest(void){
  K before=mstat();I used=kI(before)[0];cd(before);
  K x=newK(0,1),v=newK(-1,3);
  DO(3,kI(v)[i]=i+1)
  kK(x)[0]=v;shareK(v);shareK(x);
  CowTest jobs[4]={0};pthread_t threads[4];I started=0,ok=1;
  DO(4,jobs[i].source=ci(x))
  parallelPoolBegin();
  for(;started<4;started++)if(pthread_create(threads+started,0,sharedCowWorker,jobs+started))break;
  DO(started,if(pthread_join(threads[i],0))abort();)
  parallelPoolEnd();
  DO(4,if(i<started){if(!jobs[i].ok)ok=0;}else cd(jobs[i].source))
  if(rc(x)!=1 || rc(v)!=1 || x->n!=1 || v->n!=3 ||
     kI(v)[0]!=1 || kI(v)[1]!=2 || kI(v)[2]!=3)ok=0;
  // The result may keep several references to one list after join.
  // Its sole owning reference to v does not make v safe for destructive
  // reuse, even though no task is running now.
  K alias=ci(x);
  K r=reverse(v),s=plus_scan(0,v);
  if(!r || !s || r==v || s==v || kI(v)[0]!=1 ||
     kI(v)[1]!=2 || kI(v)[2]!=3 || kI(r)[0]!=3 || kI(s)[2]!=6)ok=0;
  cd(r);cd(s);cd(alias);
  cd(x);
  K after=mstat();if(kI(after)[0]!=used)ok=0;cd(after);
  R started==4 && ok;
}
// Persistent worker lanes retain free storage, not objects. Reuse an
// address across job accounting boundaries, then release all retained raw
// lanes before thread exit. The returned live value may outlive that thread.
typedef struct {K result;I ok;uintptr_t retired;} CachedPoolTest;
Z void *cachedPoolWorker(void *arg){
  CachedPoolTest *j=arg;uintptr_t last=0;j->ok=1;
  for(I round=0;round<5;round++){
    parallelPoolEnter();
    K z=newK(-1,32);
    if(!z){j->ok=0;parallelPoolLeaveCached();break;}
    if(round && (uintptr_t)z!=last)j->ok=0;
    last=(uintptr_t)z;
    if(round==4){
      kI(z)[0]=77;j->result=z;
      K spare=newK(-1,32);
      if(spare){j->retired=(uintptr_t)spare;cd(spare);}else j->ok=0;
    }else cd(z);
    parallelPoolLeaveCached();
  }
  parallelPoolRetire();R 0;
}
Z I cachedPoolTest(void){
  K before=mstat();I used=kI(before)[0],mapped=kI(before)[2];cd(before);
  CachedPoolTest j={0};pthread_t thread;
  parallelPoolBegin();
  I started=!pthread_create(&thread,0,cachedPoolWorker,&j);
  if(started && pthread_join(thread,0))abort();
  parallelPoolEnd();
  I ok=started && j.ok && j.result && kI(j.result)[0]==77;
  K reused=newK(-1,32);
  if(!reused || (uintptr_t)reused!=j.retired)ok=0;
  cd(reused);cd(j.result);
  K after=mstat();if(kI(after)[0]!=used || kI(after)[2]!=mapped)ok=0;cd(after);
  R ok;
}
// Darwin secondary pthreads normally have a 512 KiB stack. Exercise
// formatting there even on hosts whose default pthread stack is larger.
Z void *formatStackWorker(void *arg)
{
  I *ok=arg;
  parallelPoolEnter();
  K input=newK(0,4);
  kK(input)[0]=Ki(42);
  kK(input)[1]=newK(-1,3);
  kK(input)[2]=newK(-1,5);
  kK(input)[3]=newK(-1,0);
  I narrow[]={II-1,II,II-1},wide[]={-II,0,-II,65536,II};
  memcpy(kI(kK(input)[1]),narrow,sizeof(narrow));
  memcpy(kI(kK(input)[2]),wide,sizeof(wide));
  K z=format(input);
  *ok=z && z->t==0 && z->n==4;
  if(*ok){
    K a=kK(z)[1],b=kK(z)[2],empty=kK(z)[3];
    *ok=!strcmp(kC(kK(z)[0]),"42") && a->t==0 && a->n==3 &&
      b->t==0 && b->n==5 && empty->t==0 && !empty->n;
    if(*ok){
      DO(3,C expected[32];snprintf(expected,sizeof(expected),"%lld",narrow[i]);
        if(strcmp(kC(kK(a)[i]),expected))*ok=0;)
      DO(5,C expected[32];snprintf(expected,sizeof(expected),"%lld",wide[i]);
        if(strcmp(kC(kK(b)[i]),expected))*ok=0;)
      if(kK(a)[0]!=kK(a)[2] || kK(b)[0]!=kK(b)[2])*ok=0;
    }
  }
  cd(z);cd(input);
  parallelPoolLeave();
  R 0;
}
Z I formatStackTest(void)
{
  pthread_attr_t attr;
  if(pthread_attr_init(&attr))R 0;
  if(pthread_attr_setstacksize(&attr,512*1024)){
    pthread_attr_destroy(&attr);R 0;
  }
  pthread_t thread;I ok=0;
  parallelPoolBegin();
  I started=!pthread_create(&thread,&attr,formatStackWorker,&ok);
  pthread_attr_destroy(&attr);
  if(started && pthread_join(thread,0))abort();
  parallelPoolEnd();
  R started && ok;
}
Z I testsParallelPools(void)
{
  PoolTest jobs[4]={0};pthread_t threads[4];I started=0,ok=1;
  S common=sp("parallelSymbolShared");
  DO(4,jobs[i].id=i;jobs[i].common=common;jobs[i].input=newK(-1,1024);)
  parallelPoolBegin();
  for(;started<4;started++)if(pthread_create(threads+started,0,poolTestWorker,jobs+started))break;
  DO(started,if(pthread_join(threads[i],0))abort();)
  parallelPoolEnd();
  DO(4,if(i<started){
    if(!jobs[i].ok||!jobs[i].result||*kI(kK(jobs[i].result)[0])!=i)ok=0;
    cd(jobs[i].result);
  }else cd(jobs[i].input);)
  I accounting=poolAccountingTest();
  I refs=sharedRefTest();
  I cow=sharedCowTest();
  I cache=cachedPoolTest();
  I formatting=formatStackTest();
  R started==4&&ok&&accounting&&refs&&cow&&cache&&formatting;
}
