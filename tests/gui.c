/* Test the exact bridge linked into kgui, without needing a display. */
#include "gui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int requests;
static char requested[512];
void gui_request(const char *path){requests++;snprintf(requested,sizeof requested,"%s",path);}
static void require(int ok,const char *label){
  if(!ok){fprintf(stderr,"GUI FAIL: %s (%s)\n",label,gui_error());exit(1);}
}
static void run(const char *s){
  GuiValue r=gui_eval(s);require(r!=0,s);gui_release(r);
}
static void check(const char *path,long long index,const char *expected){
  GuiValue v=gui_read(path);char b[128];
  require(v!=0,path);require(gui_text(v,index,b,sizeof b),path);
  if(strcmp(b,expected))fprintf(stderr,"%s[%lld]: got '%s', expected '%s'\n",path,index,b,expected);
  require(!strcmp(b,expected),path);gui_release(v);
}
int main(int argc,char **argv){
  gui_init(argc,argv);
  run("x:42");run("show$`x");
  require(requests==1&&!strcmp(requested,".k.x"),"show path");
  require(gui_edit(".k.x",-1,"-25"),"scalar edit");check(".k.x",-1,"-25");
  run("v:1 2 3");run("alias:v");
  GuiValue snapshot=gui_read(".k.v");
  require(gui_edit(".k.v",1,"77"),"vector edit");
  check(".k.v",1,"77");check(".k.alias",1,"2");
  char b[64];require(gui_text(snapshot,1,b,sizeof b)&&!strcmp(b,"2"),"retained snapshot");
  gui_release(snapshot);
  run("v..t:\"last:v[1]\"");run("last:0");run("sum..d:\"+/v\"");
  check(".k.sum",-1,"81");
  require(gui_edit(".k.v",1,"4"),"reactive edit");
  check(".k.last",-1,"4");check(".k.sum",-1,"8");
  require(!gui_edit(".k.v",1,"12 junk"),"reject partial numeric");
  check(".k.v",1,"4");
  run("v..e:0");require(!gui_edit(".k.v",0,"9"),"readonly");
  run("v..e:1");run("v..e:1 0 1");
  require(!gui_edit(".k.v",1,"9"),"per-cell readonly");
  run("v..e:1");run("v..g:{0$x}");
  require(gui_edit(".k.v",0,"22"),"validation");check(".k.v",0,"22");
  run("v..u:{x+y}");
  require(gui_edit(".k.v",0,"8"),"update callback");check(".k.v",0,"30");
  run("v..g:{'\"reject\"}");
  require(!gui_edit(".k.v",0,"9"),"validation signal");check(".k.v",0,"30");
  run("v..g:_n");run("v..u:_n");
  run("d.a:1 2 3");run("d.b:10.0 20.0");run("d.c:\"hello\"");
  GuiValue d=gui_read(".k.d");require(gui_type(d)==5&&gui_count(d)==3,"ragged dictionary");
  require(!strcmp(gui_key(d,0),"a"),"column name");gui_release(d);
  require(gui_edit(".k.d.b",1,"2.5"),"ragged float edit");
  check(".k.d.b",1,"2.5");require(!gui_edit(".k.d.b",2,"0"),"ragged hole");
  require(gui_edit(".k.d.c",-1,"a b\"c"),"string edit");
  check(".k.d.c",-1,"a b\"c");
  run("opt:`red");run("opt..o:`red`blue");
  require(gui_edit(".k.opt",-1,"blue"),"symbol edit");check(".k.opt",-1,"blue");
  run("d.button:\"a[0]:99\"");require(gui_action(".k.d.button"),"button owner context");check(".k.d.a",0,"99");
  run("d..c:`form");GuiValue a=gui_attr(".k.d","c");
  require(gui_text(a,-1,b,sizeof b)&&!strcmp(b,"form"),"class attribute");gui_release(a);
  require(!gui_read(".k.no_such_entry"),"missing read");
  require(!gui_edit(".k.no_such_entry",-1,"2"),"missing edit");
  run(".m.ts:{[]last::last+1}");
  run("\\t 50");require(gui_timer_interval()==50,"timer interval");
  require(gui_timer_tick(),"timer callback");check(".k.last",-1,"5");
  run("v:100 200");check(".k.v",0,"100");
  run("big:!10000000");GuiValue big=gui_read(".k.big");
  require(gui_count(big)==10000000&&gui_text(big,9999999,b,sizeof b)&&!strcmp(b,"9999999"),"large vector direct indexed render");
  gui_release(big);
  int before=requests;run("\\l misc/gui-demo.k");
  require(requests==before+8,"demo shows eight displays");
  check(".k.total",-1,"108");
  puts("GUI binding tests OK");
  return 0;
}
