#include "incs.h"
#include "k.h"
#include "kc.h"
#include "km.h"
#include "p.h"
#include "v.h"
#include "ks.h"
#include "reactive.h"

typedef struct Formula {
  K entry;                    /* borrowed; removed by cdInner */
  S name;
  S *inputs;
  size_t n,cap;
  I dirty,busy;
  struct Formula *next;
} Formula;
I reactiveGlobalEnabled=0,reactiveRecordCount=0;
KONA_TLS I reactiveWorkerEnabled=0;
Z Formula *formulas=0;
Z KONA_TLS Formula *collecting=0;
Z KONA_TLS ReactiveWrite *writes=0;
Z KONA_TLS I triggerDepth=0,formulaDepth=0;
typedef struct Trigger {K entry;struct Trigger *prev;} Trigger;
Z KONA_TLS Trigger *triggers=0;

extern S ES(K);
extern I matchI(K,K);

Z K attr(K entry,S key){
  K a=kK(entry)[2];
  K e=a && a->t==5?DE(a,sp(key)):0;
  R e?kK(e)[1]:0;
}
Z I expression(K a){R a && a->t!=6;}
Z S joinName(S a,S b,I dots){
  size_t n=strlen(a),m=strlen(b);
  S s=malloc(n+m+dots+1);
  if(!s){ME;R 0;}
  memcpy(s,a,n);memset(s+n,'.',dots);memcpy(s+n+dots,b,m+1);
  S z=sp(s);free(s);R z;
}
/* Only descend through namespace dictionaries, never lists or closures. */
Z I findSlot(K *root,K *slot,S prefix,S *name,K *entry,I depth,I attrs){
  if(root==slot){*name=prefix;R 1;}
  K d=*root;
  if(depth>128 || !d || d->t!=5)R 0;
  DO(d->n,K e=DI(d,i);
    if(kK(e)+1==slot || kK(e)+2==slot ||
       (kK(e)[1] && kK(e)[1]->t==5) ||
       (kK(e)[2] && kK(e)[2]->t==5)){
      S p=joinName(prefix,ES(e),1);if(!p)R 0;
      if(kK(e)+1==slot){*name=p;*entry=attrs?0:e;R 1;}
      if(kK(e)+2==slot){*name=joinName(p,"",1);R *name!=0;}
      if(findSlot(kK(e)+1,slot,p,name,entry,depth+1,attrs))R 1;
      if(kK(e)[2] && kK(e)[2]->t==5){
        S a=joinName(p,"",1);if(!a)R 0;
        if(findSlot(kK(e)+2,slot,a,name,entry,depth+1,1))R 1;
      }
    })
  R 0;
}
Z I locate(K *slot,S *name,K *entry){
  *entry=0;*name=0;
  R slot && KTREE && findSlot(&KTREE,slot,sp(""),name,entry,0,0);
}
Z I ancestor(S a,S b){
  size_t n=strlen(a);
  R !strncmp(a,b,n) && (!n || !b[n] || b[n]=='.' || a[n-1]=='.');
}
Z I overlaps(S a,S b){R ancestor(a,b)||ancestor(b,a);}
Z Formula *getFormula(K entry,S name){
  for(Formula *f=formulas;f;f=f->next)if(f->entry==entry){f->name=name;R f;}
  Formula *f=calloc(1,sizeof(*f));if(!f){ME;R 0;}
  f->entry=entry;f->name=name;f->dirty=1;f->next=formulas;formulas=f;reactiveRecordCount++;R f;
}
void reactiveForget(K entry){
  if(workerContext)R;
  for(Formula **p=&formulas;*p;p=&(*p)->next)if((*p)->entry==entry){
    Formula *f=*p;if(f->busy)R;*p=f->next;free(f->inputs);free(f);reactiveRecordCount--;R;
  }
}
Z I addInput(Formula *f,S name){
  if(name==f->name){kerr("dependency cycle");R 0;}
  DO(f->n,if(f->inputs[i]==name)R 1)
  if(f->n==f->cap){
    size_t cap=f->cap?2*f->cap:8;
    S *p=realloc(f->inputs,cap*sizeof(*p));if(!p){ME;R 0;}
    f->inputs=p;f->cap=cap;
  }
  f->inputs[f->n++]=name;R 1;
}
void reactiveObserve(K *slot){
  if(!collecting)R;
  S name;K entry;
  /* A name on the left of specification is resolved by the parser too.
   * Reject a self-read at execution, not a self-write at resolution. */
  if(locate(slot,&name,&entry) && name!=collecting->name)addInput(collecting,name);
}
/* Dirty propagation is by absolute name, not borrowed word pointers. */
Z void invalidate(S name,I definition){
  I again=1;
  for(Formula *f=formulas;f;f=f->next){
    if(definition && ancestor(f->name,name))f->dirty=1;
    if(ancestor(name,f->name) && name!=f->name)f->dirty=1;
    DO(f->n,if(overlaps(name,f->inputs[i]))f->dirty=1)
  }
  while(again){
    again=0;
    for(Formula *f=formulas;f;f=f->next)if(!f->dirty)
      for(Formula *g=formulas;g;g=g->next)if(g->dirty && f!=g)
        DO(f->n,if(overlaps(g->name,f->inputs[i])){f->dirty=again=1;break;})
  }
}
Z S directory(S name){
  S p=strrchr(name,'.');
  R p?spn(name,p-name):sp("");
}
Z I sameValue(K a,K b){
  if(a==b)R 1;
  if(!a || !b || a->t!=b->t || a->n!=b->n)R 0;
  if(ABS(a->t)==2)R !memcmp(kF(a),kF(b),a->n*sizeof(F));
  if(a->t==7)R 0;
  if(a->t==0 || a->t==5){DO(a->n,if(!sameValue(kK(a)[i],kK(b)[i]))R 0)R 1;}
  R matchI(a,b);
}
Z I validExpression(K x){
  if(!x || ABS(x->t)!=3 || (I)strlen(kC(x))!=x->n){kerr("reactive expression");R 0;}
  R 1;
}
Z I runTrigger(K entry,S name){
  K t=attr(entry,"t");if(!expression(t))R 1;
  /* Suppression precedes expression validation: an active trigger
   * can change its own definition without invoking the new definition on
   * a nested write. A formula's explicit self-specifications are also
   * part of evaluating that dependency, rather than external writes. */
  for(Trigger *q=triggers;q;q=q->prev)if(q->entry==entry)R 1;
  for(Formula *f=formulas;f;f=f->next)if(f->entry==entry && f->busy)R 1;
  if(!validExpression(t))R 0;
  if(triggerDepth>=128){kerr("trigger cycle");R 0;}
  Trigger q={entry,triggers};triggers=&q;triggerDepth++;
  ci(entry);ci(t);
  Formula *saved=collecting;collecting=0;
  K z=reactiveEval(t,directory(name));
  collecting=saved;
  cd(t);cd(entry);triggers=q.prev;triggerDepth--;
  I ok=z && fer!=2;cd(z);R ok;
}
I reactiveRead(K *slot){
  if(!reactiveEnabled || !slot || workerContext)R 1;
  S name;K entry;
  if(!locate(slot,&name,&entry))R fer!=2;
  if(collecting && !addInput(collecting,name))R 0;
  if(!entry)R 1;
  K d=attr(entry,"d");
  if(!expression(d)){reactiveForget(entry);R 1;}
  if(!validExpression(d))R 0;
  Formula *f=getFormula(entry,name);if(!f)R 0;
  if(f->busy || formulaDepth>=128){kerr("dependency cycle");R 0;}
  if(!f->dirty)R 1;
  ci(entry);ci(d);
  Formula *parent=collecting;
  collecting=f;f->n=0;f->busy=1;f->dirty=0;formulaDepth++;
  K z=reactiveEval(d,directory(name));
  collecting=parent;f->busy=0;formulaDepth--;
  I ok=z && fer!=2;
  if(ok){
    K old=*slot;*slot=z;z=0;
    I changed=!sameValue(old,*slot);
    cd(old);
    if(changed)invalidate(name,0);
    f->dirty=0;
    /* Installing a dependency result is not an explicit specification. */
  }else f->dirty=1;
  cd(z);cd(d);cd(entry);R ok;
}
Z I hasAttrs(K a,I depth){
  if(!a || a->t!=5 || depth>128)R 0;
  DO(a->n,K e=DI(a,i);
    if(expression(attr(e,"d")) || expression(attr(e,"t")) || hasAttrs(kK(e)[1],depth+1))R 1)
  R 0;
}
I reactiveHasActive(void){R reactiveEnabled && hasAttrs(KTREE,0);}
/* Walk current entry attributes, not the historical cache: unreferenced
 * definitions are dirty, and removed/replaced definitions vanish at once.
 * A named query uses explicit source references, not transitive or dynamic
 * runtime inputs. No evaluation or lookup that can create a name occurs. */
