#include "incs.h"
#include <stdint.h>
#include "getline.h"

#ifndef WIN32
#include <netinet/tcp.h> //#include <sys/socket.h> //#include <netinet/in.h>
#include <dlfcn.h>
#include <sys/wait.h>
#else
#include <unistd.h>
#include "win/dlfcn.h"
#include "win/mman.h"
#endif

#if defined(__OpenBSD__) || defined(__FreeBSD__)  || defined(__NetBSD__) || defined(__ANDROID__)
#include <sys/socket.h>
#include <netinet/in.h>
#endif

#include "0.h"
#include "k.h"
#include "km.h"
#include "ks.h"
#include "v.h"
#include "vf.h"

//Number verbs, monadic & dyadic

//TODO: Do the 0:,1:,5:,6: writes need explicit file level locks (two K3.2 instances, second process can't write to same file first is (error))
//TODO: do these speed things up? O_DIRECT O_FSYNC O_NOFOLLOW
//TODO: ftruncate without writing zeroes after can cause file fragmentation? Google mmap fragmentation
//TODO: for monadic/dyadic 0: the full range is " IFCSDTZ" ... "DTZ" are missing

//From K2.9 \Help:
// (type;[,]delim)0:f     [names+]delimited text( IFCSDTZ)
// (type;width)0:f        fixedwidth text( IFCSDTZ)
// (type;width)1:f        fixedwidth data(cbsijfd IFCSDTZMm)
// Blank skips. S strips. f can be (f;index;length).

// MacOS X filesystem is not case-sensitive
#if !defined(WIN32) && !defined(__APPLE__)
#define KFX "K"
#else
#define KFX "l"
#endif

/* prototypes */
Z K _0d_write(K a,K b);
Z K _0d_read(K a,K b);
Z K _0d_rdDsv(K c,K b);
Z K _0d_rdDsvWc(K a,K b);
Z K rrep_mapped(V v,V aft,I*b,I y,I swap,KMapping *mapping);
Z K _1d_char(K x,K y);
Z K _1d_read(K a,K b);
Z K _1d_write(K x,K y,I dosync);
Z I disk(K x);
Z I rrep_4(S *z,S a,S t);
Z K readVector(K x,I t);
Z I sendall(I s,S b,I k);
Z K _5d_(K x,K y,I dosync);

Z V freopen_stdin() {
#if defined(__OpenBSD__)
  return freopen("/dev/stdin","r",stdin);
#else
  return freopen(0,"r",stdin);
#endif
}

K _0m(K a) {
  I t=a->t; P(4!=t && 3!=ABS(t), TE)
  I b=0,s=0; S v=0; K z=0; S m; if(3==ABS(t))m=CSK(a);

  struct stat sb; I ff=0;
  if(3==ABS(t) && strcmp(m,"/dev/fd/0") && strcmp(m,"/dev/stdin") ){
    if(stat(m,&sb)==-1)R FE;
    if((sb.st_mode & S_IFMT)==S_IFIFO)ff=1;}

  if(ff){                                                                      //read FIFO
    I fn,i,j; C buf[256]; z=newK(0,0);
    fn= open(m, O_RDONLY);
    while (read(fn,&buf,256)>0) {
      j=256; K y=0;
      for(i=0;i<256;i++){
        if(i>j){buf[j]='\0'; break;}
        if(buf[i]=='\r'||buf[i]=='\n')j=i; }
      I n=strlen(buf); y=newK(n<2?3:-3,n);
      memcpy(kC(y),&buf,n); kap(&z,&y); cd(y); }
    GC; }
  else if( 4==t && !**kS(a) ){
    char ss[300]; S adr=fgets(ss,sizeof(ss),stdin); if(adr==NULL)R newK(6,1);    //read stdin 0:`
    I i,j; for(i=0;i<300;++i){if(ss[i]=='\012')break;}
    I k=0; for(j=0;j<=i;j++){if(ss[j]!='\004')ss[k++]=ss[j];}
    z=newK(-3,k-1); for(j=0;j<k-1;++j){kC(z)[j]=ss[j];}
    GC; }
  else if( (3==ABS(t) && (!strcmp(m,"/dev/fd/0") || !strcmp(m,"/dev/stdin"))) || //read stdin
	   (4==t && (!strcmp(*kS(a),"/dev/fd/0") || !strcmp(*kS(a),"/dev/stdin"))) ){
    b=getdelim_(&v,&s,EOF,stdin);
    P(freopen_stdin() == NULL, FE)
    if(b==-1){z=newK(0,0); GC;} }
  else {                                                                //read mapped file
    I f=open(CSK(a),0);
    P(f<0,DOE)
    if(stat_sz(CSK(a),&s)){close(f);R SE;}
    if(!s){close(f);R newK(0,0);}
    if(MAP_FAILED==(v=mmap(0,s,PROT_READ,MAP_SHARED,f,0))){close(f);R SE;} //Should this be PRIVATE+NO_RESERVE ?
    I r=close(f); if(r)R FE;}

  I c=s?1:0,d=0,e;
  DO(s, if('\n'==v[i] && i < s-1)c++) //1st run: count \n
  // pahihu: on 32bit Kona, sizeof(V)<sizeof(I) !!!
  K k; z=newK(0,c); if(!z) GC;
  K zi=newK(-1,c); if(!zi){cd(z); GC;}
  DO(s, if('\n'!=v[i]&&'\r'!=v[i])kI(zi)[d]=1+kI(zi)[d]; else if('\n'==v[i])d++) //2nd run: count lengths
  DO(c,e=kI(zi)[i]; k=newK(-3,e); if(!k){cd(zi);cd(z);z=0;GC;}  kK(z)[i]=k)
  e=0;
  DO(c, k=kK(z)[i]; memcpy(kC(k),v+e,k->n); e+=k->n; if(e<s&&'\r'==v[e])e++;if(e<s&&'\n'==v[e])e++) //3rd run: populate
  cd(zi);

cleanup:
  if(v){if(b)free(v);else {I r=munmap(v,s); if(r)R UE;} }
  R z;
}

K _0d(K a,K b) {      //lfop
  I t=a->t;
  if(4==t || 3==ABS(t))R _0d_write(a,b);
  if(!t)R _0d_read(a,b);
  R TE; }

Z I ok_0dw(K b) {       //b must be +-3, or 0 containing {+3,-3,()}
  I t=b->t,n=b->n; K k;
  if(3!=ABS(t)) {
    if(!t)DO(n, k=kK(b)[i]; if(3!=ABS(k->t) && (t || k->n)) R 0 )
    else R 0;  }
  R 1; }

