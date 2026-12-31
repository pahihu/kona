/* console input, main loop */

#include "incs.h"
#include "getline.h"
#include <signal.h>
#include "k.h"
#include "kr.h"
#include "kc.h"
#include "km.h"
#include "kx.h"
#include "kn.h"
#include "ks.h"
#ifdef KONA_GUI
#include "gui.h"
#endif

#if defined(__OpenBSD__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__ANDROID__)
#include <sys/socket.h>
#include <netinet/in.h>
#endif

#ifndef WIN32
#include <netinet/tcp.h>
#include <pthread.h>
#ifndef	__FreeBSD__
#ifndef PTHREAD_MUTEX_RECURSIVE
#define PTHREAD_MUTEX_RECURSIVE PTHREAD_MUTEX_RECURSIVE_NP
#endif
#endif
#else
extern void win_usleep(unsigned int); //buggy TDMGCC64 usleep()
#include <sys/types.h>
#include <pthread.h>
;    // Need semicolon, probably missing from <pthread.h>.
#endif

#undef KONA_GSET
#undef KONA_IDX
K KONA_GSET=0,KONA_IDX=0;
#define KONA_GSET (*konaGsetSlot())
#define KONA_IDX (*konaIdxSlot())
I KONA_APL_DYAD=0;
I KONA_DEBUG=0;
I KONA_QUIET=0;

Z I randomBits();
I oerr(){if(signalError)R O("%s\n",errmsg);R O("%s %s\n",errmsg,"error");}

volatile sig_atomic_t interrupted=0;
I scrLim=0;           //script load limit
I fCheck=0;
I fCmplt=0;
KONA_TLS I fbr=0;              //brace flag
KONA_TLS I fbs=0;              //backslash flag

I prompt(I n){DO(n,O(">")) O("  ");fflush(stdout);R 0;}

I wds(K* a,FILE*f){R wds_(a,f,0);}
I wds_(K*a,FILE*f,I l) {
  S s=0,t=0;  I b=0,c=0,m=0,n=0,v=0;  K z=0; PDA p=0;
  I o=isatty(STDIN)&&f==stdin;
  if(-1==(c=getline_(&s,&n,f)))GC;
  appender(&t,&m,s,n);
  while(1==(v=complete(t,m,&p,0))) {
    b=parsedepth(p);
    if(o)prompt(b+l);
    if(-1==(c=getline_(&s,&n,f)))GC;
    appender(&t,&m,s,n); }
  SW(v){CS(2,show(kerr("unmatched"));GC) CS(3,show(kerr("nest")); GC)}
  z=newK(-3,m-1);
  strncpy(kC(z),t,m-1);
 cleanup:
  free(s);
  free(t);
  if(p)pdafree(p);
  if((v||c==-1)&&z){cd(z); *a=0;}
  else *a=z;
  R v?-v:c; }    // -1 EOF, -2 unmatched, -3 nest

K KONA_ARGS; //saved values from argv[1:]

Z void multihomeini(S*x)
{
  Z S hif;Z I nhif;
  Z C port[64+1];
  S s=*x;if(!s)R;
  S p=strchr(s,':');
  if(p){
    if(strlen(p+1)>=sizeof(port)){O("invalid port\n");exit(1);}
    strcpy(port,p+1);
    hif=s; nhif=p-s;
  }else{
    if(strlen(s)>=sizeof(port)){O("invalid port\n");exit(1);}
    strcpy(port,s);
    hif="localhost";
    nhif=9;
  }
  HOST_IFACE=spn(hif,nhif);*x=port;
  S end;long n=strtol(port,&end,10);
  if(!*port || *end || n<1 || n>65535){O("invalid port\n");exit(1);}
  *kI(KONA_PORT)=n;
  K h=Ks(HOST_IFACE);
  K client=_host(h);cd(h);
  if(client){cd(KONA_CLIENT);KONA_CLIENT=client;}
}

I args(int n,S*v) {
  K a,k; I c,len,lastn; U(KONA_ARGS=newK(0, n))
  lastn=n;
  DO(n, len=strlen(v[i]);
        if(!(a=newK(-3, len))){cd(KONA_ARGS);R 0;}
        strncpy(kC(a),v[i],len);
        if(i&&!strcmp(v[i],"--"))lastn=i;
        kK(KONA_ARGS)[i]=a)
  while(-1!=(c=getopt(lastn,v,":2gqh:i:e:x:s:")))SW(c) {
    CS('2',  KONA_APL_DYAD=1;)
    CS('g',  KONA_DEBUG=1;)
    CS('h',  if(IPC_PORT)O("-i accepted, cannot also have -h\n"); else HTTP_PORT=optarg;)
    CS('i',  if(HTTP_PORT)O("-h accepted, cannot also have -i\n"); else {IPC_PORT=optarg;*kI(KONA_PORT)=atol(IPC_PORT);})
    CS('e',  k=X(optarg); cd(k); exit(0) )
    CS('s', if(!parallelSet(optarg)){fprintf(stderr,"%s: invalid subtask count (-s)\n",optarg);exit(1);})
    CS('q',  KONA_QUIET=1;)
    CS('x',  k=X(optarg); printAtDepth(0,k,0,0,0,0); O("\n"); cd(k); exit(0) )
    CS(':', if(optopt=='s'){fprintf(stderr,"-s requires a subtask count\n");exit(1);} )
    CS('?',  O("%c\nabort",optopt); exit(0)) }
  multihomeini(IPC_PORT?&IPC_PORT:&HTTP_PORT);
  S h=getenv("KINIT");if(h){K r=load(h);if(!r){oerr();exit(1);}cd(r);}
  while(optind < lastn){K r=load(v[optind++]);if(!r){oerr();exit(1);}cd(r);}
  R 0; }