Z I inspectDirectory(K d,S prefix,S target,K *out,I depth){
  if(!d || d->t!=5 || depth>128)R 1;
  DO(d->n,K e=DI(d,i);S name=joinName(prefix,ES(e),1);if(!name)R 0;
    K def=attr(e,"d");
    if(expression(def)){
      I hit=0;
      if(!target){
        Formula *f;for(f=formulas;f && f->entry!=e;f=f->next){}
        hit=!f || f->dirty || f->busy;
      }else if(name!=target){
        K names=reactiveSourceNames(def);if(!names)R 0;
        S dir=directory(name);
        DO2(names->n,S ref=kS(names)[j];S full=*ref=='.'?ref:joinName(dir,ref,1);
          if(!full){cd(names);R 0;}
          if(full==target){hit=1;break;})
        cd(names);
      }
      if(hit && !kap(out,&name))R 0;
    }
    if(!inspectDirectory(kK(e)[1],name,target,out,depth+1))R 0;)
  R 1;
}
Z int compareNames(const void *a,const void *b){R strcmp(*(S const*)a,*(S const*)b);}
K reactiveInspect(S name,S currentDirectory){
  S target=0;
  if(name && *name){
    /* Accept a relative or absolute K variable name; do not resolve it. */
    S p=name;if(*p=='.')p++;
    while(*p){if(!isalpha((UC)*p))R DOE;
      while(isalnum((UC)*p) || *p=='_')p++;
      if(!*p)break;
      if(*p++!='.' || !*p)R DOE;
    }
    if(!strcmp(name,"."))R DOE;
    target=*name=='.'?sp(name):joinName(currentDirectory,name,1);if(!target)R 0;
  }
  K result=newK(-4,0);U(result)
  if(!inspectDirectory(KTREE,sp(""),target,&result,0)){cd(result);R 0;}
  if(result->n>1)qsort(kS(result),result->n,sizeof(S),compareNames);
  R result;
}
void reactiveMaybeEnable(K value){if(!reactiveEnabled && hasAttrs(value,0))reactiveEnabled=1;}
I reactiveBegin(ReactiveWrite *w,K *slot,I readOld,K rhs){
  memset(w,0,sizeof(*w));
  if(!reactiveEnabled && rhs && rhs->t==5)reactiveMaybeEnable(rhs);
  if(!reactiveEnabled)R 1;
  for(ReactiveWrite *p=writes;p;p=p->prev)if(p->slot==slot)R 1;
  S name;K entry;if(!locate(slot,&name,&entry))R fer!=2;
  if(inThreadTask()){kerr("parallel reactive binding");R 0;}
  /* Reject replacement of an active callback's borrowed ancestor. */
  I ownFormula=0;
  for(Formula *f=formulas;f;f=f->next)if(f->busy && ancestor(name,f->name)){
    if(name!=f->name){kerr("dependency cycle");R 0;}
    ownFormula=1;
  }
  for(Trigger *q=triggers;q;q=q->prev){
    S target;K owner;
    if(locate(kK(q->entry)+1,&target,&owner) && name!=target && ancestor(name,target)){
      kerr("trigger cycle");R 0;
    }
  }
  if(readOld && !ownFormula && !reactiveRead(slot))R 0;
  w->slot=slot;w->name=name;w->entry=ci(entry);
  w->container=readOld==2 && *slot && (*slot)->t==5;
  /* Retain data for equality/COW, not namespace or closure dictionaries. */
  if(*slot && (*slot)->t<=4)w->before=ci(*slot);
  w->prev=writes;writes=w;
  R 1;
}
I reactiveEnd(ReactiveWrite *w,I success){
  if(!w->slot)R success;
  writes=w->prev;
  if(success || w->before){
    I changed=!w->before || !sameValue(w->before,*w->slot);
    S name=w->name;C *a=strstr(name,"..");
    if(a || (strlen(name) && name[strlen(name)-1]=='.')){
      S owner=a?spn(name,a-name):spn(name,strlen(name)-1);
      if(changed && (!a || !strcmp(a,"..d")))invalidate(owner,1);
      else if(changed)invalidate(name,0);
    }else if(changed && !w->container)invalidate(name,0);
    if(w->entry && success){
      if(!expression(attr(w->entry,"d")))reactiveForget(w->entry);
      success=runTrigger(w->entry,name);
    }
  }
  cd(w->before);cd(w->entry);R success;
}
