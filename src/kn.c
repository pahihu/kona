/* networking */

#include "incs.h"
#include "k.h"
#include "km.h"
#include "kn.h"
#include "ks.h"
#ifdef KONA_GUI
#include "gui.h"
#endif
#include <stdint.h>

#if defined(__OpenBSD__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__ANDROID__)
#include <sys/socket.h>
#include <netinet/in.h>
#endif

#ifndef WIN32
#include <netinet/tcp.h> //#include <sys/socket.h> //#include <netinet/in.h>
#define  closesocket  close
#endif
M0 CP[FD_SETSIZE]; // inbound connection pool

K KONA_WHO,KONA_PORT,KONA_CLIENT;

void nfinish()
{
#ifdef WIN32
  extern SOCKET listener;
  if (listener!=INVALID_SOCKET) {
    closesocket(listener); listener=INVALID_SOCKET;
  }
  WSACleanup();
#endif
}

I ninit()
{
  static I _done = 0;

  if (!_done) {
#ifdef WIN32
    WSADATA wsaData;
    int err = WSAStartup(MAKEWORD(2,2), &wsaData);
    if(err != 0){O("WSAStartup failed with error: %d\n",err);exit(1);}
    if(LOBYTE(wsaData.wVersion) != 2 || HIBYTE(wsaData.wVersion) != 2)
      { O("Could not find useable version of Winsock.dll\n"); exit(1); }
    atexit(nfinish);
#endif
    _done = 1;
  }
  R _done;
}


void *get_in_addr(struct sockaddr *sa) {   //get sockaddr, IPv4 or IPv6
  if (sa->sa_family == AF_INET) R &(((struct sockaddr_in*)sa)->sin_addr);
  R  &(((struct sockaddr_in6*)sa)->sin6_addr); }

// recv/send use int-sized chunks on Winsock. Do not lose partial transfers
// or let a disconnected peer terminate the interpreter with SIGPIPE.
Z I net_interrupted(void) {
#ifdef WIN32
  R WSAGetLastError()==WSAEINTR;
#else
  R errno==EINTR;
#endif
}

I net_recv(I fd,S buf,I n) {
  I r;
  do {r=recv(fd,buf,(int)MIN(n,INT_MAX),0);} while(r<0 && net_interrupted());
  R r;
}

I sendall(I fd,S buf,I n) {
  I r;
  while(n>0){
#ifdef MSG_NOSIGNAL
    r=send(fd,buf,(int)MIN(n,INT_MAX),MSG_NOSIGNAL);
#else
    r=send(fd,buf,(int)MIN(n,INT_MAX),0);
#endif
    if(r<0 && net_interrupted())continue;
    if(r<=0)R -1;
    buf+=r; n-=r;
  }
  R 0;
}

void net_options(I fd) {
  int yes=1;
  setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,(cS)&yes,sizeof(yes));
#ifdef SO_NOSIGPIPE
  setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,(cS)&yes,sizeof(yes));
#endif
}

I net_close(I fd) {R closesocket(fd);}

I net_connect(S host,S port) {
  struct addrinfo hints,*ai,*p;
  I fd=-1;
  memset(&hints,0,sizeof(hints));
  hints.ai_family=AF_UNSPEC; hints.ai_socktype=SOCK_STREAM;
  if(getaddrinfo(*host?host:"localhost",port,&hints,&ai))R -1;
  for(p=ai;p;p=p->ai_next){
    fd=socket(p->ai_family,p->ai_socktype,p->ai_protocol);
#ifdef WIN32
    if(fd==(I)INVALID_SOCKET){fd=-1;continue;}
#else
    if(fd==-1)continue;
#endif
    if(!connect(fd,p->ai_addr,p->ai_addrlen)){net_options(fd);break;}
    net_close(fd);fd=-1;
  }
  freeaddrinfo(ai);
  R fd;
}

// Decode a copy of the header; the serialized bytes must remain in their
// original byte order for _db.
I net_length(M1 *m) {
  I one=1,n=m->n;
  if(m->a!=0 && m->a!=1)R -1;
  if(m->a!=*(S)&one)n=bswapI(n);
  if(n<2*(I)sizeof(I) || n>LLONG_MAX-(I)sizeof(M1)-4*(I)sizeof(I)
     || (uI)n>SIZE_MAX-sizeof(M1)-4*sizeof(I))R -1;
  R n;
}

Z void reset_frame(M0 *p) {
  I a=p->a; cd(p->k); memset(p,0,sizeof(*p));p->a=a;
}

I wipe_tape(I i) {
  if(pthread_mutex_lock(&execute_mutex))abort();
  reset_frame(CP+i);
  if(pthread_mutex_unlock(&execute_mutex))abort();
  R 0;
}

// Return -1 on EOF/error, 0 for an incomplete frame or 1 for a complete one.
// Read at most the bytes outstanding in this frame, even when the next
// frame is already queued in the socket.
Z I read_frame(M0 *p,I fd,I response) {
  I m=sizeof(M1),n,r;
  if(p->r<m){
    r=net_recv(fd,(S)&p->m1+p->r,m-p->r);
    if(r<=0)R -1;
    p->r+=r;
    if(p->r<m)R 0;
    n=net_length(&p->m1);
    // Limit a single received frame to 256 MiB before allocating memory.
    if(n<0 || n>256*1024*1024 || (response?p->m1.d!=2:(p->m1.d!=0 && p->m1.d!=1)))R -1;
    p->k=newK(-3,m+n);
    if(!p->k)R -1;
    memcpy(kC(p->k),&p->m1,m);
    R 0;
  }
  n=p->k->n-p->r;
  r=net_recv(fd,kC(p->k)+p->r,n);
  if(r<=0)R -1;
  p->r+=r;
  R p->r==p->k->n;
}