K KFIXED;

pthread_mutex_t execute_mutex;

C khome[PATH_MAX+1];
Z void khinit()
{
  I n;S h;
  khome[0]=0;
  if((h=getenv("KHOME"))){
    n=strlen(h);if(n+1>PATH_MAX)R;//doesn't fit
    strcpy(khome,h);strcpy(khome+n,"/");
  }else if((h=getenv("HOME"))){
    n=strlen(h);if(n+3>PATH_MAX)R;
    strcpy(khome,h);strcpy(khome+n,"/k/");
  }
}

I kinit() {       //oom (return bad)
  atexit(finally);

  #ifndef WIN32
  PG = sysconf(_SC_PAGE_SIZE);
  #else
  _fmode = O_BINARY;
  SYSTEM_INFO si; GetSystemInfo(&si); PG = si.dwPageSize;
  #endif

  if(PG&(PG-1)){er(Pagesize not power of 2); exit(1);}
  lszNode=lsz(sizeof(Node));lszPDA=lsz(sizeof(PDA));

  ninit();
  KONA_IR=getenv("KONA_NO_IR")==NULL;

  pthread_mutexattr_t mta;
  pthread_mutexattr_init(&mta);
  pthread_mutexattr_settype(&mta, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(&execute_mutex, &mta);
  pthread_mutexattr_destroy(&mta);

  DT_SIZE                 = DT_OFFSET(TABLE_END);
  DT_END_OFFSET           = DT_OFFSET(end);
  DT_ADVERB_OFFSET        = DT_OFFSET(over);
  DT_VERB_OFFSET          = DT_OFFSET(flip);
  DT_SPECIAL_VERB_OFFSET  = DT_OFFSET(_0m);

  offsetOver      = DT_OFFSET(over);
  offsetScan      = DT_OFFSET(scan);
  offsetEach      = DT_OFFSET(each);
  offsetEachright = DT_OFFSET(eachright);
  offsetEachleft  = DT_OFFSET(eachleft);
  offsetEachpair  = DT_OFFSET(eachpair);

  //could probably delete these variables and create func if(x<DT_SIZE) && DT[x].func == what
  offsetWhat  = (V)DT_OFFSET(what); //equiv: DT_VERB_OFFSET+1+2*charpos(vc,'?');
  offsetAt    = (V)DT_OFFSET(at);
  offsetDot   = (V)DT_OFFSET(dot);
  offsetColon = (V)DT_OFFSET(colon_dyadic);
  offsetJoin  = (V)DT_OFFSET(join);
  offsetSSR   = (V)DT_OFFSET(_ssr);
  offset3m    = (V)DT_OFFSET(_3m);

  kerr("undescribed");
  SYMBOLS=newN(); //Initialize intern pool
  seedPRNG(-271828/*randomBits()*/);
  NIL=Kn();
  KFIXED=newK(0,0); kap(&KFIXED,&NIL);cd(NIL);
  d_ = sp(".k"); LS=sp(""); DO(3,IFP[i]=sp(IFS[i]))

  #ifdef DEBUG
  test();
  #endif

  KTREE=Kd();//Initalize. Alt, KTREE=_(.,(`k;));
  K x=newEntry(sp("k"));
  kap(&KTREE,&x); cd(x);
  x=newE(sp("t"),_dot_t());
  kap(&KTREE,&x); cd(x);
  KONA_WHO=newK(1,1);*kI(KONA_WHO)=0;
  KONA_PORT=newK(1,1);*kI(KONA_PORT)=0;
  KONA_GSET=_n();
  KONA_IDX=_n();
  K host=_h();KONA_CLIENT=host?_host(host):0;cd(host);
  if(!KONA_CLIENT){KONA_CLIENT=Ki(0);kerr("undescribed");fer=0;}
  khinit();
  R 0; }

Z I randomBits(){
  I s;I f=open("/dev/urandom",0);
  I r=read(f,&s,sizeof(s)); if(!r)show(kerr("read"));
  r=close(f); if(r)show(kerr("file")); R s; }

void seedPRNG(I s){SEED=s?s:randomBits(); init_genrand64(SEED);}

Z I nodeCount_(N n) {
  I l=0, r=0;
  if(n->k){ if(strlen((S)n->k)) O("%s ",(S)n->k); else O("(nil) "); }
  if(n->c[0]) l += nodeCount_(n->c[0]);
  if(n->c[1]) r += nodeCount_(n->c[1]);
  R 1+l+r; }
Z I nodeCount(N n) { R nodeCount_(n)-1; }

S recur(S s) {
  I sl=strlen(s); I f=0,i,j,k,p,q,t,c=1;
  for(i=1;i<sl-1;i++){if(s[i]==':' && s[i+1]=='{' && (isalnum(s[i-1]) || s[i-1]==' '))
    {f=1; break;} } //find begin :{ which is i
  if(!f) R NULL;
  for(j=i-1;j>=0;j--){ if(!isalnum(s[j])) break; } //find begin-name, which is j+1
  if(isdigit(s[j+1])) R NULL;
  for(k=i+2;k<sl;k++){ if(s[k]=='{')c++; if(s[k]=='}')c--; if(!c)break; } //find end-} which is k
  I n=1+(i-1)-(j+1); char nm[n+1]; strncpy(nm, s+i-n, n); nm[n]='\0'; //n is strlen(nm)
  I m=k-i-2; char st[m+1]; strncpy(st, s+i+2, m); st[m]='\0'; //m:strlen(st), st:string within outer braces
  f=0; for(p=0;p<strlen(st);p++)if(st[p]=='{'){f=1; break;}  //check for inner braces
  if(f){for(q=strlen(st)-1;q>0;q--)if(st[q]=='}')break; for(t=p+1;t<q;t++)st[t]=' ';}  //blank out inner brace
  S rem=strstr(st,nm);  //remainder of st beginning with nm (if it exists)
  if(rem && ('['==*(rem+strlen(nm)) ||' '==*(rem+strlen(nm)))) {
    I offset=rem-st; C prior=*(s+i+2+offset-1); S res;  //prior is character before rem in s
    if('_'!=prior && !isalnum(prior) && '"'!=prior) {
      res=alloc(1+sl+(2-n)); I ii,beg=k-strlen(rem);
      for(ii=0;ii<beg;ii++){res[ii]=s[ii];}
      res[beg]='_'; res[beg+1]='f';
      for(ii=n;ii<strlen(rem);ii++){res[beg+ii+2-n]=rem[ii];}
      for(ii=k;ii<sl+1;ii++){res[ii+2-n]=s[ii];}
      R res;}
    else R NULL; }
  else R NULL; }

Z void trim(S s){    //remove leading blanks
  I i,j;
  for(i=0;i<strlen(s);++i) { if(s[i]!=' ') break; }
  if(i){ for(j=0;j<1+strlen(s);++j) {s[j]=s[j+i];} } }

/*
Z void trim(S s) {
  // initial version of trim: also removed duplicate blanks (caused problems with quoted strings)
  // it was an attempt to avoid segfaults in corner cases when manipulating input line with recur()
  I b=0,c=0,d=0,f=0;
  for(f=0;f<1+strlen(s);f++){if(s[f]!=' ') break;}
  for(d=f;d<1+strlen(s);d++){
    if(s[d]!=' '){s[c]=s[d]; c++; b=0;}
    else if(!b) {s[c]=s[d]; c++; b=1;}
    if(c>2 && (s[c-1]==':' || s[c-1]=='{') && s[c-2]==' ' && s[c-3]!='/'){s[c-2]=s[c-1]; c--;} } }
*/

I check() {      //in suspended execution mode: allows checking of state at time of error
  I ofCheck=fCheck;
  kerr("undescribed"); prompt(++fCheck); S a=0;  I n=0;  PDA q=0;
  for(;;) {
    line(stdin, &a, &n, &q);
    if(fCheck==ofCheck)GC; }
  O("\n");
cleanup:
  fCheck=ofCheck;
  R 0; }

Z I fln=0;
I lines(FILE*f) {
  S a=0;I n=0;PDA p=0; fln=1; while(-1!=line(f,&a,&n,&p)){fln=0;} R 0;}
    //You could put lines(stdin) in main() to have not-multiplexed command-line-only input

/* Step waits only for an empty line or abort. Do not evaluate debugger
 * input in the active parser/activation context. */
Z I debugRead(S *s,I *n,int mode,int depth){
#ifdef KONA_GUI
  if(gui_console_configured()){
    free(*s);*s=gui_input_line(mode,depth);
    if(!*s){*n=0;R -1;}*n=strlen(*s);R *n;
  }
#else
  (void)mode;(void)depth;
#endif
  R getline_(s,n,stdin);
}
I debugStepWait(void){
  S s=0;I n=0,c;
  for(;;){
    O("step [Return/\\ abort] ");fflush(stdout);
    c=debugRead(&s,&n,0,0);
    if(c<0 || (s[0]=='\\' && (s[1]=='\n'||s[1]=='\r'||!s[1]))){free(s);R 0;}
    if(s[0]=='\n'||s[0]=='\r'||!s[0]){free(s);R 1;}
  }
}
/* The suspended C activation remains live while prompt expressions run
 * in a separate evaluator context.  No nested lineImpl resets its state. */
// Keep monitor depth separate from the old parser-error check() counter.
// Each level owns its input buffer and returns only to its own evaluator.
Z KONA_TLS I debugMonitorDepth=0,debugMonitorBase=0;
#define DEBUG_MONITOR_MAX 16
#ifdef KONA_GUI
int gui_debugging(void){R debugMonitorDepth!=0;}
#endif
Z K debugMonitorBody(K stop,S label){
  S s=0;I n=0,c;
  if(!stop){oerr();debugLocation(label);}
  for(;;){
    prompt(debugMonitorBase+debugMonitorDepth);
    c=debugRead(&s,&n,1,(int)debugMonitorDepth);
    if(c<0){free(s);R debugCancel(stop?"stop abort":"abort");}
    while(c>0 && (s[c-1]=='\n'||s[c-1]=='\r'))s[--c]=0;
    S t=s;while(isspace((UC)*t))t++;
    if(*t=='\\' && !t[1]){free(s);R debugCancel(stop?"stop abort":"abort");}
    if(*t==':'){
      t++;while(isspace((UC)*t))t++;
      if(!*t){if(stop){free(s);R ci(stop);}O("resume with : expression\n");continue;}
      K z=debugEval(t,0);
      if(z){free(s);kerr("undescribed");fer=fer1=0;R z;}
      continue;
    }
    if(*t=='\''){
      t++;while(isspace((UC)*t))t++;
      C message[256]="";
      if(*t){
        K z=debugEval(t,0);if(!z)continue;
        if(z->t==4)snprintf(message,sizeof(message),"%s",*kS(z));
        else if(z->t==-3)snprintf(message,sizeof(message),"%s",kC(z));
        else if(z->t==3){message[0]=*kC(z);message[1]=0;}
        else{cd(z);O("type error\n");continue;}
        cd(z);
      }
      free(s);
      if(debugHasCaller())R ksignal(message);
      O("%s\n",message);R debugCancel("abort");
    }
    if(*t){K z=debugEval(t,1);cd(z);}
  }
}
Z K debugMonitor(K stop,S label){
  // A bounded number of genuine C continuations, rather than an unbounded
  // recursion through interactive inspection on the console stack.
  if(debugMonitorDepth>=DEBUG_MONITOR_MAX)R debugCancel("debug suspension limit");
  if(!debugMonitorDepth)debugMonitorBase=fCheck;
  debugMonitorDepth++;
  K z=debugMonitorBody(stop,label);
  debugMonitorDepth--;
  R z;
}
K debugStopWait(K value){R debugMonitor(value,0);}
K debugErrorWait(S label){R debugMonitor(0,label);}
Z I lineImpl(FILE*f, S*a, I*n, PDA*p,K record,I step) {  //just starting or just executed: *a=*n=*p=0,  intermediate is non-zero
  S s=0; I b=0,c=0,m=0; K k; F d;

  //kluge:  isatty() fails using mingw-10.0 with msys2
  #ifndef __MINGW32__
    //I o = isatty(STDIN) && f==stdin; //display results to stdout?
    I o = isatty(STDIN); //display results to stdout?
  #else
    I o = 1;
  #endif

  if(record){K source=kK(record)[0];c=source->n;*a=malloc(c+1);if(!*a)R -1;memcpy(*a,kC(source),c);(*a)[c]=0;*n=c;}
  else c=getline_(&s,&m,f);
  // Do not block timer callbacks while waiting for input, but keep the
  // parser, evaluation, result display and release inside one gate.
  // A timer callback can itself launch parallel workers.
  if(pthread_mutex_lock(&execute_mutex)){
    perror("Lock mutex in line()"); abort();}
  fbr=fer=0;fam=1;nfam=0;
  if(c==-1)GC;
  if(step){
    S source=record?*a:s;
    O("%s%s",source,source[0]&&source[strlen(source)-1]=='\n'?"":"\n");
    if(!debugStepWait()){c=-1;fCmplt=0;GC;}
  }
  if(!record){
  if(fln&&(s[0]=='#' && s[1]=='!')) GC;
  if(fCheck && s[0]=='\'' && s[1]=='\n'){
    fCheck--;free(s);pthread_mutex_unlock(&execute_mutex);R 0;
  }
  if(s[0]=='\\' && s[1]=='\n') {
    if(!fCheck&&fLoad) { c=-1; GC; }   //escape file load
    if(fCheck) { fCheck--;free(s);pthread_mutex_unlock(&execute_mutex);R 0; }   //escape suspended execution with single backslash
    if(*a) GC; }                    //escape continue with single backslash
  appender(a,n,s,c);         //"strcat"(a,s)
  I v=complete(*a,*n,p,0);   //will allocate if p is null
  b=parsedepth(*p);
  if(v==3) { show(kerr("nest")); GC; }
  if(v==2) { show(kerr("unmatched")); b=0; GC; }
  if(v==1) { fCmplt=1; goto done; }         //generally incomplete
  if(v==0) fCmplt=0;
  if(n && '\n'==(*a)[*n-1]) (*a)[--*n]=0;   //chop for getline

  trim(*a); //remove leading blanks
  S newA=recur(*a); if(newA){ free(*a); *a=newA; }  //check & fix 'Named Recursion' (issue #288)
  *n=strlen(*a); //strlen might have been changed in 'trim' or in 'recur'
  }else fCmplt=0;
  if((*a)[0]=='\\')fbs=1; else fbs=0;

  I oldConsole=debugConsole;debugConsole=o;
#ifdef KONA_GUI
  if(gui_console_configured()){debugConsole=gui_interactive();o=debugConsole;}
#endif
  RTIME(d,k=record?krExecuteEntry(record,*a):exTop(*a,*n))
  debugConsole=oldConsole;

  #ifdef DEBUG
    if(o&&k)O("Elapsed: %.7f\n",d);
  #endif

  if(o && fam)show(k);
  cd(k);
 cleanup:
  if(fCheck && !record && (!s || !*s || s[strlen(s)-1]<0)) exit(0);
  S ptr=0;
  if(!signalError && !strcmp(errmsg,"value"));
  else if((signalError || strcmp(errmsg,"undescribed")) && fer!=-1) { oerr(); I ctl=0;
    if(fCheck && signalError && *a && (*a)[0]=='\'')fCheck--;
    else if(fError && !debugCancelled){
      if(2==fError)exit(1);
      if(lineA){
        if(fnc){ I cnt=0,i;
          if(strlen(fnc)==1)for(i=0;i<strlen(lineA);i++) { if(lineA[i]==*fnc) cnt++; }
          else for(i=0;i<strlen(lineA)-1;i++) {if(lineA[i]==fnc[0]) if(lineA[i+1]==fnc[1]) {ptr=&lineA[i]; cnt++;}}
          if(cnt==1) { ctl=1; O("%s\n",lineA); if(!ptr)ptr=strchr(lineA,*fnc); DO(ptr-lineA,O(" ")) O("^\n"); }
          if(cnt>1 && fnci && fnci<127) { I num=0;
            for(i=0;i<fnci;i++) { if(fncp[i]==fncp[fnci-1])num++; }
            O("%s\n",lineA); O("at execution instance %lld of \"%s\"\n",num,fnc); }}}
      if(lineB && !ctl && strcmp(lineA,lineB)) {
        if(fnc) { I cnt=0,i; O("%s\n",lineB);
          for(i=0;i<strlen(lineB);i++) { if(lineB[i]==*fnc) cnt++; }
          if(cnt==1) { S ptr=strchr(lineB,*fnc); DO(ptr-lineB,O(" ")) O("^\n"); }
          if(cnt>1 && fnci && fnci<127) { I num=0;
            for(i=0;i<fnci;i++) { if(fncp[i]==fncp[fnci-1])num++; }
            O("at execution instance %lld of %s\n",num,fnc); }}}
      if(lineA || lineB)
#ifdef KONA_GUI
        {if(!gui_console_configured())check();}
#else
        check();
#endif
      if(!lineA && !lineB) O("%s\n",*a); }}
  if(*p)pdafree(*p);
  *p=0;
  free(*a);*a=0;*n=0;
  free(s);s=0;
 done:
  if(fWksp) { O("used now : %lld (%lld %lld)\n",(I)mUsed,(I)mAlloc,(I)mMap);
              O("max used : %lld\n",(I)mMax);
              O("symbols  : "); I cnt=nodeCount(SYMBOLS); O("\n");
              O("count    : %lld\n",cnt); fWksp=0; }
  if(o && !fLoad)prompt(b+fCheck);
  kerr("undescribed"); fll=fer=fer1=fnci=fom=0; fnc=lineA=lineB=0; if(cls){cd(cls);cls=0;}
  if(pthread_mutex_unlock(&execute_mutex)){
    perror("Unlock mutex in line()"); abort();}
  R c; }

I line(FILE*f,S*a,I*n,PDA*p){R lineImpl(f,a,n,p,0,0);}
I krLines(K records){
  S a=0;I n=0;PDA p=0;
  DO(records->n,if(lineImpl(0,&a,&n,&p,kK(records)[i],0)<0)R -1)
  R 0;
}

I stepLines(FILE*f){
  S a=0;I n=0;PDA p=0;fln=1;
  while(lineImpl(f,&a,&n,&p,0,1)>=0)fln=0;
  fln=0;R 0;
}
I krStepLines(K records){
  S a=0;I n=0;PDA p=0;
  DO(records->n,if(lineImpl(0,&a,&n,&p,kK(records)[i],1)<0)break;)
  R 0;
}

I tmr_ival=0;
V timer_thread(V arg)
{
  for(;;){
    if(tmr_ival){
      if(pthread_mutex_lock(&execute_mutex)){
        perror("Lock mutex in timer_thread()"); abort();}
      K a=_n(),h=*denameS(".",".m.ts",0),z=0;
      if(6!=h->t)z=at(h,a);
      cd(z);cd(a);
      if(pthread_mutex_unlock(&execute_mutex)){
        perror("Unlock mutex in timer_thread()"); abort();}

    }
#ifdef WIN32
    win_usleep(tmr_ival?1000*tmr_ival:10000);
#else
    usleep(tmr_ival?1000*tmr_ival:10000);
#endif
  }
  R 0;
}

#ifndef WIN32

Z void handle_SIGINT(int sig) { interrupted = 1; }

fd_set master; //select framework after beej's public domain c
I attend() {  //K3.2 uses fcntl somewhere
  fer=0;
  S a=0;I n=0; PDA q=0; //command-line processing variables

  fd_set read_fds;
  int fdmax=STDIN;
  int listener=0;
  int newfd; //newly accepted socket descriptor
  struct sockaddr_storage remoteaddr; // client address
  socklen_t addrlen;

  int nbytes;
  //char remoteIP[INET6_ADDRSTRLEN];
  int yes=1;  // for setsockopt() SO_REUSEADDR, below
  int i, rv;
  struct addrinfo hints, *ai, *p;
  FD_ZERO(&master); // clear the master and temp sets
  FD_ZERO(&read_fds);

  // set up SIGINT handler, so C-c can break infinite loops cleanly
  struct sigaction sa;
  sa.sa_handler = handle_SIGINT;
  sa.sa_flags = SA_RESTART;
  sigemptyset(&sa.sa_mask);
  I res=sigaction(SIGINT, &sa, NULL); if(res){show(kerr("sigaction")); R -1;}

  // get us a socket and bind it
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = AI_PASSIVE;

  FD_SET(STDIN, &master);

  //TODO: do we need SO_KEEPALIVE or SO_LINGER

  if(IPC_PORT || HTTP_PORT) {
    if((rv=getaddrinfo(HOST_IFACE, IPC_PORT?IPC_PORT:HTTP_PORT, &hints, &ai))) {fprintf(stderr, "server: %s\n", gai_strerror(rv)); exit(1);}
    for(p = ai; p != NULL; p = p->ai_next) {
      listener = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
      if (listener < 0) continue;
      // lose the "address already in use" error message

      if(listener>=FD_SETSIZE){close(listener);continue;}
      setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof(yes));
      if (bind(listener, p->ai_addr, p->ai_addrlen) < 0){
        if(close(listener))show(kerr("file"));
        continue; }
      break; }
    //K3.2 k aborts/exits if port is in use. k -i 1234. OK.  k -i 1234 ->  "i\nabort\n" exit;
    if (!p) { fprintf(stderr, "server: failed to bind\n"); exit(2); }
    freeaddrinfo(ai);
    if (-1==listen(listener, 10)) { perror("listen"); exit(3); }
    FD_SET(listener, &master);
    fdmax = listener; }

  pthread_t thread;
  if(pthread_create(&thread, NULL, timer_thread, NULL)){
    perror("Create timer thread"); abort(); }

  fln=1;
  for(;;) { // main loop  
    scrLim = 0;
    read_fds = master; // copy it
    if (-1==select(fdmax+1,&read_fds,0,0,0)) {  //null timeval -> select blocks
      if (errno == EINTR) { interrupted = 0; errno = 0; continue; } //ignore, was interrupted by C-c
      else {perror("select");exit(4);} }

    // run through the existing connections looking for data to read
    for(i = 0; i <= fdmax; i++)
      if (FD_ISSET(i, &read_fds)) {
        if(i==STDIN) {
          nbytes=line(stdin,&a,&n,&q);
          fln=0;
          if(nbytes<=0){
            if(!IPC_PORT && !HTTP_PORT) exit(0); //Catch CTRL+D
            else FD_CLR(i,&master);} }
        else if(i == listener) {         // handle new connections
          addrlen = sizeof remoteaddr;
          newfd = accept(listener, (struct sockaddr *)&remoteaddr, &addrlen);
          if (newfd == -1) perror("accept");
          else if(newfd>=FD_SETSIZE)close(newfd);
          else  {
            wipe_tape(newfd); //new conn needs this since connections can die without notification (right?)
            FD_SET(newfd, &master); // add to master set
            if (newfd > fdmax) fdmax = newfd;
            net_options(newfd);
            CP[newfd].a=ntohl(((struct sockaddr_in*)&remoteaddr)->sin_addr.s_addr);
          } }//disable nagle
            //printf("server: new connection from %s on socket %d\n", inet_ntop(remoteaddr.ss_family,
            //        get_in_addr((struct sockaddr*)&remoteaddr), remoteIP, INET6_ADDRSTRLEN), newfd);
        else if(a) continue; //K3.2 blocks if in the middle of processing the command-line (should we sleep here?)
        else read_tape(i,i); } } }

