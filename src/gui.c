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
#include "kx.h"

/* A thread-local desktop interface keeps worker threads and headless
 * output independent. No descriptors are redirected, and user output
 * never requires a temporary file or pipe. */
Z KONA_TLS GuiOutput outputSink=0;
Z KONA_TLS GuiPrompt inputSink=0;
Z KONA_TLS int interactive=0;
void gui_set_console(GuiOutput output,GuiPrompt prompt){
  outputSink=output;inputSink=prompt;
}
int gui_console_configured(void){R outputSink || inputSink;}
int gui_interactive(void){R interactive && inputSink;}
int gui_vprintf(const char *fmt,va_list args){
  if(!outputSink)R vprintf(fmt,args);
  C small[512];va_list copy;va_copy(copy,args);
  int n=vsnprintf(small,sizeof small,fmt,copy);va_end(copy);
  if(n<0)R n;
  if((size_t)n<sizeof small){outputSink(small,n);R n;}
  size_t len=(size_t)n>65536?65536:(size_t)n;
  S big=malloc(len+1);
  if(!big){outputSink(small,sizeof small-1);R n;}
  vsnprintf(big,len+1,fmt,args);outputSink(big,len);free(big);
  if((size_t)n>len)outputSink(" [formatted output truncated]",sizeof(" [formatted output truncated]")-1);
  R n;
}
int gui_printf(const char *fmt,...){
  va_list args;va_start(args,fmt);int n=gui_vprintf(fmt,args);va_end(args);R n;
}
long long gui_stdout_write(const char *bytes,size_t size){
  if(outputSink){outputSink(bytes,size);R (long long)size;}
  R write(1,bytes,size);
}
char *gui_input_line(int mode,int depth){
  if(!gui_interactive())R 0;
  size_t cap=65537;S line=malloc(cap);
  if(!line)R 0;
  line[0]=line[cap-1]=0;
  if(!inputSink(mode,depth,line,cap)){free(line);R 0;}
  line[cap-1]=0;R line;
}
void gui_print_result(GuiValue value){if(fam)show(value);}
/* Do not leave an error or return flag from one desktop event in the next. */
Z void reset(void){fbs=fer=fer1=fnci=0;kerr("undescribed");}
const char *gui_error(void){R strcmp(errmsg,"undescribed")?errmsg:"evaluation failed";}
void gui_init(int argc,char **argv){
  kinit();reset();
  args(argc,argv);
  if(HTTP_PORT){fprintf(stderr,"kgui: use headless k for HTTP listeners\n");exit(1);}
  if(!gui_ipc_start()){fprintf(stderr,"kgui: IPC: %s\n",gui_error());exit(1);}
  reset();
}
GuiValue gui_eval(const char *source){
  if(interactive)R 0; // never disturb a suspended evaluator
  reset();fam=1;nfam=0;fnc=lineA=lineB=0;S s=strdup(source);if(!s)R kerr("wsfull");
  I old=debugConsole;interactive=1;debugConsole=gui_interactive();
  fbs=(*s=='\\');K z=X(s);fbs=0;debugConsole=old;interactive=0;fnc=lineA=lineB=0;free(s);
  if(fer==2){cd(z);R 0;}R z;
}
/* Evaluate selected notebook text as consecutive complete console
 * units. Reuse the native completeness scanner: newlines inside
 * functions, strings and brackets must not split an expression.
 * Like the console, print each non-assignment result and stop on error.
 */
