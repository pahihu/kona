#include "incs.h"
#include "k.h"
#include "kc.h"
#include "km.h"
#include "v.h"
#include "vd.h"
#include "vf.h"
#include "vg.h"
#include "c.h"
#include "p.h"
#include "ks.h"
#include "0.h"
#include "reactive.h"
#include "gui.h"

/* Do not leave an error or return flag from one desktop event in the next. */
Z void reset(void){fbs=fer=fer1=fnci=0;kerr("undescribed");}
const char *gui_error(void){R strcmp(errmsg,"undescribed")?errmsg:"evaluation failed";}
void gui_init(int argc,char **argv){
  kinit();K r=X("show:`show");cd(r);reset();
  args(argc,argv);
  if(IPC_PORT || HTTP_PORT){fprintf(stderr,"kgui: use headless k for listeners\n");exit(1);}
  reset();
}
GuiValue gui_eval(const char *source){
  reset();S s=strdup(source);if(!s)R kerr("wsfull");
  fbs=(*s=='\\');K z=X(s);fbs=0;free(s);
  if(fer==2){cd(z);R 0;}R z;
}
/* Canonicalize in the current K directory at the time show is executed. */
const char *gui_path(const char *name){
  if(!name || !*name || !simpleString((S)name) || strstr(name,"..") || name[strlen(name)-1]=='.'){kerr("name");R 0;}
  if(*name=='.')R sp((S)name);
  S s=glueSS(d_,(S)name);if(!s)R 0;
  S p=sp(s);free(s);
  R p;
}
/* Unlike parser lookup, missing or malformed names never create an entry.
 * Only actual value reads evaluate a lazy dependency. */