#else

SOCKET listener=INVALID_SOCKET;

PHANDLER_ROUTINE handle_SIGINT(int sig) {
  // Forced exit can arrive during an active batch; do not join its
  // workers or tear down interpreter objects from the control handler.
  nfinish();
  //no point in setting "interrupted=1", as exit happens anyway.
  _Exit(0); }

fd_set master; int nfds;
void *socket_thread(void *arg) {
  fd_set read_fds;
  FD_ZERO(&master); FD_ZERO(&read_fds);
  int rv, i;

  struct sockaddr_storage remoteaddr; // client address
  socklen_t addrlen;

  // create socket for server
  int yes=1;struct addrinfo *result=NULL, *p=NULL, hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = AI_PASSIVE;

  // resolve local address and port
  if((rv=getaddrinfo(HOST_IFACE, IPC_PORT?IPC_PORT:HTTP_PORT, &hints, &result))){O("server: %s\n", gai_strerror(rv)); exit(1);}

  for(p = result; p != NULL; p = p->ai_next) {
    if(INVALID_SOCKET==(listener=socket(p->ai_family, p->ai_socktype, p->ai_protocol))) continue;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));

    // bind listener socket
    if(SOCKET_ERROR==bind(listener, p->ai_addr, (int)p->ai_addrlen)){
      if(closesocket(listener))show(kerr("file"));
      continue;}
    break; }

  if (!p) { fprintf(stderr, "server: failed to bind\n"); exit(2); }
  freeaddrinfo(result);

  if(SOCKET_ERROR==listen(listener, 10)){O("listen() failed with error: %ld\n", WSAGetLastError()); exit(3);}
  else FD_SET(listener, &master);

  SOCKET SockSet[FD_SETSIZE-1];
  for(i=0;i<FD_SETSIZE-1;i++)SockSet[i]=INVALID_SOCKET;
  for(;;){
    read_fds=master;
    if(SOCKET_ERROR==select(0,&read_fds,0,0,0)){
      if(WSAGetLastError()==WSAEINTR)continue;
      O("select error\n");break;
    }
    if(FD_ISSET(listener,&read_fds)){
      addrlen=sizeof(remoteaddr);
      SOCKET fd=accept(listener,(struct sockaddr *)&remoteaddr,&addrlen);
      if(fd!=INVALID_SOCKET){
        for(i=0;i<FD_SETSIZE-1 && SockSet[i]!=INVALID_SOCKET;i++){}
        if(i==FD_SETSIZE-1)closesocket(fd);
        else{
          SockSet[i]=fd;wipe_tape(i);FD_SET(fd,&master);net_options(fd);
          CP[i].a=ntohl(((struct sockaddr_in*)&remoteaddr)->sin_addr.s_addr);
        }
      }
    }
    for(i=0;i<FD_SETSIZE-1;i++)
      if(SockSet[i]!=INVALID_SOCKET && FD_ISSET(SockSet[i],&read_fds))
        if((K)-1==read_tape(i,SockSet[i]))SockSet[i]=INVALID_SOCKET;
  }
  R 0; }

