#include "incs.h"
#include "k.h"
#include "kc.h"
#include "getline.h"
#include "km.h"
#include "ks.h"
#include "p.h"
#include "kr.h"
#ifdef WIN32
#include <windows.h>
#endif

/* .kr schema v1: magic, little-endian dispatch ABI, payload length,
 * FNV-1a checksum, portable value payload. All lengths are bounded before
 * allocation. Changing opcode meanings/layout requires a format bump. */
Z const UC magic[8]={'K','O','N','A','K','R',1,0};
Z uI hashBytes(uI h,const void *v,size_t n){
  const UC *p=v;while(n--){h^=*p++;h*=1099511628211ULL;}R h;
}
#define KR_HASH 14695981039346656037ULL
Z void le64(UC *p,uI n){DO(8,p[i]=(UC)(n>>(8*i)))}
Z uI un64(const UC *p){uI n=0;DO(8,n|=(uI)p[i]<<(8*i))R n;}
Z uI dispatchABI(void){
  uI h=KR_HASH;UC buf[8];
  DO(DT_SIZE,TR *r=DT+i;
    le64(buf,r->arity);h=hashBytes(h,buf,8);
    le64(buf,r->adverbClass);h=hashBytes(h,buf,8);
    S s=r->text?r->text:"";h=hashBytes(h,s,strlen(s)+1))
  R h;
}
I krSuffix(S path,S suffix){
  size_t n=strlen(path),m=strlen(suffix);
  R n>=m && !strcmp(path+n-m,suffix);
}

typedef struct {UC *data;size_t n,cap;} Buffer;
Z I put(Buffer *b,const void *v,size_t n){
  if(n>KR_MAX_BYTES-b->n)R 0;
  if(b->n+n>b->cap){
    size_t cap=b->cap?b->cap:4096;
    while(cap<b->n+n)cap*=2;
    UC *p=realloc(b->data,cap);if(!p)R 0;
    b->data=p;b->cap=cap;
  }
  if(n)memcpy(b->data+b->n,v,n);
  b->n+=n;R 1;
}
Z I put64(Buffer *b,uI x){UC p[8];le64(p,x);R put(b,p,8);}
Z I encode(Buffer *b,K x,I depth){
  if(!x || depth>32 || x->n<0 || x->n>KR_MAX_BYTES || x->t < -4 || x->t>6 || x->t==5)R 0;
  UC tag=(UC)(x->t+4);
  if(!put(b,&tag,1) || !put64(b,x->n))R 0;
  if(!x->t){DO(x->n,if(!encode(b,kK(x)[i],depth+1))R 0)}
  else if(ABS(x->t)==1){DO(x->n,if(!put64(b,(uI)kI(x)[i]))R 0)}
  else if(ABS(x->t)==2){DO(x->n,uI bits;memcpy(&bits,kF(x)+i,8);if(!put64(b,bits))R 0)}
  else if(ABS(x->t)==3)R put(b,kC(x),x->n);
  else if(ABS(x->t)==4){DO(x->n,size_t n=strlen(kS(x)[i]);if(!put64(b,n)||!put(b,kS(x)[i],n))R 0)}
  else if(x->t!=6)R 0;
  R 1;
}
typedef struct {const UC *p,*end;size_t budget;} Reader;
Z I take(Reader *r,void *v,size_t n){
  if(n>(size_t)(r->end-r->p))R 0;
  if(v && n)memcpy(v,r->p,n);
  r->p+=n;R 1;
}
Z I take64(Reader *r,uI *n){UC p[8];if(!take(r,p,8))R 0;*n=un64(p);R 1;}
Z K decode(Reader *r,I depth){
  UC tag;uI count;
  if(depth>32 || !take(r,&tag,1) || tag>10 || tag==9 || !take64(r,&count))R 0;
  I t=(I)tag-4;
  if(count>KR_MAX_BYTES || (t>0 && count!=1))R 0;
  size_t n=(size_t)count,remain=(size_t)(r->end-r->p);
  size_t min=t==0?9:ABS(t)==3?1:t==6?0:8;
  if(min && n>remain/min)R 0;
  size_t bytes=n*(ABS(t)==3?1:8)+64;
  if(bytes>r->budget)R 0;
  r->budget-=bytes;
  if(t==6)R _n();
  K x=newK(t,n);U(x)
  if(t==0){DO(n,kK(x)[i]=decode(r,depth+1);if(!kK(x)[i]){cd(x);R 0;})}
  else if(ABS(t)==1 || ABS(t)==2){DO(n,uI bits;if(!take64(r,&bits)){cd(x);R 0;}memcpy(kI(x)+i,&bits,8))}
  else if(ABS(t)==3){if(!take(r,kC(x),n)){cd(x);R 0;}}
  else if(ABS(t)==4){DO(n,uI len;
    if(!take64(r,&len) || len>(uI)(r->end-r->p) || len>KR_MAX_ENTRY ||
       memchr(r->p,0,(size_t)len)){cd(x);R 0;}
    kS(x)[i]=spn((S)r->p,(unsigned)len);if(!kS(x)[i]){cd(x);R 0;}r->p+=len)}
  R x;
}
Z I publish(S path,Buffer *b){
  if(strlen(path)>PATH_MAX-40)R 0;
  C tmp[PATH_MAX+1];int fd=-1;
  DO(128,snprintf(tmp,sizeof(tmp),"%s.tmp.%ld.%lld",path,(long)getpid(),i);
    fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL
#ifdef WIN32
            |O_BINARY
#endif
            ,0600);
    if(fd>=0)break;if(errno!=EEXIST)R 0;)
  if(fd<0)R 0;
  FILE *f=fdopen(fd,"wb");if(!f){close(fd);unlink(tmp);R 0;}
  UC header[32];memcpy(header,magic,8);le64(header+8,dispatchABI());
  le64(header+16,b->n);le64(header+24,hashBytes(KR_HASH,b->data,b->n));
  I ok=fwrite(header,1,32,f)==32 && fwrite(b->data,1,b->n,f)==b->n;
  if(fclose(f))ok=0;