Z K _0d_write(K a,K b) {     //assumes a->t in {3,-3,4}
  I t=b->t, n=b->n; K k;
  P(!ok_0dw(b),TE)
  S m=CSK(a); I s=0,f=0;

  struct stat sb;
  if(stat(m,&sb)!=-1 && (sb.st_mode & S_IFMT)==S_IFIFO){                                 //write to FIFO
    f=open(m,O_WRONLY); P(f<0,DOE)
    if(3==ABS(t)){S msg=kC(b); if(write(f, msg, strlen(msg)+1)==-1) R WE;}
    else if(0==t){S msg; DO(n, if(ABS(kK(b)[i]->t)!=3) R DOE; msg=kC(kK(b)[i]); if(write(f, msg, strlen(msg)+1)==-1) R WE;)}
    else {I r=close(f); if(r)R FE; R DOE;}
    I r=close(f); if(r)R FE; R _n(); }

  if(3==ABS(t))s=n;
  else DO(n,s+=1+kK(b)[i]->n) //0-list adds newlines

  if(!m[0] || !strcmp(m,"/dev/fd/1") || !strcmp(m,"/dev/stdout")){    //write to stdout
    //stdout if m is ` or "" or "\000..." (is O_TRUNC necessary when we have ftruncate below?)
    I r; f=1;
    if(3==ABS(t)) {if(write(f,kC(b),s)==-1)show(WE);}
      //This is duplicated but I don't see how to factor it right now (choose write/memcpy funcs?)
    else DO(n, k=kK(b)[i];
      if(3==ABS(k->t)) r=write(f,kC(k),k->n);
      r=write(f,"\n",1); if(r==-1)show(WE);)}
  else {                                                              //write to mmap'd file
    if(m[0])f=open(m,O_RDWR|O_CREAT|O_TRUNC,07777);
    P(f<0,DOE)
    if(ftruncate(f,s)){close(f);R SE;}
    if(!s)R close(f)?FE:_n();
    //below is from Advanced Programming in the Unix Environment ... kept because windows might need them
    //if (lseek(f,s-1,SEEK_SET) == -1) R 0; //lseek error
    //if (write(f,"",1) != 1) R 0; //write error

    S v;
    if(MAP_FAILED==(v=mmap(0,s,PROT_WRITE,MAP_SHARED,f,0)))R SE; //Should this be MAP_PRIVATE|MAP_NORESERVE?

    I r=close(f); if(r)R FE;

    I c=0;
    if(3==ABS(t)) memcpy(v,kC(b),s);
    else DO(n, k=kK(b)[i]; if(3==ABS(k->t)){memcpy(v+c,kC(k),k->n); c+=k->n;} v[c++]='\n'; )

    //msync(v,s,MS_SYNC|MS_INVALIDATE); //slow
    r=munmap(v,s); if(r)R UE; }

  R _n();
}

Z K _0d_read(K a,K b) {     //K3.2 windows crash bug: (s;w) 0: (`f;0;1) where 1 is a bad length for `f
  //may assume !a->t
  K z=0; I res;
  I an=a->n, bt=b->t, bn=b->n;
  P(an!=2,DOE)
  K c=kK(a)[0],d=kK(a)[1];
  I cn=c->n, dn=d->n;
  P(3 == d->t, _0d_rdDsv(a,b))
  P(-3 == d->t, _0d_rdDsvWc(a,b))
  P(3 != ABS(c->t) || 1 != ABS(d->t), TE )//(K3.2 strictly requires lists---bad)
  P(!cn || cn != dn, LE)
  P(3 != ABS(bt) && 4 != bt && 0 != bt, TE)

  I fc=0; //field count
  DO(cn,if(' '==kC(c)[i])continue; if(stringHasChar("IFCS",kC(c)[i])) fc++; else R TE)
  I w=1,x;
  DO(dn, x=kI(d)[i]; P(x<=0, LE) w+=x)

  K ff=b,k; I fb=0,fn=0; //mostly for bt!=0

  if(!bt) {
    P(3!=bn,LE)
    ff=kK(b)[0];
    P(3!=ABS(ff->t) && 4 != ff->t,TE)// (could refactor this {-3,3,4} check )
     k=kK(b)[1];
    P(1!=k->t && 2!=k->t,TE)
    fb=k->t-1?*kF(k):*kI(k);
     k=kK(b)[2];
    P(1!=k->t && 2!=k->t,TE)
    fn=k->t-1?*kF(k):*kI(k); }

  I s; P(stat_sz(CSK(ff),&s),SE)

  if(bt) fn=s;

  //if(fn<0 || fb+fb>s || fn%w) R 0; //length error. omitted to reduce errors

  if(fn<0) fn=0; //suppress error
  if(fb<0) fb=0; //in K3.2 fb<0 is ok
  fb=MIN(fb,MAX(0,s-1));
  if(fb+fn > s) fn = s-fb;

  I f=open(CSK(ff),0);
  P(f<0,DOE)

  S v;
  if(MAP_FAILED==(v=mmap(0,fn,PROT_READ,MAP_SHARED,f,fb)))R SE;
  I r=close(f); if(r)R FE;

  r=0; I t=0;
  DO(fn, if(v[fb+i]=='\n')if(t==w-1){r++;t=0;}else t=0;else t++)//count valid rows

  //if(t || r != fn/w )R 0; //Omitted: K3.2 length error + mm/o

  z=newK(0,fc);
  if(!z) GC;
  I e=0; C g;
  DO(cn, g=kC(c)[i]; if(' '==g)continue; if(!(kK(z)[e++]=newK(-charpos("CIF S",g),r))){cd(z);z=0;GC;}) //0C, -1I, -2F, -4S

  S m;
  I u=0,y,p=0;
  for(;u<=fn-w;u+=t+1,t=0) {    //u marks start of sometimes valid row
    while(u+t<fn && ('\r'!=v[u+t]&&'\n'!=v[u+t]))t++;
    if(t==w-1 && ('\r'==v[u+t]||'\n'==v[u+t])) {
      y=u; e=x=0; K q=0;        //read row
      DO(cn, x=kI(d)[i];
             k=kK(z)[e++];
             switch(kC(c)[i]) {
               CS(' ', e--)    //TODO: errors should still unmap
               CS('I', m=strdupn(v+y,x); if(!m)R 0; q=formKiCS(m); kI(k)[p]=q?*kI(q):IN; free(m))
                  //oom m; q is ok because formKiCS unusual
               CS('F', m=strdupn(v+y,x); if(!m)R 0; q=formKfCS(m); kF(k)[p]=q?*kF(q):FN; free(m))
                  //oom m; q is ok because formKfCS unusual
               CS('C', q=newK(-3,x);     if(!q)R 0; memcpy(kC(q),v+y,x); kK(k)[p]=q; q=0;) //oom q
               CS('S', m=strdupn(v+y,x); if(!m)R 0; kS(k)[p]=sp(m); free(m);) }            //oom m
             if(q && rc(q)<1000000)cd(q);
             y+=x; )
      p++; } }

cleanup:
  res=munmap(v,s); if(res)R UE;
  R z;
}

