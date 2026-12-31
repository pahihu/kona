#ifndef KONA_GUI_H
#define KONA_GUI_H
/* The desktop bridge deliberately does not expose the interpreter headers
 * or mutable slots to C++. All calls are made on the GUI/evaluator thread. */
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct k0 *GuiValue;
/* Callbacks run only on the owning evaluator thread. Output handlers must
 * not execute K. Prompt handlers return 1 for a line, 0 to cancel. */
typedef void (*GuiOutput)(const char *bytes,size_t size);
typedef int (*GuiPrompt)(int mode,int depth,char *line,size_t capacity);
enum { GUI_PROMPT_STEP, GUI_PROMPT_DEBUG, GUI_PROMPT_INPUT };
void gui_set_console(GuiOutput output,GuiPrompt prompt);
int gui_console_configured(void);
int gui_interactive(void);
char *gui_input_line(int mode,int depth);
int gui_debugging(void);
int gui_printf(const char *format,...);
long long gui_stdout_write(const char *bytes,size_t size);
void gui_print_result(GuiValue value);

void gui_init(int argc, char **argv);
GuiValue gui_eval(const char *source);
/* Evaluate complete console units from selected notebook source; prints
 * each native result and stops on the first error. */
int gui_eval_notebook(const char *source);
const char *gui_error(void);
const char *gui_path(const char *name);
GuiValue gui_show_value(GuiValue value);
GuiValue gui_read(const char *path);
GuiValue gui_attr(const char *path, const char *name);
const char *gui_class(const char *path);
/* outer >= 0 addresses a column in a general list; index >= 0
 * addresses its item. -1 denotes the whole value at that depth. */
GuiValue gui_column(const char *path,long long outer);
/* Plot representatives can address an unnamed (series;coordinate;row). */
int gui_axis_format(const char *path,const char *name,double tick,char *out,size_t cap);
int gui_format_at(const char *path,long long outer,long long middle,long long index,GuiValue column,char *out,size_t size);
int gui_color_at(const char *path,long long outer,long long middle,long long index,GuiValue column,const char *name,unsigned *rgb);
int gui_click_at(const char *path,long long outer,long long middle,long long index,const char *event);
int gui_format(const char *path,long long outer,long long index,GuiValue column,char *out,size_t size);
int gui_color(const char *path,long long outer,long long index,GuiValue column,const char *name,unsigned *rgb);
typedef struct {const char *path;long long outer,index;const char *text;} GuiEdit;
int gui_paste_cells(const GuiEdit *edits,size_t count,size_t *completed);
int gui_static_editable(const char *path,long long outer,long long index);
int gui_edit_cell(const char *path,long long outer,long long index,const char *text);
int gui_click(const char *path,long long outer,long long index,const char *event);
GuiValue gui_retain(GuiValue v);
void gui_release(GuiValue value);
long long gui_type(GuiValue value);
long long gui_count(GuiValue value);
const char *gui_key(GuiValue dict, long long column);
GuiValue gui_item(GuiValue value, long long index);
int gui_text(GuiValue value, long long index, char *out, size_t size);
int gui_number(GuiValue value, long long index, double *out);
int gui_edit(const char *path, long long index, const char *text);
int gui_action(const char *path);
long long gui_timer_interval(void);
int gui_timer_tick(void);
/* Optional listening IPC. Poll is nonblocking for receive readiness and
 * runs native requests on the caller's evaluator thread. before_eval
 * is invoked once per poll before the first request/close callback.
 * Returns 1 if K ran (refresh views), 0 if idle/partial, -1 on failure. */
int gui_ipc_start(void);
int gui_ipc_enabled(void);
int gui_ipc_poll(void (*before_eval)(void));
void gui_ipc_stop(void);
void gui_ipc_before_eval(void); /* internal native frame hook */
/* Called by the desktop-only dollar primitive; queues opening, never
 * creates windows or re-enters evaluation inside K. */
void gui_request(const char *path);
void gui_hide(const char *path);
#ifdef __cplusplus
}
#endif
#endif
