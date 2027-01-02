#include "incs.h"
#include "tests.h"
#include "k.h"
#include "kc.h"
#include "km.h"
#include "ks.h"
#include "p.h"
#include "0.h"
#include "ko.h"
#include "kx.h"
#include "kr.h"
#include "vg.h"
#include "vc.h"

#ifdef DEBUG
#define SHOW(x)	showp(x,0)
#else
#define SHOW(x)	show(x)
#endif

//  Note:
//
//  To test out-of-memory handling on determininistic calls, execute the string
//  and record the number of allocations n. Then simulate out of memory,
//  running the string each time for each i < n. Allocating functions such as
//  malloc, mmap, newK(), etc. will need to be overridden with debug versions.
//  This will be significantly slower.
//

// These fixed functions are initialized lazily by the permutation test.
extern K dv_KVAR, dvl_KVAR;

Z I localCacheOnly(K f)
{
  if(!f || f->t!=7 || f->n!=3) R 0;
  K params=kK(f)[PARAMS], locals=kK(f)[LOCALS], tree=kK(f)[CACHE_TREE];
  if(!tree || tree->n!=params->n+locals->n) R 0;
  DO(tree->n,
    K e=kK(tree)[i];
    K expected=i<params->n?kK(params)[i]:kK(locals)[i-params->n];
    if(!matchI(kK(e)[0],kK(expected)[0])) R 0;
    if(i<params->n && kK(e)[1]) R 0;
  )
  R 1;
}

Z I testsIO();
Z I tests02();
Z I tests01();
Z I testsBook();

#define TC_(x, y ) {S s=ts(tp(tc(x, y))); if(test_print) fprintf(stderr, "%s:%u: TC( %s , %s ) ... %s\n", __FILE__, __LINE__, x, y, s); test_print=0; }
#define TC(x,...) TC_(#x,#__VA_ARGS__)

I passed=0, skipped=0, failed=0;
I tests=0;
I test_print=0;
F testtime;

S ts(I x){ switch(x){CS(0,R "fail";) CS(1,R "OK")  CS(2,R "skipped")}; R 0;}
I tp(I x){ switch(x){CS(0,failed++)  CS(1,passed++)CS(2,skipped++)} tests++; R x;} //process the test

I tc(S a, S b) //test comparison .  R 0,1,2
{
  if(!(tests % 50)) O("\nt:%lld",tests); //commenting this causes an error. no idea why. fflush? macro stuff? >2 args bc of "skip" ?
  if(!SC("skip",a)) R 2;

  kreci=0;

  KTREE=Kd();
  if(KONA_DEBUG)O("\ntesting: %s",b);
  K x = X(a); fer=fer1=fom=fbr=0; if(cls){cd(cls);cls=0;}
  K y = X(b); fer=fer1=fom=fbr=0; if(cls){cd(cls);cls=0;}
  I m=matchI(x,y);

  if(!m)
  {
    O("\nFailed. These are not equal:\n");
    O("%s , %s\n", a,b);
    O("********************************\n");
    show(x); fflush(stdout);
    O("--------------------------------\n");
    show(y); fflush(stdout);
    O("\n");
  }
  cd(x); cd(y);

  cd(KTREE);
  I c=0; DO(kreci, if(krec[i]) c++)
  if(!c) R m;

  O("\nFailed: Memory Leak - %s, %s \nAllocated K: %lld\nUnfreed K  : %lld\nLeak %%     : %f", a,b,kreci, c, c/(F)kreci);
  I j=-1;
  DO(c, do j++; while(!krec[j] && j < kreci); if(j>=kreci) break; K k=krec[j]; if(k){O("\nc:%lld t:%lld n:%lld | k:%p (%s:%lld)\n",rc(k),k->t,k->n,k,krecF[j],krecLN[j]); SHOW(k); } )
  R 0;
}