Z K _0d_rdDsv(K a,K b) {    // read delim-sep-val-file (no column headings)  (s;",")0:f
  K z=0; I res;
  I an=a->n, bt=b->t;
  P(an!=2,DOE)
  K c=kK(a)[0],d=kK(a)[1];
  I cn=c->n;
  P(3 != ABS(bt) && 4 != bt && 0 != bt, TE)
  C*x=kC(d); C w=*x; // delimiter

  I fb=0,fn=0,s; P(stat_sz(CSK(b),&s),SE)
  if(bt) fn=s;

  I f=open(CSK(b),0);
  P(f<0,DOE)
  S v; // fn: file length,  f: fd,  fb: offset
  if(MAP_FAILED==(v=mmap(0,fn,PROT_READ,MAP_SHARED,f,fb))){O("mmap failed\n"); R SE;}
  I r=close(f); if(r)R FE;

  I fc=0; DO(cn,if(' '==kC(c)[i])continue; if(stringHasChar("IFCS",kC(c)[i])) fc++; else R TE) //field count
  r=0; DO(fn, if(v[fb+i]=='\n')r++) // row count
  if(v[fn-1]!='\n')r++; // no final line feed

  z=newK(0,fc);
  if(!z) GC;
  I e=0; C g;
  DO(cn, g=kC(c)[i]; if(' '==g)continue; if(!(kK(z)[e++]=newK(-charpos("CIF S",g),r))){cd(z);z=0;GC;}) //0C, -1I, -2F, -4S

  S m; I u=0,t=0,p=0,n=0,h=0; C*tok; C y[2]; y[0]=w; K k;
  for(;u<=fn;u+=t+1,t=0) {
    while(u+t<=fn && ('\r'!=v[u+t]&&'\n'!=v[u+t]) && v[u+t]!=(L)NULL)t++;
    if((v[u+t]=='\r'||v[u+t]=='\n') || v[u+t]==(L)NULL) {
      K q=0; e=h=0;
      m=strdupn(v+u,t);
      if(!m) R 0;
      if(m[0]!=(L)NULL){
        tok=strtok(m,y);
        k=kK(z)[e++];
        switch(kC(c)[h++]) {
          CS(' ', e--)
          CS('I', q=formKiCS(tok); kI(k)[p]=q?*kI(q):IN;)
          CS('F', q=formKfCS(tok); kF(k)[p]=q?*kF(q):FN;)
          CS('C', q=newK(-3,n=strlen(tok)); if(!q)R 0; memcpy(kC(q),tok,n); kK(k)[p]=q; q=0;)
          CS('S', kS(k)[p]=sp(tok);) }
        if(q && rc(q)<1000000 && rc(q)>0)cd(q);
        while(tok != NULL) {
          tok=strtok(NULL,y);
          if(tok!=NULL) {
            k=kK(z)[e++];
            switch(kC(c)[h++]) {
              CS(' ', e--)
              CS('I', q=formKiCS(tok); kI(k)[p]=q?*kI(q):IN;)
              CS('F', q=formKfCS(tok); kF(k)[p]=q?*kF(q):FN;)
              CS('C', q=newK(-3,n=strlen(tok)); if(!q)R 0; memcpy(kC(q),tok,n); kK(k)[p]=q; q=0;)
              CS('S', kS(k)[p]=sp(tok);) } }
          if(q && rc(q)<1000000 && rc(q)>0)cd(q); } }
      free(m); }
    p++; }

cleanup:
  res=munmap(v,s); if(res)R UE;
  R z;
}

Z K _0d_rdDsvWc(K a,K b) {     // read delim-sep-val-file-with-columm-headings    (s;,",")0:f
  K z=0; I res;
  I an=a->n, bt=b->t;
  P(an!=2,DOE)
  K c=kK(a)[0],d=kK(a)[1];
  I cn=c->n;
  P(3 != ABS(bt) && 4 != bt && 0 != bt, TE)
  C*x=kC(d); C w=*x; // delimiter

  I fb=0,fn=0,s; P(stat_sz(CSK(b),&s),SE)
  if(bt) fn=s;

  I f=open(CSK(b),0);
  P(f<0,DOE)
  S v; // fn: file length,  f: fd,  fb: offset
  if(MAP_FAILED==(v=mmap(0,fn,PROT_READ,MAP_SHARED,f,fb))){O("mmap failed\n"); R SE;}
  I r=close(f); if(r)R FE;

  I fc=0; DO(cn,if(' '==kC(c)[i])continue; if(stringHasChar("IFCS",kC(c)[i])) fc++; else R TE) //field count
  r=0; DO(fn, if(v[fb+i]=='\n')r++) // row count
  if(v[fn-1]!='\n')r++; // no final line feed

  z=newK(0,2); if(!z) GC;
  kK(z)[0]=newK(-4,fc); kK(z)[1]=newK(0,fc);
  I e=0; C g;
  DO(cn, g=kC(c)[i]; if(' '==g)continue; if(!(kK(kK(z)[1])[e++]=newK(-charpos("CIF S",g),r-1))){cd(z);z=0;GC;}) //0C, -1I, -2F, -4S

  S m; I u=0,t=0,p=0,n=0,h=0; C*tok; C y[2]; y[0]=w; K k;
  for(;u<=fn;u+=t+1,t=0) {
    while(u+t<=fn && ('\r'!=v[u+t]&&'\n'!=v[u+t]) && v[u+t]!=(L)NULL)t++;
    if(0==n++ && (v[u+t]=='\n' || v[u+t]=='\r' || v[u+t]==(L)NULL)) {
      e=h=0;
      m=strdupn(v+u,t); if(!m) R 0;
      if(m[0]!=(L)NULL){
        tok=strtok(m,y);
        k=kK(z)[e++];
        if(kC(c)[h++]==' ') e--;
        else kS(kK(z)[0])[p++]=sp(tok);
        while(tok != NULL){
          tok=strtok(NULL,y);
          if(tok!=NULL) {
            k=kK(z)[e++];
            if(kC(c)[h++]==' ') e--;
            else kS(kK(z)[0])[p++]=sp(tok); } } }
      free(m); p=0; }
    if(n>1 && (v[u+t]=='\n' || v[u+t]=='\r' || v[u+t]==(L)NULL)) {
      K q=0; e=h=0;
      m=strdupn(v+u,t); if(!m) R 0;
      if(m[0]!=(L)NULL){
        tok=strtok(m,y);
        k=kK(kK(z)[1])[e++];
        switch(kC(c)[h++]) {
          CS(' ', e--)
          CS('I', q=formKiCS(tok); kI(k)[p]=q?*kI(q):IN;)
          CS('F', q=formKfCS(tok); kF(k)[p]=q?*kF(q):FN;)
          CS('C', q=newK(-3,n=strlen(tok)); if(!q)R 0; memcpy(kC(q),tok,n); kK(k)[p]=q; q=0;)
          CS('S', kS(k)[p]=sp(tok);) }
        if(q && rc(q)<1000000 && rc(q)>0) cd(q);
        while(tok != NULL){
          tok=strtok(NULL,y);
          if(tok!=NULL) {
            k=kK(kK(z)[1])[e++];
            switch(kC(c)[h++]) {
              CS(' ', e--)
              CS('I', q=formKiCS(tok); kI(k)[p]=q?*kI(q):IN;)
              CS('F', q=formKfCS(tok); kF(k)[p]=q?*kF(q):FN;)
              CS('C', q=newK(-3,n=strlen(tok)); if(!q)R 0; memcpy(kC(q),tok,n); kK(k)[p]=q; q=0;)
              CS('S', kS(k)[p]=sp(tok);) } }
          if(q && rc(q)<1000000 && rc(q)>0)cd(q); } }
      free(m); p++; } }

cleanup:
  res=munmap(v,s); if(res)R UE;
  R z;
}

//TODO: what happens if you 0: a 1:'d file ? Should 0: be rewritten to detect if the file is already mapped by 1:? Or is mmap good enough not to "remap" ?
//If you mmap the same file twice you get different resulting addresses
//TODO: Should these write functions require file locks?

// Open the native binary file, preserving the historical extension/fallback.
Z I binaryOpen(K x,int flags)
{
  S m=CSK(x); I sm=strlen(m);
  S e=sm>1 && '.'==m[sm-2] && *KFX==m[sm-1]?strdupn(m,sm):glueSS(m,KFX);
  if(!e)R -1;
  I f=open(e,flags); free(e);
  if(f<0)f=open(m,flags);
  R f;
}

Z K binaryRead(K x,I mapped)
{
  P(4!=xt && 3!=ABS(xt),TE)
  I f=binaryOpen(x,O_RDONLY); P(f<0,DOE)
  struct stat st;
  if(fstat(f,&st)){close(f);R SE;}
  if(st.st_size<4*(I)sizeof(I)||(uintmax_t)st.st_size>PTRDIFF_MAX){close(f);R NE;}
  I s=st.st_size;
  V v=mmap(0,s,PROT_READ|(mapped?PROT_WRITE:0),
           mapped?MAP_PRIVATE|MAP_NORESERVE:MAP_SHARED,f,0);
  I r=close(f);
  P(MAP_FAILED==v,SE)
  if(r){munmap(v,s);R FE;}
  KMapping *mapping=0;
  if(mapped && !(mapping=newKMapping(v,s))){munmap(v,s);R 0;}
  I b=0;
  K z=rrep_mapped(v,v+s,&b,1,0,mapping);
  r=mapping?releaseKMapping(mapping):munmap(v,s);
  if(r){cd(z);R UE;}
  R z;
}