#ifdef WIN32
  if(ok)ok=MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING)!=0;
#else
  if(ok)ok=rename(tmp,path)==0;
#endif
  if(!ok)unlink(tmp);
  R ok;
}
K krReadFile(S path){
  FILE *f=fopen(path,"rb");if(!f)R FE;
  UC header[32];UC *payload=0;K records=0;
  if(fread(header,1,32,f)!=32 || memcmp(header,magic,8) ||
     un64(header+8)!=dispatchABI() || un64(header+16)>KR_MAX_BYTES)goto bad;
  size_t n=(size_t)un64(header+16);
  if(!n || !(payload=malloc(n)))goto bad;
  if(fread(payload,1,n,f)!=n || fgetc(f)!=EOF || ferror(f) ||
     hashBytes(KR_HASH,payload,n)!=un64(header+24))goto bad;
  Reader r={payload,payload+n,KR_MAX_BYTES*4ULL};
  records=decode(&r,0);
  if(!records || r.p!=r.end || records->t || records->n>KR_MAX_RECORDS)goto bad;
  DO(records->n,if(!krValidateEntry(kK(records)[i]))goto bad)
  free(payload);fclose(f);R records;
bad:
  cd(records);free(payload);fclose(f);R kerr("kr format");
}

/* Group source exactly as the script reader does. No source entry is
 * executed, including commands, nested loads, expressions or callbacks. */
K krCompileFile(S source,S destination){
  FILE *f=fopen(source,"rb");if(!f)R FE;
  S line=0,entry=0;I n=0,first=1,cap=0,ok=0;
  PDA p=0;Buffer b={0};size_t total=0;uI count=0;
  // Emit each portable record immediately and release its K objects.
  // Reserve the root list count, filled in only after the scan succeeds.
  UC listTag=4;
  if(!put(&b,&listTag,1) || !put64(&b,0))goto cleanup;
  for(;;){
    I c=getline_(&line,&cap,f);
    if(c<0){if(ferror(f) || n)goto cleanup;break;}
    if((size_t)c>KR_MAX_BYTES-total)goto cleanup;
    total+=c;
    if(first && c>=2 && line[0]=='#' && line[1]=='!'){first=0;free(line);line=0;cap=0;continue;}
    first=0;
    if(c==2 && line[0]=='\\' && line[1]=='\n'){free(entry);entry=0;n=0;break;}
    if((size_t)c>KR_MAX_ENTRY-(size_t)n || appender(&entry,&n,line,c))goto cleanup;
    free(line);line=0;cap=0;
    I state=complete(entry,n,&p,0);
    if(state==1)continue;
    if(state)goto cleanup;
    pdafree(p);p=0;
    if(n && entry[n-1]=='\n')entry[--n]=0;
    S start=entry;while(*start==' ')start++;
    if(start!=entry)memmove(entry,start,strlen(start)+1);
    extern S recur(S);
    S fixed=recur(entry);if(fixed){free(entry);entry=fixed;}
    K record=krCompileEntry(entry);
    if(!record || count>=KR_MAX_RECORDS || !encode(&b,record,1)){cd(record);goto cleanup;}
    count++;cd(record);free(entry);entry=0;n=0;
  }
  le64(b.data+1,count);
  if(!publish(destination,&b))goto cleanup;
  ok=1;
cleanup:
  if(p)pdafree(p);
  free(line);free(entry);free(b.data);fclose(f);
  if(!ok)R kerr("kr compile");
  R _n();
}