Z void irCheck(S name,I ok){
  if(!tp(ok))O("\nFailed: compiled function %s\n",name);
}
Z void testsIR(){
  I enabled=KONA_IR;KONA_IR=1;
  kreci=0;KTREE=Kd();
  {
  // Explicit top-level entry, no synthetic brace frame. Assert actual
  // dispatch rather than only comparing final values.
  struct {S source,expected;} topCases[]={
    {"1+2*3","7"},
    {"(+/1 2 3)+2","8"},
    {"a:10 20 30","10 20 30"},
    {"a+2","12 22 32"},
    {"a+:1","11 21 31"},
    {"a[1]","21"},
    {"a[0 2]","11 31"},
    {"(+/a)","63"},
    {"b:a+1","12 22 32"},
    {"a:4","4"},
    {"(a;b)","(4;12 22 32)"},
    {"+[2;3]","5"},
    {"g:+;g/1 2 3","6"},
    {"g:+/;g'(1 2;3 4)","3 7"},
    {"10 +/'(1 2;3 4)","13 17"},
    {"10 +/''(2 2 2#1+!8)","(3 7;11 15)"},
    {"1 2 (2*+)'3 4","8 12"},
    {"+//2 3 4#1+!24","300"},
    {"*//2 2#1+!4","24"},
    {",//((1 2;3 4);(5 6;7 8))","1 2 3 4 5 6 7 8"},
  };
  DO(AE(topCases),
    I hits=irTopHits;
    K result=X(topCases[i].source);I ran=irTopHits==hits+1;
    K expected=X(topCases[i].expected);
    irCheck(topCases[i].source,result&&expected&&matchI(result,expected)&&ran);
    cd(result);cd(expected);
  )
  K result=X("g:{x+3}");cd(result);
  I hits=irTopHits;
  result=X("g[4]");irCheck("top-level named bracket application",result&&result->t==1&&*kI(result)==7
        &&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("g 5");irCheck("top-level named prefix application",result&&result->t==1&&*kI(result)==8
        &&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("g[1]+g[2]");irCheck("multiple dynamic calls compile",result&&result->t==1&&*kI(result)==9
        &&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("a:7;a+2");irCheck("multiple top-level statements compile",result&&result->t==1&&*kI(result)==9
        &&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("a:1 2+1 2 3");irCheck("failed top-level RHS executes only once",result&&result->t==6&&fer>0
        &&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("a");irCheck("failed top-level assignment leaves previous binding",result&&result->t==1&&*kI(result)==7);cd(result);
  result=X("c:0;g:{c+:1;x+1}");cd(result);
  hits=irTopHits;
  result=X("g[9]");irCheck("top-level application executes side effects once",result&&result->t==1&&*kI(result)==10
        &&irTopHits==hits+1);cd(result);
  result=X("c");irCheck("top-level application side effect count",result&&result->t==1&&*kI(result)==1);cd(result);
  // The outer native @ now compiles, but its private dictionary-string
  // evaluation must not enter the top-level program (one hit, not two).
  hits=irTopHits;
  result=X("(.((`a;99);(`b;0))) @ \"a+1\"");
  irCheck("private dictionary expression",result&&result->t==1&&*kI(result)==100&&irTopHits==hits+1);cd(result);
  S topContext=d_;
  d_=sp(".k.toptest");
  hits=irTopHits;
  result=X("a:12");irCheck("top-level assignment in current namespace",result&&result->t==1&&*kI(result)==12&&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("a+3");irCheck("relative top-level namespace read",result&&result->t==1&&*kI(result)==15&&irTopHits==hits+1);cd(result);
  // #98: parsing a fresh source after dynamic evaluation sees its
  // assignments in the current namespace. Do not change the outer
  // parser to create a late-bound bare name as a side effect.
  result=X("x1:4;x2:9;x:2 5#\"y1:x1y2:x2\";.:'x");
  K rowValues=X("4 9");
  irCheck("dynamic rows return assigned values",result&&rowValues&&matchI(result,rowValues));
  cd(result);cd(rowValues);
  result=X("y1+y2");
  irCheck("fresh parse sees relative dynamic bindings",result&&result->t==1&&*kI(result)==13);cd(result);
  d_=topContext;
  hits=irTopHits;
  result=X(".k.toptest.a+3");irCheck("qualified top-level namespace read",result&&result->t==1&&*kI(result)==15&&irTopHits==hits+1);cd(result);
  result=X("v:10 20 30");cd(result);
  result=X("alias:v");cd(result);
  result=X("v+:1");cd(result);
  result=X("alias");irCheck("top-level numeric amendment preserves aliases",result&&result->t==-1&&result->n==3&&*kI(result)==10);cd(result);
  // Every admitted control form or amendment must actually enter IR.
  struct {S source,expected;} sequences[]={
    {"seq:7;seq+2","9"},
    {"seq:1;;seq+2","3"},
    {"seq:0;if[1;seq:9];seq","9"},
    {"seq:0;if[0;seq:9];seq","0"},
    {"seq:0;:[1;seq:3;seq:9];seq","3"},
    {"seq:0;:[0;seq:3;seq:9];seq","9"},
    {"seq:0;do[5;seq+:2];seq","10"},
    {"seq:0;do[0;seq+:2];seq","0"},
    {"seq:0;while[seq<5;seq+:1];seq","5"},
    {"seq:0;do[3;do[2;seq+:1]];seq","6"},
    {"seq:10 20 30;seq[1]:99;seq","10 99 30"},
    {"seq:10 20 30;seq[1]+seq[2]","50"},
    {"seq:10 20 30;seq[0]:seq[1]+5;seq","25 20 30"},
    {"seq:(1 2;3 4);seq[1;0]+seq[0;1]","5"},
    {"seq:1 2 3;do[2;seq[0]+:seq[1]];seq","5 2 3"},
    {"seq:1 2 3;while[seq[0]<5;seq[0]+:2];seq","5 2 3"},
    {"seq:10 20 30;seq[0 2]+:1;seq","11 20 31"},
    {"seq:10 20 30;seq[1]+:5","25"},
    {"seq:10 20 30;seq[]+:1;seq","11 21 31"},
    {"seq:(1 2;3 4);seq[1;0]:9;seq","(1 2;9 4)"},
    {"seq:10 20 30;oldseq:seq;seq[1]:5;oldseq","10 20 30"},
    {"seq:(1 2;3 4);oldseq:seq;seq[1;0]:9;oldseq","(1 2;3 4)"},
    {"seq:1;seq:(1 2;3 4);seq+:1;seq","(2 3;4 5)"},
    {"seq:1;:[1;seq+3;1 2+1 2 3]","4"},
  };
  DO(AE(sequences),
    // Reset each independent case to the numeric entry domain.
    K reset=X("seq:0");cd(reset);
    I before=irTopHits;
    K actual=X(sequences[i].source);I ran=irTopHits==before+1;
    K expected=X(sequences[i].expected);
    irCheck(sequences[i].source,actual&&expected&&matchI(actual,expected)&&ran);
    cd(actual);cd(expected);
  )
  // Straight-line programs now accept materialized data and calls.
  result=X("seq:(1 2;3 4)");cd(result);
  hits=irTopHits;
  result=X("seq:7;seq+2");irCheck("preexisting nested operand compiles",result&&result->t==1&&*kI(result)==9&&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("dictseq:1 2!3 4;dictseq");
  irCheck("numeric dictionary construction compiles",result&&result->t==5&&result->n==2&&irTopHits==hits+1);cd(result);
  hits=irTopHits;
  result=X("seq:0;g[4];seq:7");
  irCheck("top mixed callable/store compiles",result&&result->t==1&&*kI(result)==7&&irTopHits==hits+1);cd(result);
  result=X("c");irCheck("compiled mixed sequence calls target once",result&&result->t==1&&*kI(result)==2);cd(result);
  hits=irTopHits;
  result=X(".k.toptest.a:8;.k.toptest.a");
  irCheck("qualified sequence write compiles",result&&result->t==1&&*kI(result)==8&&irTopHits==hits+1);cd(result);
  struct {S source,expected;} mixed[]={
    {"seq:g[4];seq+:2;seq","7"},
    {"seq:g 4;seq+:2;seq","7"},
    {"seq:+[2;3];seq+:1;seq","6"},
    {"seq:10 20 30;seq[1]:g[4];seq","10 5 30"},
    {"seq:1;g[seq];seq:g[seq];seq","2"},
    {"seq:`a`b!10 20;seq[`b]","20"},
    {"seq:`a`b!10 20;seq[`b]+:3;seq[`b]","23"},
    {"seq:`a`b!10 20;oldseq:seq;seq[`a]:99;oldseq[`a]","10"},
    {"seq:\"abcd\";seq[1]:\"z\";seq","\"azcd\""},
    {".k.toptest.a+:2;.k.toptest.a","10"},
    {".k.toptest.a:3;.k.toptest.b:5;.k.toptest.a+.k.toptest.b","8"},
  };
  DO(AE(mixed),
    I before=irTopHits;
    K actual=X(mixed[i].source);I ran=irTopHits==before+1;
    K expected=X(mixed[i].expected);
    irCheck(mixed[i].source,actual&&expected&&matchI(actual,expected)&&ran);
    cd(actual);cd(expected);
  )
  result=X("c:0;seq:0");cd(result);
  hits=irTopHits;
  result=X("g[3];seq:g[4];seq:1 2+1 2 3;g[9]");
  irCheck("mixed sequence error stops once",result&&result->t==6&&fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("c");irCheck("mixed sequence preserves effects",result&&result->t==1&&*kI(result)==2);cd(result);
  result=X("late:{x+1};rebind:{late::{x+3};x}");cd(result);
  hits=irTopHits;
  result=X("seq:rebind[1];seq:late[2];seq");
  irCheck("mixed sequence re-resolves rebound callable",result&&result->t==1&&*kI(result)==5&&irTopHits==hits+1);cd(result);
  result=X("maker:{[a] {x+a}}");cd(result);
  hits=irTopHits;
  result=X("closure:maker[2];closure[4]");
  irCheck("mixed sequence applies returned callable",result&&result->t==1&&*kI(result)==6&&irTopHits==hits+1);cd(result);
  result=X("c:0;bad:{c+:1;1 2+x}");cd(result);
  hits=irTopHits;
  result=X("bad[1 2 3];c:99");
  irCheck("failed nonterminal call is not replayed",fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("c");irCheck("failed nonterminal call stops subsequent store",result&&result->t==1&&*kI(result)==1);cd(result);
  // Every new control, projection and derived-call form must dispatch
  // as a one-shot top-level program (rather than merely agree on output).
  result=X("pair:{x-y};inc:{x+1};tri:{x-y*z};plus:{x+y};side:{c+:1;x}");cd(result);
  struct {S source,expected;} callControls[]={
    {"seq:0;do[3;seq+:g[seq]];(seq;c)","7 3"},
    {"seq:0;while[g[seq]<5;seq+:1];(seq;c)","4 5"},
    {"seq:0;if[g[0];seq:g[3]];(seq;c)","4 2"},
    {"seq:0;:[g[0];seq:g[1];seq:g[99]];(seq;c)","2 2"},
    {"seq:0;do[g 2;seq+:g 0];(seq;c)","3 4"},
    {"seq:0;do[0;g[3]];(seq;c)","0 0"},
    {"seq:0;do[3;g[seq];seq+:1];(seq;c)","3 3"},
    {"seq:0;do[2;do[2;seq+:g[0]]];(seq;c)","4 4"},
    {"seq:0;:[0;g[99];g[4]]","5"},
    {"p:pair[10;];p[3]","7"},
    {"p:pair[;3];q:p[10];q","7"},
    {"p:pair[10;];seq:0;do[3;seq+:p[seq]];seq","10"},
    {"p:+[;3];p[4]","7"},
    {"sum:+/;seq:sum 1 2 3;seq+:1;seq","7"},
    {"derived:inc';seq:derived[1 2 3];seq","2 3 4"},
    {"seq:g'1 2 3;seq","2 3 4"},
    {"seq:10 pair'1 2 3;seq","9 8 7"},
    {"seq:pair/[1 2 3];seq","-4"},
    {"seq:0;do[2;seq+: +/[1 2 3]];seq","12"},
    {"map:`a`b!1 2;do[2;map[`a]+:1];map[`a]","3"},
    {"seq:(1 2;3 4);seq[;1]","2 4"},
    {"seq:0;do[3;held:maker[2];seq+:held[3]];seq","15"},
    {"held::[1;maker[2];maker[3]];held[4]","6"},
    {"p:pair[10;];dproj:p';dproj[1 2 3]","9 8 7"},
    {"p:pair[10;];(p[3];p[4])","7 6"},
    {"p:pair[10;];p[p[5]]","5"},
    {"p:tri[;2;];q:p[10;];q[3]","4"},
    {"p:pair[;];p[10;3]","7"},
    {"p:pair[side[10];];seq:p[side[3]];(seq;c)","7 2"},
    {"seq:0;do[2;seq+: +/g'1 2 3];seq","18"},
    {"seq:0;do[2;derived:inc';seq+: +/derived[1 2 3]];seq","18"},
    {"seq:0 plus/1 2 3;seq","6"},
    {"seq:0 plus\\1 2 3;seq","0 1 3 6"},
    {"held:maker[2];held'[1 2 3]","3 4 5"},
    {"seq:0;:[1;g[4];bad[1 2 3]]","5"},

    {"seq:(g[1]) pair'1 2 3;seq","1 0 -1"},
  };
  DO(AE(callControls),
    K reset=X("c:0");cd(reset);
    I before=irTopHits;
    K actual=X(callControls[i].source);I ran=irTopHits==before+1;
    K expected=X(callControls[i].expected);
    irCheck(callControls[i].source,actual&&expected&&matchI(actual,expected)&&ran);
    cd(actual);cd(expected);
  )
  result=X("orig:{x+1};reorig:{orig::{x+10};x}");cd(result);
  hits=irTopHits;
  result=X("saved:orig';reorig[0];saved[1 2 3]");
  irCheck("derived callable preserves target across rebind",result&&result->t==-1&&result->n==3&&*kI(result)==2&&irTopHits==hits+1);cd(result);
  result=X("orig[1]");irCheck("derived source binding was rebound",result&&result->t==1&&*kI(result)==11);cd(result);
  result=X("c:0;seq:0");cd(result);
  hits=irTopHits;
  result=X("do[3;g[0];seq+:1;:[seq=2;bad[1 2 3];0]];seq:99");
  irCheck("failed call inside loop stops before later statement",fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("c");irCheck("failed loop call does not replay effects",result&&result->t==1&&*kI(result)==3);cd(result);
  result=X("seq");irCheck("failed loop retains earlier writes",result&&result->t==1&&*kI(result)==2);cd(result);
  result=X("seq:0;c:0");cd(result);
  hits=irTopHits;
  result=X("while[bad[1 2 3];seq+:1];seq:99");
  irCheck("failed control condition is not replayed",fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("c");irCheck("failed condition calls target once",result&&result->t==1&&*kI(result)==1);cd(result);
  result=X("seq");irCheck("failed condition skips body",result&&result->t==1&&*kI(result)==0);cd(result);
  // A raw literal belongs to the live parser, not a new function cache.
  // A direct callable value, primitive descriptor and empty argument
  // list are different from a composition or a NULL projection hole.
  struct {S source,expected;} literalCases[]={
    {"fresh:{x+1};fresh[4]","5"},
    {"fresh:{[a;b] a-b};fresh[10;3]","7"},
    {"{x+1}[5]","6"},
    {"{x+1} 5","6"},
    {"p:{x-y}[10;];p[3]","7"},
    {"nullary:{42};nullary[]","42"},
    {"seq:1 2 3;seq[]","1 2 3"},
    {"map:`a`b!1 2;map[]","1 2"},
    {"p:+;p[3;4]","7"},
    {"p:+;r:p[;3];r[4]","7"},
    {"fresh:{x+1};held:fresh;held[5]","6"},
    {"held:fresh;held[5]","6"},
    {"apply:{[h;v] h[v]};apply[fresh;5]","6"},
    {"other:{x*2};ls:(fresh;other);r:ls[0];r[4]","5"},
    {"ls:({x+1};{x*2});r:ls[1];r[4]","8"},
    {"held::[1;fresh;other];held[4]","5"},
    {"old:fresh;fresh:{x*2};(old[3];fresh[3])","4 6"},
    {"seq:0;do[3;held:{x+2};seq+:held[1]];seq","9"},
    {"seq:1 2 3;seq|:;seq","3 2 1"},
    {"seq:1 2 3;seq[0 2]-:;seq","-1 2 -3"},
    {"seq:1 2;seq,:3;seq","1 2 3"},
    {"map:`a`b!1 2;map[`a]-:;map[`a]","-1"},
    {"@[1 2 3;1;+;10]","1 12 3"},
    {".[ (1 2;3 4);1 0;+;10]","(1 2;13 4)"},
    {"?[1 2 3;2]","1"},
    {"c:0;nullary:{c+:1;42};nullary[];c","1"},
  };
  DO(AE(literalCases),
    I before=irTopHits;
    K actual=X(literalCases[i].source);I ran=irTopHits==before+1;
    K expected=X(literalCases[i].expected);
    irCheck(literalCases[i].source,actual&&expected&&matchI(actual,expected)&&ran);
    cd(actual);cd(expected);
  )
  // Qualified paths in different namespaces, native applications, and
  // verb-ending pieces are admitted without caching the enclosing entry.
  struct {S source,expected;} nativeCases[]={
    {".k.qone.a:1;.k.qtwo.b:2;localval:5;.k.qone.a+:localval;(.k.qone.a;.k.qtwo.b)","6 2"},
    {".k.qone.a:1;fresh:{x+1};.k.qone.a:fresh[4];.k.qone.a","5"},
    {".k.qone.a:1;fresh:{.k.qone.a::6;x+1};.k.qone.a+:fresh[4];.k.qone.a","11"},
    {".k.qone.a:1 2 3;.k.qtwo.b:2;fresh:{x+1};.k.qone.a[1]+:fresh[4];.k.qone.a","1 7 3"},
    {".k.qone.a:1;.k.qtwo.b:2;do[3;.k.qone.a+: .k.qtwo.b];.k.qone.a","7"},
    {".k.qone.a:1;.k.qone.a..note:2;(.k.qone.a;.k.qone.a..note)","1 2"},
    {"fresh:{x+1};fresh@3","4"},
    {"fresh . ,3","4"},
    {"$fresh","\"{x+1}\""},
    {"fresh~fresh","1"},
    {"#fresh","1"},
    {"held:fresh,4;#held","2"},
    {"!5","0 1 2 3 4"},
    {"^1 2 3",",3"},
    {"?1 2 1","1 2"},
    {"1 2 3?2","1"},
    {"\"abc\"?\"b\"","1"},
    {"$123","\"123\""},
    {"0$\"123\"","123"},
    {".\"1+2\"","3"},
    {"$(+*)","\"+*\""},
    {"(+/ *)[1 2 3;4 5 6]","32"},
    {"p:10+;p[3]","13"},
    {"seq:10;p:seq+;seq:20;p[3]","13"},
    {"p:2*+;p[3;4]","14"},
    {"p:10+;q:p*;q[3;4]","34"},
    {"p:10+;p 3","13"},
    {"p:10+;p'[1 2 3]","11 12 13"},
    {"fresh:{x+1};other:{x*2};held:fresh other +;held[3;4]","7"},
    {"c:0;fresh:{c::10*c+x;x};p:fresh[1]+fresh[2]*;c","210"},
    {"fresh:{x+1};seq:0;do[2;seq+:fresh@2];seq","6"},
  };
  DO(AE(nativeCases),
    I before=irTopHits;
    K actual=X(nativeCases[i].source);I ran=irTopHits==before+1;
    K expected=X(nativeCases[i].expected);
    irCheck(nativeCases[i].source,actual&&expected&&matchI(actual,expected)&&ran);
    cd(actual);cd(expected);
  )
  // Explicitly overlapping paths remain on words, even with relative
  // and absolute aliases. A nonselected branch makes this test harmless.
  result=X(".k.qone.a:3");cd(result);
  hits=irTopHits;
  result=X("if[0;.k.qone:9];.k.qone.a");
  irCheck("overlapping qualified paths decline before execution",result&&result->t==1&&*kI(result)==3&&irTopHits==hits);cd(result);
  d_=sp(".k.qone");
  hits=irTopHits;
  result=X("a:4;.k.qone.a+:2;a");
  irCheck("relative and absolute destination alias",result&&result->t==1&&*kI(result)==6&&irTopHits==hits+1);cd(result);
  d_=topContext;
  // The legacy word pointer becomes dangling when the RHS replaces
  // its namespace. The compiled destination resolves the new entry.
  result=X(".k.qone.a:1");cd(result);
  result=X("replaceq:{.k.qone::`a`b!3 4;x}");cd(result);
  hits=irTopHits;
  result=X(".k.qone.a:replaceq[9];.k.qone.a");
  irCheck("RHS replaces qualified destination namespace",result&&result->t==1&&*kI(result)==9&&irTopHits==hits+1);cd(result);
  result=X(".k.qone.b");irCheck("replacement namespace sibling preserved",result&&result->t==1&&*kI(result)==4);cd(result);
  result=X("c:0;removeq:{c+:1;.k.qone::`b! ,3;x}");cd(result);
  hits=irTopHits;
  result=X(".k.qone.a:removeq[9];c:99");
  irCheck("missing replaced destination fails without stale access",fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("c");irCheck("namespace replacement failure does not replay",result&&result->t==1&&*kI(result)==1);cd(result);
  struct {S source,expected;} longCases[]={
    {"p:++++++++;p[3;4]","7"},
    {"p:10+-+-+-+-;p[3;4]","11"},
    {"$(+-+-+-+-)","\"+-+-+-+-\""},
    {"p::[1;10+-+-+-+-;20+-+-+-+-];p[3;4]","11"},
    {"p::[0;10+-+-+-+-;20+-+-+-+-];p[3;4]","21"},
    {"c:0;fresh:{c::10*c+x;x};p:fresh[1]+fresh[2]*+-+-+-+-;c","210"},
    {"maker:{[a] {x+a}};ls:,maker[2];#ls","1"},
  };
  DO(AE(longCases),
    I before=irTopHits;
    K actual=X(longCases[i].source);I ran=irTopHits==before+1;
    K expected=X(longCases[i].expected);
    irCheck(longCases[i].source,actual&&expected&&matchI(actual,expected)&&ran);
    cd(actual);cd(expected);
  )
  // Repeat the same shape with fresh literals and names, without caching.
  result=X("planx:10;planx+2");cd(result);
  hits=irTopHits;
  result=X("plany:30;plany+4");
  irCheck("independent one-shot top-level entries",result&&result->t==1&&*kI(result)==34&&irTopHits==hits+1);cd(result);
  result=X("planx");irCheck("one-shot entry did not retain old binding",result&&result->t==1&&*kI(result)==10);cd(result);
  // Earlier side effects must survive an error exactly once, and later
  // statements must not run. No retry through native words is allowed.
  hits=irTopHits;
  result=X("seq:0;seq+:1;seq:1 2+1 2 3;seq:99");
  irCheck("top-level sequence failed RHS",result&&result->t==6&&fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("seq");irCheck("top sequence stops after error",result&&result->t==1&&*kI(result)==1);cd(result);
  hits=irTopHits;
  result=X("seq:10 20 30;seq[9]:3;seq:0");
  irCheck("top indexed error stops sequence",fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("seq");irCheck("top indexed error leaves binding",result&&result->t==-1&&result->n==3&&*kI(result)==10);cd(result);
  hits=irTopHits;
  result=X("seq:0;do[3;seq+:1;:[seq=2;1 2+1 2 3;0]];seq:99");
  irCheck("top-level loop error unwinds once",fer>0&&irTopHits==hits+1);cd(result);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  result=X("seq");irCheck("top loop stops on second iteration",result&&result->t==1&&*kI(result)==2);cd(result);
  // A file record must execute its decoded instructions, not merely
  // produce the same result by reparsing its saved source.
  K record=krCompileEntry("krbase:40");
  I ready=record && kK(record)[4]->t==0 && krValidateEntry(record);
  I before=irTopHits;
  result=ready?krExecuteEntry(record,"invalid fallback source"):0;
  irCheck("persistent IR direct dispatch",ready && result && result->t==1 &&
      *kI(result)==40 && irTopHits==before+1);
  cd(result);cd(record);
  record=krCompileEntry("krfn:{x+2}");
  ready=record && kK(record)[4]->t==0 && krValidateEntry(record);
  before=irTopHits;
  result=ready?krExecuteEntry(record,"invalid fallback source"):0;
  irCheck("persistent IR independent literal dispatch",ready && result && irTopHits==before+1);
  cd(result);cd(record);
  result=X("krfn[krbase]");K saved=X("krfn");
  irCheck("persistent brace first call has no parsed words",result && result->t==1 &&
      *kI(result)==42 && saved && saved->t==7 && kV(saved)[CACHE_IR] && !kV(saved)[CACHE_WD]);
  cd(result);cd(saved);
  // Exercise the real V2 wire path, including sharing of owning data
  // constants and repeated immutable records, but not brace templates.
  C sourcepath[128],binpath[128];int fd=-1,bd=-1;
  DO(100,snprintf(sourcepath,sizeof(sourcepath),"kona-kr-%ld-%lld.k",(long)getpid(),i);
    snprintf(binpath,sizeof(binpath),"kona-kr-%ld-%lld.kr",(long)getpid(),i);
    fd=open(sourcepath,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)continue;
    bd=open(binpath,O_WRONLY|O_CREAT|O_EXCL,0600);if(bd>=0)break;
    close(fd);unlink(sourcepath);fd=-1;)
  K decoded=0;
  if(fd>=0 && bd>=0){
    close(bd);
    FILE *file=fdopen(fd,"w");I ok=0;
    if(file){ok=fputs("krz:10 20 30\nkrw:10 20 30\nkrz:10 20 30\nkrf:{x+2}\nkrf:{x+2}\n",file)>=0;
      if(fclose(file))ok=0;}
    else close(fd);
    if(ok){K compiled=krCompileFile(sourcepath,binpath);if(compiled)decoded=krReadFile(binpath);cd(compiled);}
    unlink(sourcepath);unlink(binpath);
  }
  I wireReady=decoded && decoded->t==0 && decoded->n==5;
  irCheck("persistent V2 file decoded",wireReady);
  if(wireReady){
    K *entries=kK(decoded);
    K pool0=kK(kK(entries[0])[4])[1],pool1=kK(kK(entries[1])[4])[1];
    irCheck("persistent V2 actual owning constant sharing",entries[0]==entries[2] &&
      entries[0]!=entries[1] && pool0->n==1 && pool1->n==1 && kK(pool0)[0]==kK(pool1)[0]);
    K f0=kK(kK(kK(entries[3])[4])[1])[0],f1=kK(kK(kK(entries[4])[4])[1])[0];
    irCheck("persistent V2 fresh brace template",entries[3]!=entries[4] && f0!=f1 &&
      f0->t==7 && f1->t==7 && kV(f0)[CACHE_IR]!=kV(f1)[CACHE_IR]);
    before=irTopHits;
    DO(decoded->n,K z=krExecuteEntry(entries[i],"invalid fallback source");cd(z))
    irCheck("persistent V2 decoded records actually dispatch",irTopHits==before+decoded->n);
    cd(decoded);decoded=0; // the variables and compiled function survive the artifact
    result=X("krz[0]:99;krw");irCheck("persistent V2 retained constant COW",
      result && result->t==-1 && result->n==3 && kI(result)[0]==10);cd(result);
    result=X("krf[40]");saved=X("krf");
    irCheck("persistent V2 retained brace cold call",result && result->t==1 && *kI(result)==42 &&
      saved && saved->t==7 && kV(saved)[CACHE_IR] && !kV(saved)[CACHE_WD]);
    cd(result);cd(saved);
  }
  cd(decoded);
  cd(KTREE);KTREE=Kd();
  }
  K x=X("f:{x-y*z};f[10;2;3]"),f=X("f");
  K ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("cold execution and code creation",x&&x->t==1&&*kI(x)==4&&ir&&ir->t==0);
  cd(x);
  if(ir && ir->t==0){
    // Removing all parsed words must not force a new parse on a warm
    // call; the bytecode owns its constants and uses argument indices.
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
    x=X("f[20;3;4]");
    irCheck("warm call without word cache",x&&x->t==1&&*kI(x)==8
       && kV(f)[CACHE_IR]==ir && !kV(f)[CACHE_WD]);
    cd(x);
    K c=kclone(f),args=X("30 4 5");
    K result=c&&args?dot(c,args):0;
    irCheck("cloned function shares immutable program",c&&kV(c)[CACHE_IR]==ir
       && result&&result->t==1&&*kI(result)==10&&!kV(c)[CACHE_WD]);
    cd(result);cd(args);cd(c);
  }
  cd(f);
  x=X("f:{(x+2)*3};f 4");f=X("f");
  irCheck("parentheses and constants",x&&x->t==1&&*kI(x)==18&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);
  cd(x);cd(f);
  x=X("f:{:[x>0;x+1;0-x]};f 4");f=X("f");
  irCheck("conditional bytecode",x&&x->t==1&&*kI(x)==5&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);
  cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f -7");irCheck("conditional alternate branch",x&&x->t==1&&*kI(x)==7&&f&&!kV(f)[CACHE_WD]);
  cd(x);cd(f);
  x=X("f:{a:x+1;b:a*2;a+b};f 2");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("local stores and statement sequence",x&&x->t==1&&*kI(x)==9&&ir&&ir->t==0);
  cd(x);
  if(ir && ir->t==0){
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
    x=X("f 5");
    irCheck("warm local slots without reparsing",x&&x->t==1&&*kI(x)==18
            && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);
    cd(x);
    K c=kclone(f),arg=Ki(9),result=c?dot(c,arg):0;
    irCheck("independent local slots in clone",c&&kV(c)[CACHE_IR]==ir
            && result&&result->t==1&&*kI(result)==30&&!kV(c)[CACHE_WD]
            && kV(c)[CACHE_TREE]!=kV(f)[CACHE_TREE]);
    cd(result);cd(arg);cd(c);
  }
  cd(f);

  x=X("f:{a:x+1;a+:2;a};f 2");f=X("f");
  irCheck("augmented local assignment compiled",x&&x->t==1&&*kI(x)==5
         && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);
  cd(x);cd(f);
  x=X("f:{:[x>0;a:9;a:8];a};f 1");f=X("f");
  irCheck("conditional definite assignment",x&&x->t==1&&*kI(x)==9
         && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);
  cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f -1");
  irCheck("conditional local alternate path",x&&x->t==1&&*kI(x)==8
          && f&&!kV(f)[CACHE_WD]);
  cd(x);cd(f);
  x=X("f:{:[x>0;a:9;0];a};f 1");f=X("f");
  irCheck("possibly uninitialized local declines compilation",x&&x->t==1&&*kI(x)==9
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);
  cd(x);cd(f);
  x=X("a:3;f:{x+a};f 2");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("global load compiled",x&&x->t==1&&*kI(x)==5&&ir&&ir->t==0);
  cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("a:8;f 2");
  irCheck("global rebinding without word cache",x&&x->t==1&&*kI(x)==10
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);
  cd(x);
  K c=kclone(f),arg=Ki(3),result=c?dot(c,arg):0;
  irCheck("cloned program resolves current global",c&&kV(c)[CACHE_IR]==ir
          && result&&result->t==1&&*kI(result)==11&&!kV(c)[CACHE_WD]);
  cd(result);cd(arg);cd(c);cd(f);
  x=X("a:3;f:{x+(.k.a*2)};f 2");f=X("f");
  irCheck("qualified global in nested expression",x&&x->t==1&&*kI(x)==8
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);
  cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("a:10;f 2");
  irCheck("qualified global rebinding",x&&x->t==1&&*kI(x)==22
          && f&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("a:3;f:{x~a};f 3");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  x=X("a:\"ab\";f 3");
  irCheck("global nonnumeric fallback",x&&x->t==1&&*kI(x)==0
          && ir&&ir->t==0&&kV(f)[CACHE_WD]);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("a:3;f 3");
  irCheck("global returns to compiled path",x&&x->t==1&&*kI(x)==1
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("g:9;f:{g::x;g};f 4");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("global store compiled",x&&x->t==1&&*kI(x)==4&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f 7");
  irCheck("warm global store",x&&x->t==1&&*kI(x)==7&&f&&!kV(f)[CACHE_WD]);cd(x);
  x=X("g");irCheck("global store visible outside function",x&&x->t==1&&*kI(x)==7);cd(x);cd(f);
  x=X("g:10;f:{g+:x;g};f 2");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("global modify compiled",x&&x->t==1&&*kI(x)==12&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f 3");
  irCheck("warm global modify",x&&x->t==1&&*kI(x)==15&&f&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("ns:.((`a;3);(`b;4));f:{x+ns.a};f 2");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("nested namespace load compiled",x&&x->t==1&&*kI(x)==5&&ir&&ir->t==0);cd(x);
  x=X("ns:.((`a;8);(`b;9));f 2");
  irCheck("replaced namespace resolved by name",x&&x->t==1&&*kI(x)==10
          && f&&kV(f)[CACHE_IR]==ir);cd(x);cd(f);
  x=X("ns:.((`a;3);(`b;4));f:{x~ns.a};f 3");f=X("f");cd(x);
  x=X("ns:.((`a;\"ab\");(`b;4));f 3");
  irCheck("namespace replacement before fallback",x&&x->t==1&&*kI(x)==0
          && f&&kV(f)[CACHE_WD]);cd(x);cd(f);
  S context=d_;
  d_=sp(".k.ns");
  x=X("a:12;gf:{x+a};gf 2");f=X("gf");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("relative name compiled in function context",x&&x->t==1&&*kI(x)==14&&ir&&ir->t==0);cd(x);
  d_=context;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("a:100;.k.ns.a:20;.k.ns.gf 2");
  irCheck("relative name uses defining context",x&&x->t==1&&*kI(x)==22
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("g:{x+1};g 1;f:{g[x]*2};f 4");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("named bracket call compiled",x&&x->t==1&&*kI(x)==10&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f 5");
  irCheck("warm named call without word cache",x&&x->t==1&&*kI(x)==12
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  x=X("g:{x*3};f 5");
  irCheck("named call rebound",x&&x->t==1&&*kI(x)==30&&f&&kV(f)[CACHE_IR]==ir);cd(x);cd(f);
  x=X("f:{a:x;:[x<2;1;a*_f[x-1]]};f 5");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("recursive bracket call compiled",x&&x->t==1&&*kI(x)==120&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f 6");
  irCheck("warm recursion preserves caller locals",x&&x->t==1&&*kI(x)==720
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("e:{:[x=0;1;o[x-1]]};o:{:[x=0;0;e[x-1]]};e 0;o 0;e 4");f=X("e");
  K other=X("o");K otherIR=other&&other->t==7?kV(other)[CACHE_IR]:0;
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("mutual recursion compiled entries",x&&x->t==1&&*kI(x)==1
          && ir&&ir->t==0&&otherIR&&otherIR->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  if(other){cd(kV(other)[CACHE_WD]);kV(other)[CACHE_WD]=0;}
  x=X("e 5");
  irCheck("warm mutual recursion",x&&x->t==1&&*kI(x)==0
          && f&&kV(f)[CACHE_IR]==ir&&other&&kV(other)[CACHE_IR]==otherIR
          && !kV(f)[CACHE_WD]&&!kV(other)[CACHE_WD]);cd(x);cd(f);cd(other);
  x=X("g:{x+1};h:{g::{x*2};x};f:{g[h[x]]};f 3");f=X("f");
  irCheck("call target resolved after argument side effects",x&&x->t==1&&*kI(x)==6
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);cd(x);cd(f);
  // Every eligible control body must execute both cold and warm without
  // reparsing. Exercise negative/zero counts, nested counters, backedges
  // and a return which leaves more than one live loop counter.
  struct {S cold,warm;I cv,wv;} controls[]={
    {"f:{a:0;do[x;a+:1];a};f 4","f -2",4,0},
    {"f:{a:0;while[a<x;a+:1];a};f 4","f 7",4,7},
    {"f:{a:1;if[x;a+:4];a};f 1","f 0",5,1},
    {"f:{a:0;do[x;do[3;a+:1]];a};f 2","f 4",6,12},
    {"f:{a:0;do[x;do[3;a+:1;if[a=4;:a]]];a+9};f 3","f 1",4,12},
    {"f:{a:x+1;:a;a:0};f 2","f 5",3,6},
    {"f:{:[x>0;:7;a:9];a};f 1","f -1",7,9},
    {"f:{:[x>0;:7;:9];100};f 1","f -1",7,9},
    {"f:{if[x<1;:1];x*_f[x-1]};f 3","f 4",6,24},
    {"f:{a:0;while[1;if[a=x;:a];a+:1];0};f 2","f 5",2,5},
    {"f:{a:0;do[x;a+:1;x:0];a};f 4","f 6",4,6},
    {"f:{do[a:x;0];a};f 0","f 3",0,3},
    {"f:{a:0;if[a:x;a+:2];a};f 0","f 3",0,5},
  };
  DO(sizeof(controls)/sizeof(*controls),
    x=X(controls[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    irCheck(controls[i].cold,x&&x->t==1&&*kI(x)==controls[i].cv&&ir&&ir->t==0);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(controls[i].warm);
    irCheck(controls[i].warm,x&&x->t==1&&*kI(x)==controls[i].wv&&ir&&ir->t==0
      && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  )
  x=X("f:{if[x;a:9];a};f 1");f=X("f");
  irCheck("zero-trip assignment does not initialize local",x&&x->t==1&&*kI(x)==9
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  x=X("f:{do[x;a:9];a};f 1");f=X("f");
  irCheck("zero-count assignment does not initialize local",x&&x->t==1&&*kI(x)==9
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  x=X("f:{while[x;a:9;x:0];a};f 1");f=X("f");
  irCheck("while may not initialize local",x&&x->t==1&&*kI(x)==9
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  x=X("g:0;f:{do[x;g+:1;1 2+1 2 3];g};f 0");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("loop error test compiled",x&&x->t==1&&*kI(x)==0&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f;3;:]");
  irCheck("loop error unwinds counters without fallback",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  // Reset the independent X() invocation just as tc() does after an error.
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("g");irCheck("loop error does not replay stores",x&&x->t==1&&*kI(x)==1);cd(x);
  x=X("f 0");irCheck("warm call after loop error",x&&x->t==1&&*kI(x)==1
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  // Check bytecode creation and warm execution with no parsed-word cache.
  // Use native expected values of both scalar and vector result types.
  struct {S cold,warm,cv,wv;} indexing[]={
    {"f:{x[y]};f[10 20 30;1]","f[10 20 30;2 0]","20","30 10"},
    {"f:{a:x+1;a[y+1]};f[10 20 30;0]","f[10 20 30;0 1]","21","21 31"},
    {"f:{x[y]};f[1.2 2.4 3.6;1]","f[1.2 2.4 3.6;2 0]","2.4","3.6 1.2"},
    {"g:10 20 30;f:{g[x]};f 1","g:40 50 60;f 0 2","20","40 60"},
    {"f:{x[y]:z;x};f[10 20 30;1;7]","f[10 20 30;1 2;7 8]","10 7 30","10 7 8"},
    {"f:{x[y]+:z};f[10 20 30;1;7]","f[10 20 30;1 2;7 8]","27","27 38"},
    {"f:{x[y]:z};f[10 20 30;1;7]","f[10 20 30;1 1;7 8]","7","8 8"},
    {"f:{a:x;b:a;a[y]+:z;b+a};f[10 20 30;1;7]","f[10 20 30;1 1;7 8]","20 47 60","20 55 60"},
    {"f:{a:x;do[y;a[0]+:1];a};f[10 20;0]","f[10 20;4]","10 20","14 20"},
    {"g:0;i:{g+:1;0};r:{g+:10;g};f:{a:x;a[i[0]]:r[0];a};f 1 2","f 3 4","11 2","22 4"},
    {"g:10 20 30;f:{g[x]:y;g};f[1;7]","g:40 50 60;f[0 2;8 9]","10 7 30","8 50 9"},
    {"g:10 20 30;f:{g[x]+:y;g[x]};f[1;7]","f[0 2;8 9]","27","18 39"},
    {"g:10 20 30;h:{g::30 40 50;x};f:{g[x]:h[y];g};f[1;7]","f[0;8]","30 7 50","8 40 50"},
    {"g:10 20 30;h:{g::30 40 50;x};f:{g[h[x]]};f 1","f 2","40","50"},
  };
  DO(AE(indexing),
    x=X(indexing[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(indexing[i].cv);
    irCheck(indexing[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(indexing[i].warm);expected=X(indexing[i].wv);
    irCheck(indexing[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("g:0;f:{g+:1;a:x;a[y]:7;a};f[10 20;0]");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("indexed amendment error test compiled",x&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[10 20;];3;:]");
  irCheck("indexed amendment error without fallback",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1
          && f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("g");irCheck("index error does not replay stores",x&&x->t==1&&*kI(x)==2);cd(x);cd(f);
  x=X("f:{x[y]};f[10 20;0]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f[\"ab\";1]");
  irCheck("nonnumeric index target executes bytecode",x&&x->t==3&&*kC(x)=='b'&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f[10 20;1]");
  irCheck("numeric target returns to bytecode",x&&x->t==1&&*kI(x)==20&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("g:10 20 30;f:{g[x]};f 1");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("g:{x+100};f 2");
  irCheck("compiled bracket follows global rebind to function",x&&x->t==1&&*kI(x)==102
          && ir&&ir->t==0&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  x=X("g:40 50;f 0");
  irCheck("compiled bracket follows global rebind to vector",x&&x->t==1&&*kI(x)==40
          && ir&&ir->t==0&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  x=X("@[f;2;:]");
  irCheck("compiled read bounds error without reparsing",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&f&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f:{if[x;a:1 2];a[y]};f[1;0]");f=X("f");
  irCheck("possibly uninitialized bracket target declines compilation",x&&x->t==1&&*kI(x)==1
          && f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  // General applications: a projection is an ordinary callable value,
  // computed targets and data indexing use the same path, and the VM
  // owns argument positions (including holes) independently of CODE.
  struct {S cold,warm,cv,wv;} applications[]={
    {"g:{[a;b;c]a+b*c};f:{p:g[x;;3];p[y]};f[2;4]","f[5;6]","14","23"},
    {"g:{x-y};f:{p:g[;x];p[y]};f[2;7]","f[4;10]","5","6"},
    {"g:{[a;b;c]a+b*c};f:{p:g[;;x];q:p[y;];q[z]};f[3;2;4]","f[2;5;6]","14","17"},
    {"f:{x[y]};f[\"abc\";1]","f[\"def\";2]","\"b\"","\"f\""},
    {"f:{x[y]};f[.((`a;1);(`b;2));`b]","f[.((`a;8);(`b;9));`a]","2","8"},
    {"f:{x[y]};f[+/;1 2 3]","f[{x+4};3]","6","7"},
    {"f:{(x+1;y*2)[z]};f[2;3;1]","f[4;5;0]","6","5"},
    {"f:{(x;y;x+y)};f[2;3]","f[4;5]","2 3 5","4 5 9"},
    {"f:{x[y;z]};f[(1 2;3 4);1;0]","f[(5 6;7 8);0;1]","3","6"},
    {"f:{x[;y]};f[(1 2;3 4);1]","f[(5 6;7 8);0]","2 4","5 7"},
    {"f:{a:x;a[y;z]+:7;a};f[(1 2;3 4);1;0]","f[(5 6;7 8);0;1]","(1 2;10 4)","(5 13;7 8)"},
    {"f:{a:x;a[;y]:z;a};f[(1 2;3 4);1;9]","f[(5 6;7 8);0;3]","(1 9;3 9)","(3 6;3 8)"},
    {"f:{+[x;y]};f[2;3]","f[5;6]","5","11"},
    {"f:{@[x;y;:;z]};f[1 2;0;7]","f[3 4;1;8]","7 2","3 8"},
    {"f:{.[x;y;+;z]};f[(1 2;3 4);1 0;7]","f[(5 6;7 8);0 1;3]","(1 2;10 4)","(5 9;7 8)"},
    {"f:{p:+[x;];p[y]};f[2;3]","f[4;5]","5","9"},
    {"f:{p:+/;p[x]};f 1 2 3","f 4 5 6","6","15"},
    {"f:{p:+/';p[x]};f (1 2;3 4)","f (5 6;7 8)","3 7","11 15"},
    {"g:{x+1};f:{g x};f 2","f 4","3","5"},
    {"f:{x y};f[{x+4};3]","f[10 20 30;1]","7","20"},
    {"g:{x+1};f:{g'x+1};f 1 2","f 3 4","3 4","5 6"},
    {"f:{x'y};f[{x+1};1 2]","f[{x*2};3 4]","2 3","6 8"},
    {"g:{x+y};f:{g/'x};f (1 2;3 4)","f (5 6;7 8)","3 7","11 15"},

  };
  DO(AE(applications),
    x=X(applications[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(applications[i].cv);
    irCheck(applications[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(applications[i].warm);expected=X(applications[i].wv);
    irCheck(applications[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  // Empty argument lists are nil for application, but empty indexed
  // amendment has its own dictionary-key selection semantics.
  struct {S cold,warm,cv,wv;} moreApplications[]={
    {"f:{x[]};f 1 2 3","f 4 5","1 2 3","4 5"},
    {"g:{[]42};f:{g[]};f[]","f[]","42","42"},
    {"f:{@+[]};f[]","f[]","1","1"},
    {"f:{a:x;a[]:y;a};f[1 2 3;7]","f[4 5;8]","7","8"},
    {"f:{a:x;a[]+:y;a};f[1 2 3;7]","f[4 5;8]","8 9 10","12 13"},
    {"f:{a:x;a[]:y;a[`b]};f[.((`a;1);(`b;2));7]","f[.((`a;3);(`b;4));9]","7","9"},
    {"f:{a:x;a-:;a};f 1 2 3","f 4 5","-1 -2 -3","-4 -5"},
    {"f:{a:x;a[1]-:;a};f 1 2 3","f 4 5","1 -2 3","4 -5"},
    {"f:{a:x;a[]-:;a};f 1 2 3","f 4 5","-1 -2 -3","-4 -5"},
    {"f:{a:x;a,:y;a};f[1 2;3 4]","f[5 6;7 8]","1 2 3 4","5 6 7 8"},
    {"f:{a:x;a[0],:y;a};f[(1 2;3 4);5 6]","f[(7 8;9 10);11 12]","(1 2 5 6;3 4)","(7 8 11 12;9 10)"},
    {"g:{x+1};f:{p:g';p[x]};f 1 2 3","g:{x*2};f 4 5","2 3 4","8 10"},
    {"f:{p:x';p[y]};f[{x*2};1 2 3]","f[{x+4};3 4]","2 4 6","7 8"},
    {"g:{x+y};f:{p:g/';p[x]};f (1 2;3 4)","f (5 6;7 8)","3 7","11 15"},
    {"g:{x-y};f:{p:g[x;]';p[y]};f[9;1 2 3]","f[10;3 4]","8 7 6","7 6"},
    {"f:{+/[x]};f 1 2 3","f 4 5","6","9"},
    {"f:{+/[x;y]};f[10;1 2 3]","f[20;4 5]","16","29"},
    {"f:{+/'[x]};f (1 2;3 4)","f (5 6;7 8)","3 7","11 15"},
    {"g:{x+y};f:{g/[x]};f 1 2 3","f 4 5","6","9"},
    {"f:{x'[y]};f[{x+1};1 2 3]","f[{x*2};3 4]","2 3 4","6 8"},
    {"f:{x?y};f[1 2 3;2]","f[3 4 5;5]","1","2"},
    {"f:{!x};f 3","f 4","0 1 2","0 1 2 3"},
    {"f:{?x};f 1 1 2 3","f 4 4 5","1 2 3","4 5"},
    {"f:{x@y};f[1 2 3;1]","f[{x+1};3]","2","4"},
    {"f:{x . y};f[{x+y};(2;3)]","f[(1 2;3 4);1 0]","5","3"},
    {"f:{x y'z};f[1 2;{x+y};3 4]","f[3;{x*y};4 5]","4 6","12 15"},
    {"g:{x+y};f:{x g/y+1};f[10;1 2]","f[20;3 4]","15","29"},
  };
  DO(AE(moreApplications),
    x=X(moreApplications[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(moreApplications[i].cv);
    irCheck(moreApplications[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(moreApplications[i].warm);expected=X(moreApplications[i].wv);
    irCheck(moreApplications[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  // The reusable program must keep only names and inline composition
  // records, not pointers into the parser. Exercise the same program
  // after eviction of the entire parsed word list.
  struct {S cold,warm,cv,wv;} qualifiedAndComposed[]={
    {".k.qa.a:1;f:{.k.qa.a::x;.k.qa.a};f[4]","f[7]","4","7"},
    {".k.qa.a:1;f:{.k.qa.a:x;.k.qa.a};f[4]","f[7]","4","7"},
    {".k.qa.a:1;f:{.k.qa.a+:x;.k.qa.a};f[4]","f[3]","5","8"},
    {".k.qa.v:1 2 3;f:{.k.qa.v[x]:y;.k.qa.v};f[1;7]","f[2;8]","1 7 3","1 7 8"},
    {".k.qa.v:1 2 3;f:{.k.qa.v[x]+:y;.k.qa.v};f[1;7]","f[0;4]","1 9 3","5 9 3"},
    {".k.qa.v:1 2 3;f:{.k.qa.v[]+:x;.k.qa.v};f[4]","f[1]","5 6 7","6 7 8"},
    {".k.qa.d:`a`b!1 2;f:{.k.qa.d[`a]+:x;.k.qa.d[`a]};f[4]","f[2]","5","7"},
    {".k.qa.a:1;f:{.k.qa.a..note::x;.k.qa.a..note};f[4]","f[5]","4","5"},
    {"f:{.k.qfresh.a::x;.k.qfresh.a};f[8]","f[9]","8","9"},
    {"qa:`a`b!1 2;f:{qa.a::x;qa.a};f[5]","qa:`a`b!10 20;f[8]","5","8"},
    {".k.qa.a:1;.k.qb.b:2;f:{.k.qa.a+:x;.k.qb.b::x;.k.qa.a+.k.qb.b};f[4]","f[3]","9","11"},
    {".k.qa.a:1;f:{.k.qa.a::x;.k.qa.a};f[\"abc\"]","f[\"xyz\"]","\"abc\"","\"xyz\""},
    {"f:{p:x+;p[y]};f[10;3]","f[20;4]","13","24"},
    {"f:{p:x*+;p[y;z]};f[2;3;4]","f[3;4;5]","14","27"},
    {"f:{p:++++++++;p[x;y]};f[3;4]","f[5;6]","7","11"},
    {"f:{p:x+-+-+-+-;p[y;z]};f[2;3;4]","f[10;3;4]","3","11"},
    {"f:{p::[x;10+-+-+-+-;20+-+-+-+-];p[y;z]};f[1;3;4]","f[0;3;4]","11","21"},
    {"f:{p:x+y*+-+-+-+-;p[z;2]};f[1;2;3]","f[2;3;4]","-1","-4"},
    {"f:{x+};p:f[10];p[3]","q:f[20];(p[3];q[4])","13","13 24"},
    {"f:{p:x+-+-+-+-;p};p:f[2];p[3;4]","q:f[10];(p[3;4];q[3;4])","3","3 11"},
    {"g:{x+1};f:{g@x};f[4]","g:10 20;f[0]","5","10"},
    {"g:{x+1};f:{g . ,x};f[4]","g:{x*2};f[5]","5","10"},
    {"g:{x+1};f:{$g};f[]","g:{x*2};f[]","\"{x+1}\"","\"{x*2}\""},
    {"g:{x+1};f:{p:g x +;p[y;z]};f[{x*2};3;4]","f[{x*3};3;4]","7","7"},
    {"f:{#x};f[{x+1}]","f[1 2 3]","1","3"},
    {"f:{@x};f[{x+1}]","f[{x*2}]","1","1"},
    {"f:{,x};ls:f[{x+1}];ls[0][3]","ls:f[{x*2}];ls[0][4]","4","8"},
    {"f:{x,y};ls:f[{x+1};{x*2}];(ls[0][3];ls[1][3])","ls:f[{x+2};{x*3}];(ls[0][3];ls[1][3])","4 6","5 9"},
    {"f:{x#y};ls:f[2;{x+1}];ls[1][3]","ls:f[3;{x*2}];ls[2][4]","4","8"},
  };
  DO(AE(qualifiedAndComposed),
    x=X(qualifiedAndComposed[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(qualifiedAndComposed[i].cv);
    irCheck(qualifiedAndComposed[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(qualifiedAndComposed[i].warm);expected=X(qualifiedAndComposed[i].wv);
    irCheck(qualifiedAndComposed[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  // A called RHS may replace a qualified destination's entire parent
  // dictionary. No native word address may survive in compiled code.
  x=X(".k.qa.a:1;h:{.k.qa::`a`b!3 4;x};f:{.k.qa.a::h[x];.k.qa.a};f[9]");f=X("f");
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  irCheck("qualified body RHS replaces namespace",x&&x->t==1&&*kI(x)==9&&ir&&ir->t==0);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f[12]");
  irCheck("warm qualified body after namespace replacement",x&&x->t==1&&*kI(x)==12&&ir&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  c=kclone(f);arg=Ki(15);result=c?dot(c,arg):0;
  irCheck("cloned qualified program resolves live destination",c&&kV(c)[CACHE_IR]==ir&&result&&result->t==1&&*kI(result)==15&&!kV(c)[CACHE_WD]);
  cd(result);cd(arg);cd(c);cd(f);
  x=X("c:0;h:{c+:1;.k.qa::`a`b!3 4;x};f:{.k.qa.a::h[x];c::99;.k.qa.a};f[7]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("c:0;h:{c+:1;.k.qa::`b! ,3;x};f[8]");
  irCheck("qualified body missing destination stops after RHS",fer>0&&ir&&ir->t==0&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("c");irCheck("qualified body failure is not replayed",x&&x->t==1&&*kI(x)==1);cd(x);cd(f);
  x=X(".k.qa.a:1;f:{if[0;.k.qa::x];.k.qa.a};f[9]");f=X("f");
  irCheck("explicit overlapping paths in brace body stay on words",x&&x->t==1&&*kI(x)==1&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  // Raw inline literals and computed application targets are recreated
  // from owning templates/stack operands, not parsed dictionary entries.
  struct {S cold,warm,cv,wv;} targets[]={
    {"f:{{x+1}[x]};f 2","f 4","3","5"},
    {"f:{{[a;b]a+b}[x;y]};f[2;3]","f[4;5]","5","9"},
    {"f:{{x+y}[x;]};p:f 3;p 10","q:f 5;q 10","13","15"},
    {"f:{{x+1} x};f 2","f 4","3","5"},
    {"f:{{x+1}'x};f 1 2","f 3 4","2 3","4 5"},
    {"f:{x {x+y}/y};f[10;1 2]","f[20;3 4]","13","27"},
    {"f:{p:{x+1}';p[x]};f 1 2","f 3 4","2 3","4 5"},
    {"f:{(+/) x};f 1 2","f 3 4","3","7"},
    {"g:{x+y};f:{(g[x;]) y};f[2;3]","f[4;5]","5","9"},
    {"g:{x+y};f:{(g[x;])'y};f[2;3 4]","f[4;5 6]","5 6","9 10"},
    {"f:{x[y]};f[10 20 30;1]","f[1.5 2.5 3.5;,2]","20",",3.5"},
    {"f:{x[y]};f[10 20 30;0 2]","f[4 5 6;!0]","10 30","!0"},
    {"f:{x[y]};f[10 20 30;(0;1 2)]","f[4 5 6;(2;0 1)]","(10;20 30)","(6;4 5)"},
  };
  DO(AE(targets),
    x=X(targets[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(targets[i].cv);
    irCheck(targets[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(targets[i].warm);expected=X(targets[i].wv);
    irCheck(targets[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("f:{a:x;{x+a}[2]};f 3");f=X("f");K captureExpected=X("5");
  irCheck("free-name literal retains native closure context",x&&captureExpected&&matchI(x,captureExpected)
          &&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(captureExpected);cd(f);
  x=X("f:{x[y]};f[10 20 30;0]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[10 20 30;];3;:]");
  irCheck("single vector index error without fallback",x&&x->t==0&&x->n==2
          &&kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f[10 20 30;2]");captureExpected=X("30");
  irCheck("single vector index resumes warm",x&&captureExpected&&matchI(x,captureExpected)
          &&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(captureExpected);cd(f);
  // A computed dyadic left operand runs after the target's native
  // context preparation. Exercise the same modes after word eviction.
  struct {S cold,warm,cv,wv;} staged[]={
    {"g:{x+y};f:{(x+1) g/y};f[2;3 4]","f[4;5 6]","10","16"},
    {"g:{x+y};h:{x+1};f:{(h x) g/y};f[2;3 4]","f[4;5 6]","10","16"},
    {"g:{x+y};h:{x+1};f:{(h[x]+1) g/y};f[2;3 4]","f[4;5 6]","11","17"},
    {"g:{x+y};h:{x+1};f:{(h'x) g/y};f[2 3;3 4]","f[4 5;5 6]","10 11","16 17"},
    {"g:{x+y};h:{x*y};f:{(x h'y+1) g/z};f[2;3 4;5 6]","f[4;5 6;7 8]","19 21","39 43"},
    {"g:{x+y};h:{x*y};f:{((x+1) h/y) g/z};f[2;3 4;5 6]","f[4;5 6;7 8]","47","165"},
    {"g:{x+y};f:{(:[x>0;x+1;0-x]) g/y};f[2;3 4]","f[-3;5 6]","10","14"},
    {"g:{x+y};h:{x+1};f:{(:[x>0;h[x];0-x]) g/y};f[2;3 4]","f[-3;5 6]","10","14"},
    {"g:{x+y};h:{x*y};f:{(:[x>0;(x+1) h/y;0-x]) g/z};f[2;3 4;5 6]","f[-3;5 6;7 8]","47","18"},
    {"g:{x+y+a};h:{x+1};f:{a:x;(h[x]) g/y};f[2;3 4]","f[4;5 6]","14","24"},
    {"g:{x*y};f:{(x+1) g'y};f[2;3 4]","f[4;5 6]","9 12","25 30"},
    {"g:{x+y};f:{(x+1) g\\y};f[2;3 4]","f[4;5 6]","3 6 10","5 10 16"},
    {"g:{x-y};f:{(x+1) g/:y};f[2;3 4]","f[4;5 6]","0 -1","0 -1"},
    {"g:{x-y};f:{(x+1) g\\:y};f[2 3;4 5]","f[4 5;6 7]","(-1 -2;0 -1)","(-1 -2;0 -1)"},
    {"g:{x+y};f:{(x+1) g/y+2};f[2;3 4]","f[4;5 6]","14","20"},
    {"g:{x+y};f:{(x;y) g/z};f[2;3;4 5]","f[4;5;6 7]","11 12","17 18"},
    {"g:{x+y};f:{(x+1) y/z};f[2;g;3 4]","f[4;g;5 6]","10","16"},
    {"f:{(x+1) {x+y}/y};f[2;3 4]","f[4;5 6]","10","16"},
    {"g:{x+1};f:{g'(x+2)};f 1 2","f 3 4","4 5","6 7"},
    {"g:{x+y};f:{x g/(y+1)};f[2;3 4]","f[4;5 6]","11","17"},
    {"g:{x+y+a};f:{a:x;(a+1) g/y};f[2;3 4]","f[4;5 6]","14","24"},
  };
  DO(AE(staged),
    x=X(staged[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(staged[i].cv);
    irCheck(staged[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(staged[i].warm);expected=X(staged[i].wv);
    irCheck(staged[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  // Two escaped projections from one literal own distinct conjunctions
  // but share a memo and its immutable inner program.
  x=X("f:{{[a;b]a+b}[x;]}");cd(x);
  x=X("p:f 3");cd(x);x=X("q:f 5");cd(x);x=X("p[10]");f=X("f");
  K p=X("p"),q=X("q");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  K memo=p&&p->t==7?kV(p)[CACHE_IR]:0;
  K inner=memo&&memo->t==0&&memo->n==1?kK(memo)[0]:0;
  K template=0;
  if(ir&&ir->t==0){K pool=kK(ir)[1];DO(pool->n,if(kK(pool)[i]->t==7){template=kK(pool)[i];break;})}
  irCheck("independent projections share inner bytecode",x&&x->t==1&&*kI(x)==13&&inner&&inner->t==0&&inner->n==4
          &&q&&q->t==7&&kV(q)[CACHE_IR]==memo&&template&&kV(template)[CACHE_IR]==memo
          &&kV(p)[CONJ]!=kV(q)[CONJ]&&!kV(template)[CACHE_TREE]&&!kV(template)[CACHE_WD]);cd(x);
  irCheck("independent clones share only immutable declarations",
          p&&q&&template&&kV(p)[CODE]==kV(template)[CODE]&&kV(q)[CODE]==kV(p)[CODE]
          &&kV(p)[PARAMS]==kV(q)[PARAMS]&&kV(p)[LOCALS]==kV(q)[LOCALS]
          &&kV(p)[CACHE_TREE]!=kV(q)[CACHE_TREE]);
  if(q){cd(kV(q)[CACHE_WD]);kV(q)[CACHE_WD]=0;}
  x=X("q[10]");
  irCheck("fresh projection executes shared bytecode without parsing",x&&x->t==1&&*kI(x)==15
          &&q&&memo&&kK(memo)[0]==inner&&!kV(q)[CACHE_WD]);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("r:f 7");cd(x);x=X("r[10]");K r=X("r");
  irCheck("later instantiation shares memo after outer word eviction",x&&x->t==1&&*kI(x)==17
          &&r&&r->t==7&&kV(r)[CACHE_IR]==memo&&!kV(r)[CACHE_WD]
          &&f&&!kV(f)[CACHE_WD]);cd(x);cd(r);cd(p);cd(q);cd(f);
  x=X("g:{x+y};f:{(x+1 2 3) g/y};f[1 2 3;4 5]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[1 2;];3 4;:]");
  irCheck("computed left error unwinds prepared operands",x&&x->t==0&&x->n==2&&kK(x)[0]->t==1
          &&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f[1 2 3;4 5]");K stagedExpected=X("11 13 15");
  irCheck("warm computed left after error",x&&stagedExpected&&matchI(x,stagedExpected)
          &&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(stagedExpected);cd(f);
  // Left-side bracket application observes the prepared native context.
  x=X("g:{x+y};h:{x+1};f:{(h[x]) g/y};f[2;3 4]");f=X("f");
  ir=kV(f)[CACHE_IR];
  irCheck("calling computed left compiles",x&&x->t==1&&*kI(x)==10&&ir&&ir->t==0);cd(x);
  cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  x=X("f[4;5 6]");
  irCheck("calling computed left warms without words",x&&x->t==1&&*kI(x)==16
          &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("g:{x+y};h:{x+1 2 3};f:{(h[x]) g/y};f[1 2 3;4 5]");f=X("f");cd(x);
  ir=kV(f)[CACHE_IR];cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  x=X("@[f[1 2;];3 4;:]");
  irCheck("left-side call error unwinds suspended operands",x&&x->t==0&&x->n==2
          &&kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f[1 2 3;4 5]");K callExpected=X("11 13 15");
  irCheck("warm call after left-side call error",x&&callExpected&&matchI(x,callExpected)
          &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(callExpected);cd(f);
  x=X("g:{x+y};h:{x*y};f:{((x+1 2 3) h/y) g/z};f[1 2 3;4 5;6 7]");f=X("f");cd(x);
  ir=kV(f)[CACHE_IR];cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  x=X("@[f[;4 5;6 7];1 2;:]");
  irCheck("nested staged error releases both pairs",x&&x->t==0&&x->n==2&&kK(x)[0]->t==1
          &&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f[1 2 3;4 5;6 7]");K nestedExpected=X("53 93 133");
  irCheck("nested stage warms after error",x&&nestedExpected&&matchI(x,nestedExpected)
          &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(nestedExpected);cd(f);
  x=X("g:{x+y};c:0;h:{c+:1;x+1};f:{(:[x>0;h[x];0-x]) g/y};f[2;3 4]");f=X("f");
  ir=kV(f)[CACHE_IR];irCheck("conditional left calls selected arm",x&&x->t==1&&*kI(x)==10&&ir&&ir->t==0);cd(x);
  cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  x=X("f[-3;5 6]");irCheck("conditional left warm alternate arm",x&&x->t==1&&*kI(x)==14&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("c");irCheck("unselected staged arm does not call",x&&x->t==1&&*kI(x)==1);cd(x);
  // The target survives rebinding by a left-side call; the next
  // invocation must resolve the new binding. Each call increments once.
  x=X("g:{x+y};c:0;h:{c+:1;g::{x*y};x+1};f:{(h[x]) g/y};f[2;3 4]");f=X("f");
  ir=kV(f)[CACHE_IR];
  irCheck("left-side rebind retains prepared callable",x&&x->t==1&&*kI(x)==10&&ir&&ir->t==0);cd(x);
  cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  x=X("f[4;5 6]");
  irCheck("next call resolves replacement target",x&&x->t==1&&*kI(x)==150
          &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  x=X("c");irCheck("left-side effects occur once per call",x&&x->t==1&&*kI(x)==2);cd(x);
  // Capture snapshots have independent owning entries, not pointers into
  // the outer activation or an independent-literal program memo.
  x=X("f:{[a]{[b]a+b}};p:f 3");cd(x);f=X("f");ir=kV(f)[CACHE_IR];
  p=X("p");
  irCheck("terminal capturing literal compiled",ir&&ir->t==0&&p&&p->t==7
          &&kV(p)[CACHE_TREE]&&kV(p)[CACHE_IR]&&kK(p)[CACHE_IR]->n==2
          &&!kK(kK(p)[CACHE_IR])[1]);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("q:f 5");cd(x);q=X("q");
  irCheck("separate captured environments after word eviction",
          f&&!kV(f)[CACHE_WD]&&kV(f)[CACHE_IR]==ir&&p&&q
          &&kV(p)[CACHE_TREE]&&kV(q)[CACHE_TREE]&&kV(p)[CACHE_TREE]!=kV(q)[CACHE_TREE]);
  x=X("f:{x};(p[10];q[10])");K captureResults=X("13 15");
  irCheck("captured values survive parent replacement",x&&captureResults&&matchI(x,captureResults));
  cd(x);cd(captureResults);cd(p);cd(q);cd(f);
  // Captured environments are private; an exact layout and its program
  // may be shared by sibling instances of the same source template.
  x=X("f:{[a]{[b]a+b}};p:f 3");cd(x);p=X("p");
  K captureCache=p?kV(p)[CACHE_IR]:0;
  x=X("p[10]");
  K captureIR=captureCache&&captureCache->t==0&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("captured body uses slot bytecode",x&&x->t==1&&*kI(x)==13&&captureIR
          &&captureIR->t==0&&captureIR->n==4&&kK(captureIR)[2]->n==0);cd(x);
  if(p){cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;}
  x=X("p[20]");
  irCheck("captured body warms without words",x&&x->t==1&&*kI(x)==23&&captureIR
          &&kK(captureCache)[1]==captureIR&&!kV(p)[CACHE_WD]);cd(x);
  K clonedCapture=p?kclone(p):0;
  irCheck("legacy clone drops private captured layout and tree",clonedCapture
          &&!kV(clonedCapture)[CACHE_IR]&&!kV(clonedCapture)[CACHE_TREE]);cd(clonedCapture);
  x=X("q:f 5");cd(x);q=X("q");x=X("q[20]");
  K qcache=q?kV(q)[CACHE_IR]:0;
  irCheck("fresh sibling uses shared captured bytecode without parsing",x&&x->t==1&&*kI(x)==25
          &&qcache==captureCache&&captureIR&&kK(qcache)[1]==captureIR
          &&kV(p)[CACHE_TREE]!=kV(q)[CACHE_TREE]&&!kV(q)[CACHE_WD]);cd(x);cd(q);cd(p);
  x=X("f:{[a;c]{[b]a+b*c}};p:f[3;4]");cd(x);p=X("p");
  x=X("p[10]");captureCache=p?kV(p)[CACHE_IR]:0;
  captureIR=captureCache&&captureCache->t==0&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("two captured slots compile",x&&x->t==1&&*kI(x)==43&&captureIR&&captureIR->t==0);cd(x);
  // Simulate native replacement with a different slot ordering. A
  // stale program would compute 34 rather than 43.
  K reordered=p?kclone(kV(p)[CACHE_TREE]):0;
  if(reordered&&reordered->n==3){
    K tmp=kK(reordered)[1];kK(reordered)[1]=kK(reordered)[2];kK(reordered)[2]=tmp;
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    cd(kV(p)[CACHE_TREE]);kV(p)[CACHE_TREE]=reordered;
    x=X("p[10]");
    irCheck("changed capture layout reparses instead of using stale slots",x&&x->t==1&&*kI(x)==43
            &&kV(p)[CACHE_WD]&&kK(captureCache)[1]==captureIR);cd(x);
    tmp=kK(reordered)[1];kK(reordered)[1]=kK(reordered)[2];kK(reordered)[2]=tmp;
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X("p[10]");
    irCheck("matching capture layout resumes compiled execution",x&&x->t==1&&*kI(x)==43
            &&!kV(p)[CACHE_WD]&&kK(captureCache)[1]==captureIR);cd(x);
  }else {cd(reordered);irCheck("captured layout fixture",0);}
  cd(p);
  x=X("f:{[a]{[b]a+b}};p:f 1 2");cd(x);p=X("p");
  x=X("p[10]");K vectorCapture=X("11 12");
  captureCache=kV(p)[CACHE_IR];captureIR=captureCache&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("vector captured slot uses native addition",x&&vectorCapture&&matchI(x,vectorCapture)&&captureIR&&captureIR->t==0);
  cd(x);cd(vectorCapture);
  x=X("@[p;1 2 3;:]");
  irCheck("captured body error unwinds",x&&x->t==0&&x->n==2&&kK(x)[0]->t==1&&*kI(kK(x)[0])==1);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("p[20]");vectorCapture=X("21 22");
  irCheck("captured vector body resumes warm after error",x&&vectorCapture&&matchI(x,vectorCapture)
          &&!kV(p)[CACHE_WD]&&kK(captureCache)[1]==captureIR);cd(x);cd(vectorCapture);cd(p);
  x=X("f:{a:x;{[b]a+b}};p:f 7");cd(x);f=X("f");ir=kV(f)[CACHE_IR];
  irCheck("terminal closure captures initialized local",ir&&ir->t==0);cd(f);
  x=X("p[10]");irCheck("captured local remains after return",x&&x->t==1&&*kI(x)==17);cd(x);
  // A captured callable or vector is loaded as an application target,
  // not as a numeric data operand. The sibling memo never owns values.
  x=X("f:{[a;h]{[b]h[a+b]}};p:f[3;{x*2}];q:f[5;{x+1}]");cd(x);p=X("p");q=X("q");
  x=X("p[10]");captureCache=p?kV(p)[CACHE_IR]:0;
  captureIR=captureCache&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("captured callable bracket body compiles",x&&x->t==1&&*kI(x)==26&&captureIR&&captureIR->t==0);cd(x);
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("p[20]");
  irCheck("captured callable warms",x&&x->t==1&&*kI(x)==46&&captureIR&&!kV(p)[CACHE_WD]);cd(x);
  x=X("q[20]");
  irCheck("captured callable sibling uses its own target",x&&x->t==1&&*kI(x)==26&&captureIR
          &&kV(q)[CACHE_IR]==captureCache&&!kV(q)[CACHE_WD]);cd(x);cd(q);cd(p);
  x=X("f:{[a]{[b]a[b]}};p:f 10 20 30");cd(x);p=X("p");
  x=X("p[1]");captureCache=p?kV(p)[CACHE_IR]:0;
  captureIR=captureCache&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("captured vector indexing compiles",x&&x->t==1&&*kI(x)==20&&captureIR&&captureIR->t==0);cd(x);
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("p[2]");irCheck("captured vector indexes warm",x&&x->t==1&&*kI(x)==30&&!kV(p)[CACHE_WD]);cd(x);
  x=X("@[p;9;:]");irCheck("captured bracket error unwinds",x&&x->t==0&&x->n==2
          &&kK(x)[0]->t==1&&*kI(kK(x)[0])==1);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("p[0]");irCheck("captured bracket recovers warm",x&&x->t==1&&*kI(x)==10
          &&!kV(p)[CACHE_WD]&&kK(captureCache)[1]==captureIR);cd(x);cd(p);
  x=X("f:{[a]{[b]a+:b;a}};p:f 3");cd(x);p=X("p");
  x=X("q:f 5");cd(x);q=X("q");
  x=X("p[10]");captureCache=p?kV(p)[CACHE_IR]:0;
  captureIR=captureCache&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("mutable captured body compiles",x&&x->t==1&&*kI(x)==13&&captureIR&&captureIR->t==0);cd(x);
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("q[20]");irCheck("sibling mutation has a private slot",x&&x->t==1&&*kI(x)==25
          &&kV(q)[CACHE_IR]==captureCache&&!kV(q)[CACHE_WD]
          &&DI(kV(p)[CACHE_TREE],1)!=DI(kV(q)[CACHE_TREE],1));cd(x);
  x=X("p[1]");irCheck("mutable capture persists warm",x&&x->t==1&&*kI(x)==14&&!kV(p)[CACHE_WD]);cd(x);
  cd(p);cd(q);
  // Distinguish single-word value/assignment capture from raw application.
  struct {S cold,warm,cv,wv;} captureForms[]={
    {"f:{[a]c:{[b]a+b};c[2]};f 3","f 5","5","7"},
    {"f:{[a]c:{[b]a+b};a+:1;c[2]};f 3","f 5","5","7"},
    {"f:{[a]{[b]a+b};a+1};f 3","f 5","4","6"},
    {"f:{[a]{[b]a+b}[2]};f 3","f 5","5","7"},
    {"f:{[a]{[b]a+b} 2};f 3","f 5","5","7"},
    {"f:{[a;c]{[b]a+b*c}[2]};f[3;4]","f[5;6]","11","17"},
  };
  DO(AE(captureForms),
    x=X(captureForms[i].cold);f=X("f");ir=f?kV(f)[CACHE_IR]:0;
    K expected=X(captureForms[i].cv);
    irCheck(captureForms[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);
    cd(x);cd(expected);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(captureForms[i].warm);expected=X(captureForms[i].wv);
    irCheck(captureForms[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
            &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(expected);cd(f);
  )
  // Raw instances attach the template memo only after native bracket
  // or prefix application has supplied the actual parent dictionary.
  struct {S cold,warm,cv,wv;} rawCaptures[]={
    {"f:{[a]{[b]a+b}[2]};f 3","f 5","5","7"},
    {"f:{[a]{[b]a+b} 2};f 3","f 5","5","7"},
    {"f:{[a;c]{[b]a+b*c}[2]};f[3;4]","f[5;6]","11","17"},
    {"f:{[a]{[b]a+:b;a}[2]};f 3","f 5","5","7"},
    {"f:{[a;h]{[b]a+:h[b];a}[2]};f[3;{x*2}]","f[5;{x+1}]","7","8"},
    {"g:10;f:{[a]{[b]g+a+b}[2]};f 3","g:20;f 5","15","27"},
  };
  DO(AE(rawCaptures),
    x=X(rawCaptures[i].cold);f=X("f");ir=f?kV(f)[CACHE_IR]:0;
    K expected=X(rawCaptures[i].cv);K template=0;
    if(ir&&ir->t==0&&ir->n==4){K constants=kK(ir)[1];
      DO2(constants->n,if(kK(constants)[j]->t==7){template=kK(constants)[j];break;})}
    K memo=template?kV(template)[CACHE_IR]:0;
    K body=memo&&memo->t==0&&memo->n==2?kK(memo)[1]:0;
    irCheck("raw capture publishes inner program",x&&expected&&matchI(x,expected)&&body&&body->t==0&&body->n==4
         &&!kV(template)[CACHE_TREE]&&!kV(template)[CACHE_WD]);
    cd(x);cd(expected);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    I hits=irRawWarmHits;
    x=X(rawCaptures[i].warm);expected=X(rawCaptures[i].wv);
    irCheck("raw capture hits shared program without inner parse",x&&expected&&matchI(x,expected)
       &&irRawWarmHits==hits+1&&memo&&kK(memo)[1]==body&&!kV(f)[CACHE_WD]);
    cd(x);cd(expected);cd(f);
  )
  x=X("f:{[a;h]{[b]a+:h[b];a}};p:f[3;{x*2}];q:f[5;{x+1}]");cd(x);p=X("p");q=X("q");
  x=X("p[10]");captureCache=p?kV(p)[CACHE_IR]:0;
  captureIR=captureCache&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("captured call in numeric amendment compiles",x&&x->t==1&&*kI(x)==23&&captureIR&&captureIR->t==0);cd(x);
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("p[20]");irCheck("captured call/amendment warms",x&&x->t==1&&*kI(x)==63
           &&!kV(p)[CACHE_WD]&&kK(captureCache)[1]==captureIR);cd(x);
  x=X("q[4]");irCheck("captured mixed sibling uses own slots",x&&x->t==1&&*kI(x)==10
           &&!kV(q)[CACHE_WD]&&kV(q)[CACHE_IR]==captureCache);cd(x);cd(p);cd(q);
  // Assigned closures can escape and retain declaration sharing, but
  // each snapshot contains its own entries and its own activation tree.
  x=X("f:{[a]c:{[b]a+b};c};p:f 3");cd(x);f=X("f");p=X("p");ir=kV(f)[CACHE_IR];
  irCheck("assigned escaping capture compiles",ir&&ir->t==0&&p&&p->t==7&&kV(p)[CACHE_TREE]);
  cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  x=X("q:f 5");cd(x);q=X("q");
  irCheck("assigned sibling declarations shared, environments private",
          !kV(f)[CACHE_WD]&&kV(f)[CACHE_IR]==ir&&p&&q
          &&kV(p)[CODE]==kV(q)[CODE]&&kV(p)[PARAMS]==kV(q)[PARAMS]
          &&kV(p)[LOCALS]==kV(q)[LOCALS]&&kV(p)[CACHE_TREE]!=kV(q)[CACHE_TREE]);
  x=X("(p[2];q[4])");K escapedExpected=X("5 9");
  irCheck("assigned escaped captures keep values",x&&escapedExpected&&matchI(x,escapedExpected));
  cd(x);cd(escapedExpected);cd(p);cd(q);cd(f);
  x=X("f:{[a;h]{[b]a+:h[b];a}};p:f[3;10 20 30]");cd(x);p=X("p");
  x=X("p[1]");captureCache=p?kV(p)[CACHE_IR]:0;
  captureIR=captureCache&&captureCache->n==2?kK(captureCache)[1]:0;
  irCheck("captured indexed RHS amendment compiles",x&&x->t==1&&*kI(x)==23&&captureIR&&captureIR->t==0);cd(x);
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  // Native assignment errors return nil with fer set; @ reports (0;).
  x=X("@[p;9;:]");irCheck("captured RHS error leaves mutation pending",x&&x->t==0&&x->n==2
          &&kK(x)[0]->t==1&&*kI(kK(x)[0])==0&&kK(x)[1]->t==6&&!kV(p)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("p[0]");irCheck("captured mixed recovery does not repeat failed store",x&&x->t==1&&*kI(x)==33
          &&!kV(p)[CACHE_WD]&&kK(captureCache)[1]==captureIR);cd(x);cd(p);
  // Raw memo mismatch must never reuse slot indices for another shape.
  // Change the saved symbol layout in this isolated fixture, not the
  // actual runtime dictionary, to exercise private-memo recovery.
  x=X("f:{[a]{[b]a+b}[2]};f 3");cd(x);f=X("f");ir=kV(f)[CACHE_IR];
  K rawTemplate=0;
  if(ir&&ir->t==0&&ir->n==4){K constants=kK(ir)[1];DO(constants->n,if(kK(constants)[i]->t==7){rawTemplate=kK(constants)[i];break;})}
  K rawMemo=rawTemplate?kV(rawTemplate)[CACHE_IR]:0;
  if(rawMemo&&rawMemo->t==0&&rawMemo->n==2&&kK(rawMemo)[0]&&kK(rawMemo)[0]->n==2){
    K layout=kK(rawMemo)[0];S saved=kS(layout)[1];
    kS(layout)[1]=sp("differentCaptureName");I hits=irRawWarmHits;
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
    x=X("f 5");irCheck("raw capture mismatched layout uses private program",x&&x->t==1&&*kI(x)==7
        &&irRawWarmHits==hits&&kV(rawTemplate)[CACHE_IR]==rawMemo);cd(x);
    kS(layout)[1]=saved;
    x=X("f 7");irCheck("raw capture matching layout reuses memo again",x&&x->t==1&&*kI(x)==9
        &&irRawWarmHits==hits+1);cd(x);
  }else irCheck("raw capture layout fixture",0);
  cd(f);

  x=X("a:100;f:{[a]{[b;c]a+b+c}[;2]};p:f 3");cd(x);f=X("f");p=X("p");
  irCheck("raw capturing projection stays on native words",f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6&&p&&p->t==7);cd(p);cd(f);
  x=X("p[4]");irCheck("native projected raw function keeps legacy semantics",x&&x->t==1&&*kI(x)==9);cd(x);
  x=X("f:{[a]{[b]a[b]}[2]};f 10 20 30");cd(x);f=X("f");
  cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
  I rawHits=irRawWarmHits;
  // Invoke through the same prefix context as the warmed case. The
  // @ trap calls vf_ex directly and can have a different native parent
  // (and consequently no matching capture layout).
  x=X("f 1 2");irCheck("raw captured error uses warm inner code",!x&&fer>0&&irRawWarmHits==rawHits+1);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f 30 40 50");irCheck("raw captured warm error recovery",x&&x->t==1&&*kI(x)==50
      &&irRawWarmHits==rawHits+2&&!kV(f)[CACHE_WD]);cd(x);cd(f);

  // The expanded captured-frame whitelist is exercised on actual
  // compiled instances, with a second invocation after evicting words.
  struct {S cold,warm,cv,wv;} capturedMore[]={
    {"f:{[a]{[b]:[b>0;a+b;a-b]}};p:f 3;p[2]","p[-4]","5","7"},
    {"f:{[a]{[b]:[b>0;a+:b;a-:b];a}};p:f 3;p[2]","p[-3]","5","8"},
    {"f:{[a]{[b]+/a+b}};p:f 1 2 3;p[1]","p[2]","9","12"},
    {"f:{[a]{[b]+\\a+b}};p:f 1 2 3;p[1]","p[2]","2 5 9","3 7 12"},
    {"f:{[a]{[b]b+ +/'a}};p:f(1 2;3 4 5);p[1]","p[2]","4 13","5 14"},
    {"f:{[a;h]{[b]h[a+b;]}};p:f[3;{x+y}];q:p[2];q[4]","q:p[3];q[4]","9","10"},
    {"f:{[a]{[b]a[b]}};p:f \"abcd\";p[2]","p[1]","\"c\"","\"b\""},
    {"f:{[a]{[b]a[b]}};p:f (10;\"ab\";30);p[1]","p[2]","\"ab\"","30"},
    {"f:{[a]{[h]h[a]}};p:f 3;p[{x*2}]","p[10 20 30 40]","6","40"},
    {"d:.((`a;10);(`b;20));f:{[a]{[b]a[b]}};p:f[d];p[`b]","p[`a]","20","10"},
    {"f:{[a]{[b]a[1;0]+:b;a}};p:f(1 2;3 4);p[2]","p[4]","(1 2;5 4)","(1 2;9 4)"},
    {"f:{[a]{[b]a[;1]+:b;a}};p:f(1 2;3 4);p[2]","p[4]","(1 4;3 6)","(1 8;3 10)"},
    {"f:{[a]{[b]a[0;1]:b;a}};p:f(1 2;3 4);p[8]","p[9]","(1 8;3 4)","(1 9;3 4)"},
    {"f:{[a]{[b]a[]+:b;a}};p:f(1 2;3 4);p[2]","p[4]","(3 4;5 6)","(7 8;9 10)"},
    {"f:{[a;h]{[b]h (a+b)}};p:f[3;{x*2}];p[2]","p[4]","10","14"},
    {"f:{[a;h]{[b]h' a+b}};p:f[1 2 3;{x*2}];p[2]","p[4]","6 8 10","10 12 14"},
    {"f:{[a;h]{[b]a h/b}};p:f[3;{x+y}];p[1 2]","p[4 5]","6","12"},
    {"f:{[a]{[b]+[a;b]}};p:f 3;p[2]","p[4]","5","7"},
    {"f:{[a;h]{[b]h'[a+b]}};p:f[1 2 3;{x*2}];p[2]","p[4]","6 8 10","10 12 14"},
    {"f:{[a]{[b]a +/'b}};p:f 3;p[(1 2;3 4)]","p[(4 5;6 7)]","6 10","12 16"},
  };
  DO(AE(capturedMore),
    x=X(capturedMore[i].cold);p=X("p");
    K expected=X(capturedMore[i].cv);
    K memo=p?kV(p)[CACHE_IR]:0;
    K body=memo&&memo->t==0&&memo->n==2?kK(memo)[1]:0;
    irCheck(capturedMore[i].cold,x&&expected&&matchI(x,expected)&&body&&body->t==0&&body->n==4);
    cd(x);cd(expected);
    if(p){cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;}
    x=X(capturedMore[i].warm);expected=X(capturedMore[i].wv);
    irCheck(capturedMore[i].warm,x&&expected&&matchI(x,expected)&&body&&body->t==0
        &&!kV(p)[CACHE_WD]&&kK(memo)[1]==body);cd(x);cd(expected);cd(p);
  )
  // The same layout memo is shared, but mutation targets must be private.
  {
  x=X("f:{[a;h]{[b]a[1;0]+:h[b];a}};p:f[(1 2;3 4);{x*2}];q:f[(5 6;7 8);{x+1}]");cd(x);
  p=X("p");q=X("q");
  x=X("p[2]");K old=ci(x);captureCache=kV(p)[CACHE_IR];
  captureIR=captureCache&&captureCache->t==0&&captureCache->n==2?kK(captureCache)[1]:0;
  K expected=X("(1 2;7 4)");
  irCheck("captured path with callable RHS compiles",x&&expected&&matchI(x,expected)&&captureIR&&captureIR->t==0);cd(x);cd(expected);
  cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
  x=X("p[3]");expected=X("(1 2;13 4)");
  irCheck("captured path warms after callable RHS",x&&expected&&matchI(x,expected)&&!kV(p)[CACHE_WD]);cd(x);cd(expected);
  expected=X("(1 2;7 4)");irCheck("captured path detaches shared result",old&&expected&&matchI(old,expected));cd(old);cd(expected);
  x=X("q[4]");expected=X("(5 6;12 8)");
  irCheck("captured path sibling has independent environment",x&&expected&&matchI(x,expected)&&
    kV(q)[CACHE_IR]==captureCache&&!kV(q)[CACHE_WD]&&DI(kV(p)[CACHE_TREE],1)!=DI(kV(q)[CACHE_TREE],1));
  cd(x);cd(expected);cd(p);cd(q);
  struct {S init,call,expect;} wordCalls[]={
    {"g:+[10;];f:{g[x]};f[1]","f[1 2 3]","11 12 13"},
    {"g:-[;10];f:{g[x]};f[1]","f[1 2 3]","-9 -8 -7"},
    {"g:2*3+;f:{g[x]};f[1]","f[1 2 3]","8 10 12"},
  };
  DO(AE(wordCalls),
    x=X(wordCalls[i].init);cd(x);f=X("f");K program=kV(f)[CACHE_IR];
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;I hits=irWordDirectHits;I fast=irNumericWordHits;
    x=X(wordCalls[i].call);K expected=X(wordCalls[i].expect);
    irCheck("warm projection/composition directly dispatches",x&&expected&&matchI(x,expected)&&
      irWordDirectHits==hits+1&&irNumericWordHits==fast+1&&program&&program->t==0&&kV(f)[CACHE_IR]==program&&!kV(f)[CACHE_WD]);
    cd(x);cd(expected);cd(f);
  )
  }
  // Independent inner declarations may share code, never local entries.
  {
    x=X("f:{[a]{[b]d:b+1;d*2}}");cd(x);
    x=X("p:f 3");cd(x);x=X("q:f 4");cd(x);x=X("p[5]");f=X("f");p=X("p");q=X("q");
    K memo=p?kV(p)[CACHE_IR]:0,inner=memo&&memo->t==0&&memo->n==1?kK(memo)[0]:0;
    irCheck("independent terminal literal with locals compiles",x&&x->t==1&&*kI(x)==12&&
      inner&&inner->t==0&&q&&kV(q)[CACHE_IR]==memo&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);cd(x);
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X("q[9]");irCheck("independent locals warm across instances",x&&x->t==1&&*kI(x)==20&&
      !kV(q)[CACHE_WD]&&kV(p)[CACHE_TREE]!=kV(q)[CACHE_TREE]&&
      DI(kV(p)[CACHE_TREE],1)!=DI(kV(q)[CACHE_TREE],1));cd(x);
    x=X("p[7]");irCheck("independent locals retain private activation",x&&x->t==1&&*kI(x)==16&&
      !kV(p)[CACHE_WD]);cd(x);cd(q);cd(p);cd(f);
  }
  {
    x=X("f:{[a]{[b]d:b+1;d*2}[a]};f 3");f=X("f");
    K program=f?kV(f)[CACHE_IR]:0,raw=0;
    if(program&&program->t==0){K pool=kK(program)[1];DO(pool->n,if(kK(pool)[i]->t==7)raw=kK(pool)[i])}
    K memo=raw?kV(raw)[CACHE_IR]:0,inner=memo&&memo->t==0&&memo->n==1?kK(memo)[0]:0;
    irCheck("raw independent literal with locals compiles",x&&x->t==1&&*kI(x)==8&&inner&&inner->t==0);cd(x);
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
    x=X("f 7");irCheck("raw independent locals reuse shared program",x&&x->t==1&&*kI(x)==16&&
      !kV(f)[CACHE_WD]&&memo&&kK(memo)[0]==inner&&!kV(raw)[CACHE_TREE]);cd(x);cd(f);
  }
  {
    struct {S init,call,expect;} calls[]={
      {"g:-:-:;f:{g[x]};f[1]","f[1 2 3]","1 2 3"},
      {"g:2*-:;f:{g[x]};f[1]","f[1 2 3]","-2 -4 -6"},
      {"g:-:2*;f:{g[x]};f[1]","f[1 2 3]","-2 -4 -6"},
      {"g:10<;f:{g[x]};f[1]","f[1 20]","0 1"},
      {"g:|[10;];f:{g[x]};f[1]","f[1 20]","10 20"},
      {"g:-;f:{g[x;y]};f[2;1]","f[10 20;1 2]","9 18"},
      {"f:{-[x;y]};f[2;1]","f[10 20;1 2]","9 18"},
      {"g:-:;f:{g[x]};f[1]","f[1 2 3]","-1 -2 -3"},
    };
    DO(AE(calls),x=X(calls[i].init);cd(x);f=X("f");
       K program=kV(f)[CACHE_IR];cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;I hits=irNumericWordHits;
       x=X(calls[i].call);K expected=X(calls[i].expect);
       irCheck(calls[i].init,x&&expected&&matchI(x,expected)&&irNumericWordHits==hits+1&&
         program&&program->t==0&&kV(f)[CACHE_IR]==program&&!kV(f)[CACHE_WD]);
       cd(x);cd(expected);cd(f);)
  }
  // Captured globals are late-bound through the same metadata as
  // ordinary bodies. Two siblings share code, not environments.
  {
    x=X("g:10;f:{[a]{[b]g+a+b}}");cd(x);
    x=X("p:f 3");cd(x);x=X("q:f 5");cd(x);p=X("p");q=X("q");f=X("f");
    x=X("p[2]");K memo=kV(p)[CACHE_IR],body=memo&&memo->t==0&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured global publishes one shared program",x&&x->t==1&&*kI(x)==15&&
      body&&body->t==0&&kK(body)[2]->n==1&&kV(q)[CACHE_IR]==memo);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
    x=X("g:20;p[2]");irCheck("captured global rebind without reparsing",x&&x->t==1&&*kI(x)==25&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==body);cd(x);
    x=X("q[2]");irCheck("captured global sibling uses private frame",x&&x->t==1&&*kI(x)==27&&
      !kV(q)[CACHE_WD]&&kV(q)[CACHE_TREE]!=kV(p)[CACHE_TREE]);cd(x);cd(q);cd(p);cd(f);
  }
  {
    x=X(".k.ns:.,(`g;10);f:{[a]{[b].k.ns.g+a+b}};p:f 3;p[2]");p=X("p");
    K memo=kV(p)[CACHE_IR],body=memo&&memo->n==2?kK(memo)[1]:0;
    irCheck("qualified captured global publishes code",x&&x->t==1&&*kI(x)==15&&body&&body->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X(".k.ns:.,(`g;20);p[2]");irCheck("captured global resolves replaced namespace",x&&x->t==1&&*kI(x)==25&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==body);cd(x);cd(p);
  }
  {
    x=X("g:{x*2};f:{[a]{[b]a+g[b]}};p:f 3;p[2]");p=X("p");
    K memo=kV(p)[CACHE_IR],body=memo&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured named global call compiles",x&&x->t==1&&*kI(x)==7&&body&&body->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X("g:{x+10};p[2]");irCheck("captured global callable is late bound",x&&x->t==1&&*kI(x)==15&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==body);cd(x);cd(p);
  }
  {
    // The legacy parsed-word evaluator cannot safely retain a borrowed
    // qualified slot across replacement of the containing namespace.
    x=X(".k.ns.g:10;h:{.k.ns::`g`other!100 0;x};f:{[a]{[b]a+.k.ns.g+h[b]}};p:f 3;p[2]");p=X("p");
    K memo=kV(p)[CACHE_IR],body=memo&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured global re-resolves after call replaces namespace",x&&x->t==1&&*kI(x)==105&&
      body&&body->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X(".k.ns.g:20;p[4]");irCheck("captured global replacement works on warm call",x&&x->t==1&&*kI(x)==107&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==body);cd(x);cd(p);
  }
  {
    x=X("g:100;f:{[a]{[b]g+:b;a+g}}");cd(x);x=X("p:f 3");cd(x);x=X("q:f 5");cd(x);
    p=X("p");q=X("q");x=X("p[2]");
    K memo=kV(p)[CACHE_IR],body=memo&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured numeric global augmentation compiles",x&&x->t==1&&*kI(x)==105&&body&&body->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X("q[4]");irCheck("captured sibling augments shared global via same memo",x&&x->t==1&&*kI(x)==111&&
      !kV(q)[CACHE_WD]&&kV(q)[CACHE_IR]==memo);cd(x);
    x=X("g:200;p[1]");irCheck("captured global augmentation re-resolves binding",x&&x->t==1&&*kI(x)==204&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==body);cd(x);cd(q);cd(p);
  }
  {
    struct {S init,warm,cv,wv;} controls[]={
      {"f:{[a]{[b]do[b;a+:1];a}};p:f 3;p[2]","p[4]","5","9"},
      {"f:{[a]{[b]while[a<b;a+:1];a}};p:f 3;p[5]","p[9]","5","9"},
      {"f:{[a]{[b]if[b>0;a+:b];a}};p:f 3;p[2]","p[-2]","5","5"},
      {"f:{[a]{[b]do[b;if[a>4;:a];a+:1];a}};p:f 3;p[5]","p[2]","5","5"},
      {"g:2;f:{[a]{[b]do[b;a+:g];a}};p:f 3;p[2]","g:3;p[2]","7","13"},
    };
    DO(AE(controls),x=X(controls[i].init);p=X("p");K expected=X(controls[i].cv);
       K memo=kV(p)[CACHE_IR];K body=memo&&memo->n==2?kK(memo)[1]:0;
       irCheck(controls[i].init,x&&expected&&matchI(x,expected)&&body&&body->t==0);cd(x);cd(expected);
       cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
       x=X(controls[i].warm);expected=X(controls[i].wv);
       irCheck(controls[i].warm,x&&expected&&matchI(x,expected)&&!kV(p)[CACHE_WD]&&
         memo&&kK(memo)[1]==body);cd(x);cd(expected);cd(p);)
  }
  {
    x=X("g:{[a;b]a-b};p:g[10;]");cd(x);
    x=X("p[2]");cd(x);x=X("f:{p[x]};f[2]");cd(x);p=X("p");f=X("f");
    K body=kV(p)[CACHE_IR];K caller=kV(f)[CACHE_IR];
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;
    I hits=irBraceDirectHits;
    x=X("f[1 2 3]");K expected=X("9 8 7");
    irCheck("warm projected brace uses direct native activation",x&&expected&&matchI(x,expected)&&
      irBraceDirectHits>hits&&body&&body->t==0&&kV(p)[CACHE_IR]==body&&caller&&caller->t==0&&
      !kV(p)[CACHE_WD]&&!kV(f)[CACHE_WD]);cd(x);cd(expected);cd(p);cd(f);
  }
  {
    x=X("g:{[a;b]a+b};p:g[1 2;]");cd(x);x=X("p[3 4]");cd(x);
    x=X("f:{p[x]};f[3 4]");cd(x);f=X("f");p=X("p");
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    I hits=irBraceDirectHits;
    x=X("f[1 2 3]");irCheck("warm projected brace propagates error without replay",!x&&fer>0&&
      irBraceDirectHits>hits&&!kV(f)[CACHE_WD]&&!kV(p)[CACHE_WD]);cd(x);
    fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
    x=X("f[4 5]");K expected=X("5 7");
    irCheck("warm projected brace recovers after error",x&&expected&&matchI(x,expected)&&
      !kV(f)[CACHE_WD]&&!kV(p)[CACHE_WD]);cd(x);cd(expected);cd(p);cd(f);
  }
  // A second capture level must own its own snapshot and share only
  // the exact-layout memo. Evict parsed words at each level.
  {
    x=X("f:{[a]{[b]{[c]a+b+c}}};p:f 3;q:p[2];q[4]");p=X("p");q=X("q");f=X("f");
    K pm=p?kV(p)[CACHE_IR]:0,qm=q?kV(q)[CACHE_IR]:0;
    K pp=pm&&pm->t==0&&pm->n==2?kK(pm)[1]:0,qp=qm&&qm->t==0&&qm->n==2?kK(qm)[1]:0;
    irCheck("nested capture publishes both exact-layout programs",x&&x->t==1&&*kI(x)==9&&
      pp&&pp->t==0&&qp&&qp->t==0&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==0);
    cd(x);cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;cd(kV(q)[CACHE_WD]);kV(q)[CACHE_WD]=0;
    x=X("r:p[5];r[4]");K r=X("r");
    irCheck("nested capture reuses program and retains private snapshots",x&&x->t==1&&*kI(x)==12&&
      !kV(p)[CACHE_WD]&&r&&kV(r)[CACHE_IR]==qm&&!kV(r)[CACHE_WD]&&kV(r)[CACHE_TREE]!=kV(q)[CACHE_TREE]);cd(x);
    x=X("q[6]");irCheck("escaped nested capture survives sibling creation",x&&x->t==1&&*kI(x)==11&&
      !kV(q)[CACHE_WD]&&qm&&kK(qm)[1]==qp);cd(x);cd(r);cd(q);cd(p);cd(f);
  }
  {
    x=X("f:{[a]{[b]a*b+}};p:f 3;q:p[2];q[4]");p=X("p");
    K memo=p?kV(p)[CACHE_IR]:0,program=memo&&memo->t==0&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured composition construction compiles",x&&x->t==1&&*kI(x)==18&&program&&program->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X("r:p[4];(q[5];r[5])");K expected=X("21 27");
    irCheck("captured compositions own their nouns after sibling creation",x&&expected&&matchI(x,expected)&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==program);cd(x);cd(expected);cd(p);
  }
  {
    x=X("f:{[a]{[b]{[c]a+b+c}[4]}};p:f 3;p[2]");p=X("p");
    K memo=p?kV(p)[CACHE_IR]:0,program=memo&&memo->t==0&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured raw nested application publishes program",x&&x->t==1&&*kI(x)==9&&program&&program->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;I hits=irRawWarmHits;
    x=X("p[5]");irCheck("captured raw nested application runs warm without reparsing",x&&x->t==1&&*kI(x)==12&&
      irRawWarmHits==hits+1&&!kV(p)[CACHE_WD]&&kK(memo)[1]==program);cd(x);cd(p);
  }
  {
    x=X("f:{[a]{[b]a*b+a*b+}};p:f 3;q:p[2];q[4]");p=X("p");
    K memo=p?kV(p)[CACHE_IR]:0,program=memo&&memo->t==0&&memo->n==2?kK(memo)[1]:0;
    irCheck("captured long composition compiles",x&&x->t==1&&*kI(x)==60&&program&&program->t==0);cd(x);
    cd(kV(p)[CACHE_WD]);kV(p)[CACHE_WD]=0;
    x=X("r:p[4];r[5]");irCheck("captured long composition warms",x&&x->t==1&&*kI(x)==93&&
      !kV(p)[CACHE_WD]&&kK(memo)[1]==program);cd(x);cd(p);
  }
  {
    x=X("g:+[1 2;];f:{g[x]};f[3 4]");cd(x);f=X("f");
    cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;I hits=irNumericWordHits;
    x=X("f[1 2 3]");irCheck("numeric word kernel error is not replayed",!x&&fer>0&&
      irNumericWordHits==hits+1&&!kV(f)[CACHE_WD]);cd(x);
    fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
    x=X("f[4 5]");K expected=X("5 7");
    irCheck("numeric word recovers on warm call",x&&expected&&matchI(x,expected)&&
      irNumericWordHits==hits+2&&!kV(f)[CACHE_WD]);cd(x);cd(expected);cd(f);
  }
  // Every single-adverb instruction must be usable without the word cache.
  struct {S cold,warm,cv,wv;} adverbs[]={
    {"f:{+/x};f 1 2 3","f 4 5 6","6","15"},
    {"f:{+/x};f 1 2 3","f[!0]","6","0"},
    {"f:{*/x};f 1 2 3","f[!0]","6","1"},
    {"f:{-/x};f 10 2 3","f 20 3 4","5","13"},
    {"f:{*/x};f 1 2 3","f 4 5 6","6","120"},
    {"f:{|/x};f 1.5 2.5 0.5","f 4.5 1.5","2.5","4.5"},
    {"f:{+\\x};f 1 2 3","f 4 5 6","1 3 6","4 9 15"},
    {"f:{+\\x};f 1 2 3","f[!0]","1 3 6","!0"},
    {"f:{-\\x};f 10 2 3","f 20 3 4","10 8 5","20 17 13"},
    {"f:{x+/y};f[10;1 2 3]","f[2;4 5]","16","11"},
    {"f:{x+\\y};f[10;1 2 3]","f[2;4 5]","10 11 13 16","2 6 11"},
    {"f:{-:'x};f 1 2 3","f 4 5 6","-1 -2 -3","-4 -5 -6"},
    {"f:{x+'y};f[10 20;1 2]","f[3;4 5]","11 22","7 8"},
    {"f:{x*/:y};f[10 20;1 2]","f[3;4 5]","(10 20;20 40)","12 15"},
    {"f:{x*\\:y};f[10 20;1 2]","f[3;4 5]","(10 20;20 40)","12 15"},
    {"f:{-':x};f 1 4 9","f 5 6 7","3 5","1 1"},
    {"f:{x-':y};f[10;1 4 9]","f[3;5 6 7]","9 3 5","-2 1 1"},
    {"g:10;f:{g+/x};f 1 2 3","g:20;f 4 5","16","29"},
    {"f:{a:0;do[x;a+: +/1 2 3];a};f 2","f 3","12","18"},
    {"f:{(+/x)+y};f[1 2;3]","f[4 5;6]","6","15"},
  };
  DO(AE(adverbs),
    x=X(adverbs[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(adverbs[i].cv);
    irCheck(adverbs[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(adverbs[i].warm);expected=X(adverbs[i].wv);
    irCheck(adverbs[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("g:0;f:{g+:1;x+'y};f[1 2;3 4]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[1 2;];3 4 5;:]");
  irCheck("compiled each length error without fallback",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("g");irCheck("adverb error does not replay stores",x&&x->t==1&&*kI(x)==2);cd(x);
  x=X("f[10 20;1 2]");K expected=X("11 22");
  irCheck("warm each after error",x&&expected&&matchI(x,expected)&&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  x=X("f:{x!\\:y};f[1 2;3 4]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[;3 4];1.5 2.5;:]");
  irCheck("compiled each-left element error without fallback",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f:{#:'x};f 1 2");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f \"ab\"");expected=X("1 1");
  irCheck("nonnumeric each uses word evaluator",x&&expected&&matchI(x,expected)
          &&ir&&ir->t==0&&kV(f)[CACHE_WD]);cd(expected);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f 3 4");expected=X("1 1");
  irCheck("numeric each resumes compiled execution",x&&expected&&matchI(x,expected)
          &&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  // Named brace-function adverbs share ex2's context linkage and
  // native iteration, including captures of caller locals. Force the
  // outer bytecode to run again after its parsed words are discarded.
  struct {S cold,warm,cv,wv;} callableAdverbs[]={
    {"g:{x+1};f:{g'x};f 1 2 3","f 4 5","2 3 4","5 6"},
    {"g:{x+y};f:{g/x};f 1 2 3","f 4 5","6","9"},
    {"g:{x+y};f:{g\\x};f 1 2 3","f 4 5","1 3 6","4 9"},
    {"g:{x-y};f:{x g/y};f[10;1 2 3]","f[20;4 5]","4","11"},
    {"g:{x+y};f:{x g'y};f[1 2;3 4]","f[3;4 5]","4 6","7 8"},
    {"g:{x+y};f:{x g/:y};f[1 2;3 4]","f[3;4 5]","(4 5;5 6)","7 8"},
    {"g:{x+y};f:{x g\\:y};f[1 2;3 4]","f[3;4 5]","(4 5;5 6)","7 8"},
    {"g:{x+y};f:{g':x};f 1 2 3","f 4 5","3 5","9"},
    {"g:{x+a};f:{a:x;g'1 2};f 3","f 5","4 5","6 7"},
    {"a:50;g:{x+a};f:{a:x;g'1 2};f 3","f 5","4 5","6 7"},
    {"g:{x+1};f:{g'x};f 1 2","g:{x*2};f 3 4","2 3","6 8"},
    {"g:{[a;b]a+b};h:g[5;];f:{h'x};f 1 2","f 3 4","6 7","8 9"},
    {"a:0;g:{a+:1;x+1};f:{g'x};f 1 2","f 3 4","2 3","4 5"},
  };
  DO(AE(callableAdverbs),
    x=X(callableAdverbs[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(callableAdverbs[i].cv);
    irCheck(callableAdverbs[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(callableAdverbs[i].warm);expected=X(callableAdverbs[i].wv);
    irCheck(callableAdverbs[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("a");irCheck("callable each runs each application exactly once",x&&x->t==1&&*kI(x)==4);cd(x);
  x=X("g:{x+y};f:{x g'y};f[1 2;3 4]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[1 2;];3 4 5;:]");
  irCheck("callable each length error without reparsing",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f[1 2;4 5]");expected=X("5 7");
  irCheck("callable each recovers after error",x&&expected&&matchI(x,expected)
          &&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(expected);cd(f);
  x=X("g:{#x};f:{g'x};f 1 2");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f \"ab\"");expected=X("1 1");
  irCheck("callable each nonnumeric argument falls back",x&&expected&&matchI(x,expected)
          &&ir&&ir->t==0&&kV(f)[CACHE_WD]);cd(x);cd(expected);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f 3 4");expected=X("1 1");
  irCheck("callable each resumes bytecode",x&&expected&&matchI(x,expected)
          &&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(expected);cd(f);
  x=X("a:0;g:{a+:1;:[x=2;1 2+1 2 3;x]};f:{g'x};f 4 5");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f;1 2 3;:]");
  irCheck("callable element error without reparsing",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("a");irCheck("callable element error does not replay applications",x&&x->t==1&&*kI(x)==4);cd(x);cd(f);
  x=X("g:{x+1};f:{g'x};f 1 2");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("g:2;@[f;3 4;:]");
  irCheck("callable target rebound to data falls back",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("g:{x*2};f 5 6");expected=X("10 12");
  irCheck("callable target rebound to function resumes bytecode",x&&expected&&matchI(x,expected)
          &&f&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(x);cd(expected);cd(f);
  // Named native descriptors and nested seeded primitive chains are
  // general applications, not the numeric brace-only specialization.
  struct {S cold,warm,cv,wv;} extendedAdverbs[]={
    {"g:+;f:{g/x};f 1 2 3","g:*;f 2 3 4","6","24"},
    {"g:+;f:{x g/y};f[10;1 2 3]","g:*;f[2;3 4]","16","24"},
    {"g:+/;f:{g'x};f (1 2;3 4)","g:*/;f (2 3;4 5)","3 7","6 20"},
    {"g:2*+;f:{x g'y};f[1 2;3 4]","g:3*+;f[2 3;4 5]","8 12","18 24"},
    {"f:{x +/'y};f[10 20;(1 2;3 4)]","f[20;(5 6;7 8)]","(13 23;17 27)","31 35"},
    {"f:{x +\\'y};f[10;(1 2;3 4)]","f[20;(5 6;7 8)]","(10 11 13;10 13 17)","(20 25 31;20 27 35)"},
    {"c:0;l:{c::(10*c)+1;x};r:{c::(10*c)+2;x};f:{(l x) +/'r y};f[10;(1 2;3 4)]",
     "f[20;(5 6;7 8)]","13 17","31 35"},
  };
  DO(AE(extendedAdverbs),
    x=X(extendedAdverbs[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(extendedAdverbs[i].cv);
    irCheck(extendedAdverbs[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(extendedAdverbs[i].warm);expected=X(extendedAdverbs[i].wv);
    irCheck(extendedAdverbs[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
        &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("c");irCheck("seeded chain evaluates right before left exactly once",x&&x->t==1&&*kI(x)==2121);cd(x);
  // Two outer eachs retain the native seed handling (the seed is not
  // added to the inner row reductions).
  struct {S cold,warm,cv,wv;} deepAdverbs[]={
    {"f:{x +/''y};f[10;((1 2;3 4);(5 6;7 8))]",
     "f[20;((9 10;11 12);(13 14;15 16))]","(3 7;11 15)","(19 23;27 31)"},
    {"f:{x +/''''y};f[2;2 2 2 2 2#1 2]",
     "f[5;2 2 2 2 2#3 4]","2 2 2 2#3","2 2 2 2#7"},
    {"g:{x+y};f:{x (g)'y};f[1 2;3 4]","g:{x*y};f[2 3;4 5]","4 6","8 15"},
    {"g:{x+y};h:{g};f:{x (h[0])/y};f[10;1 2 3]","g:{x*y};f[2;3 4]","16","24"},
    {"f:{x (2*+)'y};f[1 2;3 4]","f[2 3;4 5]","8 12","12 16"},
    {"g:{x+y};f:{x (g[;])'y};f[1 2;3 4]","f[2 3;4 5]","4 6","6 8"},
    {"g:{x,y};f:{[y]\"a\" g/y};f[\"bc\"]","f[\"de\"]","\"abc\"","\"ade\""},
    {"g:{x,y};f:{x g/y};f[\"a\";\"bc\"]","f[\"d\";\"ef\"]","\"abc\"","\"def\""},
    {"g:{y[x]};f:{x (g)'y};p:{x+1};f[2;p]","p:{x*2};f[4;p]","3","8"},
    {"c:0;g:{x+y};h:{c::(10*c)+3;g};l:{c::(10*c)+1;x};r:{c::(10*c)+2;x};f:{(l x) (h[0])/r y};f[10;1 2 3]",
     "f[20;4 5]","16","29"},
  };
  DO(AE(deepAdverbs),
    x=X(deepAdverbs[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(deepAdverbs[i].cv);
    irCheck(deepAdverbs[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(deepAdverbs[i].warm);expected=X(deepAdverbs[i].wv);
    irCheck(deepAdverbs[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
        &&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("c");irCheck("computed infix evaluates right, target, left once",x&&x->t==1&&*kI(x)==231231);cd(x);
  // A callable left operand can install a native activation context.
  // Compile the initial call but keep the context-dependent warm guard.
  x=X("g:{x[y]};f:{x (g)'y};p:{x+1};f[p;2 3]");f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  expected=X("3 4");irCheck("callable left noun compiles cold",x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("p:{x*2};f[p;4 5]");expected=X("8 10");
  irCheck("rebound callable left noun preserves native context",x&&expected&&matchI(x,expected)&&ir&&kV(f)[CACHE_IR]==ir);cd(expected);cd(x);cd(f);
  x=X("c:0;g:{x+y};h:{c::(10*c)+3;g};l:{c::(10*c)+1;x[0]};r:{c::(10*c)+2;x};f:{(l x) (h[0])/r y};f[10 11;1 2 3]");
  f=X("f");cd(x);ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X(".[f;(!0;1 2 3);:]");
  irCheck("computed infix left failure releases staged target",x&&x->t==0&&x->n==2&&kK(x)[0]->t==1&&*kI(kK(x)[0])==1
          &&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("c");irCheck("computed infix failure does not replay",x&&x->t==1&&*kI(x)==231231);cd(x);
  x=X("f[20 21;4 5]");expected=X("29");
  irCheck("computed infix recovers warm",x&&expected&&matchI(x,expected)&&ir&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  x=X("g:0;f:{g+:1;x +/'y};f[10;(1 2;3 4)]");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f[10;];(1 2;\"ab\");:]");
  irCheck("seeded chain failure without replay",x&&x->t==0&&x->n==2&&kK(x)[0]->t==1&&*kI(kK(x)[0])==1
          &&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("g");irCheck("seeded chain failing call stores once",x&&x->t==1&&*kI(x)==2);cd(x);
  x=X("f[20;(5 6;7 8)]");expected=X("31 35");
  irCheck("seeded chain recovers warm",x&&expected&&matchI(x,expected)&&ir&&kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  // Array shapes are native primitives; chained each delegates each
  // subarray to its original native reduction or scan.
  struct {S cold,warm,cv,wv;} arrays[]={
    {"f:{+//x};f (1 2;3 4)","f ((1 2;3 4);(5 6;7 8))","10","36"},
    {"f:{*//x};f (1 2;3 4)","f (2 3;4 5)","24","120"},
    {"f:{,//x};f ((1 2;3 4);(5 6;7 8))","f (9 10;11 12)","1 2 3 4 5 6 7 8","9 10 11 12"},
    {"f:{&,/x};f (0 1;1 0)","f (1 0;0 1)","1 2","0 3"},
    {"f:{-+/&\\x};f 1 1 0","f 1 1 1 0","-2","-3"},
    {"f:{-+/&\\|\" \"=x};f \"abc    \"","f \"xy  \"","-4","-2"},
    {"f:{x@&~|&\\|\" \"=x};f \"abc    \"","f \"xy  \"","\"abc\"","\"xy\""},
    {"f:{x@<~|&\\|\" \"=x};f \"abc    \"","f \"xy  \"","\"    abc\"","\"  xy\""},
    {"f:{x[&||\\|~x~\\:(#+x)#\" \"]};f (\"aaa\";\"   \";\"bbb\";\"   \")",
     "f (\"abc\";\"   \";\"   \")","(\"aaa\";\"   \";\"bbb\")",",\"abc\""},
    {"f:{+/'x};f 1 2 3","f (1 2;3 4 5)","1 2 3","3 12"},
    {"f:{+/'x};f (1 2;3 4)","f (5 6;7 8)","3 7","11 15"},
    {"f:{+\\'x};f (1 2;3 4 5)","f (4 5;6 7)","(1 3;3 7 12)","(4 9;6 13)"},
    {"f:{+/''''x};f 1 2 3","f 4 5 6","1 2 3","4 5 6"},
    {"f:{+/''x};f ((1 2;3 4);(5 6;7 8))","f ((2 3;4 5);(6 7;8 9))","(3 7;11 15)","(5 9;13 17)"},
    {"f:{+/'(x*/:y)};f[1 2;3 4]","f[2 3;4 5]","9 12","20 25"},
    {"f:{+/'(2 3#x)};f 1 2 3 4 5 6","f 2 3 4 5 6 7","6 15","9 18"},
    {"f:{+/'(+:2 3#x)};f 1 2 3 4 5 6","f 2 3 4 5 6 7","5 7 9","7 9 11"},
    {"f:{x,y};f[1 2;3 4]","f[5;6 7]","1 2 3 4","5 6 7"},
    {"f:{,:x};f 1 2","f 3 4","(,1 2)","(,3 4)"},
    {"f:{<:x};f 3 1 2","f 4 2 3","1 2 0","1 2 0"},
    {"f:{>:x};f 3 1 2","f 4 2 3","0 2 1","0 2 1"},
    {"f:{=:x};f 3 1 3","f 4 2 4","(0 2;,1)","(0 2;,1)"},
    {"f:{x#y};f[2 3;1 2 3 4 5 6]","f[2 2;4 5 6 7]","(1 2 3;4 5 6)","(4 5;6 7)"},
    {"f:{_ x};f 2.5 3.7 -1.2","f 4.5 -2.7","2 3 -2","4 -3"},
    {"f:{x _ y};f[2;1 2 3 4]","f[-2;1 2 3 4]","3 4","1 2"},
    {"f:{+/'(x _ y)};f[0 2;1 2 3 4]","f[0 2 4;1 2 3 4 5 6]","3 7","3 7 11"},
    {"g:10;f:{g+ +/'x};f (1 2;3 4)","g:20;f (5 6;7 8)","13 17","31 35"},
    {"f:{,/'(2 2 2#x)};f 1 2 3 4 5 6 7 8","f 2 3 4 5 6 7 8 9","(1 2 3 4;5 6 7 8)","(2 3 4 5;6 7 8 9)"},
  };
  DO(AE(arrays),
    x=X(arrays[i].cold);f=X("f");ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
    K expected=X(arrays[i].cv);
    irCheck(arrays[i].cold,x&&expected&&matchI(x,expected)&&ir&&ir->t==0);cd(expected);cd(x);
    if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
    x=X(arrays[i].warm);expected=X(arrays[i].wv);
    irCheck(arrays[i].warm,x&&expected&&matchI(x,expected)&&ir&&ir->t==0
          && kV(f)[CACHE_IR]==ir&&!kV(f)[CACHE_WD]);cd(expected);cd(x);cd(f);
  )
  x=X("f:{+/'x};f (1 2;3 4)");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("@[f;(1 2;(1;\"a\"));:]");
  irCheck("chain element error without fallback",x&&x->t==0&&x->n==2
          && kK(x)[0]->t==1&&*kI(kK(x)[0])==1&&ir&&ir->t==0&&!kV(f)[CACHE_WD]);cd(x);cd(f);
  fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  x=X("f:{x+_t};f 1");f=X("f");
  irCheck("system underscore still declines compilation",x&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  x=X("g:0;f:{g+:1;+/'x};f 1 2");f=X("f");cd(x);
  ir=f&&f->t==7?kV(f)[CACHE_IR]:0;
  if(f){cd(kV(f)[CACHE_WD]);kV(f)[CACHE_WD]=0;}
  x=X("f (1 2;3 4)");expected=X("3 7");
  irCheck("chain with stores keeps list-argument fallback",x&&expected&&matchI(x,expected)
          &&ir&&ir->t==0&&kV(f)[CACHE_WD]);cd(expected);cd(x);
  x=X("g");irCheck("list fallback executes store once",x&&x->t==1&&*kI(x)==2);cd(x);cd(f);
  x=X("f:{+/'''''x};f 1 2 3");f=X("f");
  irCheck("oversized chain retains word evaluator",x&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  x=X("f:{+/\\x};f 1 2 3");f=X("f");
  irCheck("non-each outer chain retains word evaluator",x&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  x=X("f:{x-:/y};f[2;5]");f=X("f");
  irCheck("monadic iteration retains word evaluator",x&&f&&kV(f)[CACHE_IR]&&kK(f)[CACHE_IR]->t==6);cd(x);cd(f);
  cd(KTREE);
  I leaks=0;DO(kreci,if(krec[i])leaks++)
  irCheck("release of code, literals and function clones",!leaks);
  KONA_IR=enabled;
}

Z void symbolCheck(S name,I ok)
{
  if(!tp(ok))O("\nFailed: symbol comparison %s\n",name);
}

// Independently look up the node by unsigned byte order and length, rather
// than through the hash table (which can hide incorrect AVL ordering).
Z I symbolTreeContains(S key,I n)
{
  N t=SYMBOLS->c[1];
  while(t){
    I r=memcmp(key,t->k,MIN(n,t->nk));
    if(!r)r=n-(I)t->nk;
    if(!r)R t->k==key;
    t=t->c[r>0];
  }
  R 0;
}

Z void testsSymbols()
{
  // spI accepts a counted byte span, not necessarily a padded C string.
  // Use two pages so a word read past the last byte faults deterministically.
#ifndef WIN32
  I pg=sysconf(_SC_PAGESIZE);
  S page=pg>0?mmap(0,2*pg,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0):MAP_FAILED;
  I guarded=page!=MAP_FAILED&&!mprotect(page+pg,pg,PROT_NONE);
  symbolCheck("create guard page",guarded);
  if(guarded){
    S sample="kSymBound9";
    I ok=1;
    for(I n=0;n<=(I)strlen(sample);n++){
      S expected=spI(sample,n),p=page+pg-n;
      if(n)memcpy(p,sample,n);
      if(spI(p,n)!=expected)ok=0;
    }
    symbolCheck("intern exact spans ending at inaccessible page",ok);
  }
  if(page!=MAP_FAILED)munmap(page,2*pg);
#endif

  C a[8]={'z','S','y','m','x',0},b[8]={'z','S','y','m','x',(C)0x80};
  S first=spI(a,5),second=spI(b,5);
  symbolCheck("ignore bytes after counted span",first&&first==second);
  C c[8]={'z','S','y','m',0,'x'},d[8]={'z','S','y','m',0,'y'};
  S cs=spI(c,6),ds=spI(d,6);
  symbolCheck("embedded NUL and unequal counted spans",cs&&ds&&cs!=ds&&spI(c,6)==cs&&spI(d,6)==ds);

  // Insert in reverse bytewise order, including high-bit bytes and prefixes.
  S names[]={"zSymA\xff", "zSymA\x80", "zSymA\x7f", "zSymAz", "zSymA", "zSym"};
  S keys[AE(names)];
  DO(AE(names),keys[i]=sp(names[i]));
  I ok=1;
  DO(AE(names),if(!keys[i]||!symbolTreeContains(keys[i],strlen(names[i])))ok=0;);
  symbolCheck("unsigned lexical symbol order and prefixes",ok);
}

#include "../tests/parallel-pools.h"

// Assert actual zero-copy return, not just value equality: the worker
// receives the parent's original ordinary vector/list. The CLI suite
// also verifies post-join mutation and nested indexed amendment.
Z void testsParallelBindings(void){
  I saved=parallelTasks;parallelTasks=3;
  kreci=0;KTREE=Kd();
  K z=X("source:(!4096;2.5 3.5);f:{x;source};f':1 2 3");
  K *slot=denameS(".k","source",0);K source=slot?*slot:0;
  I shared=source && z && z->t==0 && z->n==3;
  if(shared)DO(3,if(kK(z)[i]!=source)shared=0;)
  symbolCheck("parallel ordinary payload returned without copying",shared);
  cd(z);
  z=X("f:{.k.source[0;0]+:x;.k.source};f':1 2 3");
  I path=source && source->t==0 && source->n==2 && z && z->t==0 && z->n==3;
  if(path)DO(3,K child=kK(z)[i];
    if(!child || child->t!=0 || child->n!=2 ||
       kK(child)[0]==kK(source)[0] || kK(child)[1]!=kK(source)[1] ||
       kI(kK(child)[0])[0]!=i+1 || kI(kK(source)[0])[0]!=0)path=0;)
  symbolCheck("indexed amend copies only the changed published path",path);
  cd(z);cd(KTREE);fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  I clean=1;DO(kreci,if(krec[i])clean=0)
  symbolCheck("shared binding references released",clean);
  parallelTasks=saved;
}
Z void testsParallel(void)
{
  I saved=parallelTasks;
  I count[]={0,1,3,16,
#ifndef WIN32
    -1,-3,-16,
#endif
  };
  DO(AE(count),
    parallelTasks=count[i];
    I before=parallelJobs;
    TC_("0 1 4 9 16 25 36", "{x*x}':!7")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),7):0)))
      O("\nFailed: each-parallel worker count %lld (%lld actual)\n",count[i],parallelJobs-before);
    TC_("0 -1 -2 -3 -4", "-:':!5")
    before=parallelJobs;
    TC_("3 7 11", "{+/x}':(1 2;3 4;5 6)")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),3):0)))
      O("\nFailed: each-parallel reduction worker count %lld\n",count[i]);
    before=parallelJobs;
    TC_("1 2 5 10 17", "f:{a:x*x;a+1};f':!5")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),5):0)))
      O("\nFailed: each-parallel local worker count %lld\n",count[i]);
    before=parallelJobs;
    TC_("5 6 7 8 9", "a:5;f:{x+a};f':!5")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),5):0)))
      O("\nFailed: each-parallel global read worker count %lld\n",count[i]);
    before=parallelJobs;
    TC_("1 2 3 4 5", "f:+[1;];f':!5")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),5):0)))
      O("\nFailed: each-parallel projection worker count %lld\n",count[i]);
    TC_("1 4 9", "f:{x*x};g:f':;g[1 2 3]")
    TC_("1 4 9", "f:{x*x};g:f':;g 1 2 3")
    TC_("2 3 4", "-':1 3 6 10")
    TC_("8 1", "10 -'':2 3")
    TC_(",5", "{x+1}':,4")
    TC_("()", "{x+1}':!0")
    TC_("5", "{x+1}':4")
    TC_("(,\"0\";,\"1\";,\"2\")", "{$x}':!3")
    TC_("(1 2;2 3;3 4)", "{x,x+1}':1 2 3")
    TC_("3 5 7", "{x+1}':2 4 6")
    before=parallelJobs;
    TC_("2 5 10 17", "g:{x*x};f:{g[x]+1};f':1 2 3 4")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),4):0)))O("\nFailed: general named call worker count\n");
    before=parallelJobs;
    TC_("8 9 10 11", "maker:{[a]{x+a}};c:maker[7];c':1 2 3 4")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),4):0)))O("\nFailed: captured closure worker count\n");
    before=parallelJobs;
    TC_("1 2 6 24", "f:{:[x<2;1;x*_f[x-1]]};f':1 2 3 4")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),4):0)))O("\nFailed: recursive worker count\n");
    before=parallelJobs;
    TC_("-3 -7 -11", "{+/(-:':x)}':(1 2;3 4;5 6)")
    if(!tp(parallelJobs-before==(count[i]?MIN(ABS(count[i]),3):0)))O("\nFailed: nested worker count\n");
    if(count[i]){
      TC_("0", "g:0;f:{.k.g+:x;.k.g};r:f':1 2 3 4;g")
    }

  )
  parallelTasks=saved;
}

// Prove physical thread reuse independently of the logical job count.
// Each TC_ creates and destroys its own namespace while workers stay idle.
Z void testsPersistentWorkers(void){
  I saved=parallelTasks;
  parallelSet("0");parallelSet("4");
  I starts=parallelWorkerStarts,jobs=parallelJobs;
  TC_("0 1 4 9", "{x*x}':!4")
  symbolCheck("persistent pool lazily starts four threads",parallelWorkerStarts-starts==4 && parallelJobs-jobs==4);
  starts=parallelWorkerStarts;jobs=parallelJobs;
  TC_("0 -1", "-:':!2")
  TC_("(1 3 3 7 5 11 7 15;0)", "g:0;f:{.k.g+:x;.k.g};do[5;r:f':1 2 3 4 5 6 7 8];(r;g)")
  TC_("1 2 6 24", "f:{:[x<2;1;x*_f[x-1]]};f':1 2 3 4")
  symbolCheck("persistent pool reuses workers across kernels and snapshots",parallelWorkerStarts==starts && parallelJobs-jobs==26);
  parallelSet("2");
  TC_("0 1 4 9", "{x*x}':!4")
  symbolCheck("pool shrink preserves remaining threads",parallelWorkerStarts==starts);
  parallelSet("5");
  TC_("0 1 4", "{x*x}':!3")
  symbolCheck("pool grows only for active chunks",parallelWorkerStarts==starts+1);
  TC_("0 1 4 9 16", "{x*x}':!5")
  symbolCheck("pool grows lazily to configured limit",parallelWorkerStarts==starts+3);
#ifndef WIN32
  parallelSet("-2");
  TC_("0 1 4 9", "{x*x}':!4")
  parallelSet("2");
  TC_("0 1 4 9", "{x*x}':!4")
  symbolCheck("switching to processes retires all threads",parallelWorkerStarts==starts+5);
#endif
  starts=parallelWorkerStarts;
  parallelSet("0");parallelSet("2");
  TC_("0 1 4 9", "{x*x}':!4")
  symbolCheck("zero subtasks retires all threads",parallelWorkerStarts==starts+2);
  C count[32];snprintf(count,sizeof(count),"%lld",saved);parallelSet(count);
}

// A hit still refreshes every live value/word address. A layout change
// rebuilds the plan, and a fresh namespace can reuse the same shape safely.
Z void testsBindingTemplates(void){
  I saved=parallelTasks;
  parallelSet("0");parallelSet("3");
  I builds=parallelTemplateBuilds,hits=parallelTemplateHits;
  TC_("1", "g:0;f:{.k.g+:x;.k.g};do[8;r:f':1 2 3 4 5 6];(r;g)~(1 3 3 7 5 11;0)")
  symbolCheck("namespace template layout reused",parallelTemplateBuilds>builds && parallelTemplateHits>hits);
  builds=parallelTemplateBuilds;
  TC_("1", "g:{x+1};f:{g[x],x};a:f':1 2;g:+[10;];b:f':1 2;(a;b)~((2 1;3 2);(11 1;12 2))")
  symbolCheck("namespace template invalidates changed callable layout",parallelTemplateBuilds>=builds+2);
  TC_("1", "g:10;f:{x,g};a:f':1 2;g:20;b:f':1 2;(a;b)~((1 10;2 10);(1 20;2 20))")
  TC_("1", ".k.a:1;.k.a..note:10;f:{x,.k.a..note};a:f':1 2;.k.a..note:20;b:f':1 2;(a;b)~((1 10;2 10);(1 20;2 20))")
  TC_("1", "g:`a`b!1 2;f:{x;g};r:f':1 2 3;do[10;t:f':1 2];r[0;`a]:99;(r;g)~((`a`b!99 2;`a`b!1 2;`a`b!1 2);`a`b!1 2)")
  C count[32];snprintf(count,sizeof(count),"%lld",saved);parallelSet(count);
}

// Grow a namespace enough to select worker-side shell preparation, then
// use transient callable/dictionary input graphs and a failed allocation.
Z void testsWorkerPreparation(void){
  I saved=parallelTasks;
  parallelSet("0");parallelSet("3");
  kreci=0;KTREE=Kd();
  C source[8192];size_t at=0;
  DO(180,at+=snprintf(source+at,sizeof(source)-at,"p%lld:{x+%lld};",i,i);)
  snprintf(source+at,sizeof(source)-at,"f:{x[2]};g:{[a]{x+a}};0");
  K z=X(source);cd(z);
  I prepared=parallelWorkerPrepared,evaluated=parallelWorkerEvaluated;
  z=X("f':(g[5];g[10];g[20])");
  symbolCheck("worker-side shells and transient captured input",z && z->t==-1 && z->n==3 &&
    kI(z)[0]==7 && kI(z)[1]==12 && kI(z)[2]==22 &&
    parallelWorkerPrepared==prepared+3 && parallelWorkerEvaluated==evaluated+3);
  cd(z);
  prepared=parallelWorkerPrepared;evaluated=parallelWorkerEvaluated;
  parallelSnapshotFailWorker=1;parallelSnapshotFailAt=7;
  z=X("f':({x+1};{x*3};{x-1})");
  symbolCheck("failed shell allocation prevents all chunk evaluation",!z && fer==2 &&
    parallelWorkerPrepared==prepared+2 && parallelWorkerEvaluated==evaluated);
  cd(z);fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  parallelSnapshotFailAt=-2;
  z=X("f':({x+1};{x*3};{x-1})");
  symbolCheck("failed wired snapshot releases reserved references without evaluation",!z && fer==2 &&
    parallelWorkerPrepared==prepared+4 && parallelWorkerEvaluated==evaluated);
  cd(z);fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  parallelSnapshotFailAt=-3;
  z=X("{x,x+1}':1 2 3");
  symbolCheck("failed input materialization unwinds partial prepared views",!z && fer==2 &&
    parallelWorkerPrepared==prepared+6 && parallelWorkerEvaluated==evaluated);
  cd(z);parallelSnapshotFailWorker=-1;fer=fer1=fom=fbr=0;
  if(cls){cd(cls);cls=0;}
  z=X("f':({x+1};{x*3};{x-1})");
  symbolCheck("worker pool recovers after preparation failure",z && z->t==-1 && z->n==3 &&
    kI(z)[0]==3 && kI(z)[1]==6 && kI(z)[2]==1 &&
    parallelWorkerPrepared==prepared+9 && parallelWorkerEvaluated==evaluated+3);
  cd(z);
  // Large unused brace namespaces must actually skip allocations. Use a
  // nonnumeric result to keep this on the general worker tier.
  I deferred=parallelLazyDeferred,materialized=parallelLazyMaterialized;
  z=X("h:{p11[x],x};h':1 2 3");
  symbolCheck("unused namespace bindings stay lazy, named lookup materializes one per worker",
    z && z->t==0 && z->n==3 && kI(kK(z)[0])[0]==12 &&
    kI(kK(z)[2])[0]==14 && parallelLazyDeferred-deferred>=450 &&
    parallelLazyMaterialized-materialized==3);
  cd(z);
  deferred=parallelLazyDeferred;materialized=parallelLazyMaterialized;
  z=X("h:{x;# ! .`.k};h':1 2 3");
  symbolCheck("namespace exposure materializes all deferred binding values",
    z && z->t==-1 && z->n==3 && kI(z)[0]>=180 &&
    parallelLazyDeferred>deferred &&
    parallelLazyMaterialized-materialized==parallelLazyDeferred-deferred);
  cd(z);
  // Dynamic lookup after directory growth must still see lazy values.
  z=X("h:{.k.newslot::x;(.`p12)[x]};h':1 2 3");
  symbolCheck("late-bound symbol lookup after namespace growth",z && z->t==-1 &&
    z->n==3 && kI(z)[0]==13 && kI(z)[2]==15);
  cd(z);
  parallelSnapshotFailWorker=1;parallelSnapshotFailAt=-4;
  z=X("h:{p13[x],x};h':1 2 3");
  symbolCheck("lazy materialization failure aborts batch",!z && fer==2);
  cd(z);parallelSnapshotFailWorker=-1;fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  z=X("h':1 2 3");
  symbolCheck("lazy materialization recovers on next batch",z && z->t==0 &&
    z->n==3 && kI(kK(z)[1])[0]==15);
  cd(z);
  // The candidate layout is versioned, but the live input references
  // are not: callable inputs pin their existing namespace graph.
  z=X("h:{x[2]};h':({x+1};{x*3};{x-1})");cd(z);
  deferred=parallelLazyDeferred;materialized=parallelLazyMaterialized;
  z=X("h':(p11;p11;p11)");
  symbolCheck("live callable input pins existing namespace binding",
    z && z->t==-1 && z->n==3 && kI(z)[0]==13 && kI(z)[2]==13 &&
    parallelLazyDeferred>deferred && parallelLazyMaterialized==materialized);
  cd(z);
  I lazyHits=parallelLazyLayoutHits;
  z=X("do[6;r:h':(p11;p11;p11)];r");
  symbolCheck("warm lazy layout hits still honor live callable input pins",
    z && z->t==-1 && z->n==3 && kI(z)[0]==13 &&
    parallelLazyLayoutHits>lazyHits && parallelLazyMaterialized==materialized);
  cd(z);
  at=0;
  DO(60,at+=snprintf(source+at,sizeof(source)-at,".k.nest.q%lld:{x+%lld};",i,i);)
  snprintf(source+at,sizeof(source)-at,"0");
  z=X(source);cd(z);
  I lazyBuilds=parallelLazyLayoutBuilds;
  deferred=parallelLazyDeferred;materialized=parallelLazyMaterialized;
  z=X("h:{.k.nest.q11[x],x};h':1 2 3");
  symbolCheck("nested directory bindings deferred after layout change",
    z && z->t==0 && z->n==3 && kI(kK(z)[0])[0]==12 &&
    parallelLazyDeferred-deferred>=650 && parallelLazyMaterialized-materialized==3 &&
    parallelLazyLayoutBuilds>lazyBuilds);
  cd(z);
  deferred=parallelLazyDeferred;materialized=parallelLazyMaterialized;
  z=X("h:{.k.nest.added::x;((.`.k.nest)@`q12)[x]};h':1 2 3");
  symbolCheck("nested directory exposure after growth completes private graph",
    z && z->t==-1 && z->n==3 && kI(z)[0]==13 && kI(z)[2]==15 &&
    parallelLazyDeferred>deferred &&
    parallelLazyMaterialized-materialized==parallelLazyDeferred-deferred);
  cd(z);
  // K assignment can clone a dictionary. Explicitly retain the same
  // directory here to exercise an actual graph alias, not a deep copy.
  K *ns=denameS(".k",".k.nest",0),*alias=denameS(".k","alias",1);
  K previous=*alias;*alias=ci(*ns);cd(previous);
  materialized=parallelLazyMaterialized;
  z=X("h:{(alias@`q12)[x],x};h':1 2 3");
  symbolCheck("aliased nested directory remains eager",z && z->t==0 &&
    z->n==3 && kI(kK(z)[2])[0]==15 && parallelLazyMaterialized==materialized);
  cd(z);
  z=X("h:{x[2]};a:h':(p11;p11;p11);b:h':(p11;p11;p11);(a;b)~(13 13 13;13 13 13)");
  symbolCheck("successive callable-input batches do not capture a cold parent frame",
    z && z->t==1 && *kI(z)==1);
  cd(z);
  z=X("d:`a`b!1 2;h:{x[`a]+:10;x};a:h':(d;d;d);a[0;`a]:99;(a;d)~((`a`b!99 2;`a`b!11 2;`a`b!11 2);`a`b!1 2)");
  symbolCheck("worker-side private dictionary aliases survive join",z && z->t==1 && *kI(z)==1);
  cd(z);cd(KTREE);fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
  I clean=1;DO(kreci,if(krec[i])clean=0)
  symbolCheck("worker-side preparation releases all tracked K objects",clean);
  C count[32];snprintf(count,sizeof(count),"%lld",saved);parallelSet(count);
}

Z void testsReactive(void){
  TC_("110 120 130","b:10 20 30;c:100;v..d:\"b+c\";v")
  TC_("110 120 1000","b:10 20 30;c:100;v..d:\"b+c\";v;v[2]:1000;v")
  TC_("110 125 130","b:10 20 30;c:100;v..d:\"b+c\";v;v[2]:1000;b[1]:25;v")
  TC_("100","b:1;v..d:\"b+1\";v;v:100;b:1;v")
  TC_("3","b:1;v..d:\"b+1\";v;v:100;b:2;v")
  TC_("100","b:1;q:0;v..d:\"b+1\";v;v:100;.[`.k;`q;:;3];v")
  TC_("0","b:1;hits:0;v..d:\"hits+:1;b+1\";b:2;hits")
  TC_("1","b:1;hits:0;v..d:\"hits+:1;b+1\";v;v;hits")
  TC_("2","b:1;hits:0;v..d:\"hits+:1;b+1\";v;b:2;v;v;hits")
  TC_("4","a:1;b..d:\"a+1\";c..d:\"b+1\";c;a:2;c")
  TC_("3",".k.a.b:2;.k.a.v..d:\"b+1\";.k.a.v")
  TC_("6","a:1;b..d:\"a+1\";b;f:{a+:x;b};f 4")
  TC_("6","a:1;f:{a+x};v..d:\"f 2\";v;a:4;v")
  TC_("3","a:1;b..d:\"a+1\";b;b..d:\"a+2\";b")
  TC_("2","a:1;b..d:\"a+1\";b;b..d:_n;a:2;b")
  TC_("8","x:1;y:0;x..t:\"y+:x\";x:4;x:4;y")
  TC_("5","x:1;y:0;x..t:\"y+:x\";.[`x;();:;5];y")
  TC_("5","x:1;y:0;x..t:\"y+:x\";.[`.k;`x;:;5];y")
  TC_("9","x:1 2;y:0;x..t:\"y:+/x\";x[1]:8;y")
  TC_("3",".k.a.x:1;.k.a.y:0;.k.a.x..t:\"y:x\";.k.a.x:3;.k.a.y")
  TC_("0","a:1;b..d:\"a+1\";b;v:0;b..t:\"v+:b\";a:2;b;v")
  TC_("(1;\"dependency cycle\")","x:1;x..d:\"x+1\";@[.:;\"x\";:]")
  TC_("(1;\"dependency cycle\")","a:1;b:2;a..d:\"b+1\";b..d:\"a+1\";@[.:;\"a\";:]")
  TC_("5","x:1;x..t:\"x+:1\";x:4;x")
  TC_("3 2","a:0;b:0;a..t:\"b:2\";b..t:\"a:3\";a:1;(a;b)")
  TC_("0 8","a:1;b..d:\"a+1\";v:0;b..t:\"v+:b\";b;a:2;b;r:v;b:8;(r;v)")
  TC_("7","a:1;a..d:\"a:5;7\";a")
  TC_("7","a:1;a..d:\"a+:1;7\";a")
  TC_("7 0","a:1;v:0;a..t:\"v+:1\";a..d:\"a:5;7\";a;(a;v)")
  TC_("2","b:0;c:0;b..t:\"c+:b\";a..d:\"b:2;7\";a;c")
  TC_("99 3","x:1 2;x..t:\"x[0]:99\";x[1]:3;x")
  TC_("`.k.b`.k.c", "a:1;b..d:\"a+1\";c..d:\"b+1\";.\"\\\\i\"")
  TC_(",`.k.b", "a:1;b..d:\"a+1\";c..d:\"b+1\";.\"\\\\i a\"")
  TC_("0#`", "a:1;b..d:\"a+1\";c..d:\"b+1\";c;.\"\\\\i\"")
  TC_(",`.k.c", "a:1;b..d:\"a+1\";c..d:\"b+1\";c;a:2;b;.\"\\\\i\"")
  TC_(",`.k.b", "a:1;b..d:\"{[x]x+a}[2]\";.\"\\\\i a\"")
  TC_("0#`", "a:1;b..d:\"{[x]a:3;x+a}[2]\";.\"\\\\i a\"")
  TC_("0#`", "a:1;b..d:\"`a\";b..d:_n;.\"\\\\i\"")
}

I test()
{ testtime=clock();

  testsBook();
  tests01();
  tests02();
  testsIO();  //could become slow - in the future may not want to test by default
  testsIR();
  testsSymbols();
  testsParallel();
  testsParallelBindings();
  testsPersistentWorkers();
  testsBindingTemplates();
  testsWorkerPreparation();
  symbolCheck("parallel allocation transfer, symbol marks and join accounting",testsParallelPools());
  testsReactive();
  KTREE = Kd();
  K x; x=_(567);if(!tp(x && *kI(x)==567))fprintf(stderr,"\n\nK string execution broken\n\n"); cd(x);
  cd(KTREE);

//done:
  testtime=(clock()-testtime)/(F)CLOCKS_PER_SEC;
  F rate=passed/((F)tests-skipped);
  O("Test pass rate: %.4f, Total: %lld, Passed: %lld, Skipped: %lld, Failed: %lld, Time: %fs\n", rate,tests,passed,skipped,failed,testtime);
  I r=1==rate;
  O("%s\n", ts(r));
  testtime=0; lineB=0; kerr("undescribed");
  R r;
}

Z void ioCheck(S name,I ok)
{
  if(!tp(ok))O("\nFailed: binary I/O %s\n",name);
}

Z I testsIO()
{
  // Use a private, exclusively created temporary pathname in the current
  // directory. The explicit suffix is the native binary filename suffix.
  C path[128];
#if defined(WIN32)||defined(__APPLE__)
  S suffix="l";
#else
  S suffix="K";
#endif
  I f=-1;
  DO(100, snprintf(path,sizeof(path),"kona-io-%ld-%lld.%s",(long)getpid(),i,suffix);
          f=open(path,O_WRONLY|O_CREAT|O_EXCL,0600); if(f>=0)break;)
  if(f<0){ioCheck("create test file",0);R 0;}
  close(f);
  kreci=0;
  F maps=mMap;
  K file=Ks(sp(path));
  K ints=newK(-1,8193);
  DO(ints->n,kI(ints)[i]=i*3-7)
  K wr=_1d(file,ints), a=_1m(file), b=_2m(file);
  ioCheck("integer vector mapped/copy round trip",wr&&a&&b&&isMappedK(a)&&!isMappedK(b)&&matchI(ints,a)&&matchI(ints,b));
  cd(wr); cd(b);
  if(a){
    // Mapping is sampled once into a shared heap payload. All worker
    // returns own the same sampled object, not the file mapping itself.
    I saved=parallelTasks;parallelTasks=3;KTREE=Kd();
    K *slot=denameS(".k","mappedsource",1);
    if(slot){cd(*slot);*slot=ci(a);}
    K returned=X("h:{x;mappedsource};f:{h[x]};f':1 2 3");
    I shared=slot && returned && returned->t==0 && returned->n==3 && kK(returned)[0]!=a &&
      !isMappedK(kK(returned)[0]) && matchI(a,kK(returned)[0]);
    if(shared)DO(3,if(kK(returned)[i]!=kK(returned)[0])shared=0;)
    ioCheck("mapped binding sampled once per thread batch",shared);
    cd(returned);cd(KTREE);fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
    parallelTasks=saved;
    K alias=ci(a);
    // Expand a mapped vector while another reference still needs its view.
    // Append source itself is in that view.
    I oldn=a->n;
    K r=kapn(&a,kI(a),2);
    b=_2m(file);
    ioCheck("mapped growth detaches and preserves alias",r&&!isMappedK(a)&&isMappedK(alias)&&a->n==oldn+2
      &&kI(a)[oldn]==kI(ints)[0]&&kI(a)[oldn+1]==kI(ints)[1]&&matchI(alias,ints)&&b&&matchI(b,ints));
    cd(b);
    // Private writes must not change the stored bytes or reference counts.
    kI(alias)[0]=1234;
    b=_1m(file);
    ioCheck("independent private mappings",b&&isMappedK(b)&&matchI(b,ints)&&kI(alias)[0]==1234);
    cd(b);cd(alias);
  }
  cd(a);cd(ints);
  I stored[4];
  f=open(path,O_RDONLY);
  I unchanged=f>=0&&read(f,stored,sizeof(stored))==sizeof(stored)&&stored[1]==1;
  if(f>=0)close(f);
  ioCheck("reference count header unchanged on disk",unchanged);
  ioCheck("mapping accounting after release",mMap==maps);

  // Just over the worker-preparation crossover with three chunks.
  // Reuse the now-unmapped file, not the 8193-element fixture above:
  // debug legacy execution has a deliberately expensive allocation tracker.
  K input=newK(-1,1600);DO(input->n,kI(input)[i]=i*3-7)
  wr=_1d(file,input);a=_1m(file);cd(wr);
  I sampled=0;
  if(a && isMappedK(a)){
    I saved=parallelTasks;parallelTasks=3;KTREE=Kd();
    K *slot=denameS(".k","mappedsource",1);
    if(slot){cd(*slot);*slot=ci(a);}
    I prepared=parallelWorkerPrepared;
    K returned=X("g:{x+1};f:{g[x]};f':mappedsource");
    sampled=returned && returned->t==-1 && returned->n==a->n &&
      kI(returned)[0]==kI(a)[0]+1 && kI(returned)[a->n-1]==kI(a)[a->n-1]+1 &&
      parallelWorkerPrepared==prepared+3;
    cd(returned);cd(KTREE);fer=fer1=fom=fbr=0;if(cls){cd(cls);cls=0;}
    parallelTasks=saved;
  }
  cd(a);cd(input);
  ioCheck("mapped vector input sampled before worker-side preparation",sampled&&mMap==maps);

  // The second vector header crosses a page boundary with 4K pages.
  // An embedded 2-byte string makes the last vector deliberately unaligned.
  K list=newK(0,4);
  kK(list)[0]=newK(-1,501); DO(501,kI(kK(list)[0])[i]=i)
  kK(list)[1]=newK(-2,3); DO(3,kF(kK(list)[1])[i]=i+.25)
  kK(list)[2]=newK(-3,2); memcpy(kC(kK(list)[2]),"a\0",2);
  kK(list)[3]=newK(-1,2); kI(kK(list)[3])[0]=7;kI(kK(list)[3])[1]=8;
  wr=_1d(file,list);a=_1m(file);b=_2m(file);
  ioCheck("nested packed vectors",wr&&a&&b&&matchI(a,list)&&matchI(b,list)
    &&isMappedK(kK(a)[0])&&isMappedK(kK(a)[1])&&isMappedK(kK(a)[2])&&!isMappedK(kK(a)[3]));
  cd(wr);cd(b);
  if(a){
    K child=ci(kK(a)[1]); cd(a);a=0;
    ioCheck("mapped child outlives parent",mMap>maps&&isMappedK(child)&&kF(child)[2]==2.25);
    cd(child);
  }
  cd(list);
  ioCheck("nested mapping fully released",mMap==maps);

  // Binary strings include exactly one terminator, even when appended
  // data itself contains NUL bytes or the new file spans multiple pages.
  K str=newK(-3,200000+13); memset(kC(str),'x',str->n);kC(str)[3]=0;
  K tail=newK(-3,4);memcpy(kC(tail),"a\0bc",4);
  K empty=newK(-3,0);
  wr=_1d(file,str);cd(wr);
  wr=_5d(file,tail);
  a=_1m(file);b=_2m(file);
  I length=str->n+tail->n;
  struct stat st;
  ioCheck("string append/terminator/exact file length",wr&&*kI(wr)==length&&a&&b
    &&isMappedK(a)&&a->n==length&&b->n==length
    &&!memcmp(kC(a),kC(str),str->n)&&!memcmp(kC(a)+str->n,kC(tail),tail->n)
    &&!memcmp(kC(a),kC(b),length)&&!kC(a)[length]&&!kC(b)[length]
    &&!stat(path,&st)&&st.st_size==4*sizeof(I)+length+1);
  cd(wr);cd(b);
  if(a){
    K r=kapn(&a,kC(tail),tail->n);
    ioCheck("mapped string growth preserves embedded NUL",r&&!isMappedK(a)
      &&a->n==length+tail->n&&!memcmp(kC(a)+length,kC(tail),tail->n)&&!kC(a)[a->n]);
  }
  cd(a);
  wr=_5d(file,empty); a=_1m(file);
  ioCheck("empty string append",wr&&*kI(wr)==length&&a&&a->n==length);
  cd(wr);cd(a);
  wr=_1d(file,empty);a=_1m(file);b=_2m(file);
  ioCheck("empty binary string",wr&&a&&b&&isMappedK(a)&&matchI(a,empty)&&matchI(b,empty));
  cd(wr);cd(a);cd(b);
  wr=_6d(file,empty);a=_6m(file);
  ioCheck("empty raw string",wr&&a&&matchI(a,empty));
  cd(wr);cd(a);
  wr=_0d(file,empty);a=_0m(file);
  ioCheck("empty text file",wr&&a&&!a->t&&!a->n);
  cd(wr);cd(a);cd(str);cd(tail);cd(empty);

  // Bad lengths must be rejected before mapping/allocating a vector.
  I header[]={-3,1,-1,II};
  f=open(path,O_WRONLY|O_TRUNC);
  I bad=f>=0&&write(f,header,sizeof(header))==sizeof(header);
  if(f>=0)close(f);
  a=_1m(file);b=_2m(file);
  ioCheck("overflowing/truncated length rejected",bad&&!a&&!b&&mMap==maps);
  cd(a);cd(b);
  cd(file);
  I live=0;DO(kreci,if(krec[i])live++)
  ioCheck("file tests leave no tracked K objects",!live&&mMap==maps);

  // Exercise the language evaluator as well as the C entry points.
  C expr[512];
  snprintf(expr,sizeof(expr),"f:`\"%s\";f 1:1 2 3;a:1:f;b:a;a[1]:9;(+/a;b[1];+/2:f)",path);
  TC_("13 2 6",expr)
  // An indexed amendment in a compiled function must detach the shared
  // mapped argument without changing its alias or the backing file.
  snprintf(expr,sizeof(expr),"f:`\"%s\";f 1:1 2 3;a:1:f;h:{x[y]:z;x};b:h[a;1;9];(+/a;+/b;+/2:f)",path);
  TC_("6 13 6",expr)
  snprintf(expr,sizeof(expr),"f:`\"%s\";f 1:(\"abc\";`foo`bar;1 2;.+(`a`b;1 2));(1:f)~2:f",path);
  TC_("1",expr)
  snprintf(expr,sizeof(expr),"f:`\"%s\";f 1:1 2 3;f 5:4 5;(+/1:f;+/2:f)",path);
  TC_("15 15",expr)
  unlink(path);
  R 1;
}

Z I tests02()
{
  TC(`b,(`a`b)[1])
  TC(2, {1+1} 0)
  TC(2, {a:1;a+a} _n )
  TC(_n, {a:1;a+a}0;a)
  TC_("99#1", "{1}'!99")
  TC(1 2, 2#(1;2;3.0))
  TC(1 2, -1_(1;2;3.0))
  TC({x^2}, f:{x^2};.`f)
  TC(1, (1+)~(1+))
  TC(0, (1+)~(2+))
  TC(1, {x} ~ {x})
  TC(0, {x} ~ {x })
  TC(1+2+3, {b:1;c:2;d:3;b+c+d} 0)
  TC(_n, {1;;;} 0 )
  TC({_f}, {_f} 0)
  TC_("2 6 24", "{:[x<2;1;_f[x-1]*x]}' 2 3 4")  //paired with below
  TC_("2 6 24", "{:[x<2;1;x* _f[x-1]]}' 2 3 4") //regression
  TC(60.0,   {:[(x<2)&(y<2);2;(x^2)+(y^2)+_f[x-1;y-1]]}[4;4]) //tests _f cache handled correctly
  TC(skip, (1;"stack") , .[{_f _f};0;:] ) //this test works but it takes 3x the other 600 tests
  TC(_n , _f) //nice not necessary
  TC(7, {[a;b;cc]q:0;z:1; a+b*cc}[1;2;3])
  TC(1, {x} 1)
  TC(2, {x+y}[1;1])
  TC(3, {z+y+x}[1;1;1])
  TC(12, f:{x+y}; f[1;2];f[8;4])
  TC(4, {4} 0)
  TC(5, {[] 2+3} 0)
  TC(1 2, a: 1 2;{a} 0) //Context is visible
  TC(1 2, a: 1 2;{a:3} 0;a)//Local changes are not applied to context
  TC(3 4, a: 1 2;{a+:2} 0; a)
  TC(_n, b:9;{b:b} 0)
  TC((2 4) , ((1+)[1]; (1+|+)[1;2]) )
  TC((),=!0) // =: Group had a bug with one element lists
  TC((,,0),=,1)
  TC((,0;,1),=1 2)
  TC((,0;,1),=2 1)
  TC((0 2;,1),=1 0 1)
  TC((0 2;1 3),=1 0 1 0)
  TC((,0;,1;,2;,3),=0 2 4 6)
  TC((0 2;,1),=0 0N 0)
  TC((2#,(,0;,1)), =:/:(1 2;2 1)) //Nice extension to K3.2, which errs on both =/: and =:/:

  //Projections
  TC((1;"valence"),@[.:;"{x}[1;]";:])
  TC((1;"valence"),@[.:;"+[1;2;;;]";:])
  TC(skip, (1;"valence"), .[+[1;2;;;]; 5;:] ) //fill in error trap //this has a problem?  +[1;2;;;;] causing valence when shouldn't?
  TC((1;"type"), .[+;(1;`b);:])
  TC(0 43, b:.[+;(1;42);:]; b)

  TC({x+y}[1;],{x+y}[1;])
  TC({x+y}[;1],{x+y}[;1])
  TC(!3, {x,y,z}[;;2][;1][0])
  TC(1 2 3 4, {x[z;y]}[,][3 4;1 2])
  TC(!3, f:{[a;b;c]a,b,c}; g:f 0; h:g 1; h 2)
  TC(skip, {[a;b;c;d;e]a+b+c+d+e}[;;1;1;1]'[;1] , {[a;b;c;d;e]a+b+c+d+e}[;;1;1;1]'[;1])
  TC((1 0;1 3) , a:(1 0;3 2); f:{a[x;y]}; (a[]0;f[]0)) //Cross-sectional indexing inconsistent with simple composition/projection
  TC(2 1, f:![1;]; f 1 2)
  TC(3, f:+[;]; g:f 1; g 2)
  TC(8.0, f:^[;]; g:f[;3]; g 2)
  TC_("4 5", "+[3;]'1 2")
  TC_("7 8", "+[3;]\'[4 5]")

  //Global Assignment
  TC(7, {a::7} 0; a)
  TC(7, a::[1;7];a) //Mix with conditionals
  TC(7, {a:::[1;7]}0;a)
  TC(7, {a::[1;7];a} 0)

  //Subfunctions
  TC( 3, {b:3; g:{b}; b:4; g[]}0)       // inheritance: same var in prnt&child  child res
  TC( 4, {b:3; g:{b}; b:4; b}0)         // inheritance: same var in prnt&child  prnt res
  TC(_n, {b:3; g:{a}; b:4; g[]}0)       // inheritance: diff var in prnt/child, child res
  TC( 4, {b:3; g:{a}; b:4; b}0)         // inheritance: diff var in prnt/child, prnt res
  TC( 1, {g:{b:1}; g[]}0)               // :: subf-asgn, no prnt-asgn
  TC(12, {g:{b:1}; b::12; g[]}0;b)      // :: gl-asgn, gl-res (no prnt-asgn)
  TC( 1, {g:{b:1}; b::12; g[]}0)        // :: gl-asgn, child-res (no prnt-asgn)
  TC( 1, {g:{b:1}; c::12; g[]}0)        // :: gl-asgn, child-res (diff gl variable)
  TC( 4, {g:{b:1}; b::12; b:4; b}0)     // :: gl-asgn, prnt-res (prnt-asgn after gl-asgn)
  TC(_n, {g:{b:1}; b::12; b:4; b}0;b)   // :: gl-asgn, glbl-res (prnt-asgn after gl-asgn)
  TC(12, {g:{b:1}; b::12; b}0)          // :: gl-asgn, prnt-res (no prnt-asgn)
  TC(12, {g:{b:1}; b:4; b::12; b}0)     // :: gl-asgn, prnt-res (prnt-asgn before gl-asgn)
  TC(_n, {g:{b:1}; b:4; b::12; b}0;b)   // :: gl-asgn, glbl-res (prnt-asgn before gl-asgn)
  TC(12, b:3;{g:{b:1};b::12;g[]} 0;b)   // :: gl-asgn, pre-existing gl
  TC( 1, {g:{b:1;b}; b:12; g[]}0)       // :  prnt-asgn, child res
  TC( 3, {b:3; {b:4; b}0; b}0)          // :  prnt-asgn, prnt res
  TC( 3, {[a;b]{[c;d]c+d}[a;b]}[1;2])   // 2 explicit bracket args
  TC( 2, {[a;a]a+a}[1;9])               // oddly enough (no subfunction)
  TC( 1 10, {a:10; {x,a}x}1)            // 1 implicit arg: x
  TC( 1 2 10, {a:10;{x,y,a}[x;y]}[1;2]) // 2 implicit args x,y
  TC( 7, {{x+y+z}[x;y;z]+1}[1;2;3])     // 3 implict args: x,y,z
  TC( 8, {x+{b:3;g:{b};b:4;g[]}0}5)     // Depth-2 and inheritance
  TC( 4, {x-{x+{b:3;g:{b};b:4;g[]}0}5}12)  // Depth-3 and inheritance
  TC(3 5, {x+y,{x-{x+{b:3;g:{b};b:4;g[]}0}5}12}[1;2])  // Depth-4
  TC( 9, {+/x,{x+y,4}[1;2]}1)           // 2-level implicit args
  TC( 9, {+/x,{x+y,{x-{x+{b:3; g:{b}; b:4; g[]}0}5}12}[1;2]}1) // Depth-5
  TC( 5, {+/x,{x+y,{x-{x+{b:3; g:{b}; b:4; :7; g[]}0}5}12}[1;2]}1) // early-return in level-5
  TC( 7, {+/x,{x+y,{x-{x+{b:3; g:{b}; b:4; g[]}0}5}12}[1;2]; :7}1) // early-return in level-1
  TC( 3, {{b:3; g:{b}; b:4; g[]}0}0)    // unbuffered double braces
  TC( 4, {1+{b:3; g:{b}; b:4; g[]}0}0)  // buffered double braces
  TC( 8, {({b:3;g:{b};b:4;g[]}0) + {b:5;g:{b};b:6;g[]}0}0) //double independent subfuncs
  TC( 3, b:9; {b:3;g:{b};b:4;g[]}0)     // pre-existing K-Tree entry
  TC(25, {{+/x,{x+y,{x-{x+{b:3;g:{b};b:4;g[]}0}5}12}[1;2]}1 + {x+{b:3;g:{b};b:4;g[]}0}5 + {x-{x+{b:3;g:{b};b:4;g[]}0}5}12 + x}4)
         // 4 stacks: depth-5, depth-2, depth-3, and implicit
  TC(1 3 10 3 10, g:1; do[2;{a:10; g::g,{x,a}x}3]; g) // do[2;] loop with subfunction (implicit arg)
  TC( 7, f:{x+y+z}; g:f[1;;3]; {b:3; h:{b}; b:4; g[h[ ] ] }0) // projection and subfunction
  TC_( "3", "{:[x<2;1;_f[x-1]*x]}'2 3 4; {b:3; g:{b}; b:4; g[]}0") // muti-statement combo test
  TC(120, {b:3; g:{b}; a::{:[x<2; 1; _f[x-1]*x]}5; g[ ]}0; a) // embedded _f with atom-arg
  TC_("2 6 24", "{b:3; g:{b}; a::{:[x<2; 1; _f[x-1]*x]}'2 3 4; g[ ]}0; a") // embedded _f with list-arg
  TC( 5, {x + {[a] a+a} y}[1;2])        // Leon Baum test
  TC( 5, {[a;b] a + {x+x} b}[1;2])      // Leon Baum test-2
  TC_("(7 0;7 1;7 2)", "f:{(7;x)};{[n]a:n;f'[!a]}[3]") // Variable scope
  TC_("(7 0;7 1;7 2)", "{a:5;{(7;x)}'[!3]}[]")         // More complicated variable scope
  TC(1 3, a:{x/y}; b:{a[{(x;#y)};x]}; b[(1;1 2 3)])    // Subfunctions and juxtaposition
  TC_("2 2#!4" , "a:{[f;c]f/'c}; c:2 2#!4; {d:a[{(x;y)};x];d}c") // Subfunction args & local variables
  TC(1 2, {a:x;{a,x}y}[1;2])  // Outer scope shadowed depending on argument passing syntax: issue #221
  TC(1 2, {a:x;{[b]a,b}y}[1;2])  // Outer scope shadowed depending on argument passing syntax: issue #221
  TC_("(1 0;3 2)", "g:{[x;f]l:x[;0];r:x[;1];l f' r}; d:2 2#!4; g[d;{y,x}]")      // issue #221
  TC_("(1 0;3 2)", "g:{[x;f]l:x[;0];r:x[;1];l f' r}; a:{y,x}; d:2 2#!4; g[d;a]") // issue #221
  TC_("(0 3;1 3;2 3;3 3;4 3;5 3)","{{[x;t](t,x)}[x]'!y+x}[3;3]") // s0 from issue #221 comments
  TC_("(0 3;1 3;2 3;3 3;4 3;5 3)","{{[t](t,x)}'!y+x}[3;3]")      // s1 from issue #221 comments
  TC_("(0 3;1 3;2 3;3 3;4 3;5 3)","{a:x;{[t](t,x)}'!y+x}[3;3]")  // s2 from issue #221 comments
  TC_("0 0 0 1 0 0 0 0 0 0", "f:{a:!x;{3=x!10}'a};f 10")         // issue #232
  TC(15 20 25, f:{a:x; 1 2 3{a+x*y}\\:5} ;f 10)   // issue #234 (extra escape needed for C)
  TC(99, f:{a:x; 2{a+x+y}/42}; f 55)              // issue #234
  TC(29, g:{a:x; 2{a+x+y}/!6}; g 1; g 2)                    // issue #235 case 1
  TC_("1 2", "{a:x;{a}()}'1 2")                             // issue #235 case 2
  TC(123, f:{a:x; {a+x}}; g:f 123; h:f 456; g 0)            // issue #235 case 3a
  TC(456, f:{a:x; {a+x}}; g:f 123; h:f 456; h 0)            // issue #235 case 3b
  TC(10, f:{a:x; g::{a+x}; a+:a; h::{a+x}}; f 10; g 0)      // issue #235 case 4a
  TC(20, f:{a:x; g::{a+x}; a+:a; h::{a+x}}; f 10; g 0; h 0) // issue #235 case 4b
  TC(_n, f:{a}; {a:x; f()}1)                      // issue #236
  TC(1, f: {x {x}/ 1}; f 1; f 1)                  // issue #237
  TC(1, f:{x}; g:{x f/1}; g 1; g 1)               // issue #238 case 1
  TC(1, f:{x}; g:{x f/1}; g 2)                    // issue #238 case 2
  TC(1, f:{x}; g:{x f/1}; g 1; g 2)               // issue #238 case 3
  TC(22, {[e]{[x]e}1}@22)                         // issue #239
  TC_( "(7 0;7 1;7 2)", "f:{(7;x)}; {[n]a:n;f'[!a]}[3]; {[n]a:n;f'[!a]}[3]")  // issue #243
  TC(456 123, f:{{[a]a,x}}123; f 456)             // issue #220
  TC(456 123, x:999; f:{{[a]a,x}}123; f 456)      // issue #220
  TC(3, {{[a]a+x}}[1][2])                         // issue #220
  TC(3, {{[a]a+x}}[1]2)                           // issue #220 and #432
  TC(1 2, {a:x;{[b](a;b)}y}[1;2])                 // issue #220
  //TC(3 1 2, f:{{[a]a,x,y}}[1]2; f 3)              // issue #244
  //TC(3 1 2, {{[a]a,x,y}}[1][2]3)                  // issue #244
  //TC(4 1 2 3, f:{{[a]a,x,y,z}}[1][2]3; f 4)       // issue #247
  //TC(4 1 2 3, {{[a]a,x,y,z}}[1][2][3]4)           // issue #247
  TC(2 1, a:1;{a:2;{a}[]}[],a)                    // issue #287
  TC(2 1, a:1;{a:2;{a+x}[0]}[],a)                 // issue #287
  TC( (0;"s"), {@[b;"s";:]}[] )                   // issue #313
  TC(5 3, {m:{x,y}[5]; {m[x]}[3]}[])              // issue #309
  TC_("5 5", "{[m] {}[]; {x;m}\'1 2}5")           // issue #341
  TC(.[ :[1;>:;<:];(1;2);:], (1;"valence"))       // issue #352
  TC_("15 19", "10+/\'(2 3;4 5)")                 // issue #376
  TC_("(10 12 15;10 14 19)","10+\\\'(2 3;4 5)")   // issue #376
  TC_("60 200","10*/\'(2 3;4 5)")                 // issue #376
  TC_("(10 20 60;10 40 200)","10*\\\'(2 3;4 5)")  // issue #376
  // Native prefix application can join a callee's frame repeatedly.
  // Bodies beginning with two verb words previously kept stale word
  // addresses (the old heuristic only reparsed a leading noun).
  TC_("2 1","g:{+/x};f:{(g x)};a:f 1 1 0;b:f 1 0;(a;b)")
  TC_("-2 -1","g:{-+/x};f:{(g x)};a:f 1 1 0;b:f 1 0;(a;b)")
  TC_("2 1 3","g:{+/x};f:{(g x)};a:f 1 1 0;b:f 1 0;c:f 1 1 1;(a;b;c)")
  TC_("(\" a\";\" bc\";\" d e\";\" fg h\";\" ij kl\";\"mnopqr\")",
      "nctb:{-+/&\\|\" \"=x};rj:{(nctb x)!x};rj'(\"a \";\"bc \";\"d e \";\"fg h \";\"ij kl \";\"mnopqr\")")
  TC_("(\"ab\";\"ba\")", "p:{[n]:[1=#n;,n;{x,\',/p[n _dv x]}\'n]}; perm:{,/p[x]}; perm \"ab\"") //issue #377
  TC(.[3 3#0;(1 2;0 1);{x;y};1], 3 3#0 0 0 1 1 0 1 1 0) // issue #378
  TC_( "(2 0;2 1)", "for:{[n;f]f\'!n}; {[i]for[i]{[j]i,j}}2" )                 //issue #388
  TC_( "(();,1 0;(2 0;2 1))", "for:{[n;f]f\'!n}; for[3]{[i]for[i]{[j]i,j}}" )  //issue #388
  TC(21.8, c: 1 4 3 0.5 -2; mdev:{x-(+/x)%#x}; fo:{+/ _sqr mdev x}; fo c)      //issue #390
  TC(2, mi:{:[x!2;(x-1)%2; _ ((x-1),x)%2.0]}; {mi x}5; {mi x}5)                //issue #391
  TC(1, m:{:[x!2; 1; 2]}; {m x}5; {m x}5)                                      //issue #391
  TC(1, m:{:[x; 1; 2]}; {m x}5; {m x}5)                                        //issue #391
  TC(1, m:{:[x; 1; 2]}; {m 3}5; {m 3}5)                                        //issue #391
  TC(6, mi:{:[x!2;(x-1)%2; _ ((x-1),x)%2.0]}; am:{(+/x)%#x}; p: 1 4 6 7 8; km:{am x[mi(#x)]}; km p; km p) //#391
  TC(2 2#16.434 9.6192 7.2 12.114, e:2 2 # 2.1 4.008 3 0.3; e _mul e)          //issue #392
  TC_("2 2#0 1 1 0", "p:{:[1<x;,/(>:\'(x,x)#1,x#0)[;0,\'1+_f x-1];,!x]}; p 2; p 2")   //issue #393
  TC_("1.5", "i:{(2#x)#1.,x#0.};f:{(+%\':+x)[;!-1+#x]};*{+/(f(+\\x))[!-1+#x;]*|i -1+#x}2 2#2. 3 1 2")   //issue #396
  TC(9, {c:{. x};c "9"}0)                         // issue 397
  TC(3, :(3;4)@0)                                 // issue 397
  TC((), ,/())                                    // issue 399
  TC(1 2, {a:x; {a,x}@2}1)                        // issue 405
  TC(1 2, {a:x; {a,x}. 2}1)                       // issue 405
  TC(1 2, {a:x; {a,x}.,2}1)                       // issue 405
  TC(1 1, a:@[!2;0;:;1]; a)                       // issue 411
  TC_("\\\\", "(\\\\)")                           // issue 413
  TC_(";\\\\", "(\\\\)")                          // issue 413
  TC_("_n", "if[1;\\\\]")                         // issue 413
  TC_("_n", "do[5;\\\\]")                         // issue 413
  TC((,2), l:,0; (.[`l;0;:;])2; l)                // issue 414
  TC((.,(`a;2;)), d:.();  (.[`d;`a;:;])2; d)      // issue 414
  TC_("(1 2;3 4)", "({x,y}.)\'(1 2;3 4)")         // issue 415
  TC_(",0 1 2", "= 0 0 0")                        // issue 416
  TC_(",1", "#:\',0")                             // issue 417
  TC_(",1", "#:\',,0")                            // issue 417
  TC_("(1 3;2 4)", "f:{x,y};(f\').(1 2;3 4)")     // issue 420
  TC(1, a:1; .k~...k)                             // issue 429
  TC_("0 1 0 1", "?[\"+-<>[].\";]'\"+-+-\"")      // issue 443
  TC_("0 1 0 1", "(\"+-<>[].\"?)'\"+-+-\"")       // issue 443
  TC(9, f:{x*x}; g:{x+1}; (f;g)[0;3])             // issue 419
  TC(3, g:{x+1}; (0 1 2 3;g)[0;3])                // issue 419
  TC_("_n","{c:y}[];" )                           // issue 451
  TC("foo ", foo:{[] "foo "}; foo[])              // issue 454
  TC({(y)+x}, {(y)+x})                            // issue 458
  TC((0 1;2 3;4 5), t:.+(`f`g`h;3 2#!6); t`f`g`h) // issue 460
  TC((0 1;2 3), t:.+(`f`g`h;3 2#!6); t`f`g)       // issue 460
  TC(0=/!0, 0)                                    // issue 468
  TC(=/!0, 1)                                     // issue 475
  TC(=/1 2 3, 0)                                  // issue 475
  TC(120, fac:{[n] :[n=0;1;n*fac n-1]}; fac 5)    // issue 487
  TC(120, fac:{[n] :[n=0;1;n*_f n-1]}; fac 5)     // issue 487

  //Error trap: {[a;b][c;d] a+b} -> parse error ; { {[a][b] }} -> parse error
  TC(.[*; (3;4); :], (0;12) )
  TC(.[*;3 4 5;:], (1;"valence"))
  TC((.[-1 -2 _; ,!9; :]) , (1;"domain"))
  TC((.[0 10 100 _; ,!9; :]) , (1;"length"))
  //TC(.[=; 0; :] , (1;"valence") ) // ignore: better to return =[0;] than valence error
  TC((.[.:;,"{_foo[x]}";:]),(1;"reserved"))
  TC((.[.:;,"{_vs.a[x]}";:]),(1;"parse"))
  TC((.[.:;,"{_vs.abc[x]}";:]),(1;"parse"))
  TC((.[.:;,"{_vs_a[x]}";:]),(1;"parse"))
  TC((@[.:;"{_foo[x]} 0";:]),(1;"reserved"))//.[NULL;...] errors inside bracket should not be interpreted as projections
  TC(a:1+`d, )

  TC(-9131, _jd 20100101)

  //Degenerate uses of : colon verb
  TC(1, (::)[1])  //monadic
  TC(2, (:)[0;2]) //dyadic

  //Conditionals
  TC(_n,:[1;])
  TC(_n,:[0;])
  TC(_n,:[0;1])
  TC(1,:[1;1])
  TC(2,:[0;1;2])
  TC(2,:[1;2;3])
  TC(2,:[1+1;2;3])
  TC(3,:[0;2;3])
  TC(2,:[1;2;3;4;5;6])
  TC(7,:[0;1;0;3;0;5;1;7;0;9;10])
  TC(3,:[0+0;1;1-1;2;1;3])
  TC(4,:[0+0;1;1-1;2;-1+1;3;4])
  TC(2,:[0;;0;;0;;1;2;0;])
  TC(_n,:[0;;0;;0;;0;2;0;])
  TC(_n,:[0;;0;;0;;0;2;0;;])
  TC(1,:[0;;0;;0;;0;2;0;; 1 ])
  TC(_n,:[,0;1])
  TC(1,:[,1;1;2])
  TC(2,:[,,0;1;2])
  TC(1,:[,,1;1;2])
  TC((1;"type"),@[.:;":[,!0;1;2]";:])
  TC(2 3, f:{[a] :[a;2;3]}; (f 1;f 0))
  TC(skip,(1;"parse"),:[1])
  TC(_n,if[3<4;a:20])
  TC(40,a:10;if[5<6;a:40];a)
  TC(30,a:30;if[5>6;a:20];a)
  TC(30,a:10;if[1;a:20;a:30;];a)
  TC(20,a:10;if[2>,1;a:20];a)
  TC(20,a:10;if[2>,,,1;a:20];a)
  TC((1;"type"),@[.:;"a:10;if[,!0;a:20];a";:])
  TC(_n,i:0;while[7>i;0+0;i+:1])
  TC(7,i:0;while[7>i;0+0;i+:1];i)
  TC(5,i:0;while[5>i+:1];i)
  TC_(",5","i:,0;while[5>i+:1];i")


  TC(_n,do[5;0])
  TC(7,i:0;do[7;0+0;i+:1;];i)
  TC(5,i:0;do[,5;i+:1];i)

  //Commands
  TC((1;"parse"), @[.:;"\b";:]) //trap parse errors  (\b  backspace)

  TC(51, a:101#"1+"; . a) //In debug mode repeating . a;. a; causes execution time to build

  TC(6, (+/)[1 2 3])
  TC(7, (+/)[1; 1 2 3])

  TC(1,~0.0)
  TC(1,~ -0.0)

  TC((1;"valence"), @[.:;",\\: 1 2 3";:])

  TC(((0 2;0 3);(1 2;1 3)),  0 1 ,/:\\:2 3 )
  TC(((0 2;0 3);(1 2;1 3)),  0 1 ,/:\\:\\:2 3 )

  TC(((0 2;1 2);(0 3;1 3)),  0 1 ,\\:/: 2 3 )
  TC( ((0;1;2 3;4 5);(0;1;6 7;8 9)) ,   0 1 ,/: ((2 3;4 5);(6 7;8 9)))
  TC( ((0 1 2 3;0 1 4 5);(0 1 6 7; 0 1 8 9)) ,   0 1 ,/:/: ((2 3;4 5);(6 7;8 9)))
  TC( (((0 1 2;0 1 3);(0 1 4; 0 1 5));((0 1 6; 0 1 7);(0 1 8; 0 1 9))) , 0 1 ,/:/:/: ((2 3;4 5);(6 7;8 9)))

  //_bd _db
  TC_("1" , "a:(1;1.0;\"c\";`d;1 2;3.0 4.0;\"ef\";`g`h;();(1;`z)); &/{x~_db _bd x}'a,,a")
  TC_("1" , "a:(!11)#\\:`a`b; &/{x~_db _bd x}'a")
  TC_("1" , "a:(!11)#\\:\"cd\"; &/{x~_db _bd x}'a")
  TC_("1" , "a:(!11)#\\:(`a;\"c\";1); &/{x~_db _bd x}'a")
  TC_("1" , "a:(!11)#\\:,(`a;\"c\";1); &/{x~_db _bd x}'a")
  //TC((1;"parse"), .[.:;,"_db_bd 1";:] ) //we handle this case now instead of error
  TC(2,  _db_bd_db_bd 2) //should be able to handle this case

  TC(skip, 1,&/{x~_db _bd x}/: (+;+:;-;-:)) // handle unreserved monadic,dyadic verbs

  TC(0 2, @[.:;"1+1";:])

  TC(32, (+/ *)[1 2 3;4 5 6])
  TC(32,  1 2 3 _dot 4 5 6)

  TC((0.5 0 0;0 0.5 0;0 0 0.5), _inv (2 0 0;0 2 0; 0 0 2)  )
  TC((0.1 0 0;0 0.1 0;0 0 0.1), _inv (10 0 0;0 10 0; 0 0 10)  )
  TC(400 400, 10 10 _mul 20 20)

  //_sv _vsx and _vs
  TC(13, 11(_+)\\2)
  TC(11 13 16, 11(_+)\\2 3)
  TC( 2010,  10 _sv 2 0 1 0)
  TC( 11,     2 _sv 1 0 1 1 )

  TC(1 2 3 4 _bin/: 1 2 3 4 5 0 0.5 1.5 2.5 3.5 4.5, 0 1 2 3 4 0 0 1 2 3 4)


  // \p
  TC( 4:."\\p", 1) //return the result,can be used in scripts

  TC(3999, #5:2000#1) //5:monadic should not be subject to "..." display eliding (before displaying it anyway)
  //TC(33599997, #5:16799999#1) // Forces r>KP_MAX in kexpander for 32-bit-Linux or OSX
  //TC(33999997, #5:16999999#1) // Forces r>KP_MAX in kexpander for Cygwin
  TC(5:(+),   (,"+"))
  TC(5:(|/), "|/")
  TC(5:(_acos;_tanh;_abs;_size;_bin;_vsx;_ssr;_vs), "(_acos;_tanh;_abs;_size;_bin;_vsx;_ssr;_vs)")
  TC_("a:.'(+;-);a@\\:1 2", "3 -1")

  TC(3 3#!0, (0 0 0;0 0 0; 0 0 0))
  TC(3 3#0#0.0, (0 0 0.0;0 0 0.0; 0 0 0.0))
  TC(2 2#0#"", ("  ";"  ") )
  TC(1 1#0#`, ,,` )
  TC(2 2#(), ((;);(;)))

  TC({x+y}/1 2 3 4, 10)

  //Radix _vsx and _vs (unbounded)
  TC(!0, 2 _vs 0) //an artifact of writing K in K (K3.2),
                  //but sensible if you intend 30000 and 30 to have the same length _vsx[2;] (leading zeroes)
  TC((,0), 2 _vsx 0)
  TC((,1), 2 _vs 1)
  TC((,1), 2 _vsx 1)
  TC(1 0, 2 _vs 2)
  TC(1 0, 2 _vsx 2)
  TC(1 0 1 1,  2 _vs 11)
  TC(1 0 1 1,  2 _vsx 11)
  TC(1 1 0 0,  2 _vs 12)
  TC(1 1 0 0,  2 _vsx 12)
  TC(2 0 1 0, 10 _vs 2010)
  TC(2 0 1 0, 10 _vsx 2010)
  TC(1 2 3 4 5, 10 _vs 12345)
  TC(1 2 3 4 5, 10 _vsx 12345)
  //TC(((2;2 2);(0;0 0);(1; 1 1);(0;1 2)), 10 _vsx (2010;2011 2012)) //Unclear to me whether this level of generalization makes sense
  //TC(skip,  2 _vsx (2; 4 8;(16 32;64 128))) //see above
  //Clock arithmetic _vsx (bounded)
  TC(1 6 40, 24 60 60 _vs 4000)
  TC(1 6 40, 24 60 60 _vsx 4000)
  TC(0 0 0, 1 2 3 _vs 0)
  TC(0 0 0, 1 2 3 _vsx 0)
  TC(23 59 0, 24 60 60 _vs -60)
  TC(23 59 0, 24 60 60 _vsx -60)
  TC(13 20 0, 24 60 60 _vs -6000000)
  TC(13 20 0, 24 60 60 _vsx -6000000)
  TC((0 0 10;0 16 40;13 46 40) , 24 60 60 _vs/: 10 1000 1000000)
  TC((0 0 10;0 16 40;13 46 40) , 24 60 60 _vsx/: 10 1000 1000000) // /: is redundant for us
  TC(0 0, 1 1 _vs 0)
  TC(0 0, 1 1 _vsx 0)

  TC(skip, 0, (_+[2;]) 11) //segfault
  TC((1;"parse"),  @[.:;"if[1; `0:“bad unicode quotes”]";:])
  TC(1, 40<#0:"README.md")

  //f'[x;y;z;...]
  TC_("6", "f:{x+y+z}; f'[1;2;3]")
  TC_("6", "f:{x+y+z}; f''[1;2;3]")
  TC_("()", "f:{x+y+z}; f'[();2;3]")
  TC_("_n","{x}'[]");
  TC_("12 15 18", "f:{x+y+z}; f'[1 2 3;4 5 6;7 8 9]")
  TC_("22 25 28", "f:{[a;b;c;d] a+b+c+d}; f'[1 2 3;4 5 6;7 8 9;10]")
  TC_("22 26 30", "f:{[a;b;c;d] a+b+c+d}; f'[1 2 3;4 5 6;7 8 9;10 11 12]")
  TC_("12 14 16", "f:{x+y+z}; f'[1;4 5 6;7 8 9]")
  TC_("12 14 16", "{x+y+z}'[1;4 5 6;7 8 9]")
  TC_("(9 12;9 12)", "{x+y+z}'[(1 2;1 2);(3 4;3 4);(5 6;5 6)]")
  TC_("9 12", "{x+y+z}'[1 2;3 4;5 6]")
  TC_("9 12", "{x+y+z}''''''[1 2;3 4;5 6]")
  TC_("12 15 18", "f:{x+y+z}; f''[1 2 3;4 5 6;7 8 9]")

  //f/[x;y;z;...]
  TC(16 17 18, {x+y}/[1 2 3;4 5 6] )
  TC(16 17 18, (+)/[1 2 3;4 5 6] )
  TC((), {x+y+z}/[();1 2 3;4 5 6])
  TC(1 4 2 5 3 6, {x,y,z}/[();1 2 3;4 5 6])
  TC((,7), @/[,1;0 0 0;+;1 2 3])
  TC((,5), @/[,1;4#0;+;1])
  TC(3 1,  ./[1 1;0 0;+; 1 1])
  TC(2,+/[1 1])
  TC(3 3,+/[1 1;1 1])
  TC(_n, +/[])

  //f\[x;y;z;...]
  TC((1 2 3;5 6 7;10 11 12;16 17 18), (+)\\[1 2 3;4 5 6] )
  TC((1 2 3;5 6 7;10 11 12;16 17 18), +\\[1 2 3;4 5 6] )
  TC((1 2;1 2 3 5;1 2 3 5 4 6)  , {x,y,z}\\[1 2;3 4;5 6])
  TC(3 , {x+y+z}\\[1;1;1])
  TC((1 1;3 3;5 5) , {x+y+z}\\[1 1;1 1;1 1])
  TC((,1), {x,y,z}\[1;();()])
  TC(1 3 6, +\\[1 2 3])
  TC(1 3 6, (+\\)[1 2 3])
  TC((1 1;2 2;3 3), +\\[1 1;1 1])
  TC((1 1;2 2;3 3), (+\\)[1 1;1 1])
  TC((1 1;10 10;19 19) ,{[a;b;c;d]a+b+c+d}\\[1 1;2 2;3 3;4 4])

  //f'/\...[x;y;z;...]
  TC_("(33 34;39 40)", "{x+y+z}'/[(1 2;3 4);(5 6;7 8);(9 10;11 12)]")
  TC_("(31 32;41 42)", "{x+y+z}/'[(1 2;3 4);(5 6;7 8);(9 10;11 12)]")

  TC( (@[0$;0 1;:])   , (1;"type"))
  TC( (@[0$;0 1.0;:]) , (1;"type"))
  TC( (@[0$;`a`a;:])  , (1;"type"))

  TC( (@[.:;"a:(1 2)[0]:3";:] ), (1;"parse") )
  TC( (@[.:;"a:(0 1;2 3); a[0][1]:9";:] ), (1;"parse") )
  TC( (@[.:;"(1):2";:] ), (0;2) )    //optional, differs from K3.2
  TC( (@[.:;"a: 1 1 1; a/[0] +: 10";:] ), (1;"valence") ) //not clear here. think ... +:10 is ... index flip 10. Should be parse err?
  TC( (@[.:;"5 (a:5)/1";:] ), (1;"rank") )

  TC(13, ({x(|+\\)\\1 1} 5)[5;0])
  TC( (.[.:;,"@[a-b]";:]) , (1;"parse") )

  TC( 5, _ceiling 4.6)
  TC(-4, _ceiling -4.6)
  TC( 5, _ceiling 5.0)
  TC( 2, _ceiling 1.001)
  TC( 2, _ceiling 1.0000001)
  TC( 1, _ceiling 1.00000000000000000001)
  TC( 1, _ceiling 0.00000000000000000001) //per defn. as -_-

  TC(1 2, @[1 2;0;0])
  TC(1 2, .[1 2;0;0])
  TC(6 2, @[1 2;0;5 6 7])
  TC(6 2, .[1 2;0;5 6 7])

  TC_("(1;\"index\")", "f:4 4#!16;i:(0;1 2;3 4 5;6 7 8 9); @[f;i;:]")
  TC_("(1;\"index\")", "f:4 4#!16;i:(0;1 2;3 4 5;6 7 8 9); @[.:;\"f@'i\";:]")

  TC_("(0;1 2)", "@[.:;\"1 2(+\\:)'1 2\";:]")
  TC_("(1;\"valence\")", "@[.:;\"1 2(+\\\\:)'1 2\";:]")
  TC_("(1;\"type\")", "@[.:;\"(2=\\\"2\\\") 2\";:]")


  TC_("(0;6 7 8)", "a:{x+y};@[.:;\"a'[5;1 2 3]\";:]")
  TC_("(0;6 7 8)", "a:{x+y};@[.:;\"a\\\\:[5 6 7;1]\";:]")
  TC_("(\"ab\"\n \"ac\")", "{x,y}'[\"a\";\"bc\"]")
  TC(-1 0 1, flip:{[f;x;y]f[y;x]};flip[-\\:][2;1 2 3])

  TC_("10#2", "{x+1}'10#1")
  TC_("c:{&:'y(?,/(1!)\\'1,')/,&x-y}; {x@<x}@c[4;2]","(0 1;0 2;0 3;1 2;1 3;2 3)")

  TC(:,:)
  TC(::,::)
  TC(::::,::::)
  TC(5:(:), ,":")
  TC(5:(::), "::")
  TC(5:(::::), "::::")
  TC_("(1;\"parse\")", "@[.:;\":::\";:]")  //:::, :::::, and so on return parse error (monadic colons ending in dyadic) with
  TC_("(1;\"parse\")", "@[.:;\":::::\";:]")//more elborate code you could handle these cases, but that seems pointless
  TC_("(1;\"parse\")", "@[.:;\":::5::::\";:]")
  TC_("(1;\"parse\")", "@[.:;\"a _abs: \";:]") //more generally PE for anything not assignment ending in dyadic colon (except a solitary dyadic colon)
  TC_("(1;\"parse\")", "@[.:;\"4:::\";:]")

  TC(2,a:2 3;a@*:0)
  TC(0=#:,a:0;a=#:)

  TC(skip, _n, do[3;."\" \"_sv 1"]) //bv_ex error mishandling caused crash  //k2.8 and Kona yield "type error" not _n
  TC(skip, _n, do[3;."1_sv \" \""]) //^^    //k2.8 yields _n   Kona yields "type error" (Kona seems correct. See ref p.221)

  TC(6 7 8, (21>+/)(2+)/!3)
  TC((1;"wsfull"),@[.:;"0I#0";:])
  TC((1;"wsfull"),@[.:;"&0I";:])
  #if defined(__MACH__) && defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__)
  TC((1;"limit"),@[.:;"!0I";:])
  #else
  TC((1;"wsfull"),@[.:;"!0I";:])
  #endif

  TC(1 3    ,  +\\ 1 2)
  TC(1 3.0  ,  +\\ 1.0 2.0)
  TC(1 2 4.0,  1.0 +\\ 1 2)
  TC(1 2 4.0,  1.0 +\\ 1.0 2.0)
  TC(1 2 4  ,  1 +\\ 1 2)     //These change in K4
  TC(1 2 4.0,  1 +\\ 1.0 2.0) //We break with K3's (1;2.0;4.0). K3 bug?

  TC(8 1, ."10 -'': 2 3")
  TC(8 1, ."10 -': 2 3")
  TC(8, ."10 -': 2")
  TC(12, ."10 +': 2")
  TC(12 5, ."10 +': 2 3")

  TC(0 12345 1406932606 654583808 1358247936, 4{((1103515245*x)+12345)!(_2^31)}\\0 )
  TC(0, (_2^31)-2147483648)
  TC(6, -8!7)

  //bv_ex subtriadic
  //bv_ex 1. doesn't seem to handle projectons correcly
  //      2. doesn't let / \ etc handle themselves correctly in the dyadic (monadic, niladic?) case
  TC(+/[1;],+/[1;])    // valid as test for memory leak (not for correct result)
  TC(10 , +/[1;]2 3 4)
  TC(10 , (+/)[1;]2 3 4)
  TC(1 3 6 10 , +\\[1;]2 3 4)
  TC(+\\[1;],+\\[1;])    // valid as test for memory leak leak (not for correct result)
  TC(+/[;1],+/[;1])    // valid as test for memory leak leak (not for correct result)
  TC_("+'[;1]","+'[;1]")  // valid as test for memory leak leak (not for correct result)
  TC_("3 4 5","+'[1;]2 3 4")
  TC({x+y}/[1;], {x+y}/[1;])  // valid as test for memory leak leak (not for correct result)
  TC(10 , {x+y}/[1;]2 3 4)
  TC(10 , ({x+y}/)[1;]2 3 4)
  TC(1 3 6 10 , {x+y}\\[1;]2 3 4) //k4 deviates from k3 and gives 3 6 10
  TC({x+y}\\[1;],{x+y}\\[1;])  // valid as test for memory leak leak (not for correct result)
  TC({x+y}/[;1], {x+y}/[;1])  // valid as test for memory leak leak (not for correct result)
  TC_("{x+y}'[1;]","{x+y}'[1;]")  // valid as test for memory leak leak (not for correct result)
  TC_("3 4 5","{x+y}'[1;]2 3 4")
  TC_("skip","(,':)[1 2;3 4] ~ (1 2;4 3)")

  TC(("ab";,"ab";("ab";"cd")), (2 2 # "abcd")[(0;,0;0 1)]) // indexing scalars & singletons
  TC(("a";),"a",:[1;;"b"])  // concatenating with "nothing"

  //COW: Copy On Write
  TC(0 1 2 3, a:b:!4; a[1]:9; b)     // update integer vector w integer atom
  TC(0 1 2 3, a:b:!4; a[1 2]:8 9; b) // update integer vector w integer vector
  TC((.1;.2;.3;.4), a:b:(.1;.2;.3;.4); a[1]:.9; b)         // update float vector w float atom
  TC((.1;.2;.3;.4), a:b:(.1;.2;.3;.4); a[1 2]:(.8;.9); b)  // update float vector w float vector
  TC(d:.((`a;1;);(`b;2;));d[!d]:d, (.((`a;1;);(`b;2;));.((`a;1;);(`b;2;)))  ) //update dictionaries
  TC(x:2 2#!4;x[0]:x;x, ((0 1;2 3);2 3)) //update list
  TC(x:!10;y:x;y[1]:100;x, !10) //cross-variable assignment
  TC(x:(1;1.0;"1");y:x;z:x;z[0]:2;y, (1;1.0;"1")) //demonstrate need for recursive ci/cd
  TC(1, x:.+(`a`b;1 2); y:x; ."y.a:11; x.a") //dict references
  TC(x:.+(`a`b;1 2); y:x; y[`a]:11;x, .+(`a`b;1 2) )  // Bakul comments #205, case 1 [pahihu y.a is VLE in K3.2]
  TC(d:.+(`a`b;1 2);d[`a]:d, .+(`a`b;1 2) )         // Bakul comments #205, case 2a
  TC(d:.+(`a`b;1 2);d[`a]:d, .+(`a`b;1 2) )         // Bakul comments #205, case 2b [pahihu d.a is VLE in K3.2]
  TC(d:.+(`a`b;1 2); d[!d]:d, (.((`a;1;);(`b;2;));.((`a;1;);(`b;2;))) )   // #188
  TC(.((`a;(9 9 9;9 9 9;9 9 9););(`b;2;)), d:.+(`a`b;(3 3#9;2));e:d;d[`a;1;2]:e) //case 3 [pahihu d.a is VLE in K3.2]
  TC( (.((`a;(9 9;9 9););(`b;2;));.((`a;(9 9;9 9););(`b;2;))), d:.+(`a`b;(2 2#9;2));d[]:d)  // case 4
  TC((2;(9 9 9;9 9 9;9 9 9)),  d:.+(`a`b;(3 3#9;2));d[]:|d[])                   //case 5
  TC(x:.((`a;(0 1 2;3 4 5;6 7 8););(`b;10;));(x;x;x), d:.+(`a`b;(3 3#!9; 10));d[`a;2]:(d;d;d)) // #43 case 3 [pahihu d.a is VLE in K3.2]
  TC_(".,(`d;;)", "d:.k")  // #43 cases 1 & 2
  TC_(".,(`d;.,(`d;;);)", "d:.k;d:.k;d")  // #43 case 4
  TC_(".((`a;;);(`b;;))", "a:b:.k;a")    // #43 case 5a
  TC_(".((`a;;);(`b;;))", "a:b:.k;b")    // #43 case 5b
  TC_(".((`a;.,(`c;;););(`b;.,(`c;;);))", "c:.+(`a`b;(.k;.k));c") // #43 case 6
  TC_("(.((`a;;);(`b;;);(`c;;));.((`a;;);(`b;;);(`c;;));.((`a;;);(`b;;);(`c;;)))", "a:b:c:(.k;.k;.k);a") // #43 case 7a
  TC_("(.((`a;;);(`b;;);(`c;;));.((`a;;);(`b;;);(`c;;));.((`a;;);(`b;;);(`c;;)))", "a:b:c:(.k;.k;.k);b") // #43 case 7b
  TC_("(.((`a;;);(`b;;);(`c;;));.((`a;;);(`b;;);(`c;;));.((`a;;);(`b;;);(`c;;)))", "a:b:c:(.k;.k;.k);c") // #43 case 7c
  TC_("(.((`x;;);(`y;;));.((`x;;);(`y;;)))", "x:y:(.k;.k);x") // #43 case 8x
  TC_("(.((`x;;);(`y;;));.((`x;;);(`y;;)))", "x:y:(.k;.k);y") // #43 case 8y
  TC(3 4 5, x:2 3#!6; y:x; z:y[1]; y[1;1]:99; z)
  TC(3.1 4.1 5.1, x:.1+2 3#!6; y:x; z:y[1]; y[1;1]:99.1; z)

  TC(1 0, ("a.c";"bc") _sm "*.[ch]")
  TC_("0 1", "($`one;$`two) _sm $`two")
  TC_("0 1", "`one `two  _sm $`two")
  TC_("$`xxx", "`hostname _setenv $`xxx; _getenv `hostname")
  TC(".k", ."\\d a"; ."\\d .k"; $_d)  // check for memory leaks
  TC(1 2, a:.((`b;1);(`c;2)); `a[`b`c])
  TC(3, a:1; \\b:2; c:3) // check: \b n
  TC(skip, 5, a[5])                // value error
  TC(skip, 5 6, a[5 6])            // value error
  TC(skip, 5, a 5)                 // value error
  TC(skip, 5 6, a 5 6)             // value error
  TC(a:{a[x]}; a 5, )
  TC(4 3 2 1 0, r:{:[x;x,_f[x-1];0]}; r[4])
  TC(4 3 2 1 0, r:{:[x;x,r[x-1];0]}; r[4])
  TC(1, `a.1)   //issue #290
  TC(1, `a@1)         //issue #291
  TC(1 2 3, `a@1 2 3) //issue #291
  TC(9, a:8 9 4; `a . 1) //issue #292
  TC(9, a:8 9 4; `a @ 1)     //issue #293
  TC(9 4, a:8 9 4; `a @ 1 2) //issue #293
  TC(6, m:3 4#!12; m\[1;2])  //issue #297
  TC(2, m:3 4#!12; m\\2)     //issue #298
  TC(2 2#0, 2<2 2#1)         //issue #299
  TC(6, m:3 4#!12; 1 m\\2)   //issue #296
  TC(2 3 7 43 1807 3263443, {x, 1+*/x}/[5;2])  //issue #277
  TC(,/$!2 2, (,"0";,"0";,"0";,"1";,"1";,"0";,"1";,"1"))  //issue #307 (check for leaks)
  TC(13, f:{x+1}; 2 f/11)                 //issue #325a
  TC(13, f:{x+1}; f/[2;11])               //issue #325b
  TC(13, f:{x+1}; f/[;11] 2)              //issue #325c
  TC(1968 880, _mul[(3 5;1 3)]/[;1 0] 5)  //issue #325d
  TC(3, #"   ")                           //issue #336
  TC( .[{x};1;:], 0 1)                    //issue #337
  TC( .[{x};1 2;:], (1;"valence"))        //issue #337
  TC( .[{x};"2";:], (0;"2"))              //issue #337
  TC( .[{x};"2+2";:], (0;"2+2"))          //issue #337
  TC( .[{. x};"2+2";:], 0 4)              //issue #337
  TC( 4 5 6>5, 0 0 1)                     //issue #339
  TC( 4 5 6<5, 1 0 0)                     //issue #339
  TC( 5<4 5 6, 0 0 1)                     //issue #339
  TC( 5>4 5 6, 1 0 0)                     //issue #339
  TC( b:.[+;(1;"b");:]; b[1], "type")     //issue #343
  // K2 Signal supersedes issue #367's old identity behavior.
  TC_("(1;\"abc\")", "@[{'\"abc\"};();:]")
  TC_("(1;\"oops\")", "@[{a:('\"oops\");a};();:]")
  TC_("(1;\"type\")", "@[{'42};();:]")
  TC_("(1;,\"a\")", "@[{'\"a\"};();:]")
  TC_("(1;\"\")", "@[{' `};();:]")
  TC_("(1;\"domain error\")", "@[{' `\"domain error\"};();:]")
  TC_("0 1 2", "+:'0 1 2")

  TC(6, fac:{:[x>1;x*fac[x-1];1]}; fac 3) //issue #373 (valgrind leaks)
  TC(6, fac:{:[x>1;x*fac x-1;1]}; fac 3)  //issue #373 (valgrind leaks)
  TC(2, 1 2 3 . (,1))
  TC(1, (-0i) = -0I)                      // nan and inf handling
  TC(1, 0n = 0N)
  TC(1, 0n < 0)
  TC(0, 0n > 0)
  TC(1, 0n < 0i)
  TC(1, 0n < -0i)
  TC(1, 0n < 0I)
  TC(1, 0n < -0I)
  TC(1, 0N < 0)
  TC(0, 0N > 0)
  TC(1, 0N < 0i)
  TC(1, 0N < -0i)
  TC(1, 0N < 0I)
  TC(1, 0N < -0I)
  TC(0, 2=1.999999999999)                 // comparison tolerance
  TC(1, 2=1.9999999999999)
  TC(1, _1.999999999999)
  TC(2, _1.9999999999999)
  TC(1.0, _floor 1.999999999999)
  TC(1.0, _floor 1.9999999999999)
  TC(0, 4.9406564584124654e-324=-4.9406564584124654e-324)
  TC( 0N, _ 0n)
  TC( 0I, _ 0i)
  TC(-0I, _ -0i)
  TC(-0I, _ -5+1.0*1+-0I)
  TC(1.618033988749908447, ?[{(x^2)+(-x)+(-1)};0;1])
  TC(-0.6180339887194686854, ?[{(x^2)+(-x)+(-1)};0;.25])
  TC(0n -0i 0 0i, v@<v:0. 0i -0i 0n)
  TC(0 1 2 3,<("aaa";"bb";,"c";"d"))
  TC(0 1 3 2,<("aaa";"bb";"c";,"d"))
  TC(0 1,<("abd";"ad"))
  TC(1 0,<("ad";"abd"))
  TC(3 2 0 1,>("ab";,"a";"aba";"a"))
  TC(0 1,<("";,"\000"))
  TC(1 0,>("";,"\000"))
  TC(0 1 2,<("";,"\000";" "))
  TC(2 1 0,>("";,"\000";" "))
  TC(1 2 0,<(" ";"";,"\000"))
  TC(0 2 1,>(" ";"";,"\000"))
  TC(0 1 2,<(,"\000";"\000\000";"\000\000\000"))
  TC(2 1 0,>(,"\000";"\000\000";"\000\000\000"))
  TC((,0;1 5;,2;,3;,4), ="arthur")
  TC((0 4 5;1 6;,2;,3), =``a`b`c```a)
  TC((,0), (?,0))
  TC((,"\000";"\000\000";"\000\000\000"), ?(,"\000";"\000\000";"\000\000\000"))
  TC(("\000a";"\000b";"\000c"), ?("\000a";"\000b";"\000c"))
  TC(83, #0:"README.md")
  TC(1 0 1 0, x:1 0 1 0; +\\x; x)
  TC(3, c:2; .k["c+1"])
  TC(43, c:2; d.c:42; d["c+1"])
  TC(`a`b`c, a:1;b:2;c:3; ."\\v")
  TC(2 2.0, ?2. 1.9999999999999)
  TC((,0;,1), =2. 1.9999999999999)
  TC(0, v:1.9999999999999 2.;v?2)         // _hash
  TC(0, v:1.9999999999999 2.;v?2.)
  TC(2, v:1.9999999999999 2.;(v;_hash v)?2)
  TC(1, v:1.9999999999999 2.;(v;_hash v)?2.)
  TC((), "",())                           // join-over
  TC("", "",/())
  TC((,0), 0,/())                         // leading 0 in x _vs y
  TC(201512 12, 0 100_vs 20151212)
  TC(-1 0, 0 100_vs-100)                  // c/ join
  TC("", " "/"")
  TC(" ", " "/" ")
  TC(" ", ";"/" ")
  TC(" ; ; ", ";"/(," ";," ";," "))
  TC("alphabeta", ""/("alpha";"beta"))
  TC((,"alpha"), " "\"alpha")             // c\ split
  TC(("";"lph";""), "a"\"alpha")
  TC((,"a";"pha"), "l"\"alpha")
  TC(("";"";"";""), "a"\"aaa")
  TC_("x:.+(`a`b;1 2); y:x; f:{.[x;,`a;:;11]}; f`y; x",".+(`a`b;1 2)")
  TC_("x:.+(`a`b;1 2); y:x; f:{.[x;,`a;:;11]}; f`y; y",".+(`a`b;11 2)")
  TC_(",0 1 2", "= 0 0 0")
  TC("6cf192c1938b79012c323fa30e62787e", _md5"this is a not so secret message")
  TC(1, -20<10)
  TC(1, -20.0<10.0)
  TC(1, -10.0<20)
#ifdef K3_ARITH
  TC(0i, 0i+0i)                           // plus
  TC(0i, 0i+0I)
  TC(0n, 0i+0n)
  TC(0n, 0i+0N)
  TC(0n, 0i-0i)                           // minus
  TC(0n, 0i-0I)
  TC(0n, 0i-0n)
  TC(0n, 0i-0N)
  TC(1.0, 0n^0)                           // power
  TC(0.0, 0n^1)
  TC(0.0, 0n^0i)
  TC(0.0, 0n^-0i)
  TC(1.0, 0n^0n)
  TC(1.0, 0^0)
  TC(0.0, 0^1)
  TC(0.0, 0^0i)
  TC(0.0, 0^-0i)
  TC(1.0, 0^0n)
  TC(1.0, 0.0^0)
  TC(0.0, 0.0^1)
  TC(0.0, 0.0^0i)
  TC(0.0, 0.0^-0i)
  TC(1.0, 0.0^0n)
  TC(0.0, 0^0I)
  TC(0.0, 0^-0I)
  TC(1.0, 0^0N)
  TC(0.0, 0.0^0I)
  TC(0.0, 0.0^-0I)
  TC(1.0, 0.0^0N)
  TC(0.0, 0n^0I)
  TC(0.0, 0n^-0I)
  TC(1.0, 0n^0N)
  TC(1.0, 0N^0)
  TC(0.0, 0N^1)
  TC(0.0, 0N^0I)
  TC(0.0, 0N^-0I)
  TC(1.0, 0N^0N)
  TC( 0n, 0i^0)
  TC( 0i, 0i^1)
  TC( 0i, 0i^0i)
  TC(0.0, 0i^-0i)
  TC( 0n, 0i^0n)
  TC( 0n, 0I^0)
  TC( 0i, 0I^1)
  TC( 0i, 0i^0I)
  TC(0.0, 0i^-0I)
  TC( 0n, 0i^0N)
  TC( 0i, 0I^0I)
  TC(0.0, 0I^-0I)
  TC( 0n, 0I^0N)
  TC(1.0, 1^0)
  TC(1.0, 1^1)
  TC( 0n, 1^0i)
  TC( 0n, 1^-0i)
  TC( 0n, 1^0n)
  TC( 0n, 1^0I)
  TC( 0n, 1^-0I)
  TC( 0n, 1^0N)
  TC(1.0, 12^0)
  TC( 0i, 12^0i)
  TC( 0n, 12^0n)
  TC( 0i, 12^0I)
  TC( 0n, 12^0N)
  TC(0.0, 12^-0i)
  TC(0.0, 12^-0I)
  TC(1.0, (-1)^0)
  TC(-1.0,(-1)^1)
  TC( 0n, (-1)^0n)
#endif
  R 0;
}

Z I tests01()
{
  //Backslashes must be represented as \\, percent-signs as %%
  //For ' and // use TC_("string","string")
  //TC(skip,1,1) //How to skip a test that used to look like TC(1,1)
  //First argument is everything before the first exposed comma. Second argument is everything after.
  TC(sizeofS:sizeof(S),sizeofI:sizeof(I))
  TC(1,1)
  TC(1 1, 1 1)
  TC(1 1,1,1)
  TC(2,1+1)
  TC((),())
  TC((),1 2 3@())
  TC((), (1 2 3)())
  TC(1 2 3, (1 2 3).())
  TC(3, 3 4[0])
  TC(10+1+, 10 + 1 2[0] +)
  TC(7 6,1+1+1+1+1+|||1 2)
  TC(_n,;)
  TC((;),(;))
  TC((;;),(;;))
  TC(1, (((((1))))))
  TC(5, 1+(1+(1+(1+1))))
  TC(2, 1+(((((1))))))
  TC(2 2, (2 2;3 4)[0])
  TC((1 2;3 4),  (1 2;3 4)[0 1] )
  TC(1 3, (1 2;3 4)[0 1;0])
  TC(1 2, (1 2;3 4)[0;0 1])
  TC(10,  (10 20;30 40)[0;0])
  TC(10,  (10 20;30 40)[0][0])
  TC(2,  (1 2;3 4)[0;1])
  TC(20,  (10 20;30 40)[0][1])
  TC(30,  ((10 20;30 40);50)[0;1;0])
  TC(30,  ((10 20;30 40);50)[0][1][0])
  TC(10 20 30, m:(1 2 3;10 20 30;100 200 300); m[1;])
  TC(2 20 200, m:(1 2 3;10 20 30;100 200 300); m[;1])
  TC((0 1;1 2 3) , a:(!a)+!:/:2+!a:4; a[0 1;]) //Extension: !:/:2+!4 works. K3.2 valence err for !, !:, or (!:)
  TC(a:2 2 2#1+!10, a[0 1;;0 1])
  TC(2 , # (+;+))
  TC(7, 4:(`a 1 \\ ))
  TC(1, 7=4:(`.))
  TC(+,+)
  TC(+-|, ||;+-|)
  TC(1 , 1 2 . 0)
  TC(skip, 11, .(`a;();:;11);a;a;a;a)           // This fails in k2.8 & k3.2
  TC(`a, .(`a;();:;22))
  TC(skip, 33, .(`a;();:;33);a)                 // This fails in k2.8 & k3.2
  TC(1,a:1)
  TC(2,a:2)
  TC(3,+[1;2])
  TC(`b, .[`b;();:;33])
  TC(33,..[`b;();:;33])
  TC(1+2 3,..[`b;();:;3 4])
  TC(2, a:1;b:4;b:5;c:1;d:2)
  TC(30,  ((10 20;30 40);50)[0;1;0])
  TC(`b,b:1;.[`b;();-:])
  TC(33,b:33;..[`b;()])
  TC(-33,b:33; ..[`b;();-:])
  TC(10,a:10)
  TC(1 2 3,a:1 2 3)
  TC(3,a:1+a:1+a:1)
  TC(1 1 1 1, a:b:c:d:1;(a,b,c,d))
  TC(+, a:+)
  TC(11+, 11+)
  TC(1-1+, 1-1+)
  TC(0, (10+1+) ~ (11+)) //Interesting case
  TC(_n, a:) //In K3.2 this is parse error
  TC(4,#(+;+:;0:;:))
  TC(-10, a:0;a:a-10)
  TC(-12, .(10;();:;-12))
  TC(-3, z:1;z+:2;z-:)
  TC(7 8, a:1 2 3;1+a[0 1]:6 7)
  TC(`a`b, a:1 2 3;a[0 1]:`a`b)
  TC(`a`b, a:(1 2 3;1.0 2.0 3.0); a[0 1]:`a`b)
  TC(1, a:(((((1))))))
  TC(6, a:2;f:(1+a+);a:10; f 3) //Phrases ending in verb/adverb that get converted to 7-types need to "finally resolve" variables
  TC(0,a:b:10;a:14;b~14)
  TC(-10, a:0; a -: 10)
  TC(-1 -2 -3, a:1 2 3; a -:)
  TC(6, a: 1 2 3; 1+a[0]+:4)
  TC(5, a: 1 2 3; 1+a[0]+:4;a[0])
  TC(2, a: 1 2 3; 1-a[0]-:)
  TC(-1, a: 1 2 3; 1-a[0]-:;a[0])
  TC(3, a:2; z:1 2 3; z[a])
  TC(1, a:0; z:(1 2; 3 4); z[a][a])
  TC(1   , a:0;z:((1 2;3 4);(5 6;7 8);(9 10;11 12));z[a][a][a])
  TC(8   , a:0;z:((1 2;3 4);(5 6;7 8);(9 10;11 12));z[a][a][a:1])
  TC(1 2, a:_n; 1 2[a][a][a][a][a][a][a][a][][][][][][][a][][][][][][a][][][][])
  TC((1 2;3 4) , ( 1 2 \n 3 4))
  TC(0 1 2,! 3)
  TC(4 ,2*2 )
  TC(0,+/())
  TC(0,|/())
  TC(1,*/())
  TC(1,&/())
  TC(3,+/1 2)
  TC(1,+/1)
  TC(1,+/,1)
  TC(1 3,+\\1 2)
  TC(1,+\\1)
  TC(14, 2+/3 4 5)
  TC(a:(1 2 3;"CCC";`x`y`z), ++a)
  TC(1 2 4 7, 1+\\1 2 3)
  TC((.,(`k;)), .,(`k;))
  TC(0 8 , a:0;z:((1 2;3 4);(5 6;7 8);(9 10;11 12));a,(z+a:0)[a][a][a:1])
  TC(0 0 0 1, 1   < -1 0 1 2  )
  TC(0 0 0 1, 1   < -1 0 1 2.0)
  TC(0 0 0 1, 1.0 < -1 0 1 2  )
  TC(0 0 0 1, 1.0 < -1 0 1 2.0)
  TC(1 1 0 0, 1   > -1 0 1 2  )
  TC(1 1 0 0, 1   > -1 0 1 2.0)
  TC(1 1 0 0, 1.0 > -1 0 1 2  )
  TC(1 1 0 0, 1.0 > -1 0 1 2.0)
  TC(0 0 0 1, "c" < "abcd")
  TC(1 1 0 0, "c" > "abcd")
  TC(0 0 0 1, `c < `a`b`c`d)
  TC(1 1 0 0, `c > `a`b`c`d)
  TC(6 ,f:|/0(0|+)\\; f 2 1 -4 2 -1 5)
  TC(5#45 , f:|/0(0|+)\\; a:!10; (f (!10); f[!10]; f a; f @ a; f .,a) )
  TC(2,."0+0\n1+1")
  TC_("4",".\"1+1\\n2+2\"")
  R 0;
}


Z I testsBook()
{
  //K Manual 2.0 compliance
  TC(1 0 1 0 0 2 0 1 2 1,A.I:1 2 3;A.F:2 5 7;B.F: 5 2 5 2 2 7 2 5 7 5; A.F ?/: B.F )
  //TC((2 1 2 1 1 3 1 2 3 2;5 2 5 2 2 7 2 5 7 5) ,A.I:1 2 3;A.F:2 5 7;B.F: 5 2 5 2 2 7 2 5 7 5; A[;A.F?/:B.F] )
  TC(10,+/1 2 3 4)
  TC(26, 16 +/ 1 2 3 4)
  TC(3.5, (1;"a";3.5;`xyz) 2)
  TC(25 20 5 ,x:10; (x+5;x:20;x-5))
  TC((98 54;2.5;3.5 -1; 54; 24)  ,  x:99 55; (x-1;3.5-1;3.5 -1;x[1]-1;(12+13)- 1) )
  TC(-3 -4 -5, - 3 4 5)
  TC((-5 -2;-3;8 0 -2), - (5 2; 3; -8 0 2))
  TC(5 9, 2 6 + 3)
  TC(5 -6, 2 + 3 -8)
  TC(5 -2, 2 6 + 3 -8)
  TC(((7 8;9 10 11);(13;15 16)), (2;3 4) + ((5 6;7 8 9);(10;11 12)))
  TC((2 7;-23), 2 4 -23 8 7 @ (0 4; 2))
  TC(1, @"a")
  TC( (1;(+;102)) , f:+; (@f;(f;102)))
  TC((1;;2), (1; _n ; 2))
  TC(4 3, ^ (1 2 3; "abc"; `x `y `z; 5.4 1.2 -3.56))
  TC(2 3 2, ^ ((1 2; `a `b; "AB"); ("CD"; 3 4; `c `d)))
  TC(2 3, ^ ((0 1 2; `a; "AB"); ("CD"; 3 4; `c `d)))
  TC(3, # 1 -2 3)
  TC(-2, 1 -2 3[1])
  TC(4, # 3 4 5.721 1.023e10)
  TC(5 , #"hello")
  //End of "Terminology" section, Begin Verbs A-F
  TC(9 14 19 6 5 4 3 5 7 0, d: 9 8 7 6 5 4 3 2 1 0;i: 2 7 1 8 2 8; y: 5 3 6 2 7 4;@[d;i;+;y])
  TC(((9;"a";"b";"c");(8;1.5;`xyz);(7;100;3.76;`efgh)),d:9 8 7; i:(0;(1;2 2)); y: ("abc";((1.5;`xyz);(100;(3.76;`efgh)))); @[d;i;,;y] )
  TC(9 60 70 6 5 4 3 30 40 0, d:9 8 7 6 5 4 3 2 1 0;i:2 7 1 8 2 8; y: 50 30 60 20 70 40; @[d;i;:;y])
  TC((5 2.14;("a";"b";"cxyz")), .[(5 2.14; "abc");1 2; ,; "xyz"])
  TC( ((1 2 3 400 600;4 5 6 7 500);(8 9;10;11 12);(13 14 100 300;15 16 17 18 200;19 20)),
       d:((1 2 3;4 5 6 7);(8 9;10; 11 12);(13 14;15 16 17 18; 19 20)); i:(2 0;0 1 0); y:(100 200 300; 400 500 600); .[d;i;,;y])
  TC((600 500;(8 9;10;11 12);(300;200;19 20)), d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20)); i: (2 0; 0 1 0); y:(100 200 300; 400 500 600);.[d;i;:;y])
  TC(((1 2 3;-4 -5 -6 -7);(8 9;10;11 12);(13 14;-15 -16 -17 -18;19 20))  , d:((1 2 3; 4 5 6 7);(8 9;10; 11 12);(13 14; 15 16 17 18;19 20)); i: (2 0; 0 1 0); y: (100 200 300; 400 500 600); .[d;i;-:])
  TC(2 3 4 5 6, .[2 3;();,;4 5 6])
  TC((2 4;3 5), .[2 3; ,_n;,;4 5])
  TC("c" , (5 2.14;"abc") . 1 2)
  TC(1,-2~4:0.0 0i)
  TC(0.0 0i,0.0 0I)
  TC(1, 0i = 0I)
  TC(0, 0i ~ 0I)
  TC(1, @1)
  TC(0, @2 3 )
  TC(1, @"Z" )
  TC(0, @"" )
  TC(1, @{x+y} )
  TC(0, @(+;-) )
  TC(1, @ `symbol )
  TC(1, @ .((`a;2);(`b;3)) )
  TC(1, @ _n)
  TC(4 , #3 1 4 2 )
  TC(3 , #(8 1 6;3 7;4 9 2) )
  TC(1 , #"A" )
  TC(1 , #,"A" )
  TC(5 , #"count" )
  TC("tares", 1 _ "stares")
  TC("star", -2 _ "stares")
  TC(7, 0 _ 7)
  TC("", 88 _ "")
  TC(!0 , 9 _ !6)
  TC((0 1 2;3 4 5), 0 3 _ 0 1 2 3 4 5)
  TC((0 1 2 3;4 5), 0 4 _ 0 1 2 3 4 5)
  TC(("seas";"hells"), 0 4 _ "seashells")
  TC(("try";" to";" cut";" into";" words"), a:"try to cut into words"; (0,(&a=" ")) _ a)
  TC((!0;1 2;3 4 5), 1 1 3 _ !6)
  TC((,3), ^ 1 2 3)
  TC(1 3, ^,1 2 3)
  TC(0 1 2 3 4, !5)
  TC(1, 3=3)
  TC(0, 3= -3)
  TC(0 1 1, "cat" = "rat")
  TC(0, `abc = `abcdefg)
  TC(0, 3.0=3.1)
  TC(0, 3.0 = 3.0001)
  TC(1, 3.0 = 3.0000000000000001)
  TC(2, 9 8 7 6 5 4 3 ? 7)
  TC(7, 9 8 7 6 5 4 3 ? 1)
  TC(2 , (8 16; "abcdef"; 4 9 2; `x`y`z`w; 4 9 2) ? 4 9 2)
  TC(2 6, words:("canoe";"tug";"raft";"rowboat";"ark";"liner"); (words?"raft";words?"submarine"))
  TC("a",*"abc")
  TC("abc", *("abc";"defg";"hijkl"))
  TC((,`pqr), *,,`pqr)
  TC(`pqr, *`pqr)
  TC(0,*!0)
  TC(0.0, *0#0.0)
  TC(" ",*0#"")
  TC(`, *0#`)
  TC(_n, *())
  //End of 'First', Begin 'Flip'
  TC((0 4 8;1 5 9;2 6 10;3 7 11) , +3 4#!12)
  TC(((0 1 2;4 5;10 11);(3;6 7 8 9;12)), a:((0 1 2;3);(4 5;6 7 8 9);(10 11;12)); +a )
  TC(((1;"C";`x);(2;"C";`y);(3;"C";`z)), +(1 2 3;"C";`x`y`z))
  TC(((1;"C";`x);(2;"C";`y);(3;"C";`z)), +(1 2 3;"CCC";`x`y`z))
  TC(`abc,+`abc)
  TC(67,+67)
  TC({x*y},+{x*y})
  TC(`a`b`c,+`a`b`c)
  TC(4, _ 4.6)
  TC(-5, _ -4.6)
  TC(0, 2=1.999)
  TC(1, 2=1.9999999999999999999)
  TC(0, 1=1.001)
  TC(1, 1=1.00000000000000000001)
  TC(1, _ 1.999)
  TC(2, _ 1.999999999999999999)
  TC((,"0";,"9") , $ 0 9)
  TC("123", $"123")
  TC((,"+"), $(+))
  TC("+:", $(+:))
  TC("{x}", ${x})
  TC("_ssr", $(_ssr))
  TC("+/", $(+/))
  TC("+/:", $(+/:))
  TC("_ssr/", $(_ssr/))
  TC("+*", $(+*))
  TC("**", 2$2.345)
  TC("   abcd",  7$`abcd)
  TC("   2.35", 7.2 $ 2.345)
  TC(" 714.00", 7.2 $ 714)
#ifdef WIN32
  TC("1.2e-034", $ 1.2e-34)
  TC("2.35e+000" , -9.2 $ 2.345)
  TC("7.14e+002" , -9.2 $ 714)
#else
  TC("1.2e-34", $ 1.2e-34)
  TC("2.35e+00 " , -9.2 $ 2.345)
  TC("7.14e+02 " , -9.2 $ 714)
#endif
  TC(27, 0$"27")
  TC(3.4, 0.0$"3.4")
  TC(27.0 , 0.0$"27")
  TC("ab", " "$"ab")
  TC(`abc , `$"abc")
  TC((23;(23.4;`abc)), (0;(0.0;`)) $ ("23";("23.4";"abc")))
  TC( 4#$ _log 2 , 4#$ (_exp) ? 2)
  TC( 4#$_sqrt 2, 4#$ {x^2} ? 2)
  TC( 2 0 3 1, > 3 1 4 2)
  TC( 4 3 2 1 , 3 1 4 2[2 0 3 1])
  TC(0 2 1, > (8 1 6;3 5 7; 3 9 2))
  TC("zoned", a:"dozen"; a[>a])
  TC(2 1 0, > `aaa `bb `c)
  //End of 'Grade Down', Begin 'Grade Up'
  TC(1 3 0 2, < 3 1 4 2)
  TC(1 2 3 4, 3 1 4 2[1 3 0 2])
  TC("adept",a:"taped"; a[<a])
  TC((1 2 0;(3 5 7;4 9 2;8 1 6)),ms:(8 1 6;3 5 7;4 9 2); (<ms;ms[<ms]) )
  TC((0 2 3;1 4 5), = 2 1 2 2 1 1 )
  TC((,0;1 2 4;,3;,5;,6),="weekend")
  TC((0 2 5;1 4;,3),=(9 2 3;4 5;9 2 3;6 7 8;4 5;9 2 3))
  TC("e","abcdefg"@4)
  TC("faded","abcdefg"@ 5 0 3 4 3)
  TC(("fa";("d";,"ed")),"abcdefg"@(5 0;(3;,4 3)))
  TC(((7 4 9 2;3 5);(3 5;7 4 9 2;8 1 6)), (8 1 6;3 5;7 4 9 2) @ ( 2 1; 1 2 0))
  TC((2 3 4;("abcdefg";2 3 4)), d:.((`a;2 3 4);(`b;"abcdefg")); (d @`a; d @ `b`a))
  TC(((8 9;10;11 12);11 12;11) , d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20) ); (d . 1; d . 1 2; d . 1 2 0) )
  TC(11 11, d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20) ); ((((d @ 1)@2)@0);(d @/1 2 0)) )
  TC(((13 14;15 16 17 18);(1 2 3;4 5 6 7)), d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20) ); d . (2 0;0 1)  )
  TC((1 2 3;8 9;13 14), d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20) ); d . (;0)  )
  TC(((2 1;5 4);(14 13;16 15;20 19)), d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20)); d . (0 2;;1 0) )
  TC(30,(1;.((`a; 2 3 4);(`b; 10 20 30 40))) . (1; `b; 2))
  TC(1 2 3, 1 2 3 . ())
  TC(10, 10 . ())
  TC(1 4 5 6 7, 1 , 4 5 6 7)
  TC(1 2 3 4, 1 2 3 , 4)
  TC(1 2 3 4 5 6 7, 1 2 3 , 4 5 6 7)
  TC((1;2;3;8 1 6;3 5 7;4 9 2), 1 2 3, (8 1 6;3 5 7;4 9 2))
  TC(0 0 0 1, 1 < -1 0 1 2)
  TC(1, "a" < "z")
  TC(0 1, "aA" < "Z")
  TC(0 1, `inch`mile < `foot`yard)
  TC(1,1 < 1.000000000001)
  TC(0,1 < 1.0000000000000000001)
  TC(1,0.999999999999 < 1)
  TC(0,0.999999999999999999 < 1)
  TC(x:.((`a;4 4);(`b;"aa"));x, .(. x))
  TC(1, 2 3 ~ 2 3)
  TC(0, () ~ !0)
  TC(0, "a" ~ ,"a")
  TC(8, 3|8)
  TC(3, 3| -8)
  TC(987.65, 123.45 | 987.65)
  TC(123.45, 123.45 | -987.65)
  TC(0 1 1 1, 0 0 1 1 | 0 1 0 1)
  TC(3, 3 & 8)
  TC(-8, 3 & -8)
  TC(123.45, 123.45 & 987.65)
  TC(-987.65, 123.45 & -987.65)
  TC(0 0 0 1, 0 0 1 1 & 0 1 0 1)
  TC(1 1 0 0, 1 > -1 0 1 2)
  TC(0, "a" > "z")
  TC(1 0, "aA" > "Z")
  TC(1 0, `inch`mile > `foot`yard)
  TC(1, 1.000000000001 > 1)
  TC(0, 1.0000000000000000001 > 1)
  TC(1,1 > 0.999999999999)
  TC(0,1 > 0.999999999999999999)
  TC(0 1,~ 1 0 )
  TC(0 1 0, ~ 4.6 0 -4.6)
  TC( ~`c , `c.) // Attribute in Not/Attribute
  //End of 'Not/Attribute', begin 'Plus'
  TC(8.0, 2^3)
  TC(-8.0, -2^3)
  TC(1.0, 0^0)
  TC(4.0,-2.0^2)
  TC(3#$1.414214,3#$ 2.0^0.5)
  TC(0i,10^1000)
  TC(9 6 8 7, ? 9 6 8 6 9 7 8 9 6)
  TC("strange",?"strange")
  TC("racon",?"raccoon")
  TC((9 2 3;4 5;6 7 8), ? (9 2 3;4 5;9 2 3;6 7 8;4 5;9 2 3))
  TC(2.0 , %% 2) //Kind of cheating here. C parser complains on single %
  TC(1.0, %%1)
  TC(0.0, %%0)
  TC(0i, %0)
  TC(1, 0i>3.13)  // test for issue #230
  TC(0N, 0%0)
  TC(2 4 1 3, |3 1 4 2)
  TC(m:(8 1 6;3 5 7;4 9 2); |m , (4 9 2;3 5 7;8 1 6))
  TC(`three, *|`one`two`three)
  TC("a",|"a")
  TC(!0, |!0)
  TC((,3 1 4 2), |,3 1 4 2)
  TC(2,5 ! 3)
  //TC(0.0, 2.4 ! 0.4) //yields 0.4 in K4
  TC(0.0,2.0 ! 1.0)
  TC(2.0,5.0 ! 3)
  TC(("  0";"0.1") , 3 $  1.8 -2.7 ! 0.2)
  TC(-1,5 ! -3)
  TC(-1.0, 5.0 ! -3.0)
  TC(-3 0 -1, -3 4 -17 ! -4)
  TC(-3 0 -1.0, -3.0 4 -17 ! -4)
  TC("fghabcde", 5 ! "abcdefgh")
  TC("fghabcde", 21 ! "abcdefgh")
  TC("defghabc", -5 ! "abcdefgh")
  TC("defghabc", -21 ! "abcdefgh")
  TC(!0, ^ 3.14)
  TC(4 3 2, r:(("ab";"cd";"ef");("gh";"ij";"kl");("mn";"op";"qr");("st";"uv";"wx"));^r) //see refactor below
  TC(4 3, s:(("aby";"cd";"ef");("gh";"i";"kl1");("mn";"opz";"qr");("st";"uv";"w"));^s)
  TC((,4), t:(("ab";"cd";"ef");("gh";"ij");("kl";"mn";"op";"qr");("st";"uv";"wx"));^t)
  TC(4 5 6 , 3 # 4 5 6 7 8 9)
  TC(7 8 9, -3 # 4 5 6 7 8 9)
  TC(4 5 6 7 8 9 4 5, 8 # 4 5 6 7 8 9)
  TC(9 4 5 6 7 8 9 4 5 6 7 8 9, -13 # 4 5 6 7 8 9)
  TC(1, r:(("ab";"cd";"ef");("gh";"ij";"kl");("mn";"op";"qr");("st";"uv";"wx")); r ~ 4 3 2 # "abcdefghijklmnopqrstuvwxyz")
  TC(2 3 4 0, ^ 2 3 4 0 7 8 # "abc")
  TC(("ab";"cd"), 2 -1 # "abcd" )
  TC(("abcd";"efgh"), 2 -1 # "abcdefgh")
  TC(2 2,^ 2 -1 # "abcd" )
  TC(2 4,^ 2 -1 # "abcdefgh")
  TC((,"abc";,"def"), 2 -1 3 # "abcdef")
  TC((("abc";"def");("ghi";"jkl")), 2 -1 3 # "abcdefghijkl")
  TC(2 1 3, ^ 2 -1 3 # "abcdef")
  TC(2 2 3, ^ 2 -1 3 # "abcdefghijkl")
  TC_("(1;\"domain\")", "@[.:;\"2 -1 -1#1 2\";:]")
  TC_("(1;\"domain\")", "@[.:;\"2 -2 3#1 2\";:]")
  TC_("(1;\"domain\")", "@[.:;\"2 0N#1\";:]")
  TC_("(1;\"domain\")", "@[.:;\"0N#1\";:]")
  TC_("(1;\"domain\")", "@[.:;\"0 0 -2#1\";:]")
  TC_("(1;\"length\")", "@[.:;\"2 -1#1 2 3\";:]")
  TC_("(1;\"length\")", "@[.:;\"0 -1#1\";:]")
  TC_("(1;\"length\")", "@[.:;\"50000000 50000000 -1#1\";:]")
  TC_("(1;\"limit\")", "@[.:;\"50000000 50000000 50000000#1\";:]")
  TC_("(1;\"limit\")", "@[.:;\"(129#1)#1\";:]")
  TC(2 0,^2 -1#!0)
  TC_(",0","^0 50000000 50000000 50000000#1")
  TC(1 1,^ -1 1# .((`a;1);(`b;2)))
  TC(14, ."2+3*4")
  TC(2 4 7, & 0 0 1 0 1 0 0 1)
  TC( 0 0 0 2 2 2 2, & 3 0 4)
  TC(0 0 0, &3)
  //End 'Where'. End Verbs.
  //Begin Adverbs. Begin 'Each'
  TC_("(!6;!4;!5)","!:' 6 4 5")
  TC_("6 4 5"," #:'!:'6 4 5")
  TC_("(1 0;2 1 0)", "|:'!:'2 3")
  TC_("15 6 10", "+/' !:'6 4 5")
  TC_("\"ab\"", "\"a\" ,' \"b\"")
  TC_("1", "(\"a\",'\"b\") ~ \"a\" , \"b\"")
  TC_("(\"ab\";\"ac\";\"ad\")"," \"a\" ,' \"bcd\"")
  TC_("(\"ad\";\"bd\";\"cd\")"," \"abc\" ,' \"d\"")
  TC_("(\"ad\";\"be\";\"cf\")"," \"abc\" ,' \"def\"")
  TC_("1", "((,\"a\") ,' (,\"b\")) ~ ,\"ab\"")
  //Begin 'Each Left'
  TC((2 5 6 7;3 5 6 7;4 5 6 7), 2 3 4 ,\\: 5 6 7)
  TC_("3 5 5 11 11", "-': 1 4 9 14 25 36")
  TC((2 3 4 5;2 3 4 6;2 3 4 7) , 2 3 4 ,/:  5 6 7)
  TC(3, 1 7 2 4 6 10 3 ? 4)
  TC(7, 1 7 2 4 6 10 3 ? 4 3)
  TC(3 6, 1 7 2 4 6 10 3 ?/: 4 3)
  TC(16,10+/1 2 3)
  TC(6,+/1 2 3)
  TC(1, +/1)
  TC(1, +/,1)
  TC(9, |/1 4 -6 9 1 3)
  TC(-6 , &/ 1 4 -6 9 1 3)
  TC_("(\"a\";1;2;`bc;\"x\";\"y\";\"z\";2.35)",",//(\"a\";(1 2;`bc;(\"xyz\";2.35)))") //TC_ for raze ",//" (not comment)
  TC_("25.0", "|/,//(1;(2.3 25.0;(6 7 -9;10)))" )
  TC_("-9.0", "&/,//(1;(2.3 25;(6 7 -9;10)))" )
  TC(1 4 9 16, +\\ 1 3 5 7)
  TC_("\"aeh\"", "m:3 3#\"abcdefghi\"; f:m@\'; f 0 1 1")
  TC_("(\"aeh\";\"aei\")", "m:3 3#\"abcdefghi\"; f:m@\'; f\'(0 1 1;0 1 2)")
  //End Adverbs
  //Amend, Index, Apply & Assign
  TC(6 7 8, a:1 2 3;a+:5; a)
  TC((0 2 4;1 3 5) , b: 3 2 # ! 6; r: b +:; b ) //manual has error
  TC(((101 2 103;103 4 105);(103 105;101 103))  , a:(1 2 3;3 4 5); r: a[1 0;0 2] +: 100; (a;r) )
  TC((10 11 12 13;(`ab;"cde");-8 -9 -10 -11), a:3 4#!12; a[1]:(`ab;"cde"); a[0]+:10;a[2] -:;a  )
  TC((101 2 103 4;101 103 ) ,a:1+!4;r: a[0 2] +: 100; (a;r) )
  TC( (.,(`a;(`b;"c"))) , d:.,(`a;1 2 3); d[`a]: (`b;"c"); d)
  TC_(".((`a;1;)\n  (`b;1;)\n  (`c;1;))","a[`a`b`c]:1;a")
  TC(10 20 30, a:3 3#!9; a[;1]:10 20 30)
  TC(10 20 30, a:3 3#!9; a[1;]:10 20 30)
  TC(3 4, d:.((`a;1);(`b;2)); d[!d]:3 4)
  TC(3 4, d:.((`a;1);(`b;2)); .[`d;_n;:;3 4]; d[!d])
  TC(3 4, d:.((`a;1);(`b;2)); @[`d;_n;:;3 4]; d[!d])
  TC(3 4, d:.((`a;1);(`b;2)); d[]:3 4; d[!d])

  //System Functions
  TC(2#1.0, _abs - _cos 0 0)

  //Names
  TC( a.b_c.d:1;a.b_c.d, 1)

  TC_("#:'(1;,1;1 2;1 2 3)","1 1 2 3")
  TC_("skip", "#'(1;1 2)"  "(#[1;];#[1 2;])")  //This is true, and will pass, but set to skip until projections are actually compared correctly
  TC_("a:(#'3 4 6)[0]; a 9", "9 9 9")
  TC_(".'\"98\"", ".'\"98\"") // .'"98" was causing crash bug. now projects

  TC(1, 4 _in 1 7 2 4 6 3)
  TC(0, 4 3 _in 1 7 2 4 6 3)
  TC(1 1, 4 3 _in\\: 1 7 2 4 6 3)
  TC(skip,("abcdefg";"bdf"), dir:.((`a;2 3 4);(`b;"abcdefg")); (`dir . `b; `dir . (`b;1 3 5)) )  //dename without path creation
  TC(skip,(1 2 3;"2+3";`button), c:.((`a;1 2 3);(`b;"2+3";.,(`c;`button))); (c.a;c.b;c.b..c))

  TC(skip, 1 2, d:_n;d. 1 2) // d . or d.  ?
  TC(skip, _n, ."r:2+3*4")
  //TC_("\"..\"" , "a:\"The quick. Brown fox.\"; b: & {(x=\" \") & y=\".\"}': a; a[b]")
  TC(3, {x-2} 5)
  TC(9.0, {x^2} @ 3)
  TC(skip, 15, f:{a:10; :x+a; a:20}; f[5])
  TC( 12 23, a:2 3;b:10 20; {a+b} . ,_n)
  TC(skip, "{[x;y] x+y}", ${[x;y] x+y})
  TC(6, {x+y+z}[1;2;3])
  TC(6, g:{x+y+z}[1;;3]; g[2])
  TC(6, h:{x+y+z}[1]; h[2;3])
  TC(6, e:{x+y+z}[;2]; e[1;3])
  TC(skip, (,5; 12 6 3) , f:{:[x ! 2; x; _ x %% 2]} ; (f\\ 5; f\\ 12) )
  TC(skip, 640640 320320 160160 80080, b:{x>100000}; b f\\ 640640)
  TC(skip, 2, {}$"1+1")
  TC(("canoe";`dinghy;"kayak";66545;{x+y}) , ("canoe";`dinghy),("kayak";66545;{x+y})   )
  TC(skip, 1++, 1+a:+)  //Should seven_types merge sub-seven_types ?
  TC(skip, +\\(!2;!3))  //error (adverbs check intermediate values)
  TC((1;"index"), @[.:;"1+/() 1 2 3";:]) 

  TC(640640, f:{:[x!2;x;_ x*0.5]}; (640640<) f/640640)
  TC(320320, f:{:[x!2;x;_ x*0.5]}; (640639<) f/640640)
  TC(5005,   f:{:[x!2;x;_ x*0.5]}; (10000<) f/640640)
  TC(5005,   f:{:[x!2;x;_ x*0.5]}; {x>10000} f/640640)

  TC((,640640), f:{:[x!2;x;_ x*0.5]}; (640640<) f\\640640)
  TC(640640 320320, f:{:[x!2;x;_ x*0.5]}; (640639<) f\\640640)
  TC(640640 320320 160160 80080 40040 20020 10010 5005,f:{:[x!2;x;_ x*0.5]}; (10000<) f\\640640)
  TC(640640 320320 160160 80080 40040 20020 10010 5005,f:{:[x!2;x;_ x*0.5]}; {x>10000} f\\640640)

  TC(1, a:`a`b`c!3 3#!9;b:.((`a;0 1 2);(`b;3 4 5);(`c;6 7 8));a~b ) // pahihu
  TC(1, a:`a`b`c!1 2 3;b:.((`a;1);(`b;2);(`c;3));a~b ) // bang mkdict
  TC(1, a:`a!1;b:.,(`a;1);a~b )
  TC(1, a:1 2!3 4;b:.((`"1";3);(`"2";4));a~b )
  TC(1, a:1.1 2.2!3 4;b:.((`"1.1";3);(`"2.2";4));a~b )
  TC(1, a:"ab"!3 4;b:.((`a;3);(`b;4));a~b )
  TC(1, a:(`a`b`c;(1 2;10 20;100 200);(;;));b:+`a`b`c!(1 2;10 20;100 200);a~b )

  TC_(",\"a\"", "$\"a\"") // pahihu memory leaks
  TC_("`a", "`$\"a\"")
  TC_(",\"a\"", "\"\"$\"a\"")

  TC(0 1, a:("roam";"rome");a _rematch "r.me") // pahihu _rematch
  TC(1 1, a:("roam";"rome");a _rematch "ro.*")
  TC(1 0, a:("roam";"rome");a _rematch "ro[ab].")
  TC(0 1, a:("roam";"rome");a _rematch "ro[^ab].")
  TC(1, "a[c"_rematch"a[[]c")
  TC(1 0, (`$("ab*c";"abcc"))_rematch"ab[*]c")
  TC(1 0, (`$("ab?c";"abcc"))_rematch"ab[?]c")
  TC(1 0, (`$("ab^c";"abcc"))_rematch"ab[*^]c")

  TC(0 1, a:("roam";"rome");a _like "r?me") // pahihu _like
  TC(1 1, a:("roam";"rome");a _like "ro*")
  TC(1 0, a:("roam";"rome");a _like "ro[ab]?")
  TC(0 1, a:("roam";"rome");a _like "ro[^ab]?")
  TC(1, "a[c"_like"a[[]c")
  TC(1 0, (`$("ab*c";"abcc"))_like"ab[*]c")
  TC(1 0, (`$("ab?c";"abcc"))_like"ab[?]c")
  TC(1 0, (`$("ab^c";"abcc"))_like"ab[*^]c")

  TC(1, s:`$"a"; s~`a) // pahihu trim on symbol cast
  TC(1, s:`$" a"; s~`a)
  TC(1, s:`$"a "; s~`a)
  TC(1, s:`$" a "; s~`a)
  TC(1, s:`$" "; s~`)
  TC(1, s:`$"  "; s~`)
  TC(1, s:`$""; s~`)

  TC_("1", "1=&/#:'$10?`\"1\"") // pahihu random sym gen
  TC_("1", "2=&/#:'$10?`\"2\"")
  TC_("1", "3=&/#:'$10?`\"3\"")
  TC_("1", "4=&/#:'$10?`\"4\"")
  TC_("1", "5=&/#:'$10?`\"5\"")
  TC_("1", "6=&/#:'$10?`\"6\"")
  TC_("1", "7=&/#:'$10?`\"7\"")
  TC_("1", "8=&/#:'$10?`\"8\"")

  TC(3 2 1 0, <`d`cc`bbb`aaaa) // pahihu scn() fix

  TC(5 7, f:{:[x>0;x+1;0-x]};(f 4;f -7))
  TC(11 22 33, f:{:[x<0;11;x=0;22;33]};(f -1;f 0;f 1))
  TC(4, f:{:[x;x+3;1 2+1 2 3]};f 1)
  TC(_n, f:{:[x;7]};f 0)
  TC(9 18, f:{a:x+1;b:a*2;a+b};(f 2;f 5))
  TC(6 12, f:{a:b:x+1;a+b};(f 2;f 5))
  TC(4 7, f:{x:x+2;x};(f 2;f 5))
  TC(5 8, f:{a:x+1;a+:2;a};(f 2;f 5))
  TC(1 4, f:{a:x+1;a-:2;a};(f 2;f 5))
  TC(9 8, f:{:[x>0;a:9;a:8];a};(f 1;f -1))
  TC(3, f:{;a:x+1;;a};f 2)
  TC(_n, f:{a:x+1;};f 2)
  TC((0;_n), f:{a:x+1 2 3;a};@[f;1 2;:])
  TC((0;1 2), f:{a:x;a+:1 2 3;a};@[f;1 2;:])
  TC((1;"length"), f:{a:x+1;a+1 2 3};@[f;1 2;:])
  TC(4 8 12, f:{x-y*z}; (f[10;2;3];f[20;3;4];f[32;4;5]))
  TC(9 12 15, f:{(x+2)*3};f 1 2 3)
  TC(3.5 4.5, f:{x+0.5};f 3 4)
  TC(4 8, f:{x-y*z};f[10;2;3];g:f[20;;];(f[10;2;3];g[3;4]))
  TC((1;"length"), f:{x+y};f[1;2];@[{f[x;y]}[1 2;];1 2 3;:])
  TC(3, f:{x+y};f[1;2];f[1;2])
  TC(5 3, m:{x,y}[5]; m[3]) // pahihu shallow cpy
  TC(5 3, m:{x,y}[5]; {m[x]}[3])
  TC(5 3, m:{x,y}[5]; {{m[x]}[3]}[])
  // TC(5 3, {m:{x,y}; m[5;3]}[]) weird segfault

  TC(1, d:`a`b!1 2; e:.:.:d; d~e)
  TC_("(\"ab\";\"ba\")", "p:{[n]:[1=#n;,n;{x,\',/p[n _dv x]}\'n]}; ,/p[\"ab\"]") // pahihu issue #377: first use of cached _dv/_dvl inside a closure
  if(!tp(localCacheOnly(dv_KVAR) && localCacheOnly(dvl_KVAR)))
    O("\nFailed: scripted built-in cache captured caller locals\n");
  TC_("(\"cd\";\"dc\")", "p:{[n]:[1=#n;,n;{x,',/p[n _dv x]}'n]}; ,/p[\"cd\"]") // warm cache, different caller data
  TC_("(\"ab\";\"ba\")", "p:{[n]:[1=#n;,n;{x,\',/p[n _dv x]}\'n]}; ,/p\"ab\"") // pahihu variations of issue #377: NO leaks
  TC_("(,\"ab\";,\"ba\")", "p:{[n]:[1=#n;,n;{x,\',/p[n _dv x]}\'n]}; p[\"ab\"]") // pahihu variations of issue #377: NO leaks
  TC_("(\"ab\";\"ba\")", "p:{[n]:[1=#n;,n;{x,\',/p[n _dv x]}\'n]}; ,/p@\"ab\"") // pahihu variations of issue #377: NO leaks

  TC((1;"type") , @[.:;"_sin _sin (;)";:])
  TC((1;"type") , @[.:;"_sin _sin (0;)";:])

  TC((1;"domain") , @[.:;".`\"1\"";:])
  TC((1;"domain") , @[.:;".`\" \"";:])
  TC((1;"domain") , @[.:;".`\"Ŕ̡̢͘͝x̀2́̀H̨̀͘l͘͞͞͠v̶̡͘͡k̷̡͞͝ ̛(̨͏͏͞Q̧͏y̵̴͘͠͡,̶̴̴̕͞\"";:])

  TC(_n,.`"f")
  TC(_n,.`".f")
  TC(_n,.`".k.xyz")
  TC(_n,.`".k.xyz.")
  TC(_n,.`".k.xyz.b")
  TC(_n,.`".k.xyz..b")

  TC(_ssr[1], _ssr 1)
  TC(_ssr[1;2], (_ssr 1) 2)
  TC(_ssr[()], _ssr ())
  TC(_ssr[("this";"is";,"at")], _ssr ("this";"is";,"at"))
  TC(_ssr[("this";"is";,"at")], _ssr ("this";"is";"at"))
  TC("that", _ssr["this";"is";,"at"])
  TC("that", _ssr["this";"is";"at"])
  TC("asdf", _ssr["gsdf";"g";,"a"])
  TC("asdf", _ssr["gsdf";"g";"a"])
  TC("ebcde", _ssr["abcda";"a";"e"])   //issue #302

  //Regressions
  TC(2, _2.5)

  //Early Return
  TC(:, :)
  TC(1, :1)
  TC(1, :1;2;3)
  TC(2, 1;:2;3)
  TC(1 2 3, (1;2;3))
  TC(2, 0 5 9[:2])
  TC(10, 0 5 9[:10])
  TC(20, 0 5 9[:10;:20])
  TC(20, 0 5 9[(:10;:20)])
  TC(40, 0 5 9[(:10;:20);(:30;:40)])
  TC(3, (;1;:2;:3))
  TC(3, :[(:1;:2;:3);:4])
  TC(4 5 6 7, :4,5,6,7)
  TC(4, (:1\n:2\n:3\n:4))
  TC(1, {:1\n:2\n:[:4;:5]\n:6}0)
  TC(4, {:[:4;:5]}0)
  TC(5, while[:5;:6])
  TC(6, while[5;:6])
  TC(6, do[5;:6])
  TC(5, do[:5;:6])
  TC(6, if[5;:6;:7;:8])
  TC(6, if[5;(:3;:2;:6);:7;:8])
  TC(4, while[1;if[5;do[6;:4]]])
  TC({:1}, :[5;{:1}])
  TC(5, :[5;:[6;5;{1+4;(:1;:2;:3)}0]])
  TC(3, {1+{1;:2;1+x}0}0)
  TC(0, {1+{1;:2;1+x}0;7;0}0)
  TC(7, {1+{1;:2;1+x}0;:7;0}0)
  TC(32.0, {1;:4*2^3;1}0)
  TC(2, a:1;b:2;c:3;a;:b;c)
  TC(2, {[d]d:4;e:5;f:6;a:1;b:2;c:3;a;:b;c}0)
  TC(4, {[d]d:4;e:5;f:6;a:1;b:2;c:3;a;:d;c}0)
  TC(2, {x;4;e:5;f:6;a:1;b:2;c:3;a;:b;c}0)
  TC(4, {x:4;e:5;f:6;a:1;b:2;c:3;a;:x;c}0)
  TC(4, f:{x:4;e:5;f:6;a:1;b:2;c:3;a;:x;c};f 0;f 0)
  TC(2, f:{x;4;e;5;f:t;a:1;b:2;c:3;a;:b;c};f 0;f 0)
  TC(5, {b::4; b:5; b}0)   // verify that global assign not interpreted as early return
  TC(5, {b:4; b::5; b}0)
  TC(2, a:1; :b:2; c:3)

  //lower
  TC("alpha", _"ALPHA")
  TC("alpha", _"alpha")
  TC(`ibm,  _`IBM)
  TC(`ibm,  _`ibm)
  TC_("(,\"alpha\";,\"beta\")", "_(,\"ALPHA\";,\"BETA\")")
  TC(`ibm`msft`csco, _`IBM`MSFT`CSCO)

  //overMonad
  TC("abcd" ,("abcd";"efgh")/0)
  TC("efgh" ,("abcd";"efgh")/1)
  TC("b" ,("abcd";"efgh")/0 1)
  TC("g" ,("abcd";"efgh")/1 2)
  TC(0, (%[;2])/9999)
  TC(0.0, (%[;2.0])/9999.0)
  TC("AAA", {:[3=#x;x;(1+#x)#x]}/"A")    //issue #303
  TC(-:/1, -1)                           //issue #380
  TC(f:{(x+1)!3}; f/2, 1)                //issue #380

  //stack counter
  TC(skip, 500, {:[x>0;1+_f[x-1];0]}500)                    // works but is slow
  TC(skip, stack error, {:[x>0;1+_f[x-1];0]}500)            // fails with stack error
  TC(skip, 500, rcr:{:[x>0;1+_f[x-1];0]}; rcr 1000)         // works but is slow 
  TC(skip, stack error, rcr:{:[x>0;1+_f[x-1];0]}; rcr 1001) // fails with stack error
  TC(skip, stack error, . t : ". t")                        // fails with stack error

  TC((1;"syntax") , @[.:;"0-8^-4&1/::=-";:]) //if we ever handle this, then won't be error

  TC((0 0;0 1;1 0;1 1) ,!2 2)
  TC(a:2 1 3; a _vs/:!*/a, !2 1 3)
  TC(a:2 1 3; a _vsx/:!*/a, !2 1 3)
  TC(3 2, 1 2 3 4 (2 1))
  TC(2 1, x:!10; x 2 1)
  TC(3 2, y:2 1; 1 2 3 4 y)

  R 0;
}


//K x; K zero=Ki(0); K a=Ki(9);
//K b = enumerate(a); K c = times(b,b); K d = plus(b,c); K e = times(enlist(promote(a)), promote(a));
//K f=newK(0,2); kK(f)[0]=b; kK(f)[1]=e; K empty=newK(0,0);
//K g=newK(0,4); kK(g)[0]=f; kK(g)[1]=empty; kK(g)[2]=f; kK(g)[3]=enumerate(zero);
//K h=enlist(enlist(enlist(enumerate(Ki(5)))));
//K i=plus(Ki(2),enumerate(Ki(3))); K j=take_reshape(reverse(plus(Ki(3),enumerate(Ki(3)))),enumerate(Ki(10)));
//K k=join(join(Ki(2),Kf(3.0)),Kc('c')); K l=take_reshape(Ki(3),Kc('d'));

//TODO: add a test to make sure wordfuncs (,/:) and (,\:) work and have valence 2
 /*
 show(enumerate(Ki(10)));
 show(format_dyadic(Ki( 10),Kf(123.45678)));
 show(format_dyadic(Ki(-10),Kf(123.45678)));
 show(format_dyadic(Ki(3),Kf(123.45678)));
 printf("%.*f\n",9, 123.123456789012345 );
 */
 /*
 show(Kf(1.2));
 show(format(Kc('c')));
 show(format(Kf(1.123456789)));
 show(format(Ks(sp("what"))));
 show(count(format(Ks(sp("ok")))));
 show(count(format(Ks(sp("o")))));
 show(count(format(Ks(sp("")))));
 */

 /*
 K z=newK(0,3);
 DO(z->n, kK(z)[i]=enumerate(Ki(10)))
 K e2=plus(Ki(1),enumerate(Ki(2)));
 K je=join(enlist(join(enlist(e2),enlist(e2))),enlist(e2));
 show(je);
 show(dot(z,je));
 */

  /*
  //Dictionaries
  K dict=newK(0,2);
  kK(dict)[0]=newK(0,2);
  kK(dict)[1]=newK(0,2);
  x=kK(dict)[0];
  kK(x)[0]=Ks(sp("a"));
  kK(x)[1]=Ki(9);
  x=kK(dict)[1];
  kK(x)[0]=Ks(sp("b"));
  kK(x)[1]=Kf(4.5);
  //show(dict);
  K gd=dot_monadic(dict);
  //show(gd); P("%d\n", isKey(gd,sp("a"))); P("%d\n", isKey(gd,sp("b"))); P("%d\n", isKey(gd,sp("c")));

  K d2=newK(0,2);
  kK(d2)[0]=cl0ne(kK(dict)[0]);
  K b2=newK(0,3);
  kK(b2)[0]=Ks(sp("f"));
  kK(b2)[1]=Kc('r');;
  kK(b2)[2]=dot_monadic(dict);
  kK(d2)[1]=b2;

  K d3=newK(0,2);
  kK(d3)[0]=join(Ks(sp("a")),Ks(sp("b")));
  kK(d3)[1]=join(Ks(sp("c")),Ks(sp("d")));

  //show(d2);
  //show(dot_monadic(d2));
  //show(dot_monadic(dot_monadic(d2)));
  //show(dot_monadic(drop_cut(Ki(-1),d2)));
  show(dot_monadic(d3));//Also a valid dictionary
  show(at_verb(dot_monadic(dict), Ks(sp("a"))));
  show(at_verb(dot_monadic(d2), Ks(sp("f"))));
  show(at_verb(dot_monadic(d2), Kn()));

  show(dot_monadic(d2));
  show(dot(dot_monadic(d2),Kn()));
  */

  //DO(10,dd(rp2(i)))
  //printf("%d\n", rp2(-1)); printf("%d\n", rp2(0)); printf("%d\n", rp2(1)); printf("%d\n", rp2(2)); printf("%d\n", rp2(3)); printf("%d\n", rp2(4));
  //printf("%d\n", rp2(5)); printf("%d\n", rp2(6)); printf("%d\n", rp2(7)); printf("%lld\n", rp2(8));
  //printf("%lld\n", rp2(8000000000)); printf("%lld\n", rp2(5223372036854775805));
  /*
  //Not/Attribute
  K ps = Ks(sp("ok"));
  K pt = Ks(sp("duh"));
  K pu = join(join(ps,pt),pt);
  show(pu);
  K pv=not_attribute(pu);
  show(pv);
  P("%d %d\n", kS(pv)[1], kS(pv)[2]);
  K pw=not_attribute(plus(Kf(-1.0),enumerate(Ki(10))));
  show(not_attribute(pw));
  show(not_attribute(join(pu,pw)));
  show(not_attribute(not_attribute(pw)));
  */

  //show(range(l));
  //show(range(b));
  //show(range(g));

  /*
  K fc=newK(-3,-1);
  C* fcs="weekender";
  fc->n=strlen(fcs);//don't do this
  ke(fc)=fcs;//or this
  show(fc);
  show(group(fc));
  //run grade_up on this to test low/high chars: "abcdefghi\001\002\xff\xfe";
  K ic=newK(-1,6);
  kI(ic)[0]=2; kI(ic)[1]=1; kI(ic)[2]=2; kI(ic)[3]=2; kI(ic)[4]=1; kI(ic)[5]=1;
  show(ic);
  show(group(ic));
  K gsc=enlist(Kc('c')); show(sc); show(group(sc));
  */

  /*
  //Grades
  I di=10,dj=5;
  K ds=(plus(Ki(5),enumerate(Ki(di))));
  ds = join(ds,reverse(ds));
  show(ds);
  show(distributionGrade(ds,0,0,di+dj));
  show(mergeGrade(ds,0));
  show(mergeGrade(ds,1));
  show(grade_up(ds));
  show(grade_down(ds));
  //Character Vector Grade
  K cc=join(Kc('c'),Kc('d'));
  cc = take_reshape(Ki(20),cc);
  show(cc);
  show(charGrade(cc,1));
  show(distributionGrade(newK(-1,0),0,0,0));//Empties
  show(mergeGrade(newK(0,0),0));
  show(charGrade(newK(-3,0),0));
  */


  //show(Ks(sp("gg"))); show(Ks(sp("xx"))); show(Ks(sp("aa"))); show(Ks(sp("bb")));
  /*
  S z; z=""; P("%s - %s\n", z, sp(z));
  #include <time.h>
  time_t seconds;
  time(&seconds);
  srand((unsigned int) seconds);
  char ok[255];
  I y;
  for(y=0;y<999888;y++)
  {
    I x;
    sprintf(ok,"%d\0", (x=rand()) % 100);
    if(0 == (y % 100000))P("%d\n",y);
    sp(ok);
    if(strcmp(ok,sp(ok))){P("VERY BAD!\n");break;}
  }
  pt(SYMBOLS);
  */

 /*
  show(minus(d,c)); show(divide(d,c)); show(divide(zero,a)); show(divide(a,zero));
  show(atom(zero)); show(atom(enlist(zero)));
  show(join(b,divide(d,c))); show(join(a,b));
  show(enlist(enumerate(Ki(1))));
  show(negate(a));show(negate(zero));show(reverse(negate(g)));
  show(where(zero)); show(where(a)); show(reverse(where(b))); show(where(d));
  show(reciprocal(negate(b)));
  show(drop_cut(Ki(9),enumerate(Ki(15)))); show(drop_cut(Ki(-9),enumerate(Ki(15)))); show(drop_cut(Ki(2),enumerate(Ki(15))));
  show(drop_cut(Ki(-2),enumerate(Ki(15)))); show(drop_cut(Ki(15),enumerate(Ki(15)))); show(drop_cut(Ki(15),enumerate(Ki(0))));
  show(drop_cut(join(Ki(2),join(Ki(2),Ki(8))),enumerate(Ki(10))));
  show(drop_cut(join(Ki(2),join(Ki(10),Ki(12))),join(enumerate(Ki(10)),Kf(3.4) )));//Error. 12>b->n
  show(rotate_mod(enumerate(Ki(0)),Kf(0)));
  show(rotate_mod(enumerate(Ki(5)),Ki(0)));
  show(rotate_mod(enumerate(Ki(5)),Ki(3)));
  show(rotate_mod(negate(enumerate(Ki(5))),Ki(3)));
  show(rotate_mod(enumerate(Ki(5)),Kf(0.0)));
  show(rotate_mod(enumerate(Ki(5)),Kf(1.333)));
  show(rotate_mod(negate(enumerate(Ki(5))),Kf(2.5)));
  show(equal(Ki(3),enumerate(Ki(10)))); show(equal(enumerate(Ki(9)),Kf(4.000000000000000000001)));
  show(equal(enumerate(Ki(10)),enumerate(Ki(10)))); show(equal(Kc('a'),Kc('s'))); show(equal(Kc('s'),Kc('s')));
  show(floor_verb(enlist(join(Kf(1.99999999),Kf(-1.000000000000000001)))));
  show(shape(enumerate(Ki(3)))); show(shape(enlist(enumerate(Ki(3)))));
  show(shape(join(join(h,h),h)));
  show(shape(join(join(h,h),enlist(enlist(b)))));
  show(take_reshape(Ki(0),Kf(9)));
  show(take_reshape(Ki(10),Kf(9)));
  show(take_reshape(Ki(0),newK(0,0)));
  show(take_reshape(Ki(5),newK(-3,0)));
  show(take_reshape(Ki(-4),enumerate(Ki(15))));
  show(take_reshape(Ki(-4),first(enumerate(Ki(15)))));
  show(take_reshape(enlist(Ki(0)),enumerate(Ki(10))));
  show(take_reshape(enumerate(Ki(0)),enumerate(Ki(10))));
  show(take_reshape(join(i,Ki(0)),Kc('c')));
  show(take_reshape(join(i,Ki(0)),Ki(0)));
  show(take_reshape(join(i,Ki(0)),Kn()));
  show(take_reshape(i,Kn()));
  show(join(Kn(),Kn()));
  show(join(take_reshape(Ki(2),Kn()),join(Kn(),Kn())));
  show(plus(j,j)); show(times(j,Ki(3)));
  show(max_or(j,Kf(3.1))); show(min_and(j,Ki(1)));
  show(shape(h));
  show(join(enumerate(Ki(10)),enlist(enlist(Ki(3)))));
  */
  //show(flip(flip(join(join(enlist(k),enlist(k)),enlist(k)))));
  //show(flip(join(join(join(enlist(k),enlist(k)),enlist(k)),l)));
  //show(flip(join(join(join(enlist(k),enlist(k)),enlist(k)),Kc('d'))));
  //show(match(zero,zero));
  //show(match(enumerate(Ki(3)),plus(Ki(1),enumerate(Ki(3)))));
  //show(match(b,b)); show(match(plus(Ki(1),b),plus(Kf(1.0),b)));
  //show(find(b,Kf(3.0))); show(find(b,Ki(20))); show(find(g,f));
  //show(less(reverse(b),b)); show(less(reverse(b),Kf(4.5)));
  //show(more(reverse(b),b)); show(more(reverse(b),Kf(4.5)));

  //S ga="asasaa"; S gb="asasaa"; S gc="cccccc"; printf("%d %d %d", ga, gb, gc);//GCC sourcefile string interning
  //show(less(sa,sb)); show(more(sa,sb));

  //V wsomesyms[] = {Ks(sp("a")),join,Ks(sp("b")),join,Ks(sp("c")),'\0'};
  //K somesyms = ex(wsomesyms);
  //K verb = newK(7,1);
  //kV(verb)[0] = dot_monadic;
  //show(verb);
  //V words[] = {i,minus,i,plus,i,'\0'};
  //V words[] = {i,minus,i,plus,enumerate,Ki(3),'\0'};
  //V words[] = {i,join,each,i,'\0'};
  //V words[] = {i,join,eachleft,eachright,i,'\0'};
  //V words[] = {somesyms,join,eachright,eachleft,i,'\0'};
  //V words[] = {enumerate,each,i,'\0'};
  //V words[] = {d,Ki(-18),plus,first,reverse,first,Ki(2),plus,flip,flip,enlist,enumerate,Ki(10),times,i,Ki(0),'\0'};
  //V words[] = {where,each,Ki(10),'\0'};
  //V words[] = {Ki(5),minus,eachpair,enumerate,Ki(0),'\0'};
  //V words[] = {Ki(5),minus,eachpair,enumerate,Ki(1),'\0'};
  //V words[] = {Kf(5),minus,eachpair,reverse,Kf(2),power,enumerate,Ki(6),'\0'};
  //V words[] = {Kf(5),plus,over,Ki(1),plus,enumerate,Ki(3),'\0'};
  //V words[] = {Kf(5),plus,over,newK(0,0),'\0'};
  //V words[] = {Kf(5),plus,over,enlist,Ki(1),'\0'};
  //V words[] = {Kf(5),plus,over,Ki(1),'\0'};
  //V words[] = {newK(-4,0),plus,over,enumerate,Ki(3),'\0'};//should error
  //V words[] = {newK(0,0),plus,over,enumerate,Ki(3),'\0'};

  //V words[] = {Kf(5),plus,scan,Ki(1),plus,enumerate,Ki(3),'\0'};
  //V words[] = {Kf(5),plus,scan,newK(0,0),'\0'};
  //V words[] = {Kf(5),plus,scan,enlist,Ki(1),'\0'};
  //V words[] = {Kf(5),plus,scan,Ki(1),'\0'};
  //V words[] = {newK(-4,0),plus,scan,enumerate,Ki(3),'\0'};//should error
  //V words[] = {newK(0,0),plus,scan,enumerate,Ki(3),'\0'};


  //V words[] = {negate,over,Ki(10),'\0'};
  //V words[] = {negate,over,Ki(10),'\0'};
  //V words[] = {flip,over,Ki(10),'\0'};
  //V words[] = {negate,scan,Ki(1),plus,enumerate,Ki(3),'\0'};
  //V words[] = {flip,scan,Ki(10),'\0'};
  //V words[] = {negate,scan,Ki(1),plus,enumerate,Ki(3),'\0'};
  //V words[] = {Ki(5),plus,scan,enlist,Ki(1),'\0'};
  //V words[] = {max_or,over,Ki(0), '\0'};
  //V words[] = {Ki(10),take_reshape,Ki(1),'\0'};
  //V words[] = {max_or,over,Ki(0),take_reshape,Ki(1),'\0'};
  //V words[] = {plus,over,Ki(0),take_reshape,Ki(1),'\0'};
  //V words[] = {min_and,over,Ki(0),take_reshape,Ki(1),'\0'};
  //V words[] = {times,over,Ki(0),take_reshape,Ki(1),'\0'};
  //V words[] = {max_or,over,Ki(0),take_reshape,Kf(1),'\0'};
  //V words[] = {plus,over,Ki(0),take_reshape,Kf(1),'\0'};
  //V words[] = {min_and,over,Ki(0),take_reshape,Kf(1),'\0'};
  //V words[] = {times,over,Ki(0),take_reshape,Kf(1),'\0'};
  //V words[] = {max_or,over,Ki(1),join,Ki(4),join,Ki(-6),join,Ki(9),join,Ki(1),join,Ki(3),'\0'};
  //V words[] = {Ki(10),max_or,over,Ki(1),join,Ki(4),join,Ki(-6),join,Ki(9),join,Ki(1),join,Ki(3),'\0'};
  //V words[] = {Ki(10),max_or,over,Ki(0),take_reshape,Ki(0),'\0'};
  //V words[] = {join(plus(Ki(2),enumerate(Ki(3))),take(Ki(2),Ki(0))),over,Ki(0),'\0'};
  //V words[] = {join(plus(Ki(2),enumerate(Ki(3))),take(Ki(2),Ki(0))),scan,Ki(0),'\0'};
  //V words[] = {join,over,over,join(enlist(join(enlist(join(Ki(1),Ki(2))),enlist(join(Ki(3),Ki(4))))),enlist(join(enlist(join(Ki(5),Ki(6))),enlist(join(Ki(7),Ki(8)))))), '\0'};

  //show(ex(words));

  //V words[] = {enumerate(Ki(6)),plus,eachpair,enumerate(Ki(3)), '\0'};

  //show(ex(sw("1+2+3")));
  //show(ex(sw("-1+2+3")));
  //show(ex(sw("6---1+2+3")));
  //show(ex(sw("|\\1,4,0,9,1,3")));
  //show(ex(sw("3|\1,4,0,9,1,3")));
  //show(ex(sw("1,,,,,,2,,,,,,3,,,,,,,4,,,,,,,,5,,,,,6")));
  //show(ex(sw(",/1,,,,,,2,,,,,,3,,,,,,,4,,,,,,,,5,,,,,6")));
  //show(ex(sw(",//1,,,,,,2,,,,,,3,,,,,,,4,,,,,,,,5,,,,,6")));
  //show(ex(sw("+\\1,2,3,4,5")));
  //show(ex(sw("4+\\1,2,3,4,5")));
  //show(ex(sw("3,//1,,,,,,2,,,,,,3,,,,,,,4,,,,,,,,5,,,,,6")));
  //show(ex(sw("3-:\\1")));
  //show(ex(sw("-:\\1")));

  //K mf= Kv(); kV(mf)[2] = calloc(10,sizeof(V)); kW(mf)[0] = reciprocal; kW(mf)[1] = reverse; kW(mf)[2] = negate;
  //K mf2= Kv(); kV(mf2)[2] = calloc(10,sizeof(V)); kW(mf2)[0] = reciprocal; kW(mf2)[1] = negate; kW(mf2)[2] = plus;
  //K mo3 = Kv(); kV(mo3)[2] = calloc(10,sizeof(V)); kW(mo3)[0] = negate; kW(mo3)[1] = negate; kW(mo3)[2] = negate;
  //K mf3= Kv(); kV(mf3)[2] = calloc(10,sizeof(V)); kW(mf3)[0] = reverse; kW(mf3)[1] = mo3; kW(mf3)[2] = over; kW(mf3)[3] = negate; kW(mf3)[4] = plus;

  //V words[] = {mf,ex(sw("1,2,3")),'\0'};
  //V words[] = {mf,enumerate(Ki(2)),'\0'};
  //V words[] = {enumerate(Ki(5)),negate,mf3,over,enumerate(Ki(3)),'\0'};
  //V words[] = {Ki(1),plus,mf2,scan,Ki(1),plus,enumerate(Ki(2)),'\0'};
  //V words[] = {mo3,scan,enumerate(Ki(3)),'\0'};

  //V words[] = {mf3,scan,enumerate(Ki(3)),'\0'};
  //show(ex(words));

  //show(ex(sw("1+,,,///:")));
  //K mf4= Kv(); kV(mf4)[2] = calloc(10,sizeof(V)); kW(mf4)[0] = ex(sw("1+2+3+//,/:/")); kW(mf4)[1] = mo3; kW(mf4)[2] = over; kW(mf4)[3] = negate; kW(mf4)[4] = plus;
  //show(mf4);

//show(what(ex(sw("3*")),ex(sw("1,2,3"))));
//show(what(ex(sw("3*1-")),ex(sw("1,2,3"))));
//show(what(ex(sw("3*1-")),ex(sw("1,2,3"))));

//show(vf_ex(what,join(ex(sw("3+")), ex(sw("7,2")))));
//show(vf_ex(what,join(ex(sw("1+2+3+")), ex(sw("1,4")))));
//show(vf_ex(what,join(ex(sw("1+2+3+")), ex(sw("1,,4,4")))));

//show(what_triadic(ex(sw("3+")),ex(sw("0")),ex(sw("1")) ));
//show(what_triadic(ex(sw("3+")),ex(sw("0")),ex(sw("1,2")) ));
//show(what_triadic(ex(sw("3+")),ex(sw("0,1")),ex(sw("1")) ));
//show(what_triadic(ex(sw("3+")),ex(sw("0,1")),ex(sw("1,2")) ));
//show(what_triadic(ex(sw("3+")),ex(sw("0,1")),newK(0,0)));
//show(what_triadic(ex(sw("3+")),ex(sw("0,1")),newK(-1,0)));

  //I wn = 3; V* words = alloc(1+wn*sizeof(V*)); words[wn]=0; free(words);

  //V words[] = {sp("a"),,i,'\0'};
  //preventing us from making words a K: variables (a:5+a:2), verbs.
  //maybe there is a way: raw symbol pointer in type7 is implicit symtree/ktree lookup?

  //show(ex(sw("1")));
  //show(dot(ex(sw("+")),ex(sw("1,2"))));
  //show(KTREE);show(_d);


  //all this glue/isGlobalHandle/unhand business was replaced with dename functions
  //dd(isGlobalHandle(Ks(sp("a."))))
  //show(glue(Ks(sp("")),Ks(sp("aaa"))));
  //show(glue(Ks(sp(".k")),Ks(sp("aaa.m"))));
  //show(glue(Ks(sp(".k.m.n")),Ks(sp("aaa"))));

  //K* kz = unhand(Ks(sp(".k"))); *kz=ex(sw("1+1")); show(*kz); show(KTREE); //WARNING - no free; wrecks .`.k

  //unhandOrCreate(Ks(sp(".a.b")));
  //unhandOrCreate(Ks(sp(".a.b")));
  //unhandOrCreate(Ks(sp(".a.c")));
  //unhandOrCreate(Ks(sp(".a.b.d")));
  //unhandOrCreate(Ks(sp(".a.c.e.f.g.h")));
  //show(KTREE);

  //show(at_tetradic(_(1,2),_(0),_(-:),0));
  //show(at_tetradic(_(1,2),_(0,1),_(-:),0));
  //show(at_tetradic(_(1,2),_(0,0),_(-:),0));
  //show(at_tetradic(Ks(sp("")),Ks(sp("abc")),_(:),_(1)));  show(KTREE);
  //show(at_tetradic(make(newK(0,0)),Ks(sp("a")),_(:),_(1)));
  //show(at_tetradic(_(!5),_(0,1,2,3,0),_(:),_(9)));
  //show(at_tetradic(_(!5),_(0,1,2,3,0),_(:),_(9,8,7,6,5)));
  //show(at_tetradic(_(!5),_(0,1,2,3,0),_(+),_(9,8,7,6,5)));
  //show(at_tetradic(_(!3),_(,!3),_(+),_(2)));

  //show(at_tetradic(Ks(sp(".k")),Ks(sp("kxyz")),_(:),_(1)));  show(KTREE);
  //show(at_tetradic(Ks(sp(".k")),Ks(sp("a")),_(:),_(1)));  show(KTREE);
  //show(at_tetradic(Ks(sp(".k")),Ks(sp("a")),_(+),_(2)));  show(KTREE);
  //show(at_tetradic(Ks(sp(".k")),Ks(sp("a")),_(*),_(3)));  show(KTREE);
  //show(at_tetradic(Kn(),Ks(sp("kxyz")),_(:),_(1)));

  //show(dot_tetradic(_(1,2,3),newK(0,0), _(-:), 0 ));
  //show(dot_tetradic(_(1,2,3),newK( 0,0),_(:),_(1)));
  //show(dot_tetradic(_(1,2,3),newK(-1,0),_(:),_(2)));
  //show(dot_tetradic(_(1,2,3),newK(-2,0),_(:),_(3)));
  //show(dot_tetradic(_(1,2,3),newK(-4,0),_(:),_(4)));
  //show(dot_tetradic(Ks(sp("a")),newK(0,0),_(:),_(7)));show(KTREE);

  //show(dot_tetradic(Kn(),_(`a,`b,`c),_(*:),0));
  //dot_tetradic(_(`),_(`a,`b,`c),_(*:),0);
  //dot_tetradic(_(`),_(`a,`b,`d),_(:),Ki(7));
  //show(KTREE);

  //K aa = join(_(,1,2),_(,3,4));
  //K bb = join(enlist(aa),enlist(plus(Ki(10),aa)));
  //show(dot_tetradic(aa,_(0),_(:),_(8)));
  //show(dot_tetradic(aa,_(0,0),_(:),_(8)));
  //show(dot_tetradic(aa,_(0,0),_(:),_(8)));
  //show(dot_tetradic(bb,newK(0,0),_(:),0));

  //show(dot_tetradic(bb,_(0),_(-:),0));     show(Kn());
  //show(dot_tetradic(bb,_(1),_(-:),0));     show(Kn());
  //show(dot_tetradic(bb,_(0,0),_(-:),0));   show(Kn());
  //show(dot_tetradic(bb,_(0,1),_(-:),0));   show(Kn());
  //show(dot_tetradic(bb,_(1,0),_(-:),0));   show(Kn());
  //show(dot_tetradic(bb,_(1,1),_(-:),0));   show(Kn());
  //show(dot_tetradic(bb,_(0,0,1),_(-:),0)); show(Kn());
  //show(dot_tetradic(bb,_(0,1,0),_(-:),0)); show(Kn());
  //show(dot_tetradic(bb,_(0,1,1),_(-:),0)); show(Kn());
  //show(dot_tetradic(bb,_(1,0,0),_(-:),0)); show(Kn());
  //show(dot_tetradic(bb,_(0,1,,1,1),_(+),Ki(100))); show(Kn());

  //show(vf_ex(at, join(_(,!5),join(_(1),_(-:)))));
  //show(vf_ex(at, join(_(,!5),join(_(0),join(_(:),_(7))) ) ));
  //show(vf_ex(dot, join(_(,!5),join(_(1),_(-:)))));
  //show(vf_ex(dot, join(_(,!5),join(_(0),join(_(:),_(7))) ) ));

  //K dc=newK(-3,-1); C* dcs="12.34"; dc->n=strlen(dcs); ke(dc)=dcs;//don't do this
  //show(dollar(Ki(0),dc));
  //show(dollar(Kf(0.0),dc)); //Test on 12.34, a12.34, 12.34a, +-inf etc.
  //show(dollar(Kc('a'),dc));
  //show(dollar(Ks(sp("")),dc));
  //show(dollar(_(9),Kn()));
  //show(dollar(_(0),Kc('\0')));
  //show(dollar(Kf(7.2),Kf(2.345)));
  //show(dollar(Kf(7.2),Ki(714)));
  //show(dollar(Kf(-9.2),Kf(2.345)));
  //show(dollar(Kf(-9.2),Kf(714)));
  //Under Linux A+ had a problem with strtod on string "00" (0.0 $ "00")

  //show(_abs  (enumerate(Ki(10))));
  //show(_acos (enumerate(Ki(10))));
  //show(_asin (enumerate(Ki(10))));
  //show(_atan (enumerate(Ki(10))));
  //show(_cos  (enumerate(Ki(10))));
  //show(_cosh (enumerate(Ki(10))));
  //show(_exp  (enumerate(Ki(10))));
  //show(_floor(enumerate(Ki(10))));
  //show(_log  (enumerate(Ki(10))));
  //show(_sin  (enumerate(Ki(10))));
  //show(_sinh (enumerate(Ki(10))));
  //show(_sqr  (enumerate(Ki(10))));
  //show(_sqrt (enumerate(Ki(10))));
  //show(_tan  (enumerate(Ki(10))));
  //show(_tanh (enumerate(Ki(10))));

  // also  "1+ * :'(3 0;5 2;7 4)" works (monad colon not flush with *)

  //K x = newK(0,0), K k;
  //DO(1000, k = Ki(i); kap(&x,&k); show(x)  )
  //dd(x->n)

  //show(make(newK(0,0))); //empty dict works .()

  //K *g=denameS("dfsf",".f.hi");
  //*g=enumerate(Ki(10));
  //show(KTREE);


  //  empty symbol ` is global/absolute like `.a might be.
  //  so it needs to be treated as a global by the variable parser
  //  in both terminal input and inside functions? verify cases

  //show(_(_size `h.h));
  //show(_(_size "h.h"));

  //(0;0.0) $\: ("0N";"-0I";"0I";"0n";"-0i";"0i")

  // .(`;();:;1)  --> Bug / reference error, adds empty dictionary to .k, empties other dictionaries

  //K k; k=_("ab"); DO(5000, kap(&k,"c")) cd(k); k=_(1 2 3); DO(5000, kap(&k,&i); ) cd(k); //Make sure kap works and is speedy