K _1m(K x){R binaryRead(x,1);}

K _1d(K x,K y) {
  I t=x->t;
  if(4==t || -3==t)R _1d_write(x,y,0); //char-vector but not char-atom
  if(!t)R _1d_read(x,y);
  if(3==t)R _1d_char(x,y);
  R TE; }

//TODO: for testing this, use 1:write and 2:read (or 1:read) to confim items are the same before write & after read
Z K _1d_write(K x,K y,I dosync) {
  //Note: all file objects must be at least 4*sizeof(I) bytes...fixes bugs in K3.2, too
  //K3.2 Bug - "a"1:`a;2:"a" or 1:"a" - wsfull, tries to read sym but didn't write enough bytes?
  I n=disk(y);

  //Copy-pasted from 2:
  S m=CSK(x);
  I sm = strlen(m);
  S e= sm > 1 && '.'==m[sm-2] && *KFX==m[sm-1] ? strdupn(m,sm) : glueSS(m,KFX);
     //lfop (lower-case l on Windows -- differs from 'L' in manual)
  U(e)

  //Largely copy-pasted from 6:dyadic
  I f=open(e,O_RDWR|O_CREAT|O_TRUNC,07777);
  free(e);
  P(f<0,SE)

  if(ftruncate(f,n)){close(f);R SE;}
  S v=mmap(0,n,PROT_WRITE,MAP_SHARED,f,0);
  I r=close(f);
  P(MAP_FAILED==v,SE)
  if(r){munmap(v,n);R FE;}

  wrep(y,v,1);

  if(dosync)msync(v,n,MS_SYNC|MS_INVALIDATE); //slow,but necessary
  r=munmap(v,n); if(r)R UE;

  R _n();
}

I wrep(K x,V v,I y) {   //write representation. see rep(). y in {0,1}->{net, disk}
  I t=xt, n=xn;
  I w[4];
  I m=y?2:0;

  if(y){w[0]=-3; w[1]=1;}
  w[m]=t; w[m+1]=n;
  memcpy(v,w,(2+m)*sizeof(I));

  V d=v+(2+m)*sizeof(I); //disk/destination for lists/vectors

  I e=(2+m)*sizeof(I); if(0!=t&&5!=t&&-4!=t) e=rep(x,y); //don't rep() on nested structures -- O(n^2)

  I r=0,s;
  if(0==t||5==t) DO(n, V point = d+r; I delta = wrep(kK(x)[i],point,y); r+=delta )
  else if(-4==t) DO(n, s=1+strlen(kS(x)[i]); memcpy(d+r,kS(x)[i],s); r+=s )
  else if( '\007'==t || '\010'==t) {   //TODO: write seven_types to disk
                                       //TODO: calculate return length r optimally for seven_type since seven_type can nest
    if(1==xn && 1==kVC(x)->n-1 && offsetColon==(V)kS(kK(x)[CODE])[0]){
      K k=*kW(x); I s=sva(k); w[m]=1==s?'\007':'\010'; w[1+m]=(L)offsetColon; memcpy(v,w,(2+m)*sizeof(I));}
      //TODO: work for more than just unreserved monadic, dyadic verbs
    else R (L)SYE; }
  else {V s=ke(x); I b=n*bp(t)+(3==ABS(t)); if(t>0)d-=sizeof(I); if(4==t){s=*kS(x); b=1+strlen(*kS(x));} memcpy(d,s,b);}
  R e+r;
}

Z I disk(K x) {R rep(x,1);}   //how many bytes does this take on disk?
I rep(K x,I y) {   //#bytes in certain net/disk representations
  //Notes on verbs/functions: (changes must go to rep(),wrep(),and rrep()
  //_bd (%:) is type 7
  //_bd (%) is type 8
  //_bd {x} is type 10
  //_bd (+/) is type 20, -': -/ -\ all seem to have have their own types
  //projection causes nonce error

  I m=sizeof(I)*(y?4:2), r=m, n=xn, q=0;  //y crutch for factor {0,1}->{net size, disk size}
  SW(xt) {
    CSR(0,) CS(5, DO(xn,r+=rep(kK(x)[i],y)))
    CSR('\007',) CS('\010', if(1==xn)
       ;  )  //TODO - seven_types on disk  (1==xn --> no size increase)
    CS(-4, DO(n, r+=1+strlen(kS(x)[i])))
    CS(-3, r+= (1+n)*sizeof(C))
    CS(-2, r+=     n*sizeof(F))
    CS(-1, r+=     n*sizeof(I))
    CS( 4, q=1+strlen(*kS(x)); if(q>=sizeof(I))r+=q-sizeof(I)) }  //without q check can cause trouble on 32-bit
  R MAX(r,m);
}

// The disk representation is packed (strings and symbols have variable
// length records). Load headers without unaligned integer accesses and copy
// vectors whose native K header would be unaligned.
Z K rrep_mapped(V v,V aft,I*b,I y,I swap,KMapping *mapping)
{
  I m=y?2:0, header=(2+m)*sizeof(I), s=aft-v, r=header;
  I w[4],t,n=1;
  P(s<header,NE)
  memcpy(w,v,header);
  if(y)P(-3!=w[0],NE)
  membswpI(&t,w+m,sizeof(I),swap);
  if(t<=0||5==t)membswpI(&n,w+1+m,sizeof(I),swap);
  P(t<-4||t>8||n<0,NE)
  V data=v+header;
  if(-3<=t && t<=-1){
    I extra=-3==t, width=bp(t);
    P(s-r<extra || n>(s-r-extra)/width,NE)
    r+=n*width+extra;
    if(mapping && !swap && (uintptr_t)(v+sizeof(I))%__alignof__(struct k0)==0
       && (!extra || !((S)data)[n])){
      K z=mappedK(mapping,v+sizeof(I));
      *b+=r;
      R z;
    }
  } else if(0==t||5==t){
    P(n>(s-r)/header,NE)
  } else if(-4==t){
    P(n>s-r,NE)
  }
  // Bound allocation arithmetic even when serialized element width differs
  // from the native pointer width (symbol vectors and nested objects).
  P((uI)n>(SIZE_MAX-3*sizeof(I)-1)/bp(t),NE)

  K z=6==t?_n():t<6?newK(t,n):Kv(); U(z)
  switch(t){
    CSR(0,)
    CS(5, DO(n, K k=rrep_mapped(v+r,aft,&r,y,swap,mapping);
               M(z,k) kK(z)[i]=k;))
    CS(-4, DO(n,I bytes=rrep_4(kS(z)+i,v+r,aft);
               if(!bytes){cd(z);R NE;} r+=bytes;))
    CS(-3,memcpy(kC(z),data,n))
    CS(-2,membswpF(kF(z),data,n*sizeof(F),swap))
    CS(-1,membswpI(kI(z),data,n*sizeof(I),swap))
    CS(1,membswpI(kI(z),w+1+m,sizeof(I),swap))
    CS(2,membswpF(kF(z),w+1+m,sizeof(F),swap))
    CS(3,memcpy(kC(z),w+1+m,1))
    CS(4,{I bytes=rrep_4(kS(z),data-sizeof(I),aft);
          if(!bytes){cd(z);R NE;} r+=bytes-(I)sizeof(I);})
    CS(6,)
    CSR(7,)
    CS(8,{K f=newK(-4,2); M(z,f) kV(z)[CODE]=f;
          I verb; membswpI(&verb,w+1+m,sizeof(I),swap);
          if(verb<0||verb>=DT_SIZE){cd(z);R NE;} *kK(f)=(V)(L)verb;})
    CD: cd(z);R NE;
  }
  *b+=MAX(r,header);
  R z;
}