int gui_eval_notebook(const char *source){
  if(interactive)R 0;
  reset();S copy=strdup(source);if(!copy){kerr("wsfull");R 0;}
  S start=copy,end=copy;PDA p=0;I ok=1;
  while(*end){
    S next=strchr(end,'\n');if(next)next++;else next=end+strlen(end);
    I state=complete(start,next-start,&p,0);
    if(state==1 && *next){end=next;continue;}
    if(p){pdafree(p);p=0;}
    if(state){kerr(state==1?"open-in-next-line":state==2?"unmatched":state==3?"nest":"wsfull");ok=0;break;}
    S stop=next;if(stop>start && stop[-1]=='\n')--stop;
    C saved=*stop;*stop=0;
    S expr=start;while(*expr==' ' || *expr=='\t')++expr;
    if(*expr && *expr!='\n' && *expr!='/'){
      K r=gui_eval(expr);
      if(!r){ok=0;break;}
      gui_print_result(r);cd(r);
    }
    *stop=saved;start=end=next;
  }
  if(p)pdafree(p);
  free(copy);R ok;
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
/* Anonymous displays own an ordinary K-tree binding, not a GUI copy.
 * Avoid overwriting even a nil-valued existing entry. Return the absolute
 * handle so that it remains usable after a directory change. */
GuiValue gui_show_value(GuiValue value){
  Z unsigned long long serial=0;
  if(!value)R 0;
  const char *path;C name[32];
  do{
    if(serial==~0ULL)R kerr("display names");
    snprintf(name,sizeof name,"s%llu",serial++);
    path=gui_path(name);if(!path)R 0;
  }while(entry(path,0));
  K handle=Ks(sp((S)path));if(!handle)R 0;
  K *slot=denameS(d_,(S)path,1);
  if(!slot){cd(handle);R 0;}
  ReactiveWrite write;
  if(!reactiveBegin(&write,slot,0,value)){cd(handle);R 0;}
  K old=*slot;*slot=ci(value);cd(old);
  if(!reactiveEnd(&write,1)){cd(handle);R 0;}
  gui_request(path);
  R handle;
}
GuiValue gui_read(const char *path){
  reset();K e=entry(path,1);
  if(!e){if(fer!=2)kerr("value");R 0;}
  R ci(EV(e));
}
Z K attribute(K e,S name){
  if(!e)R 0;
  K a=*EAP(e);if(!a || a->t!=5)R 0;
  K x=DE(a,name);R x?EV(x):0;
}
GuiValue gui_attr(const char *path,const char *name){K a=attribute(entry(path,0),sp((S)name));R a?ci(a):0;}
Z const char *classOf(K e,I depth){
  if(!e || depth>=128)R "data";
  K c=attribute(e,sp("c"));
  if(c && c->t==4 && **kS(c))R *kS(c);
  K v=EV(e);
  if(v && v->t==5){
    DO(v->n,K child=DI(v,i);
      if(strcmp(classOf(child,depth+1),"data"))R "form";)
  }
  R "data";
}
const char *gui_class(const char *path){R classOf(entry(path,0),0);}
Z K columnAt(K v,I outer){
  if(!v)R 0;
  if(outer<0)R v;
  R v->t==0 && outer<v->n?kK(v)[outer]:0;
}
GuiValue gui_column(const char *path,long long outer){
  K v=gui_read(path),c=columnAt(v,outer);
  if(c)ci(c);else if(v)kerr("index");
  cd(v);R c;
}
GuiValue gui_retain(GuiValue v){R ci(v);}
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
/* Avoid the console printer's unbounded recursive output (and its
 * fixed-size intermediate formatting buffer) for arbitrary functions.
 * A plain brace or dispatch-only verb has a useful source representation;
 * projected, foreign and composed word functions are explicitly read-only. */
Z int functionText(K v,char *out,size_t cap){
  K code=kV(v)[CODE];
  if(kV(v)[CONJ]){copyText("[projection]",12,out,cap);R 0;}
  if(v->n==3 && code && code->t==-3){
    size_t n=code->n;
    if(cap<3 || n>cap-3 || memchr(kC(code),0,n)){
      copyText("[long function]",15,out,cap);R 0;
    }
    out[0]='{';memcpy(out+1,kC(code),n);out[n+1]='}';out[n+2]=0;R 1;
  }
  if(v->n==1 && code && code->t==-4 && code->n>1){
    size_t used=0;
    for(I i=0;i<code->n-1;i++){
      L q=(L)kW(v)[i];
      if(q<=0 || q>=DT_SIZE || !DT[q].text || !*DT[q].text)goto unsupported;
      char verb[3]={0};const char *name=DT[q].text;
      if(q<DT_SPECIAL_VERB_OFFSET){
        if(q>=DT_VERB_OFFSET && DT[q].arity){verb[0]=verbsChar((V)q);if(DT[q].arity==1)verb[1]=':';name=verb;}
      }
      size_t n=strlen(name);int colon=q>=DT_SPECIAL_VERB_OFFSET && n && name[n-1]==':' && DT[q].arity==1;
      if(n+(size_t)colon>=cap-used)goto unsupported;
      memcpy(out+used,name,n);used+=n;if(colon)out[used++]=':';
    }
    out[used]=0;R 1;
  }
unsupported:
  copyText("[function]",10,out,cap);R 0;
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
    case 7:R functionText(v,out,cap);
    default:R copyText("[list]",6,out,cap) && 0;
  }
}
int gui_number(GuiValue v,long long i,double *out){
  if(!v || !out || i<0 || i>=v->n)R 0;
  /* A general list can hold mixed numeric atoms and missing items.
   * Do not allocate an item or recursively descend into nested arrays. */
  if(!v->t){v=kK(v)[i];i=0;if(!v || (v->t!=1 && v->t!=2))R 0;}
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
/* A native dot path and matching _i are built from the same indices.
 * A two-dimensional general-list cell is never written through its
 * borrowed child pointer. */
Z K indexArgAt(I outer,I middle,I index){
  if(middle<0 && outer<0)R index<0?newK(0,0):Ki(index);
  if(middle<0 && index<0)R Ki(outer);
  I n=middle<0||index<0?2:3;
  K b=newK(-1,n);
  if(b){kI(b)[0]=outer;kI(b)[1]=middle<0?index:middle;if(n==3)kI(b)[2]=index;}
  R b;
}
Z K indexArg(I outer,I index){R indexArgAt(outer,-1,index);}
Z K cellAt(K column,I index){
  if(!column)R 0;
  if(index<0)R ci(column);
  if(column->t>0 || index>=column->n)R 0;
  R itemAtIndex(column,index);
}
Z K callback(K fn,K arg,K a,K b,int niladic){
  if(!fn || fn->t!=7)R kerr("callback type");
  I n=valence(&fn);
  if(n!=1 && !(niladic && n==0))R kerr("callback valence");
  K args=newK(0,n);if(!args)R 0;
  if(n)kK(args)[0]=ci(arg);
  K oa=KONA_GSET,ob=KONA_IDX;
  KONA_GSET=ci(a);KONA_IDX=ci(b);
  K r=dot(fn,args);cd(args);
  cd(KONA_GSET);cd(KONA_IDX);KONA_GSET=oa;KONA_IDX=ob;
  R r;
}
/* Integer atoms can apply to the entire object; indexed lists can
 * optionally hold per-column scalar attributes for a nested table. */
Z K indexedAttrAt(K ed,I outer,I middle,I index){
  K a=ci(ed);
  I at[]={outer,middle,index};
  DO(3,if(!a)break;if(at[i]>=0 && a->t<=0){
    K next=at[i]<a->n?itemAtIndex(a,at[i]):0;cd(a);a=next;})
  R a;
}
Z K indexedAttr(K ed,I outer,I index){R indexedAttrAt(ed,outer,-1,index);}
Z K styleValue(const char *path,I outer,I middle,I index,K column,const char *name){
  K f=gui_attr(path,name);
  if(!f || f->t==6){cd(f);R 0;}
  K result=0;
  if(f->t==7){
    K a=Ks(sp((S)path)),b=indexArgAt(outer,middle,index),item=cellAt(column,index);
    if(a && b && item)result=callback(f,item,a,b,1);
    cd(a);cd(b);cd(item);
  }else result=indexedAttrAt(f,outer,middle,index);
  cd(f);R result;
}
int gui_format_at(const char *path,long long outer,long long middle,long long index,GuiValue column,char *out,size_t cap){
  reset();
  K f=gui_attr(path,"f");int custom=f && f->t!=6;cd(f);
  if(!custom)R gui_text(column,index,out,cap);
  K r=styleValue(path,outer,middle,index,column,"f");int ok=0;
  if(r && ABS(r->t)==3 && fer!=2)ok=copyText(kC(r),r->n,out,cap);
  else {if(fer!=2)kerr("format type");copyText("[format error]",14,out,cap);}
  cd(r);R ok;
}
int gui_format(const char *path,long long outer,long long index,GuiValue column,char *out,size_t cap){
  R gui_format_at(path,outer,-1,index,column,out,cap);
}
/* Axis labels are evaluated only for prepared ticks, not during paint.
 * A missing or invalid formatter falls back to the frontend's numeric label. */
int gui_axis_format(const char *path,const char *name,double tick,char *out,size_t cap){
  reset();
  if(strcmp(name,"xf") && strcmp(name,"yf"))R 0;
  K f=gui_attr(path,name),a=Ks(sp((S)path)),b=newK(0,0),v=Kf(tick),r=0;
  if(f && f->t==7 && a && b && v)r=callback(f,v,a,b,1);
  int ok=r && ABS(r->t)==3 && fer!=2 && copyText(kC(r),r->n,out,cap);
  cd(r);cd(f);cd(a);cd(b);cd(v);R ok;
}
int gui_color_at(const char *path,long long outer,long long middle,long long index,GuiValue column,const char *name,unsigned *rgb){
  reset();K r=styleValue(path,outer,middle,index,column,name);
  if(!r || r->t!=1 || fer==2){cd(r);R 0;}
  I c=*kI(r)%1000000;cd(r);if(c<0)c+=1000000;
  *rgb=(unsigned)((c/10000*255/99)<<16)| (unsigned)((c/100%100*255/99)<<8) | (unsigned)(c%100*255/99);
  R 1;
}
int gui_color(const char *path,long long outer,long long index,GuiValue column,const char *name,unsigned *rgb){
  R gui_color_at(path,outer,-1,index,column,name,rgb);
}
Z int editable(const char *path,I outer,I index,K column,K a,K b){
  K f=gui_attr(path,"e");
  if(!f || f->t==6){cd(f);R 1;}
  K item=0,r=0;
  if(f->t==7){
    item=cellAt(column,index);if(item)r=callback(f,item,a,b,1);
  }else r=indexedAttr(f,outer,index);
  int ok=r && r->t==1 && *kI(r) && fer!=2;
  cd(f);cd(item);cd(r);
  if(!ok && fer!=2)kerr("readonly");
  R ok;
}
/* Static inspection does not run function-valued editability. */
int gui_static_editable(const char *path,long long outer,long long index){
  K a=gui_attr(path,"e"),item=0;
  int ok=!a || a->t==6 || a->t==7;
  if(!ok){item=indexedAttr(a,outer,index);ok=item && item->t==1 && *kI(item);}
  cd(item);cd(a);R ok;
}
int gui_edit_cell(const char *path,long long outer,long long index,const char *text){
  reset();
  K e=entry(path,1);if(!e){if(fer!=2)kerr("value");R 0;}
  K v=columnAt(EV(e),outer),old=cellAt(v,index);
  if(!old){kerr("index");R 0;}cd(old);
  K a=Ks(sp((S)path)),b=indexArg(outer,index),y=0,c=0,r=0,g=0,u=0;
  if(!a || !b || !editable(path,outer,index,v,a,b))goto done;
  /* Editability and validation may run K code. Re-resolve the binding
   * after either callback, never use a borrowed value across it. */
  e=entry(path,1);
  if(!e){if(fer!=2)kerr("value");goto done;}
  v=columnAt(EV(e),outer);old=cellAt(v,index);
  if(!old){kerr("index");goto done;}
  g=gui_attr(path,"g");
  if(g && g->t!=6){
    K str=newK(-3,strlen(text));
    if(str){memcpy(kC(str),text,str->n);y=callback(g,str,a,b,0);}
    cd(str);cd(old);
    if(!y || fer==2)goto done;
    e=entry(path,1);
    if(!e){if(fer!=2)kerr("value");goto done;}
    v=columnAt(EV(e),outer);old=cellAt(v,index);
    if(!old){kerr("index");goto done;}cd(old);
  }else if(old->t==7){
    char oldtext[4096];int supported=functionText(old,oldtext,sizeof oldtext);
    if(!supported){cd(old);kerr("readonly function");goto done;}
    if(!strcmp(oldtext,text))y=ci(old); // preserve an untouched closure
    else{
      K source=newK(-3,strlen(text));S dir=strdup(path);
      if(source && dir){
        memcpy(kC(source),text,source->n);S p=strrchr(dir,'.');*p=0;
        y=reactiveEval(source,sp(dir));
      }else kerr("wsfull");
      cd(source);free(dir);
    }
    if(!y || fer==2){cd(old);goto done;}
    if(y->t!=7){cd(old);kerr("function type");goto done;}
    e=entry(path,1);v=e?columnAt(EV(e),outer):0;
    K current=cellAt(v,index);int unchanged=current==old;
    cd(current);cd(old);
    if(!unchanged){kerr("cell changed");goto done;}
  }else{y=textValue(old,text);cd(old);if(!y)goto done;}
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
/* Clipboard edits are ordinary amendments, not a transaction. Preflight
 * static flags and plain conversions, never execute user callbacks twice.
 * Recheck destination values before each amendment. */
Z int sameCell(K a,K b){
  if(!a || !b || a->t!=b->t || a->n!=b->n)R 0;
  SW(a->t){
    CS(1,R *kI(a)==*kI(b))
    CS(2,R !memcmp(kF(a),kF(b),sizeof(F)))
    CS(4,R *kS(a)==*kS(b))
    CS(3,case -3:R !memcmp(kC(a),kC(b),a->n))
    CS(6,R 1)
  }
  R 0;
}
Z K pasteCell(const GuiEdit *edit){
  K e=entry(edit->path,1);
  if(!e){if(fer!=2)kerr("value");R 0;}
  K item=cellAt(columnAt(EV(e),edit->outer),edit->index);
  if(!item){kerr("index");R 0;}
  if(item->t!=1 && item->t!=2 && item->t!=3 && item->t!=4 && item->t!=-3 && item->t!=6){
    cd(item);R kerr("type");
  }
  R item;
}
int gui_paste_cells(const GuiEdit *edits,size_t count,size_t *completed){
  reset();*completed=0;
  if(!count || count>4096){kerr("paste limit");R 0;}
  K *old=calloc(count,sizeof(K));if(!old){kerr("wsfull");R 0;}
  int ok=0;
  for(size_t i=0;i<count;i++){
    const GuiEdit *edit=edits+i;
    if(!(old[i]=pasteCell(edit)))goto done;
    if(!gui_static_editable(edit->path,edit->outer,edit->index)){kerr("readonly");goto done;}
    K g=gui_attr(edit->path,"g");
    if(!g || g->t==6){
      cd(g);K v=textValue(old[i],edit->text);
      if(!v || fer==2){cd(v);goto done;}
      cd(v);
    }else{
      int valid=g->t==7;cd(g);
      if(!valid){kerr("callback type");goto done;}
    }
  }
  for(size_t i=0;i<count;i++){
    const GuiEdit *edit=edits+i;
    K current=pasteCell(edit);
    int unchanged=sameCell(old[i],current);
    cd(current);cd(old[i]);old[i]=0;
    if(!unchanged){kerr("paste cell changed");goto done;}
    if(!gui_edit_cell(edit->path,edit->outer,edit->index,edit->text))goto done;
    ++*completed;
  }
  ok=1;
done:
  for(size_t i=0;i<count;i++)cd(old[i]);
  free(old);R ok;
}

int gui_edit(const char *path,long long index,const char *text){R gui_edit_cell(path,-1,index,text);}
int gui_click_at(const char *path,long long outer,long long middle,long long index,const char *event){
  reset();K source=gui_attr(path,event);
  if(!source || source->t==6){cd(source);R 1;}
  if(source->t!=-3){cd(source);kerr("event type");R 0;}
  K a=Ks(sp((S)path)),b=indexArgAt(outer,middle,index),r=0;
  S dir=strdup(path);
  if(a && b && dir){
    S p=strrchr(dir,'.');*p=0;
    K oa=KONA_GSET,ob=KONA_IDX;
    KONA_GSET=ci(a);KONA_IDX=ci(b);
    r=reactiveEval(source,sp(dir));
    cd(KONA_GSET);cd(KONA_IDX);KONA_GSET=oa;KONA_IDX=ob;
  }
  free(dir);int ok=r && fer!=2;cd(source);cd(a);cd(b);cd(r);R ok;
}

int gui_click(const char *path,long long outer,long long index,const char *event){
  R gui_click_at(path,outer,-1,index,event);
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
