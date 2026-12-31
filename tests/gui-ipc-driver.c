/* Exercise the same desktop IPC pump and native K bridge without FLTK/X11.
 * The Python peer sends native messages; no background evaluator is used. */
#include "incs.h"
#include "gui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int prepared,shows,hides,turns;
static pthread_t owner;
static void check(int ok){if(!ok){fprintf(stderr,"GUI IPC invariant failed\n");exit(1);}}
static void before(void){
  check(pthread_equal(owner,pthread_self()) && !prepared);
  prepared=1;
}
void gui_request(const char *path){
  check(pthread_equal(owner,pthread_self()) && prepared && !strcmp(path,".k.remote"));
  shows++;
}
void gui_hide(const char *path){
  check(pthread_equal(owner,pthread_self()) && prepared && !strcmp(path,".k.remote"));
  hides++;
}
static void publish(void){
  char source[128];
  snprintf(source,sizeof(source),"gui_turns:%d;gui_shows:%d;gui_hides:%d",turns,shows,hides);
  GuiValue r=gui_eval(source);check(r!=0);gui_release(r);
}
int main(int argc,char **argv){
  owner=pthread_self();gui_init(argc,argv);
  check(gui_ipc_enabled());publish();
  for(;;){
    prepared=0;
    int activity=gui_ipc_poll(before);
    check(activity>=0 && (!!activity==!!prepared));
    if(activity){
      turns++;publish();
      GuiValue v=gui_read(".k.gui_stop");
      double stop=0;int done=v&&gui_number(v,0,&stop)&&stop;
      gui_release(v);if(done)break;
    }
#ifdef WIN32
    Sleep(1);
#else
    usleep(1000);
#endif
  }
  gui_ipc_stop();check(!gui_ipc_enabled() && gui_ipc_poll(before)==0);
  return 0;
}