K rrep(V v,V aft,I*b,I y,I x){R rrep_mapped(v,aft,b,y,x,0);}

Z I rrep_4(S*z,S a,S t)
{
  S end=memchr(a,0,t-a); if(!end)R 0;
  I c=end-a;
  *z=sp(a); if(!*z)R 0;
  R c+1;
}


//From http:/kx.com/q/c/c/readme.txt
//type: KBGHIJEFSCDTZ
//base: KGGHIJEFSCIIF
//size: *1124848*1448

Z K _1d_read(K a,K b) {
  S types = "cbsijfdmIFCSDZM"; //Help has this with space ' ' as full list (with 'm' at end)?
                               //But "@cbsifdMmDTZIFSCY" (and N in k20.dll) from strings. Manual has outdated "cbsifd CS"
  I fixed[] = {sizeof(C),sizeof(int8_t),sizeof(int16_t),sizeof(int32_t), //1,1,2,4,8,4,8 on 64-bit arch
               sizeof(I),sizeof(float),sizeof(F),9};  //lowercase, must be at beginning of types string.
                                                      //TODO: Replace the 9 placeholder for 'm'
  I typelist[] = {-3,-1,-1,-1,-1,-2,-2,9,9,9,0,-4,9,9,9}; //TODO: replace 9s with proper corresponding values
  C g;
  //Largely copy/pasted from _0d_read
  //may assume !a->t
  K z=0;
  I an=a->n, bt=b->t, bn=b->n;
  P(an!=2,DOE)
  K c=kK(a)[0],d=kK(a)[1];
  I cn=c->n, dn=d->n;
  P(3 != ABS(c->t) || 1 != ABS(d->t),TE) // (K3.2 strictly requires lists---bad)
  P(!cn || cn != dn,LE)
  P(3 != ABS(bt) && 4 != bt && 0 != bt, TE)

  I fc=0; //field count
  DO(cn,g=kC(c)[i];if(' '==g)continue;if(stringHasChar(types,g))fc++;else R TE;if(islower(g)&&fixed[charpos(types,g)]!=kI(d)[i])R LE)

  I w=0,x; //Note: w=0 here, but w=1 in 0:dyadic
  DO(dn, x=kI(d)[i]; P(x<=0,LE) w+=x)

  K ff=b,k; I fb=0,fn=0; //mostly for bt!=0

  if(!bt) {
    P(3!=bn,LE)
    ff=kK(b)[0];
    P(3!=ABS(ff->t) && 4 != ff->t,TE) //  (could refactor this {-3,3,4} check )
     k=kK(b)[1];
    P(1!=k->t && 2!=k->t,TE)
    fb=k->t-1?*kF(k):*kI(k);
     k=kK(b)[2];
    P(1!=k->t && 2!=k->t,TE)
    fn=k->t-1?*kF(k):*kI(k); }

  I s; P(stat_sz(CSK(ff),&s),SE)

  if(bt) fn=s;

  //if(fn<0 || fb+fn>s || fn%w) R 0; //length error. omitted to reduce errors

  if(fn<0) fn=0; //suppress error
  if(fb<0) fb=0; //in K3.2 fb<0 is ok
  fb=MIN(fb,MAX(0,s-1));
  if(fb+fn > s) fn = s-fb;

  I f=open(CSK(ff),0);
  P(f<0, DOE)

  S v;

  I fb_off_by  = fb % PG; //desired offset fb misaligned from page boundary by
  I map_length = fn + fb_off_by;
  I map_offset = fb - fb_off_by;

  if(MAP_FAILED==(v=mmap(0,map_length,PROT_READ,MAP_SHARED,f,map_offset)))R SE;
  I r=close(f); if(r)R FE;

  //End of copy/paste

  r=fn/w;//valid rows (if no error checking implemented for fn%w this code still works)

  z=newK(0,fc);
  if(!z) R 0;//TODO oom unmap
  I e=0;
  DO(cn, g=kC(c)[i]; if(' '==g)continue; kK(z)[e++]=newK(typelist[charpos(types,g)],r))

  //(kC(c)[], kI(d)[] ) 1: (ff,fb,fn)
  I i,j;
  V p=v + fb_off_by;

  //cbsijfdmIFCSDZM
  for(j=0;j<r;j++) {  //read row
    e=0;
    for(i=0;i<cn;i++) {
      x=kI(d)[i];
      K q=kK(z)[e++];
      S u;
      switch(g=kC(c)[i]) {
        CS(' ', e--)
        CS('c',kC(q)[j]=*((      C*)p))
        CS('b',kI(q)[j]=*(( int8_t*)p))
        CS('s',kI(q)[j]=*((int16_t*)p))
        CS('i',kI(q)[j]=*((int32_t*)p))
        CS('j',kI(q)[j]=*((      I*)p))
        CS('f',kF(q)[j]=*((  float*)p))
        CS('d',kF(q)[j]=*((      F*)p))
        CS('m', ) //TODO: fill in remaining character reads
        CS('I', )
        CS('F', )
        CS('C',k=newK(-3,x); if(!k)R 0; memcpy(kC(k),p,x); kK(q)[j]=k) //TODO: oom  unmap
        CS('S',if(!(u=spn(p,x)))R 0; kS(q)[j]=u ) //TODO: oom unmap
        CS('D', )
        CS('Z', )
        CS('M', )  }
      p+=x; } }
  I res=munmap(v,map_length); if(res)R UE;
  R z;
}

Z K _1d_char(K x, K y) {
  C a=*kC(x);
  if('c'==a) R readVector(y,-3);
  if('d'==a) R readVector(y,-2);
  if('i'==a) R readVector(y,-1);
  R NE; }


K _2m(K a){R binaryRead(a,0);}

K _2m_r(V v, V aft,I*b) {R rrep(v,aft,b,1,0);}

K _2d(K a,K b) {
  //K3.2 dlopen,dlsym,dlerr but not dlclose
  //max 7 args
  //Mac OS X: gcc -m64 -flat_namespace -undefined suppress -dynamiclib file.c -o file.dylib
  K c,d;
  P((4!=a->t && 3!=ABS(a->t)) || b->t || b->n!=2 || (4!=(c=kK(b)[0])->t && 3!=ABS(c->t)) || 1!=(d=kK(b)[1])->t, TE)
  L v=*kI(d);
  P(v<0 || v > 7, VE)

  cS e;
  V x=dlopen(CSK(a),RTLD_LAZY|RTLD_LOCAL),y;

  e=dlerror();
  if (e) { O("error loading %s\nerr=%s\n", CSK(a), e); R 0; }
  if (!x){ O("error loading %s \n", CSK(a)); R 0; }
  y=dlsym(x,CSK(c));
  e=dlerror();
  P(e&&*e,kerr(e))
  P(!y,DOE)

  K z=Kv(), w=newK(-4,3); M(z,w); z->n=2;
  kK(w)[0]=(V)v;//valence
  kK(w)[1]=y;   //function*
  //kK(w)[2]=0;   //reminder
  kV(z)[CODE] = w;

  R z;
}

