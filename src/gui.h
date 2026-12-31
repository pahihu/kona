#ifndef KONA_GUI_H
#define KONA_GUI_H
/* The desktop bridge deliberately does not expose the interpreter headers
 * or mutable slots to C++. All calls are made on the GUI/evaluator thread. */
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct k0 *GuiValue;
void gui_init(int argc, char **argv);
GuiValue gui_eval(const char *source);
const char *gui_error(void);
const char *gui_path(const char *name);
GuiValue gui_read(const char *path);
GuiValue gui_attr(const char *path, const char *name);
const char *gui_class(const char *path);
/* outer >= 0 addresses a column in a general list; index >= 0
 * addresses its item. -1 denotes the whole value at that depth. */
GuiValue gui_column(const char *path,long long outer);
int gui_format(const char *path,long long outer,long long index,GuiValue column,char *out,size_t size);
int gui_color(const char *path,long long outer,long long index,GuiValue column,const char *name,unsigned *rgb);
typedef struct {const char *path;long long outer,index;const char *text;} GuiEdit;
int gui_paste_cells(const GuiEdit *edits,size_t count,size_t *completed);
int gui_static_editable(const char *path,long long outer,long long index);
int gui_edit_cell(const char *path,long long outer,long long index,const char *text);
int gui_click(const char *path,long long outer,long long index,const char *event);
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
/* Called by the desktop-only dollar primitive; queues opening, never
 * creates windows or re-enters evaluation inside K. */
void gui_request(const char *path);
void gui_hide(const char *path);
#ifdef __cplusplus
}
#endif
#endif
