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

/* .kr schemas v1/v2: magic, little-endian dispatch ABI, payload length,
 * FNV-1a checksum, portable value payload. All lengths are bounded before
 * allocation. Changing opcode meanings/layout requires a format bump. */
Z const UC magic[8]={'K','O','N','A','K','R',2,0};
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
/* V2 uses canonical unsigned LEB128, zigzag signed integers, and three
 * length-delimited pools. Hashes accelerate exact byte equality only.
 * Offsets, not pointers into reallocating buffers, identify pool keys. */
#define KR_MAX_POOL 1000000U
Z I putV(Buffer *b,uI v){
  UC bytes[10];size_t n=0;
  do{bytes[n++]=(UC)((v&127)|(v>=128?128:0));v>>=7;}while(v);
  R put(b,bytes,n);
}
Z uI zig(I v){R ((uI)v<<1) ^ (v<0?~(uI)0:0);}
Z I unzig(uI v){R (I)((v>>1)^((uI)0-(v&1)));}
Z I takeV(Reader *r,uI *v){
  uI x=0;
  DO(10,UC c;if(!take(r,&c,1) || (i==9 && c>1))R 0;
    x|=(uI)(c&127)<<(7*i);
    if(!(c&128)){if(i && !c)R 0;*v=x;R 1;})
  R 0;
}
Z I takeN(Reader *r,uI limit,uI *n){R takeV(r,n) && *n<=limit;}
Z I putText(Buffer *b,K x){R putV(b,x->n) && put(b,kC(x),x->n);}
typedef struct {uI hash;size_t off,n;uI id;} PoolKey; // id+1; zero is empty
typedef struct {Buffer bytes;PoolKey *keys;size_t cap,used;uI count;} Pool;
Z I poolGrow(Pool *p){
  size_t cap=p->cap?p->cap*2:32;
  PoolKey *keys=calloc(cap,sizeof(*keys));if(!keys)R 0;
  DO(p->cap,PoolKey k=p->keys[i];if(k.id){
    size_t s=(size_t)k.hash&(cap-1);while(keys[s].id)s=(s+1)&(cap-1);
    keys[s]=k;})
  free(p->keys);p->keys=keys;p->cap=cap;R 1;
}
Z I poolAdd(Pool *p,const void *data,size_t n,I share,uI *id){
  uI h=0;size_t s=0;
  if(share){
    if(!p->cap || p->used*2>=p->cap){if(!poolGrow(p))R 0;}
    h=hashBytes(KR_HASH,data,n);s=(size_t)h&(p->cap-1);
    while(p->keys[s].id){
      PoolKey *k=p->keys+s;
      if(k->hash==h && k->n==n && (!n || !memcmp(p->bytes.data+k->off,data,n))){
        *id=k->id-1;R 1;
      }
      s=(s+1)&(p->cap-1);
    }
  }
  if(p->count>=KR_MAX_POOL || !putV(&p->bytes,n))R 0;
  size_t off=p->bytes.n;
  if(!put(&p->bytes,data,n))R 0;
  *id=p->count++;
  if(share){p->keys[s]=(PoolKey){h,off,n,*id+1};p->used++;}
  R 1;
}
Z void poolFree(Pool *p){free(p->keys);free(p->bytes.data);}
typedef struct {Pool symbols,data,defs;Buffer order,scratch,record;uI count;} Encoder;
Z I putSymbol(Encoder *e,Buffer *b,S s){
  size_t n=strlen(s);uI id;
  R n<=KR_MAX_ENTRY && poolAdd(&e->symbols,s,n,1,&id) && putV(b,id);
}
Z I putNames(Encoder *e,Buffer *b,K names){
  if(!putV(b,names->n))R 0;
  DO(names->n,if(!putSymbol(e,b,kS(names)[i]))R 0)
  R 1;
}
/* Numeric scalar type determines count=1; vectors/lists carry a count.
 * Select fixed-width integer vectors when varints would be larger. */