void dm1(S msg,M1*m)
{
  O("=== %s ===\n",msg);
  O("a: %d\n",m->a);
  O("n: %lld\n",m->n);
  O("d: %d\n",m->d);
}

Z I sendall(I s,S b,I k) {I t=0,r=k,n=0;while(t<k){n=send(s,b+t,r,0);if(-1==n)break;t+=n;r-=n;}R -1==n?n:0;} //from beej

I ksender(I sockfd,K y,I t) {
  I r=0;
  K k; U(k=_bd(y))
  M1*m=(V)kC(k);
  m->d=t; //{0,1,2} -> {3:,4:,4: resp}
  //dm1("ksender",m);
  if(-1==(r=sendall(sockfd,kC(k),k->n)))perror("conn: send error");
  cd(k);
  R r; }

Z K _3d_(K x,K y) {
  I res=-1;
  if(y->t==-3)res=ksender(*kI(x),y,0);
  else if(y->t==0 && y->n==4 && kK(y)[3]->t==7 && kK(y)[3]->n==3 && kK(y)[1]->t==0 && kK(y)[1]->n==0
    && kK(kK(kK(y)[2])[CODE])[0]==(V)offsetColon){
      S sym=*kS(kK(y)[0]); I lenS=strlen(sym);
      S cod=kC(kK(kK(y)[3])[CODE]); I lenC=strlen(cod);
      C str[lenS+lenC+4]; I i=0;
      for(i=0;i<lenS;i++)str[i]=sym[i];
      for(i=0;i<lenC;i++)str[i+lenS+2]=cod[i];
      str[lenS]=':'; str[lenS+1]='{'; str[lenS+lenC+2]='}'; str[lenS+lenC+3]='\0';
      K q=Ks(str); res=ksender(*kI(x),q,0); cd(q); }
  else if(y->t==0 && y->n==4 && kK(y)[3]->t==7 && kK(y)[3]->n==1 && kK(y)[1]->t==0 && kK(y)[1]->n==0
    && kK(kK(kK(y)[2])[CODE])[0]==(V)offsetColon){
      S sym=*kS(kK(y)[0]); I lenS=strlen(sym);
      S cod=kC(_5m(kK(y)[3])); I lenC=strlen(cod);
      C str[lenS+lenC+2]; I i=0;
      for(i=0;i<lenS;i++)str[i]=sym[i];
      for(i=0;i<lenC;i++)str[i+lenS+1]=cod[i];
      str[lenS]=':'; str[lenS+lenC+1]='\0';
      K q=Ks(str); res=ksender(*kI(x),q,0); cd(q); }
  else if(y->t==0 && y->n==3 && kK(y)[2]->t==7 && kK(y)[2]->n==3 && kK(y)[1]->t==0 && kK(y)[1]->n==0) {
    S sym=*kS(kK(y)[0]); I lenS=strlen(sym);
    S cod=kC(kK(kK(y)[2])[CODE]); I lenC=strlen(cod);
    C str[(2*lenS)+lenC+4]; I i=0;
    for(i=0;i<lenS;i++)str[i]=sym[i];
    for(i=0;i<lenC;i++)str[i+lenS+2]=cod[i];
    for(i=0;i<lenS;i++)str[i+lenS+lenC+3]=sym[i];
    str[lenS]=':'; str[lenS+1]='{'; str[lenS+lenC+2]='}'; str[(2*lenS)+lenC+3]='\0';
    K q=Ks(str); res=ksender(*kI(x),q,0); cd(q); }
  else if(y->t==0 && y->n==3 && kK(y)[2]->t==7 && kK(y)[2]->n==1 && kK(y)[1]->t==0 && kK(y)[1]->n==0) {
    S sym=*kS(kK(y)[0]); I lenS=strlen(sym);
    S cod=kC(_5m(kK(y)[2])); I lenC=strlen(cod);
    C str[(2*lenS)+lenC+2]; I i=0;
    for(i=0;i<lenS;i++)str[i]=sym[i];
    for(i=0;i<lenC;i++)str[i+lenS+1]=cod[i];
    for(i=0;i<lenS;i++)str[i+lenS+lenC+1]=sym[i];
    str[lenS]=':'; str[(2*lenS)+lenC+1]='\0';
    K q=Ks(str); res=ksender(*kI(x),q,0); cd(q); }
  else R NYI;
  P(-1==res,DOE)
  R _n();
  //Communicate with 32-bit K3.2, but see _3m where handshake is purposefully broken
  //C buf[]="\001\000\000\000\020\000\000\000\375\377\377\377\007\000\000\000`0:$`hi\000";
  //I n; //DO(10, if ((n = send(sockfd, buf, -1 + sizeof buf, 0)) == -1) { perror("send error"); R DOE; } else hi(OK))
}

#ifdef WIN32
#define  popen    _popen
#define  pclose   _pclose
#endif

K popen_charvec(S cmd) {
  FILE *f; K z,l; S s=0; I n=0;
  f=popen(cmd,"r"); P(!f,_n())
  z=newK(0,0); //oom
  while (getline_(&s, &n, f) >= 0) {
    l=newK(-3,n-1); strncpy(kC(l),s,n-1); kap(&z,&l); }
  free(s); pclose(f);
  R z; }

Z void parse(S s, S *argv, C c) {
  while(*s != '\0') {
    while(*s == c || *s == '\t' || *s == '\n') *s++ = '\0';
    *argv++ = s;
    while(*s != '\0' &&  *s != c && *s != '\t' && *s != '\n') s++; }
  *argv = NULL; }

#ifndef WIN32

Z void execute(S *argvP, I fWait) {
  pid_t  pid; I status;
  if((pid = fork()) < 0) { O("*** ERROR: forking child process failed\n"); exit(1); }
  else if(pid == 0) {
    if(execvp(*argvP,argvP) < 0) { O("*** ERROR: exec failed\n"); exit(1); } }
  else {
    if(fWait) { while (wait((int*)&status) != pid)  ; } } }

K _4d_(S srvr,S port,K y){
  struct addrinfo hints, *servinfo, *p; int rv,sockfd; S errstr; I r;
  memset(&hints,0,sizeof hints); hints.ai_family=AF_UNSPEC; hints.ai_socktype=SOCK_STREAM;
  if((rv=getaddrinfo(srvr,port,&hints,&servinfo))){fprintf(stderr,"conn: %s\n",gai_strerror(rv)); R DOE;}
  for(p=servinfo; p!=NULL; p=p->ai_next)
    if((sockfd=socket(p->ai_family,p->ai_socktype,p->ai_protocol))==-1)continue;
    else if(connect(sockfd,p->ai_addr,p->ai_addrlen)==-1){errstr=strerror(errno); r=close(sockfd); if(r)R FE; continue;}
    else break;
  if(p==NULL){fprintf(stderr, "conn: failed to connect (%s)\n",errstr); freeaddrinfo(servinfo); R DOE;}
  I n=strlen(kC(y)); C msg[n+5]; I i=0; for(i=0;i<n+1;i++){msg[i]=kC(y)[i];}
  msg[n]='\r'; msg[n+1]='\n'; msg[n+2]='\r'; msg[n+3]='\n'; msg[n+4]='\0';
  if(write(sockfd, &msg, strlen(msg))==-1){r=close(sockfd); if(r)R FE; R WE;}
  C buf[20000]; n=read(sockfd,&buf,20000); r=close(sockfd); if(r)R FE;
  K z=newK(n==1?3:-3,n); memcpy(kC(z),&buf,n);
  freeaddrinfo(servinfo);
  if(n==0)R _n();
  else R z; }