I attend() {
  S a=0;I n=0; PDA q=0; //command-line processing variables

  //set up SIGINT handler, so C-c can break infinite loops cleanly
  SetConsoleCtrlHandler((PHANDLER_ROUTINE)handle_SIGINT, TRUE);

  pthread_t thread;
  if(pthread_create(&thread, NULL, timer_thread, NULL)){
    perror("Create timer thread"); abort(); }

  if(IPC_PORT || HTTP_PORT) {
    if(pthread_create(&thread, NULL, socket_thread, NULL)){
      perror("Create socket thread"); abort();} }

  for(;;) {   // main loop for Windows stdin
    scrLim = 0;
    for(;;) {
      if (-1==line(stdin, &a, &n, &q)) exit(0);
      } }
  R 0; }

#endif

#ifdef KONA_GUI
/* The desktop owns the same native IPC frame pool as attend(), but
 * never launches its stdin, timer or socket threads. A ready socket
 * is consumed a frame fragment at a time; partial frames retain
 * their native state without evaluating or invalidating GUI snapshots. */
Z I gui_listener=-1,gui_peers[FD_SETSIZE-1];
Z int gui_ipc_dirty=0;
Z void (*gui_ipc_prepare)(void)=0;
Z int gui_socket_valid(I fd){
#ifdef WIN32
  R (SOCKET)fd!=INVALID_SOCKET;
#else
  R fd>=0 && fd<FD_SETSIZE;
#endif
}
int gui_ipc_enabled(void){R gui_listener!=-1;}
int gui_ipc_start(void){
  if(!IPC_PORT || gui_ipc_enabled())R 1;
  struct addrinfo hints,*ai,*p;
  memset(&hints,0,sizeof(hints));hints.ai_family=AF_INET;
  hints.ai_socktype=SOCK_STREAM;hints.ai_flags=AI_PASSIVE;
  if(getaddrinfo(HOST_IFACE,IPC_PORT,&hints,&ai)){kerr("resolve failed");R 0;}
  I fd=-1;int yes=1;
  for(p=ai;p;p=p->ai_next){
    fd=socket(p->ai_family,p->ai_socktype,p->ai_protocol);
    if(!gui_socket_valid(fd)){
#ifdef WIN32
      if((SOCKET)fd!=INVALID_SOCKET)net_close(fd);
#else
      if(fd>=0)net_close(fd);
#endif
      fd=-1;continue;
    }
#ifndef WIN32
    /* Windows SO_REUSEADDR can steal a listening endpoint. */
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,(cS)&yes,sizeof(yes));
#else
    setsockopt(fd,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(cS)&yes,sizeof(yes));
#endif
    if(!bind(fd,p->ai_addr,p->ai_addrlen) && !listen(fd,10))break;
    net_close(fd);fd=-1;
  }
  freeaddrinfo(ai);
  if(fd==-1){kerr("bind/listen failed");R 0;}
  FD_ZERO(&master);FD_SET(fd,&master);gui_listener=fd;
  DO(FD_SETSIZE-1,gui_peers[i]=-1;)
  R 1;
}
void gui_ipc_before_eval(void){
  if(!gui_ipc_enabled())R;
  if(!gui_ipc_dirty){
    gui_ipc_dirty=1;
    if(gui_ipc_prepare)gui_ipc_prepare();
  }
  /* A remote message is not a console debugger session. */
  fer=fer1=fnci=0;fam=1;nfam=0;fnc=lineA=lineB=0;kerr("undescribed");
}
void gui_ipc_stop(void){
  if(!gui_ipc_enabled())R;
  DO(FD_SETSIZE-1,if(gui_peers[i]!=-1){
    wipe_tape(i);CP[i].a=0;net_close(gui_peers[i]);gui_peers[i]=-1;})
  net_close(gui_listener);gui_listener=-1;FD_ZERO(&master);
}
int gui_ipc_poll(void (*before_eval)(void)){
  if(!gui_ipc_enabled() || gui_interactive())R 0;
  gui_ipc_dirty=0;gui_ipc_prepare=before_eval;
  /* A ready header, body and immediately queued frames can be handled
   * in one timeout instead of imposing a poll interval on each fragment.
   * Bound the rounds so a busy connection yields to other FLTK events. */
  for(int round=0;round<8;round++){
    fd_set ready=master;
    struct timeval tv={0,0};
    int nf=0;
#ifndef WIN32
    nf=(int)gui_listener+1;
    DO(FD_SETSIZE-1,if(gui_peers[i]>=nf)nf=(int)gui_peers[i]+1;)
#endif
    int n=select(nf,&ready,0,0,&tv);
    if(n<0){
#ifdef WIN32
      if(WSAGetLastError()==WSAEINTR)break;
#else
      if(errno==EINTR)break;
#endif
      gui_ipc_prepare=0;gui_ipc_stop();kerr("IPC select failed");R -1;
    }
    if(!n)break;
    if(FD_ISSET(gui_listener,&ready)){
      struct sockaddr_storage remoteaddr;socklen_t len=sizeof(remoteaddr);
      I fd=accept(gui_listener,(struct sockaddr*)&remoteaddr,&len);
      if(gui_socket_valid(fd)){
        I i=0;while(i<FD_SETSIZE-1 && gui_peers[i]!=-1)i++;
        if(i==FD_SETSIZE-1)net_close(fd);
        else{
          wipe_tape(i);CP[i].a=ntohl(((struct sockaddr_in*)&remoteaddr)->sin_addr.s_addr);
          gui_peers[i]=fd;FD_SET(fd,&master);net_options(fd);
        }
      }
#ifndef WIN32
      else if(fd>=0)net_close(fd);
#endif
    }
    DO(FD_SETSIZE-1,if(gui_peers[i]!=-1 && FD_ISSET(gui_peers[i],&ready)){
      if((K)-1==read_tape(i,gui_peers[i]))gui_peers[i]=-1;
    })
  }
  gui_ipc_prepare=0;fnc=lineA=lineB=0;
  R gui_ipc_dirty;
}

#endif