K read_response(I fd) {
  M0 p={0};
  I r; K h=0,z=0;
  while(!(r=read_frame(&p,fd,1))){}
  if(r>0)h=_db(p.k);
  reset_frame(&p);
  if(!h || h->t || h->n!=2 || kK(h)[0]->t!=1)goto bad;
  K status=kK(h)[0],value=kK(h)[1];
  if(!*kI(status))z=ci(value);
  else if(*kI(status)==1 && ABS(value->t)==3)kerr(kC(value));
  else goto bad;
  cd(h);
  R z;
bad:
  cd(h);net_close(fd);R DOE;
}

Z K modified_execute(K x) {
  if(4==xt || 3==ABS(xt))R X(CSK(x));
  if(!xt && xn>0)R vf_ex(offsetDot,x);
  R ci(x);
}

Z void close_tape(I i,I fd) {
  wipe_tape(i); CP[i].a=0;
  FD_CLR(fd,&master);net_close(fd);
  K x=*denameS(".",".m.c",0);
  if(6==xt)R;
  if(3!=ABS(xt)){O("type error\n");R;}
  ci(x);K z=KX(x);cd(z);cd(x);
}

// The HTTP hook is a line-oriented interface, not a full HTTP parser.
// Accumulate lines per connection and pass literal K strings, never source.
Z I read_http(I i,I fd) {
  M0 *p=CP+i;
  C buf[4096]; I n=net_recv(fd,buf,sizeof(buf));
  if(n<=0)R -1;
  K h=*denameS(".",".m.h",0);
  if(6==h->t){sendall(fd,buf,n);R -1;}
  if(7!=h->t || 3!=h->n){S msg=".m.h is not type 7-3";sendall(fd,msg,strlen(msg));R -1;}
  I na=valence(&h);
  if(na<1 || na>3)R -1;
  if(!p->k)p->k=newK(-3,0);
  if(!p->k || p->k->n+n>65536 || !kapn(&p->k,buf,n))R -1;
  S start=kC(p->k),end=start+p->k->n,lines[3],ends[3];
  DO(na,lines[i]=start;S e=memchr(start,'\n',end-start);if(!e)R 0;
        ends[i]=e>start && e[-1]=='\r'?e-1:e;start=e+1;)
  K args=newK(0,na);if(!args)R -1;
  DO(na,K a=newK(-3,ends[i]-lines[i]);if(!a){cd(args);R -1;}
        memcpy(kC(a),lines[i],a->n);kK(args)[i]=a;)
  ci(h);K z=dot(h,args);cd(h);cd(args);
  if(z){
    C out[128];I len=0;
    if(ABS(z->t)==3)sendall(fd,kC(z),z->n);
    else if(z->t==1)len=snprintf(out,sizeof(out),"%lld",*kI(z));
    else if(z->t==2)len=snprintf(out,sizeof(out),"%f",*kF(z));
    else len=snprintf(out,sizeof(out),"NYI: .m.h result of that type and count");
    if(len>0)sendall(fd,out,MIN(len,(I)sizeof(out)-1));
    cd(z);
  }
  R -1;
}

K read_tape(I i,I fd) {
  // All K allocations, callbacks and connection context are protected from
  // console/timer evaluation (the mutex is recursive).
  if(pthread_mutex_lock(&execute_mutex))abort();
  I oldw=*kI(KONA_WHO),oldc=*kI(KONA_CLIENT),r=0,msg_type;
  *kI(KONA_WHO)=fd;*kI(KONA_CLIENT)=CP[i].a;
  if(HTTP_PORT){r=read_http(i,fd);goto done;}
  r=read_frame(CP+i,fd,0);
  if(r<=0)goto done;
#ifdef KONA_GUI
  gui_ipc_before_eval();
#endif
  msg_type=CP[i].m1.d;
  K h=_db(CP[i].k);wipe_tape(i);
  if(!h){r=-1;goto done;}
  K m=*denameS(".",msg_type?".m.g":".m.s",0);
  ci(m);K z=6==m->t?modified_execute(h):at(m,h);cd(m);
  cd(h);
  if(msg_type){
    K u=newK(0,2);
    K status=newK(1,1);if(status)*kI(status)=!z;
    if(!z){z=newK(-3,strlen(errmsg));if(z)memcpy(kC(z),errmsg,z->n);}
    if(u && status && z){kK(u)[0]=status;kK(u)[1]=z;r=ksender(fd,u,2);cd(u);}
    else {cd(u);cd(status);cd(z);r=-1;}
  }else{
    if(!z)O("%s error\n",errmsg);
    cd(z);r=0;
  }
done:
  if(r<0){
#ifdef KONA_GUI
    gui_ipc_before_eval();
#endif
    close_tape(i,fd);
  }
  kerr("undescribed");fer=0;
  *kI(KONA_WHO)=oldw;*kI(KONA_CLIENT)=oldc;
  if(pthread_mutex_unlock(&execute_mutex))abort();
  R r<0?(K)-1:0;
}