#else

Z void execute(S *argvP, I fWait) {
  S argv=*argvP;
  I i=0,j=0;
  if(argv[0]==' '){
    while(argv[i]==' ')++i;
    while(i<(strlen(argv)+1)){argv[j]=argv[i]; ++i; ++j;} }
  STARTUPINFO si;
  PROCESS_INFORMATION pi;
  ZeroMemory( &si, sizeof(si) );
  si.cb = sizeof(si);
  ZeroMemory( &pi, sizeof(pi) );
  if( !CreateProcess(NULL,argv,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi) ) {
    O( "CreateProcess failed (%d).\n", GetLastError() ); R; }
  if(fWait) WaitForSingleObject( pi.hProcess, INFINITE );
  CloseHandle( pi.hProcess );
  CloseHandle( pi.hThread ); }

K _4d_(S srvr,S port,K y) {
  int rv; I i=1,r,neterrno; //S errstr;
  struct addrinfo *result = NULL,*ptr = NULL,hints;
  ZeroMemory( &hints, sizeof(hints) );
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if((rv=getaddrinfo(srvr, port, &hints, &result))){O("getaddrinfo failed with error: %d\n", rv); R DOE; }
  I sockfd;
  for(ptr=result; ptr != NULL ;ptr=ptr->ai_next)
    if(INVALID_SOCKET==(sockfd=socket(ptr->ai_family,ptr->ai_socktype,ptr->ai_protocol)))continue;
    else if(-1==connect(sockfd,ptr->ai_addr,ptr->ai_addrlen)){neterrno=WSAGetLastError(); r=closesocket(sockfd); if(r)R FE; continue;}
    else break;
  if(!ptr){fprintf(stderr, "conn: failed to connect (lld%s)\n",neterrno); freeaddrinfo(result); R DOE;}
  I n=strlen(kC(y)); C msg[n+5]; for(i=0;i<n+1;i++){msg[i]=kC(y)[i];}
  msg[n]='\r'; msg[n+1]='\n'; msg[n+2]='\r'; msg[n+3]='\n'; msg[n+4]='\0';
  if(send(sockfd, msg, strlen(msg), 0)==-1){O("errno:%d\n",errno); r=closesocket(sockfd); if(r)R FE; freeaddrinfo(result); R WE;}
  C buf[20000]; n=recv(sockfd,buf,20000,0); r=closesocket(sockfd); if(r)R FE;
  K z=newK(n==1?3:-3,n); memcpy(kC(z),buf,n);
  freeaddrinfo(result);
  R(n)?z:_n(); }

#endif

Z K run(K x) {
  S line=kC(x), argvL[64], argvP[64]; I i,fWait=1;
  parse(line,argvL,';');
  i=0; while(argvL[i]!=NULL) {
    parse(argvL[i],argvP,' ');
    if(argvL[1]==NULL && (strcmp(argvP[0],"echo")!=0))fWait=0;
    execute(argvP,fWait); i++; }
  R _n(); }

K _3d(K x,K y) {      //'async' TCP
  if(3==ABS(xt)) R _5d_(x,y,0); // f 5: x fast logging
  if(4==xt) R!**kS(x)?run(y):_5d_(x,y,0);
  P(1!=xt, TE)
  R _3d_(x,y); }

K _4d(K x,K y) {      //see _3d
  if (4==xt && !**kS(x) && -3==y->t) { R popen_charvec(kC(y)); } // `4:"ls" -> lines from popen("ls", "r"), blocking
  if(1==xt){
    I sockfd=*kI(x); P(-1==ksender(sockfd,y,1),DOE)   K z=0;
    #ifndef WIN32
    while((2!=fer)&&!(z=read_tape(sockfd,sockfd,1))){}
    #else
    while((2!=fer)&&!(z=read_tape(FD_SETSIZE,sockfd,1))){}
    #endif
    P(z==(K)-1,DOE)
    P(!z,0) R z;}
  if(-4==xt && 2==xn) R _4d_(kS(x)[0],kS(x)[1],y);      //(`"www.google.com";`http) or (`"173.194.43.80";`http)
  if(0==xt && 2==xn && 4==kK(x)[0]->t && 1==kK(x)[1]->t && 0<=*kI(kK(x)[1])){  //`"www.google.com";80) or (`"173.194.43.80";80)
    C port[6]; int n=snprintf(port,6,"%lld",*kI(kK(x)[1])); if(n>=6) R WE;
    R _4d_(*kS(kK(x)[0]),port,y); }
  R TE; }

K _4m(K x) {R Ki(x->t);}

K _5m(K x) {
  K z;
  U(z=newK(-3,0))
  printAtDepth(&z,x,0,0,0,0);
  R z; }

//TODO Does 5:d need a filesize double? Trunc replace O_Creat? In other numeric i/o verbs? Note: trunc doesn't necessarily reserve disk space so can still have disk err
K _5d_(K x,K y,I dosync) {
  //TODO: what if a file is mapped using 1: read and I use 5: write to append to it? does my variable holding the 1: map change?
  //K3.2 5:dyadic can create files for all types except +1 (uses 1:dyadic). +1 maybe a bug? fixed here
  //       TODO: update: it's not a bug, see K2.9   f 5:n   truncate file to n items
  //K3.2 5:dyadic can add to files for <=0 only. added list/vector must be exact same type (0==0, -1==-1, ...)
  //we add support for type5 dictionaries, easy to turn off, but keep in mind .((`a;1);(`b;2);(`a;3)) happens but d[`a]=1 as expected

  //can't write symbols/chars efficiently if #bytes rounded up. for this reason switched to using MAX(.,4*sizeof(I)) instead of nearI(.)

  //Largely Copy/pasted from 2:monadic
  if(4!=xt && 3!=ABS(xt)) R 0;//TODO: type error

  I f=binaryOpen(x,O_RDWR);
  if(f<0)R _1d_write(x,y,1);
  struct stat st;
  I h[4];
  if(fstat(f,&st)||st.st_size<(I)sizeof(h)||(uintmax_t)st.st_size>PTRDIFF_MAX
     ||read(f,h,sizeof(h))!=sizeof(h)||h[0]!=-3||h[3]<0){close(f);R NE;}
  I s=st.st_size,ft=h[2],fn=h[3];
  if((yt>0&&yt!=5)||ft!=yt){close(f);R TE;}
  if(-3<=ft&&ft<=-1){
    I extra=-3==ft;
    if(s-(I)sizeof(h)<extra||fn>(s-(I)sizeof(h)-extra)/bp(ft)
       ||s!=(I)sizeof(h)+fn*bp(ft)+extra){close(f);R NE;}
  }
  I b=disk(y)-(I)sizeof(h)-(-3==yt);
  if(b<0||b>II-s||yn>II-fn||(uI)(s+b)>SIZE_MAX){close(f);R NE;}
  I n=s+b;
  if(ftruncate(f,n)){close(f);R SE;}
  S v=mmap(0,n,PROT_WRITE,MAP_SHARED,f,0);
  I res=close(f);
  P(MAP_FAILED==v,SE)
  if(res){munmap(v,n);R FE;}

  I*w=(I*)v;
  w[3]=fn+yn;

  I r=0;
  V d=v+s;
  //This is copy/pasted from 1:dyadic, with subtle differences (x->y, -3 char '\0')
  if(0==yt||5==yt) DO(yn, r+= wrep(kK(y)[i],d+r,1) )
  else if(-4==yt) DO(yn, s=1+strlen(kS(y)[i]); memcpy(d+r,kS(y)[i],s); r+=s )
  else if(-3==yt) memcpy(d-1,kC(y),yn+1); // include the new terminator
  else if(-2==yt)  memcpy(d,ke(y),y->n*sizeof(F));
  else if(-1==yt)  memcpy(d,ke(y),y->n*sizeof(I));

  if(dosync)msync(v,n,MS_SYNC|MS_INVALIDATE); //slow,but necessary
  res=munmap(v,n); if(res)R UE;

  R Ki(fn+yn); //mm/o
}
K _5d(K x,K y) { R _5d_(x,y,1); }