Z I sizeV(uI x){I n=1;while(x>=128){x>>=7;n++;}R n;}
Z I encodeData(Encoder *e,Buffer *b,K x,I depth){
  if(!x || depth>16 || x->n<0 || x->n>KR_MAX_BYTES || x->t < -4 || x->t>6 || x->t==5)R 0;
  UC tag=(UC)(x->t+4);
  if(x->t==-1){
    uI bytes=0;DO(x->n,bytes+=sizeV(zig(kI(x)[i])))
    if(bytes>(uI)x->n*8)tag=11;
  }
  if(!put(b,&tag,1) || (x->t<=0 && !putV(b,x->n)))R 0;
  if(!x->t){DO(x->n,if(!encodeData(e,b,kK(x)[i],depth+1))R 0)}
  else if(ABS(x->t)==1){
    DO(x->n,if(!(tag==11?put64(b,(uI)kI(x)[i]):putV(b,zig(kI(x)[i]))))R 0)}
  else if(ABS(x->t)==2){DO(x->n,uI bits;memcpy(&bits,kF(x)+i,8);if(!put64(b,bits))R 0)}
  else if(ABS(x->t)==3)R put(b,kC(x),x->n);
  else if(ABS(x->t)==4){DO(x->n,if(!putSymbol(e,b,kS(x)[i]))R 0)}
  else if(x->t!=6)R 0;
  R 1;
}
Z I encodeProgram(Encoder *e,Buffer *b,K ir,I top,I *share){
  K ops=kK(ir)[0],pool=kK(ir)[1],names=kK(ir)[2],roles=kK(ir)[3];
  if(!putV(b,ops->n/2))R 0;
  DO(ops->n/2,I op=kI(ops)[2*i];I a=kI(ops)[2*i+1];
    // Zigzag opcode, then a low bit indicating a nonzero operand.
    if(a<0 || !putV(b,(zig(op)<<1)|(a!=0)) || (a && !putV(b,a)))R 0;)
  if(!putV(b,pool->n))R 0;
  DO(pool->n,K c=kK(pool)[i];
    if(*kI(kK(c)[0])==0){
      uI id;e->scratch.n=0;
      if(!encodeData(e,&e->scratch,kK(c)[1],0) ||
         !poolAdd(&e->data,e->scratch.data,e->scratch.n,1,&id) || !putV(b,id+1))R 0;
    }else{
      // Keep brace literals separate even when the source and immutable
      // data match: their native context, memo and activation can change.
      *share=0;
      if(!top || !putV(b,0) || !putText(b,kK(c)[1]) ||
         !putNames(e,b,kK(c)[2]) || !putNames(e,b,kK(c)[3]) ||
         !encodeProgram(e,b,kK(c)[4],0,share))R 0;
    })
  if(!putV(b,names->n))R 0;
  DO(names->n,if(!putSymbol(e,b,kS(names)[i]) || !putV(b,kI(roles)[i]))R 0)
  R putV(b,kI(roles)[names->n]);
}
Z I encodeRecord(Encoder *e,K r){
  Buffer *b=&e->record;b->n=0;
  K text=kK(r)[0],names=kK(r)[1],creates=kK(r)[2],ir=kK(r)[4];
  I share=1;uI id;
  UC flags=ir->t==6?0:1+*kI(kK(r)[3]);
  if(!putText(b,text) || !put(b,&flags,1))R 0;
  if(flags){
    if(!putV(b,names->n))R 0;
    DO(names->n,uI symbol;S s=kS(names)[i];size_t n=strlen(s);
      if(n>KR_MAX_ENTRY || !poolAdd(&e->symbols,s,n,1,&symbol) ||
         !putV(b,(symbol<<1)|kI(creates)[i]))R 0)
    if(!encodeProgram(e,b,ir,1,&share))R 0;
  }
  // Record references do not memoize execution. Every occurrence runs
  // separately, with live global resolution and the normal line boundary.
  if(e->count>=KR_MAX_RECORDS || !poolAdd(&e->defs,b->data,b->n,share,&id) ||
     !putV(&e->order,id))R 0;
  e->count++;
  R e->symbols.bytes.n+e->data.bytes.n+e->defs.bytes.n+e->order.n<=KR_MAX_BYTES;
}
Z I finishPool(Buffer *b,Pool *p){R putV(b,p->count) && put(b,p->bytes.data,p->bytes.n);}
Z I finishEncoder(Encoder *e,Buffer *b){
  R finishPool(b,&e->symbols) && finishPool(b,&e->data) &&
    finishPool(b,&e->defs) && putV(b,e->count) && put(b,e->order.data,e->order.n);
}
Z void freeEncoder(Encoder *e){
  poolFree(&e->symbols);poolFree(&e->data);poolFree(&e->defs);
  free(e->order.data);free(e->scratch.data);free(e->record.data);
}

