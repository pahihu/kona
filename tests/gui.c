/* Test the exact bridge linked into kgui, without needing a display. */
#include "gui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int requests,hides;
static char requested[512];
void gui_request(const char *path){requests++;snprintf(requested,sizeof requested,"%s",path);}
void gui_hide(const char *path){hides++;snprintf(requested,sizeof requested,"%s",path);}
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
static char output[32768];
static size_t used;
static const char **answers;
static const int *modes,*depths;
static size_t answer_count,answer_pos;
static void capture(const char *p,size_t n){
  require(n<sizeof(output)-used,"test output fits");
  memcpy(output+used,p,n);used+=n;output[used]=0;
}
static int prompt_line(int mode,int depth,char *line,size_t capacity){
  require(answer_pos<answer_count,"unexpected GUI prompt");
  require(mode==modes[answer_pos]&&depth==depths[answer_pos],"prompt mode and depth");
  // A nested event must not reset or execute the suspended console.
  require(!gui_eval("gui_reentered:1"),"reject nested GUI evaluation");
  require(!gui_eval_notebook("gui_reentered:1"),"reject nested notebook evaluation");
  const char *answer=answers[answer_pos++];
  if(!answer)return 0;
  require(strlen(answer)<capacity,"test prompt fits");
  strcpy(line,answer);return 1;
}
static void script(const char **a,const int *m,const int *d,size_t n){
  answers=a;modes=m;depths=d;answer_count=n;answer_pos=0;used=0;output[0]=0;
}
static void result(const char *source,const char *expected){
  GuiValue r=gui_eval(source);require(r!=0,source);
  gui_print_result(r);gui_release(r);
  require(answer_count==answer_pos,"all scripted prompts consumed");
  if(!strstr(output,expected))fprintf(stderr,"output: %s\nexpected: %s\n",output,expected);
  require(strstr(output,expected)!=0,source);
}
static void console_test(void){
  gui_set_console(capture,prompt_line);
  script(0,0,0,0);
  result("1 2 3","1 2 3\n");
  script(0,0,0,0);result("gui_assigned:123","");require(!used,"assignment output suppressed");
  result("` 0:\"hello\"","hello");
  result("` 6:\"world\"","world");
  script(0,0,0,0);result("\\d",".k");
  const int input_modes[]={GUI_PROMPT_INPUT},input_depths[]={0};
  const char *input[]={"desktop line"};script(input,input_modes,input_depths,1);
  result("0:`","\"desktop line\"");
  const char *cancel[]={0};script(cancel,input_modes,input_depths,1);result("0:`","");
  script(0,0,0,0);run("\\e 1");
  const int dm[]={GUI_PROMPT_DEBUG,GUI_PROMPT_DEBUG,GUI_PROMPT_DEBUG},dd[]={1,2,1};
  const char *nested[]={"\"abc\"[3]","\\",":100"};
  script(nested,dm,dd,3);result("4#3+\"a\"","100 100 100 100\n");
  require(strstr(output,"type error")&&strstr(output,"index error"),"nested diagnostic output");
  script(0,0,0,0);run("gui_counter:0");run("gui_f:{gui_counter+:1;2*(x+\"a\")}");
  const int single[]={GUI_PROMPT_DEBUG},depth[]={1};
  const char *replace[]={":10"};script(replace,single,depth,1);
  result("gui_f[4]","20\n");check(".k.gui_counter",-1,"1");
  script(cancel,single,depth,1);
  require(!gui_eval("gui_f[4]"),"cancel suspended evaluation");require(answer_pos==1,"cancel prompt");
  check(".k.gui_counter",-1,"2");
  script(0,0,0,0);result("2+3","5\n");
  run("\\e 0");run("\\b s");run("gui_stop:{a:x+1;\\a;a*2}");
  const char *inspect[]={"a",":"};
  const int im[]={GUI_PROMPT_DEBUG,GUI_PROMPT_DEBUG},id[]={1,1};
  script(inspect,im,id,2);result("gui_stop[4]","10\n");require(strstr(output,"5\n")!=0,"inspect local");
  script(0,0,0,0);run("\\b n");run("gui_step:{a:x+1;a*:2;a+1}");run("\\s gui_step");
  run("gui_step_button:\"gui_step[2]\"");
  require(gui_action(".k.gui_step_button"),"noninteractive action does not consume step");
  const int sm[]={GUI_PROMPT_STEP,GUI_PROMPT_STEP,GUI_PROMPT_STEP},sd[]={0,0,0};
  const char *steps[]={"","",""};script(steps,sm,sd,3);result("gui_step[2]","7\n");
  script(0,0,0,0);run("\\s gui_step");
  script(cancel,sm,sd,1);require(!gui_eval("gui_step[2]"),"step cancel");
  script(0,0,0,0);result("2+3","5\n");
  // Notebook selection uses the same native console/debugger hooks for
  // each complete unit, preserving source and stopping at the first error.
  script(0,0,0,0);
  require(gui_eval_notebook("gui_nb:4\n/ old result\ngui_nb+2\ngui_nb*2\n"),"notebook units");
  require(!strcmp(output,"6\n8\n"),"notebook native assignment suppression and outputs");
  require(!gui_eval_notebook("gui_nb:5\ngui_nb+\"abc\"\ngui_nb:99"),"notebook stops on error");
  check(".k.gui_nb",-1,"5");
  require(!gui_eval_notebook("gui_nb:{x+1"),"incomplete notebook expression");
  require(!strcmp(gui_error(),"open-in-next-line"),"native completeness diagnostic");
  check(".k.gui_nb",-1,"5");
  run("\\e 1");
  script(replace,single,depth,1);
  require(gui_eval_notebook("gui_f[4]\n2+3"),"notebook live debugger continuation");
  require(answer_pos==1&&strstr(output,"20\n")&&strstr(output,"5\n"),"notebook continuation results");
  run("\\e 0");
  gui_set_console(0,0);
}
int main(int argc,char **argv){
  gui_init(argc,argv);
  run("mixed:(1;2.5;_n;\"x\";1 2;0N;0i)");
  GuiValue numbers=gui_read(".k.mixed");double num=0;
  require(gui_number(numbers,0,&num)&&num==1,"mixed integer coordinate");
  require(gui_number(numbers,1,&num)&&num==2.5,"mixed real coordinate");
  for(int i=2;i<7;i++)require(!gui_number(numbers,i,&num),"missing or nonnumeric coordinate");
  gui_release(numbers);
  char tick[256];
  run("axis:1 2;axis..xf:{\"tick\", $x};axis..yf:{[]\"Y\"}");
  require(gui_axis_format(".k.axis","xf",2.5,tick,sizeof tick)&&!strcmp(tick,"tick2.5"),"monadic axis labels");
  require(gui_axis_format(".k.axis","yf",2.5,tick,sizeof tick)&&!strcmp(tick,"Y"),"niladic axis labels");
  run("axis..xf:{x};axis..yf:_n");
  require(!gui_axis_format(".k.axis","xf",2.5,tick,sizeof tick),"invalid axis result");
  require(!gui_axis_format(".k.axis","yf",2.5,tick,sizeof tick),"missing axis formatter");
  run("fnbox.offset:7;fnbox.f:{x+offset}");
  check(".k.fnbox.f",-1,"{x+offset}");
  require(gui_edit(".k.fnbox.f",-1,"{x*offset}"),"edit brace function in binding directory");
  run("fnanswer:fnbox.f[3]");check(".k.fnanswer",-1,"21");
  require(gui_edit(".k.fnbox.f",-1,"{x*offset}"),"unchanged function source");
  require(!gui_edit(".k.fnbox.f",-1,"99"),"reject nonfunction replacement");
  require(!gui_edit(".k.fnbox.f",-1,"{"),"reject invalid function source");
  check(".k.fnbox.f",-1,"{x*offset}");
  run("fnprimitive:(+)");
  check(".k.fnprimitive",-1,"+");
  require(gui_edit(".k.fnprimitive",-1,"(-)"),"replace primitive");
  run("fnanswer:fnprimitive[10;3]");check(".k.fnanswer",-1,"7");
  run("fnmono:(-:)");check(".k.fnmono",-1,"-:");
  run("fnprojection:fnprimitive[;3]");
  GuiValue projection=gui_read(".k.fnprojection");
  require(!gui_text(projection,-1,tick,sizeof tick)&&!strcmp(tick,"[projection]"),"projection read-only placeholder");
  gui_release(projection);
  run("fnarray:({x+1};{x*2})");
  require(gui_edit(".k.fnarray",1,"{x*3}"),"edit function list cell");
  run("fnanswer:(fnarray[1])[4]");check(".k.fnanswer",-1,"12");
  GuiEdit fnpaste={".k.fnarray",-1,0,"{x+2}"};
  size_t fncompleted=99;
  require(!gui_paste_cells(&fnpaste,1,&fncompleted)&&!fncompleted,"function paste does not evaluate code");
  require(!gui_read(".k.show") && !gui_read(".k.hide"),"no reserved GUI variables");
  run("show:42");run("hide:17");
  run("x:42");run("`show$`x");
  require(requests==1&&!strcmp(requested,".k.x"),"show path");
  run("`hide$`x");require(hides==1&&!strcmp(requested,".k.x"),"hide path");
  check(".k.show",-1,"42");check(".k.hide",-1,"17");
  run("s0:_n");run("anon:1 2 3");
  {
    GuiValue r=gui_eval("`show$anon");char handle[128],expr[192];
    require(gui_type(r)==4&&gui_text(r,-1,handle,sizeof handle),"anonymous handle");
    require(!strcmp(handle,".k.s1")&&!strcmp(requested,handle),"anonymous skips nil binding");
    gui_release(r);check(handle,1,"2");
    require(gui_edit(handle,1,"42"),"anonymous edit");check(handle,1,"42");check(".k.anon",1,"2");
    snprintf(expr,sizeof expr,"`hide$`%s",handle);run(expr);
    require(!strcmp(requested,handle),"anonymous hide");check(handle,1,"42");
    require(!gui_eval("`hide$42"),"hide requires symbol handle");
  }
  run("anondata.a:7");run("anondata.a..l:\"label\"");
  {
    GuiValue r=gui_eval("`show$anondata");char handle[128],child[160],label[32];
    require(gui_type(r)==4&&gui_text(r,-1,handle,sizeof handle),"anonymous dictionary");
    gui_release(r);snprintf(child,sizeof child,"%s.a",handle);check(child,-1,"7");
    GuiValue attr=gui_attr(child,"l");
    require(gui_text(attr,-1,label,sizeof label)&&!strcmp(label,"label"),"anonymous child attributes");
    gui_release(attr);
  }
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
  run("matrix:(1 2 3;10 20)");
  require(gui_edit_cell(".k.matrix",1,1,"42"),"two-dimensional edit");
  GuiValue col=gui_column(".k.matrix",1);
  require(gui_text(col,1,b,sizeof b)&&!strcmp(b,"42"),"nested amendment");gui_release(col);
  run("matrix..f:{5$x}");
  col=gui_column(".k.matrix",1);
  require(gui_format(".k.matrix",1,1,col,b,sizeof b)&&!strcmp(b,"   42"),"custom format");
  run("matrix..fg:{[]990000}");
  unsigned rgb=0;
  require(gui_color(".k.matrix",1,1,col,"fg",&rgb)&&rgb==0xff0000,"niladic color");
  gui_release(col);
  run("xy:((0 2 4;10 20 30);(1 3;40 50))");
  run("xy..f:{5$x}");
  run("xy..fg:{:[(_i~1 1 1)&x=50;990000;99]}");
  {
    GuiValue xy=gui_read(".k.xy"),pair=gui_item(xy,1),y=gui_item(pair,1);
    require(gui_format_at(".k.xy",1,1,1,y,b,sizeof b)&&!strcmp(b,"   50"),"three-dimensional format");
    require(gui_color_at(".k.xy",1,1,1,y,"fg",&rgb)&&rgb==0xff0000,"three-dimensional color context");
    gui_release(y);gui_release(pair);gui_release(xy);
  }
  run("matrix..e:{x<30}");
  require(!gui_edit_cell(".k.matrix",1,1,"5"),"monadic editable false");
  require(gui_edit_cell(".k.matrix",1,0,"8"),"monadic editable true");
  run("matrix..e:{[]1}");
  require(gui_edit_cell(".k.matrix",1,1,"6"),"niladic editable true");
  run("matrix..k:\"clicked:_i\"");
  require(gui_click(".k.matrix",1,0,"k"),"indexed click");
  check(".k.clicked",0,"1");check(".k.clicked",1,"0");
  run("classTest.sub.x:1");require(!strcmp(gui_class(".k.classTest"),"data"),"default data");
  run("classTest.sub.x..c:`check");require(!strcmp(gui_class(".k.classTest"),"form"),"recursive automatic form");
  run("classTest.sub..c:`data");require(!strcmp(gui_class(".k.classTest.sub"),"data"),"explicit data class");
  require(!strcmp(gui_class(".k.classTest"),"data"),"explicit default does not infer form");
  run("paste.a:1 2");run("paste.b:3.0 4.0");run("paste.n:0");
  run("paste.a..t:\"n+:1\"");
  GuiEdit edits[]={{".k.paste.a",-1,0,"10"},{".k.paste.b",-1,0,"bad"},{".k.paste.a",-1,1,"20"}};
  size_t completed=99;
  require(!gui_paste_cells(edits,3,&completed)&&completed==0,"paste preflight typed conversion");
  check(".k.paste.a",0,"1");check(".k.paste.n",-1,"0");
  edits[1].text="30.5";
  run("paste.a..e:1 0");
  require(!gui_paste_cells(edits,3,&completed)&&completed==0,"paste preflight readonly");
  run("paste.a..e:1");run("paste.a..g:{0$x}");
  require(gui_paste_cells(edits,3,&completed)&&completed==3,"paste across named columns");
  check(".k.paste.a",1,"20");check(".k.paste.b",0,"30.5");check(".k.paste.n",-1,"2");
  run("paste.a..t:\"b[0]:99.0\"");
  require(!gui_paste_cells(edits,3,&completed)&&completed==1,"paste stops on trigger conflict");
  check(".k.paste.b",0,"99");
  run("paste.a..t:_n");run("paste.a..g:_n");run("paste.a..u:{x+y}");
  edits[0].text="2";edits[2].text="3";edits[1].index=10;
  require(!gui_paste_cells(edits,3,&completed)&&completed==0,"paste preflight ragged hole");
  edits[1].index=0;
  require(gui_paste_cells(edits,3,&completed)&&completed==3,"paste native update callback");
  check(".k.paste.a",0,"12");check(".k.paste.a",1,"23");
  run("paste.a..u:_n");run("paste.a..e:{x<20}");
  require(!gui_paste_cells(edits,3,&completed)&&completed==2,"paste stops on dynamic readonly");
  check(".k.paste.a",0,"2");check(".k.paste.a",1,"23");
  run("paste.a..f1:\"key:_i\"");
  require(gui_click(".k.paste.a",-1,1,"f1"),"keyboard action context");check(".k.paste.key",-1,"1");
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
  before=requests;run("\\l misc/gui-form-demo.k");
  require(requests==before+1,"dashboard shows one form");
  require(!strcmp(gui_class(".k.desk"),"form"),"dashboard automatic form");
  check(".k.desk.total",-1,"108");
  col=gui_column(".k.desk.prices",-1);
  require(gui_format(".k.desk.prices",-1,0,col,b,sizeof b),"dashboard format");
  require(gui_color(".k.desk.prices",-1,2,col,"fg",&rgb)&&rgb==0xff0000,"dashboard color");
  gui_release(col);
  require(gui_edit(".k.desk.prices",0,"100"),"dashboard edit");
  check(".k.desk.total",-1,"288");
  require(gui_action(".k.desk.controls.reset"),"dashboard reset");
  check(".k.desk.total",-1,"108");
  before=requests;int hidden=hides;run("\\l misc/gui-events-demo.k");
  require(requests==before+4,"events demo display requests");
  require(!strcmp(gui_class(".k.commands"),"button"),"events demo button dictionary");
  require(gui_action(".k.commands.close")&&hides==hidden+1&&!strcmp(requested,".k.table"),"button group hide");
  require(gui_action(".k.commands.open")&&requests==before+5&&!strcmp(requested,".k.table"),"button group show");
  require(gui_click(".k.table.values",-1,2,"f1"),"demo F1");check(".k.selected",-1,"2");
  require(gui_click(".k.xy",1,1,"k"),"demo plot click");check(".k.selected",-1,"1");
  before=requests;run("\\l misc/gui-plot-demo.k");
  require(requests==before+4&&!strcmp(requested,".k.path"),"plot demo display requests");
  require(gui_axis_format(".k.path","xf",2.5,tick,sizeof tick)&&!strcmp(tick,"2.5 s"),"unordered path demo axis formatting");
  require(!strcmp(gui_class(".k.curves"),"plot"),"independent plot demo class");
  require(gui_click(".k.curves.first",1,3,"k"),"independent plot callback");check(".k.selected",-1,"3");
  require(gui_click(".k.curves.first",1,4,"kr"),"independent right click");check(".k.selected",-1,"4");
  console_test();
  puts("GUI binding and console/debugger tests OK");
  return 0;
}