K _6m(K x) { R readVector(x,-3);} //Believe 6:"file.K" to be equivalent to "c"1:"file.K"

Z K readVector(K x,I t) { //This is largely copy/pasted from 0:. Written only for -1,-2,-3
  P(4!=xt && 3!=ABS(xt), TE)

  I s; P(stat_sz(CSK(x),&s),SE)

  I f=open(CSK(x),0);
  P(f<0, DOE)
  S v;
  if(!s){close(f);R newK(t,0);}

  if(MAP_FAILED==(v=mmap(0,s,PROT_READ,MAP_SHARED,f,0))){close(f);R SE;}
  I r=close(f); if(r)R FE;

  K z=newK(t,ceil(s/(F)bp(t)));//TODO: oom (unmap, etc.)
  memcpy(ke(z),v,s); //K3.2 on -1 and 2 leave garbage here for files not a multiple of sizeof(I) or sizeof(F)
  r=munmap(v,s); if(r)R UE;
  R z;
}


K _6d(K a,K b) {  //A lot of this is copy/paste from 0: dyadic write
  //K3.2 bug:  (,`) 6: "chars" -> prints ": No such device or address"
  //TODO?  (1.0) 6: "data" -> stop

  // -this is a lot like 0: write without the newline business
  // -if the first argument is an enlisted sym(4) or enlisted -3 then this is append
  // and not overwrite  (,`a) 6: "aaa"  or (,"abc") 6: "aaa"
  I append = 0;

  K c=a;
  if(0==a->t && 1==a->n) {append=1; c=kK(a)[0];}
  else if (-4==c->t && 1==c->n) append = 1;

  if(4!=c->t && 3!=ABS(c->t) && (!append && -4==c->t))R 0; //TODO: err? (1)6:"a" -> nothing,  (1.0 or `a`b) 6: "a" -> stop

  I t=b->t, n=b->n;
  P(3!=ABS(t),TE)

  S m=CSK(c); //possible inputs reaching this point: 4,3,-3, and -4 (size 1)

  I f=m[0]?open(m,O_RDWR|O_CREAT|(append ?0:O_TRUNC),07777):1; //stdout if m is ` or "" or "\000..."
  I e=0;
  if(append && m[0]) //below 'open' : don't fail if file didn't exist prior to this append
    P(stat_sz(m,&e),SE)

  P(f<0,SE)
  I r;
  if(1==f) {r=write(f,kC(b),n); if(r!=n)R WE;}       //write to stdout on empties
  else {                       //write to mmap'd file
    if(ftruncate(f,e+n)){close(f);R SE;}
    if(!n){R close(f)?FE:_n();}
    S v=mmap(0,e+n,PROT_WRITE,MAP_SHARED,f,0);
    r=close(f);
    P(MAP_FAILED==v,SE)
    if(r){munmap(v,e+n);R FE;}
    memcpy(v+e,kC(b),n);
    msync(v,e+n,MS_SYNC|MS_INVALIDATE); //keep msync for _6d ??? see issue 163
    r=munmap(v,e+n); if(r)R UE; }

  R _n();
}

#ifndef WIN32

//TODO: Manual's section on interprocess communication. {-h, .m.u, .m.c, .m.g, .m.s, .m.h}
K _3m(K x) {
  if(1==xt){I i=close(*kI(x)); R i?DOE:_n();} // 3: 1
  else P(xt|| xn!=2 || kK(x)[0]->t!=4 || kK(x)[1]->t!=1, TE)
  //3:`"999.999.999.999",1234   // same host: 3:`,1234
  S host=CSK(*kK(x)), errstr;
  char port[256];
  snprintf(port,256,"%lld",*kI(kK(x)[1]));

  int sockfd, rv;  struct addrinfo hints, *servinfo, *p; I r;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;

  if ((rv=getaddrinfo(host, port, &hints, &servinfo))) { fprintf(stderr, "conn: %s\n", gai_strerror(rv)); R DOE; }
  // loop through all the results and connect to the first we can
  for(p = servinfo; p != NULL; p = p->ai_next)
    if ((sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol)) == -1) {  continue; } //perror("client: socket");
    else if (connect(sockfd, p->ai_addr, p->ai_addrlen) == -1) { errstr=strerror(errno); r=close(sockfd); if(r)R FE; continue; }
      //perror("client: connect");
    else break;

  if (!p) { fprintf(stderr, "conn: failed to connect (%s)\n", errstr);freeaddrinfo(servinfo); R DOE; }

  //char s[INET6_ADDRSTRLEN];
  //inet_ntop(p->ai_family, get_in_addr((struct sockaddr *)p->ai_addr), s, sizeof s);
  //O("client: connecting to %s\n", s);
  I yes=1;
  setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(I));//disable nagle

  #if defined(__MACH__) && defined(__APPLE__) || defined(__FreeBSD__)  || defined(__NetBSD__)
  setsockopt(sockfd, SOL_SOCKET,  SO_NOSIGPIPE,&yes, sizeof(I));
  #endif

  freeaddrinfo(servinfo);

  //Z C m[ 8]; if(-1==sendall(sockfd,(S)&m,sizeof m))R DOE; //not really sure what this handshake is for, 32-bit K3.2 requires it

  wipe_tape(sockfd);
  R Ki(sockfd);
}

#else

//TODO: Manual's section on interprocess communication. {-h, .m.u, .m.c, .m.g, .m.s, .m.h}
K _3m(K x) {
  if(1==xt){I i=closesocket(*kI(x)); R i?DOE:_n();} // 3: 1
  else P(xt|| xn!=2 || kK(x)[0]->t!=4 || kK(x)[1]->t!=1, TE)
  //3:`"999.999.999.999",1234   // same host: 3:`,1234
  S host=CSK(*kK(x));
  char port[256];
  snprintf(port,256,"%lld",*kI(kK(x)[1]));
  int rv; struct addrinfo *servinfo = NULL, *p = NULL, hints;
  ZeroMemory( &hints, sizeof(hints));
  hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;

  if((rv=getaddrinfo(host, port, &hints, &servinfo))){O("getaddrinfo failed:%d\n", rv); exit(4);}
  //else O("getaddressinfo OK\n");

  SOCKET sockfd = INVALID_SOCKET;

  // loop through all the results and connect to the first we can
  for(p = servinfo; p != NULL; p = p->ai_next)
    if(INVALID_SOCKET==(sockfd=socket(p->ai_family,p->ai_socktype,p->ai_protocol))){
      O("client socket(): %ld\n", WSAGetLastError()); continue; }
    else if(-1==connect(sockfd, p->ai_addr, p->ai_addrlen)){
      O("client connect(): %d\n", WSAGetLastError());
      rv=closesocket(sockfd); if(rv)R FE; continue; }
    else break;

  if (!p) { fprintf(stderr, "conn: failed to connect (%d)\n", WSAGetLastError());freeaddrinfo(servinfo); R DOE; }
  I yes=1; setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, (cS)&yes, sizeof(I));//disable nagle
  freeaddrinfo(servinfo);

  wipe_tape(FD_SETSIZE);
  R Ki(sockfd);
}

#endif