/* Never decode a generic packed-IR K tree for V2. Instantiate the four
 * native program fields, references to owned data constants, and a fresh
 * brace template directly, then use the existing IR verifier. */
Z I budget(Reader *r,size_t n,size_t width){
  if(r->budget<64 || n>(r->budget-64)/width)R 0;
  r->budget-=64+n*width;R 1;
}
Z K allocV(Reader *r,I t,size_t n){
  if(!budget(r,n,ABS(t)==3?1:8))R 0;
  R newK(t,n);
}
Z I subReader(Reader *r,Reader *sub){
  uI n;if(!takeN(r,(uI)(r->end-r->p),&n) || n>(uI)(r->end-r->p))R 0;
  *sub=(Reader){r->p,r->p+n,r->budget};r->p+=n;R 1;
}
Z I subDone(Reader *r,Reader *sub){r->budget=sub->budget;R sub->p==sub->end;}
Z K readText(Reader *r){
  uI n;if(!takeN(r,KR_MAX_ENTRY,&n) || n>(uI)(r->end-r->p) || memchr(r->p,0,n))R 0;
  K x=allocV(r,-3,n);U(x)
  memcpy(kC(x),r->p,n);r->p+=n;R x;
}
Z K readSymbols(Reader *r){
  uI n;if(!takeN(r,KR_MAX_POOL,&n) || n>(uI)(r->end-r->p))R 0;
  K x=allocV(r,-4,n);U(x)
  DO(n,Reader sub;if(!subReader(r,&sub) || sub.end-sub.p>KR_MAX_ENTRY ||
      memchr(sub.p,0,sub.end-sub.p) || !budget(r,sub.end-sub.p,1)){cd(x);R 0;}
    kS(x)[i]=spn((S)sub.p,(unsigned)(sub.end-sub.p));if(!kS(x)[i]){cd(x);R 0;})
  R x;
}
Z I readSymbol(Reader *r,K symbols,S *s){
  uI id;if(!takeV(r,&id) || id>=(uI)symbols->n)R 0;
  *s=kS(symbols)[id];R 1;
}
Z K readNames(Reader *r,K symbols,uI max){
  uI n;if(!takeN(r,max,&n) || n>(uI)(r->end-r->p))R 0;
  K x=allocV(r,-4,n);U(x)
  DO(n,if(!readSymbol(r,symbols,kS(x)+i)){cd(x);R 0;})
  R x;
}
Z K readData(Reader *r,K symbols,I depth){
  UC tag;uI n=1;
  if(depth>16 || !take(r,&tag,1) || tag>11 || tag==9)R 0;
  I t=tag==11?-1:(I)tag-4;
  if(t<=0 && !takeN(r,KR_MAX_BYTES,&n))R 0;
  size_t min=(ABS(t)==2 || tag==11)?8:t==6?0:1;
  if(min && n>(uI)(r->end-r->p)/min)R 0;
  if(t==6)R _n();
  K x=allocV(r,t,n);U(x)
  if(!t){DO(n,kK(x)[i]=readData(r,symbols,depth+1);if(!kK(x)[i]){cd(x);R 0;})}
  else if(ABS(t)==1){
    DO(n,uI v;if(!(tag==11?take64(r,&v):takeV(r,&v))){cd(x);R 0;}
      kI(x)[i]=tag==11?(I)v:unzig(v))
  }else if(ABS(t)==2){
    DO(n,uI v;if(!take64(r,&v)){cd(x);R 0;}memcpy(kF(x)+i,&v,8))
  }else if(ABS(t)==3){memcpy(kC(x),r->p,n);r->p+=n;}
  else if(ABS(t)==4){DO(n,if(!readSymbol(r,symbols,kS(x)+i)){cd(x);R 0;})}
  R x;
}
Z K readDataPool(Reader *r,K symbols){
  uI n;if(!takeN(r,KR_MAX_POOL,&n) || n>(uI)(r->end-r->p))R 0;
  K pool=allocV(r,0,n);U(pool)
  DO(n,Reader sub;if(!subReader(r,&sub)){cd(pool);R 0;}
    kK(pool)[i]=readData(&sub,symbols,0);
    if(!kK(pool)[i] || !subDone(r,&sub)){cd(pool);R 0;})
  R pool;
}
Z K readProgram(Reader *r,K symbols,K data,I top,I *share);
Z K readFunction(Reader *r,K symbols,K data){
  // Budget the native type-7 declaration dictionaries and memo too.
  K body=readText(r);U(body)
  K params=readNames(r,symbols,KR_IR_MAX);M(params,body)
  K locals=readNames(r,symbols,KR_IR_MAX);M(locals,body,params)
  K ir=0,f=0;I share=1;
  if(params->n+locals->n<=KR_IR_MAX && budget(r,params->n+locals->n+4,256)){
    ir=readProgram(r,symbols,data,0,&share);
    if(ir)f=krMakeFunction(body,params,locals,ir);
  }
  cd(body);cd(params);cd(locals);cd(ir);R f;
}
Z K readProgram(Reader *r,K symbols,K data,I top,I *share){
  uI n;if(!takeN(r,KR_IR_MAX,&n) || !n || n>(uI)(r->end-r->p))R 0;
  K ir=allocV(r,0,4);U(ir)
  K ops=kK(ir)[0]=allocV(r,-1,2*n);M(ops,ir)
  DO(n,uI code;uI a=0;
    if(!takeV(r,&code) || ((code&1) && (!takeV(r,&a) || !a || a>(uI)II))){cd(ir);R 0;}
    kI(ops)[2*i]=unzig(code>>1);kI(ops)[2*i+1]=(I)a;)
  if(!takeN(r,KR_IR_MAX,&n) || n>(uI)(r->end-r->p)){cd(ir);R 0;}
  K pool=kK(ir)[1]=allocV(r,0,n);M(pool,ir)
  DO(n,uI id;if(!takeV(r,&id) || id>(uI)data->n){cd(ir);R 0;}
    K x=0;
    if(id)x=ci(kK(data)[id-1]);
    else if(top){*share=0;x=readFunction(r,symbols,data);}
    if(!x){cd(ir);R 0;}kK(pool)[i]=x;)
  if(!takeN(r,KR_IR_MAX,&n) || n>(uI)(r->end-r->p)/2){cd(ir);R 0;}
  K names=kK(ir)[2]=allocV(r,-4,n),roles=kK(ir)[3]=allocV(r,-1,n+1);
  if(!names || !roles){cd(ir);R 0;}
  DO(n,uI role;if(!readSymbol(r,symbols,kS(names)+i) || !takeN(r,31,&role)){cd(ir);R 0;}
    kI(roles)[i]=role;)
  uI flags;if(!takeN(r,II,&flags)){cd(ir);R 0;}kI(roles)[n]=flags;
  R ir;
}
Z K readRecord(Reader *r,K symbols,K data,I *share){
  K record=allocV(r,0,5);U(record)
  K text=kK(record)[0]=readText(r);M(text,record)
  UC flag;if(!take(r,&flag,1) || flag>2){cd(record);R 0;}
  if(!flag){DO(4,kK(record)[i+1]=_n()) R record;}
  uI n;if(!takeN(r,1024,&n) || n>(uI)(r->end-r->p)){cd(record);R 0;}
  K names=kK(record)[1]=allocV(r,-4,n),creates=kK(record)[2]=allocV(r,-1,n);
  K silent=kK(record)[3]=Ki(flag-1);
  if(!names || !creates || !silent){cd(record);R 0;}
  DO(n,uI v;if(!takeV(r,&v) || (v>>1)>=(uI)symbols->n){cd(record);R 0;}
    kS(names)[i]=kS(symbols)[v>>1];kI(creates)[i]=v&1;)
  K ir=kK(record)[4]=readProgram(r,symbols,data,1,share);
  if(!ir || !krValidateNativeEntry(record)){cd(record);R 0;}
  R record;
}
Z K decodeV2(Reader *r){
  K symbols=readSymbols(r);U(symbols)
  K data=readDataPool(r,symbols);M(data,symbols)
  K defs=0,records=0;UC *share=0;uI n;
  if(!takeN(r,KR_MAX_RECORDS,&n) || n>(uI)(r->end-r->p))goto cleanup;
  defs=allocV(r,0,n);share=calloc(n?n:1,1);
  if(!defs || !share)goto cleanup;
  DO(n,Reader sub;I reusable=1;
    if(!subReader(r,&sub))goto cleanup;
    kK(defs)[i]=readRecord(&sub,symbols,data,&reusable);
    if(!kK(defs)[i] || !subDone(r,&sub))goto cleanup;
    share[i]=reusable?2:1;)
  if(!takeN(r,KR_MAX_RECORDS,&n) || n>(uI)(r->end-r->p))goto cleanup;
  records=allocV(r,0,n);if(!records)goto cleanup;
  DO(n,uI id;if(!takeV(r,&id) || id>=(uI)defs->n || !share[id])goto invalid;
    if(share[id]==1)share[id]=0;
    kK(records)[i]=ci(kK(defs)[id]);)
  if(r->p!=r->end)goto invalid;
  goto cleanup;
invalid:cd(records);records=0;
cleanup:free(share);cd(defs);cd(data);cd(symbols);R records;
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
  if(fread(header,1,32,f)!=32 || memcmp(header,magic,6) || (header[6]!=1 && header[6]!=2) || header[7] ||
     un64(header+8)!=dispatchABI() || un64(header+16)>KR_MAX_BYTES)goto bad;
  size_t n=(size_t)un64(header+16);
  if(!n || !(payload=malloc(n)))goto bad;
  if(fread(payload,1,n,f)!=n || fgetc(f)!=EOF || ferror(f) ||
     hashBytes(KR_HASH,payload,n)!=un64(header+24))goto bad;
  Reader r={payload,payload+n,KR_MAX_BYTES*4ULL};
  if(header[6]==1){
    records=decode(&r,0);
    if(!records || r.p!=r.end || records->t || records->n>KR_MAX_RECORDS)goto bad;
    DO(records->n,if(!krValidateEntry(kK(records)[i]))goto bad)
  }else{records=decodeV2(&r);if(!records)goto bad;}
  free(payload);fclose(f);R records;
bad:
  cd(records);free(payload);fclose(f);R kerr("kr format");
}

/* Group source exactly as the script reader does. No source entry is
 * executed, including commands, nested loads, expressions or callbacks. */
K krCompileFile(S source,S destination){
  FILE *f=fopen(source,"rb");if(!f)R FE;
  S line=0,entry=0;I n=0,first=1,cap=0,ok=0;
  PDA p=0;Buffer b={0};Encoder e={0};size_t total=0;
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
    if(!record || !encodeRecord(&e,record)){cd(record);goto cleanup;}
    cd(record);free(entry);entry=0;n=0;
  }
  if(!finishEncoder(&e,&b) || !publish(destination,&b))goto cleanup;
  ok=1;
cleanup:
  if(p)pdafree(p);
  free(line);free(entry);free(b.data);freeEncoder(&e);fclose(f);
  if(!ok)R kerr("kr compile");
  R _n();
}
