#include <stdio.h>
#include <string.h>
#ifndef WIN32
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "kona.h"

static int pass,fail;
#define TEST(e) do{if(e)pass++;else{fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#e);fail++;}}while(0)
static K add(K a,K b){if(a->t!=1 || b->t!=1)return kerr("type");return gi(Ki(a)+Ki(b));}
static K recur(K a){return ksk("{x*x}",a);}
#ifndef WIN32
static int called;
static I ready(I fd){char c; if(read((int)fd,&c,1)==1 && c=='x')called++;return 0;}
#endif
int main(void){
  K a=ksk("",0);TEST(a && a->t==6);cd(a);
  a=ksk("",0);TEST(a && a->t==6);cd(a);
  a=ksk("2+3",0);TEST(a && a->t==1 && Ki(a)==5);cd(a);
  K args=gnk(2,gi(20),gi(22));
  a=ksk("{x+y}",args);TEST(a && a->t==1 && Ki(a)==42);cd(a);
  a=ksk("{x*y}",args);TEST(a && a->t==1 && Ki(a)==440);cd(a);cd(args);
  a=gi(9);K b=ksk("{x*x}",a);TEST(b && Ki(b)==81 && Ki(a)==9);cd(a);cd(b);
  a=gpn("a\0b",3);TEST(a && a->n==3 && !memcmp(KC(a),"a\0b",3));cd(a);
  a=gpn("abc",3);TEST(a && a->n==3 && !memcmp(KC(a),"abc",3));cd(a);
  a=gpn(0,0);TEST(a && a->n==0);cd(a);
  a=gpn("abc",-1);TEST(!a);cd(a);
  TEST(jd(20350101)==0 && dj(0)==20350101);
  TEST(dj(jd(20240229))==20240229);
  K d=gtn(5,1);KK(d)[0]=gsk("v",gi(7));a=ksk("{x@`v}",d);TEST(a && Ki(a)==7);cd(a);cd(d);
  TEST(!sfn("capadd",(K(*)())add,2));
  a=ksk("capadd[12;30]",0);TEST(a && a->t==1 && Ki(a)==42);cd(a);
  a=ksk("p:capadd[10;];p[32]",0);TEST(a && a->t==1 && Ki(a)==42);cd(a);
  TEST(!sfn("caprecur",(K(*)())recur,1));
  a=ksk("caprecur 6",0);TEST(a && a->t==1 && Ki(a)==36);cd(a);
  a=ksk("f:{a:x+1;caprecur[a]+a};f[3]",0);TEST(a && a->t==1 && Ki(a)==20);cd(a);
  args=gnk(0);a=ksk("{[]42}",args);TEST(a && a->t==1 && Ki(a)==42);cd(a);cd(args);
  a=ksk("capadd[1;`x]",0);TEST(!a);cd(a);
  a=ksk("capadd[1;2]",0);TEST(a && Ki(a)==3);cd(a);
  TEST(sfn("bad",(K(*)())add,8)==-1);
#ifndef WIN32
  int fd[2];if(socketpair(AF_UNIX,SOCK_STREAM,0,fd)==0){
    TEST(!sdf(-fd[0],(I(*)())ready));TEST(kpoll(0)==0);
    TEST(write(fd[1],"x",1)==1);TEST(kpoll(100)==1 && called==1);
    TEST(!scd(fd[0]));TEST(kpoll(0)==0);close(fd[1]);
  }else TEST(0);
#endif
  printf("C API: %d passed, %d failed\n",pass,fail);return !!fail;
}