Z K entry(const char *name,int read){
  if(!name || *name!='.' || !name[1])R 0;
  K d=KTREE,e=0;const char *s=name+1;
  while(*s){
    const char *end=strchr(s,'.');size_t n=end?(size_t)(end-s):strlen(s);
    if(!n || !d || d->t!=5)R 0;
    S key=spI((S)s,n);if(!key)R 0;
    e=DE(d,key);if(!e)R 0;
    if(read && reactiveEnabled && !reactiveRead(EVP(e)))R 0;
    if(!end)R e;
    d=EV(e);s=end+1;
  }
  R 0;
}
GuiValue gui_read(const char *path){
  reset();K e=entry(path,1);
  if(!e){if(fer!=2)kerr("value");R 0;}
  R ci(EV(e));
}
GuiValue gui_attr(const char *path,const char *name){
  K e=entry(path,0);if(!e)R 0;
  K a=*EAP(e);if(!a || a->t!=5)R 0;
  K x=DE(a,sp((S)name));R x?ci(EV(x)):0;
}
void gui_release(GuiValue v){cd(v);}
long long gui_type(GuiValue v){R v?v->t:99;}
long long gui_count(GuiValue v){R v?v->n:0;}
const char *gui_key(GuiValue v,long long i){R v && v->t==5 && i>=0 && i<v->n?ES(DI(v,i)):0;}
GuiValue gui_item(GuiValue v,long long i){
  if(!v || i<0 || i>=v->n || v->t>0)R 0;
  R itemAtIndex(v,i);
}
Z int copyText(const char *s,size_t n,char *out,size_t cap){
  if(!cap)R 0;
  size_t len=n<cap-1?n:cap-1;
  memcpy(out,s,len);out[len]=0;R len==n && !memchr(s,0,n);
}
int gui_text(GuiValue v,long long i,char *out,size_t cap){
  if(!cap)R 0;*out=0;
  if(!v)R 0;
  if(i>=0 && (v->t>0 || i>=v->n))R 0;
  if(i>=0 && v->t==0)R gui_text(kK(v)[i],-1,out,cap);
  I t=i>=0?-v->t:v->t,j=i>=0?i:0;
  switch(t){
    case 1:{I x=kI(v)[j];if(x==IN || x==II || x==-II)R copyText(x==IN?"0N":x==II?"0I":"-0I",x==-II?3:2,out,cap);
      int n=snprintf(out,cap,"%lld",x);R n>=0 && (size_t)n<cap;}
    case 2:{F x=kF(v)[j];if(!isfinite(x)){const char *p=isnan(x)?"0n":x>0?"0i":"-0i";R copyText(p,strlen(p),out,cap);}
      int n=snprintf(out,cap,"%.17g",x);R n>=0 && (size_t)n<cap;}
    case 3:R copyText(kC(v)+j,1,out,cap);
    case -3:R copyText(kC(v),v->n,out,cap);
    case 4:R copyText(kS(v)[j],strlen(kS(v)[j]),out,cap);
    case 6:R 1;
    default:R copyText("[list]",6,out,cap) && 0;
  }
}
int gui_number(GuiValue v,long long i,double *out){
  if(!v || !out || i<0 || i>=v->n)R 0;
  if(v->t==-1 || v->t==1){I x=kI(v)[i];if(x==IN||x==II||x==-II)R 0;*out=(double)x;R 1;}
  if(v->t==-2 || v->t==2){*out=kF(v)[i];R isfinite(*out);}
  R 0;
}
Z K textValue(K old,const char *text){
  size_t n=strlen(text);
  if(old->t==4)R Ks(sp((S)text));
  if(old->t==3){if(n!=1)R kerr("length");R Kc(*text);}
  if(old->t==-3){K z=newK(-3,n);if(z)memcpy(kC(z),text,n);R z;}
  if(old->t==1 || old->t==2){
    /* Native Form understands K infinity/null spellings. Reject trailing
     * junk, overflow and accidental partial numbers before calling it. */
    const char *p=text;while(isspace((unsigned char)*p))p++;
    if(*p && strcmp(p,"0N") && strcmp(p,"0I") && strcmp(p,"-0I") && strcmp(p,"0n") && strcmp(p,"0i") && strcmp(p,"-0i")){
      char *end;errno=0;
      if(old->t==1)(void)strtoll(p,&end,10);else (void)strtod(p,&end);
      if(end==p || errno==ERANGE)R kerr("domain");
      while(isspace((unsigned char)*end))end++;
      if(*end)R kerr("domain");
    }
    R old->t==1?formKiCS((S)text):formKfCS((S)text);
  }
  R kerr("type");
}
int gui_edit(const char *path,long long index,const char *text){
  reset();
  K e=entry(path,1);if(!e){if(fer!=2)kerr("value");R 0;}
  K v=EV(e);
  K ed=gui_attr(path,"e");
  if(ed && ((ed->t==1 && !*kI(ed)) || (ed->t==-1 && index>=0 && index<ed->n && !kI(ed)[index]))){cd(ed);kerr("readonly");R 0;}
  if(ed && ed->t!=1 && ed->t!=-1 && ed->t!=6){cd(ed);kerr("unsupported editable attribute");R 0;}
  if(ed && ed->t==-1 && (index<0 || index>=ed->n)){cd(ed);kerr("readonly");R 0;}
  cd(ed);
  if(index>=0 && (v->t>0 || index>=v->n)){kerr("index");R 0;}
  K a=Ks(sp((S)path)),b=index<0?newK(0,0):Ki(index),y=0,c=0,r=0;
  K g=gui_attr(path,"g"),u=0;
  if(!a || !b)goto done;
  if(g && g->t!=6){
    if(g->t!=7){kerr("validation type");goto done;}
    /* Establish the same event context as the native amendment bridge.
     * The validator receives literal text, never generated K source. */
    K oa=KONA_GSET,ob=KONA_IDX;
    KONA_GSET=ci(a);KONA_IDX=ci(b);
    K args=newK(0,1),str=newK(-3,strlen(text));
    if(args && str){
      memcpy(kC(str),text,str->n);kK(args)[0]=str;str=0;
      y=dot(g,args);
    }
    cd(str);cd(args);
    cd(KONA_GSET);cd(KONA_IDX);KONA_GSET=oa;KONA_IDX=ob;
    if(!y || fer==2)goto done;
    /* User code may replace a namespace or resize the target. No stale
     * slot is carried through a callback, and missing paths stay missing. */
    e=entry(path,1);
    if(!e){if(fer!=2)kerr("value");goto done;}
    v=EV(e);
    if(index>=0 && (v->t>0 || index>=v->n)){kerr("index");goto done;}
  }else{
    K old=index<0?ci(v):itemAtIndex(v,index);
    if(!old)goto done;
    y=textValue(old,text);cd(old);if(!y)goto done;
  }
  u=gui_attr(path,"u");
  if(u && u->t!=6){
    if(u->t!=7){kerr("update type");goto done;}
    c=ci(u);
  }else c=X("(:)");
  if(c && fer!=2)r=dot_tetradic(a,b,c,y);
done:;
  int ok=r && fer!=2;cd(r);cd(a);cd(b);cd(c);cd(y);cd(g);cd(u);
  R ok;
}

int gui_action(const char *path){
  reset();K e=entry(path,1);if(!e){if(fer!=2)kerr("value");R 0;}
  K v=ci(EV(e)),r=0;
  if(v->t==-3){
    S dir=strdup(path);if(dir){S p=strrchr(dir,'.');*p=0;
      r=reactiveEval(v,sp(dir));free(dir);}
  }else if(v->t==7){K args=newK(0,0);if(args){r=dot(v,args);cd(args);}}
  else kerr("type");
  int ok=r && fer!=2;cd(r);cd(v);R ok;
}

/* Same timer callback as attend(), but driven by the FLTK event loop
 * on the evaluator thread instead of a background interpreter thread. */
extern I tmr_ival;
long long gui_timer_interval(void){R tmr_ival>0?tmr_ival:0;}
int gui_timer_tick(void){
  reset();K e=entry(".m.ts",1);
  if(!e)R fer!=2;
  K h=ci(EV(e)),a=_n(),z=0;
  if(h->t==6){cd(h);cd(a);R 1;}
  if(a)z=at(h,a);
  int ok=z && fer!=2;cd(z);cd(h);cd(a);R ok;
}
