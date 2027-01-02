#include "gui.h"
#include "gui_path_cache.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif
#include <fcntl.h>
#include <cerrno>
#include <cstdlib>
#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Table.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_utf8.h>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Round_Button.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Box.H>
#include <FL/fl_draw.H>
#include <FL/fl_ask.H>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <map>
#include <set>
#include <memory>
#include <utility>
#include <vector>

namespace {
using std::string;
using std::vector;
struct Value {
    GuiValue v;
    explicit Value(GuiValue x=nullptr):v(x){}
    ~Value(){gui_release(v);}
    Value(const Value&)=delete;
    Value& operator=(const Value&)=delete;
    Value(Value&& x) noexcept:v(x.v){x.v=nullptr;}
    Value& operator=(Value&& x) noexcept {
        if(this!=&x){gui_release(v);v=x.v;x.v=nullptr;}return *this;
    }
};
static string text(GuiValue v,long long i=-1) {
    char b[4096];gui_text(v,i,b,sizeof b);return b;
}
static string attribute(const string& path,const char *name) {
    Value a(gui_attr(path.c_str(),name));return text(a.v);
}
// Empty text is a real label, not a missing attribute.
static string label_for(const string& path,const string& fallback){
    Value a(gui_attr(path.c_str(),"l"));
    long long t=gui_type(a.v);
    if(t==3||t==-3)return text(a.v);
    if(t==4){string v=text(a.v);if(!v.empty())return v;}
    return fallback;
}
struct Request {string path;bool show;};
static vector<Request> pending;
class Display;
static vector<Display*> views;
static bool modal_io=false;
static void flush_output();
static void refresh();
static void refresh_later();
static void sync_timer();
static void sync_ipc();
static void ipc_cb(void*);
static void release_all();
static void pause_desktop();
static void report(const string& s);
static void edit(const string&,long long,long long,const string&);
static void action(const string&);
struct Click {
    string path,event,popup;long long outer,index,middle;
    Click(string p,string e,long long o,long long i,long long m=-1,string label=""):
        path(std::move(p)),event(std::move(e)),popup(std::move(label)),outer(o),index(i),middle(m){}
};
static vector<Click> clicks;
static bool has_attribute(const string& path,const char *name){
    Value a(gui_attr(path.c_str(),name));return a.v && gui_type(a.v)!=6;
}
static Fl_Color color_rgb(unsigned rgb){return fl_rgb_color((rgb>>16)&255,(rgb>>8)&255,rgb&255);}
static string click_label(const string& path,const char *event){
    if(strcmp(event,"k") && strcmp(event,"kk") && strcmp(event,"kr"))return "";
    Value label(gui_attr(path.c_str(),!strcmp(event,"kr")?"klr":"kl"));
    return gui_type(label.v)==-3 || gui_type(label.v)==3?text(label.v):"";
}


struct Column {
    string path,label;
    Value value;
    long long outer,middle;
    bool formatted,fg,bg;
    Column(string p,string l,GuiValue v,long long o=-1,long long m=-1):path(p),label(l),value(v),outer(o),middle(m),
        formatted(has_attribute(p,"f")),fg(has_attribute(p,"fg")),bg(has_attribute(p,"bg")){}
    long long length() const {
        if(!value.v)return 0;
        long long t=gui_type(value.v);
        return (t<=0 && t!=-3)?gui_count(value.v):1;
    }
    long long index(long long r)const {
        long long t=gui_type(value.v);return t<=0 && t!=-3?r:-1;
    }
};
struct Appearance {
    string text;
    bool formatted=false,format_ok=false,fg=false,bg=false;
    unsigned foreground=0,background=0;
};
struct Clipboard {
    vector<string> fields;
    size_t width=0;
};
// Optional quoted fields, doubled quotes and CRLF, with hard size limits.
static bool decode_tsv(const char *data,size_t n,Clipboard& out){
    if(n>1024*1024 || (n && (!data || memchr(data,0,n))))return false;
    Clipboard parsed;size_t i=0,columns=0;
    for(;;){
        string field;
        if(i<n && data[i]=='"'){
            ++i;bool closed=false;
            while(i<n){
                char c=data[i++];
                if(c=='"'){
                    if(i<n && data[i]=='"'){field+='"';++i;}
                    else {closed=true;break;}
                }else field+=c;
            }
            if(!closed || (i<n && data[i]!='\t' && data[i]!='\r' && data[i]!='\n'))return false;
        }else while(i<n && data[i]!='\t' && data[i]!='\r' && data[i]!='\n')field+=data[i++];
        parsed.fields.push_back(std::move(field));++columns;
        if(parsed.fields.size()>4096)return false;
        if(i<n && data[i]=='\t'){++i;continue;}
        if(!parsed.width)parsed.width=columns;
        else if(parsed.width!=columns)return false;
        columns=0;
        if(i==n)break;
        if(data[i++]=='\r' && i<n && data[i]=='\n')++i;
        if(i==n)break;
    }
    out=std::move(parsed);return true;
}
class Grid : public Fl_Table {
    Fl_Input *editor;
    Fl_Scrollbar *scroll;
    vector<Column> columns;
    std::map<std::pair<int,int>,Appearance> looks;
    long long total=0,first=0;
    int edit_row=-1,edit_col=-1;
    long long edit_outer=-1,edit_index=-1,edit_type=99;
    string edit_path,edit_origin;
    Value edit_function;
    static constexpr int cell_height=24;
    static constexpr int header_height=26;
    static constexpr int max_cols=4096;
    int page() const {return std::max(1,std::min(1000,(h()-header_height-20)/cell_height));}
    bool styled()const {for(auto& c:columns)if(c.formatted||c.fg||c.bg)return true;return false;}
    void invalidate_style(){looks.clear();if(styled())refresh_later();}
    void position(long long p) {
        long long next=std::max(0LL,std::min(p,std::max(0LL,total-page())));
        int n=(int)std::min<long long>(page(),std::max(0LL,total-next));
        if(next!=first || rows()!=n){first=next;invalidate_style();}
        if(rows()!=n){rows(n);row_height_all(cell_height);}
        if(scroll){
            if(total<=page()){scroll->value(0,page(),0,page());scroll->deactivate();return redraw();}
            scroll->activate();
            long long range=std::max(1LL,total-page());
            int limit=(int)std::min<long long>(INT_MAX-1,range);
            int pos=(int)((long double)first*limit/range);
            int thumb=(int)std::max(1.0L,(long double)page()*limit/range);
            if(thumb>INT_MAX-limit)thumb=INT_MAX-limit;
            scroll->value(pos,thumb,0,limit+thumb);scroll->redraw();
        }
        redraw();
    }
    static long long cell_type(GuiValue v,long long i){
        long long t=gui_type(v);
        if(i<0)return t;
        if(t==0){Value item(gui_item(v,i));return gui_type(item.v);}
        return t<0?-t:99;
    }
    bool unchanged(GuiValue v)const {
        char b[4096];
        if(edit_type==7){
            if(edit_index<0)return v==edit_function.v;
            Value item(gui_item(v,edit_index));return item.v==edit_function.v;
        }
        return cell_type(v,edit_index)==edit_type &&
               gui_text(v,edit_index,b,sizeof b) && edit_origin==b;
    }
    string cell_text(int r,int c)const {
        if(c<0 || c>=(int)columns.size() || r<0 || first+r>=columns[c].length())return "";
        auto it=looks.find({r,c});
        if(it!=looks.end() && it->second.formatted)return it->second.text;
        auto& col=columns[c];return text(col.value.v,col.index(first+r));
    }
    void begin_edit(int r,int c) {
        if(modal_io)return;
        cancel();
        if(r<0||c<0||c>=(int)columns.size()||first+r>=columns[c].length())return;
        auto& col=columns[c];char b[4096];
        if(!gui_static_editable(col.path.c_str(),col.outer,col.index(first+r))){report("Read-only cell");return;}
        if(!gui_text(col.value.v,col.index(first+r),b,sizeof b))return;
        int X,Y,W,H;if(find_cell(CONTEXT_CELL,r,c,X,Y,W,H))return;
        edit_row=r;edit_col=c;edit_path=col.path;edit_outer=col.outer;edit_index=col.index(first+r);
        edit_type=cell_type(col.value.v,edit_index);edit_origin=b;
        if(edit_type==7)edit_function=Value(edit_index<0?gui_retain(col.value.v):gui_item(col.value.v,edit_index));
        auto it=looks.find({r,c});
        if(edit_type!=7 && it!=looks.end() && it->second.format_ok)editor->value(it->second.text.c_str());
        else editor->value(b);
        editor->resize(X,Y,W,H);editor->position(0,editor->size());
        editor->show();editor->take_focus();
    }
    static void event_cb(Fl_Widget*,void *p) {
        if(modal_io)return;
        auto *g=static_cast<Grid*>(p);
        if(g->callback_context()!=CONTEXT_CELL || Fl::event()!=FL_PUSH)return;
        int r=g->callback_row(),c=g->callback_col();
        if(r<0||c<0||c>=(int)g->columns.size())return;
        auto& col=g->columns[c];
        if(g->first+r>=col.length())return;
        int mouse=Fl::event_button();
        if(mouse!=FL_LEFT_MOUSE && mouse!=FL_RIGHT_MOUSE)return;
        const char *event=mouse==FL_RIGHT_MOUSE?"kr":Fl::event_clicks()?"kk":"k";
        bool action=has_attribute(col.path,event);
        string label=click_label(col.path,event);
        if(action || (!label.empty() && strcmp(event,"kk"))){
            clicks.push_back({col.path,event,col.outer,col.index(g->first+r),-1,label});refresh_later();
        }else if(mouse==FL_LEFT_MOUSE && Fl::event_clicks())g->begin_edit(r,c);
    }
    static void input_cb(Fl_Widget*,void *p) {
        if(modal_io)return;
        auto *g=static_cast<Grid*>(p);
        if(g->edit_col<0||g->edit_row<0)return;
        string path=g->edit_path,value=g->editor->value();
        long long i=g->edit_index,o=g->edit_outer;
        release_all();
        Value current(gui_column(path.c_str(),o));
        bool ok=g->unchanged(current.v);current=Value();g->cancel();
        if(ok)edit(path,o,i,value);
        else {report("Cell changed during editing; edit discarded");refresh_later();}
    }
    static void scroll_cb(Fl_Widget*,void *p) {
        auto *g=static_cast<Grid*>(p);g->cancel();
        long long range=std::max(0LL,g->total-g->page());
        double max=g->scroll->maximum();
        g->position(max>0?(long long)std::llround((long double)g->scroll->value()*range/max):0);
    }
    void navigate(int key){
        if(!rows()||!cols())return;
        int r,c,r2,c2;get_selection(r,c,r2,c2);
        long long target=first+std::max(0,r2);c=std::max(0,c2);
        if(key==FL_Up)target--;else if(key==FL_Down)target++;
        else if(key==FL_Page_Up)target-=page();else if(key==FL_Page_Down)target+=page();
        else if(key==FL_Home)target=0;else if(key==FL_End)target=total-1;
        else if(key==FL_Tab)c+=Fl::event_state(FL_SHIFT)?-1:1;
        else if(key==FL_Left)c--;else if(key==FL_Right)c++;
        if(c<0){c=cols()-1;target--;}else if(c>=cols()){c=0;target++;}
        target=std::max(0LL,std::min(total-1,target));
        if(target<first)position(target);
        else if(target>=first+rows())position(target-page()+1);
        int a,b,l,h;visible_cells(a,b,l,h);
        if(c<l||c>h){col_position(c);invalidate_style();}
        int rr=(int)(target-first);set_selection(rr,c,rr,c);redraw();
    }
    bool key_action(int key){
        string event;
        if(key==FL_Insert)event="ins";
        else if(key==FL_Delete)event="del";
        else if(key>=FL_F+1 && key<=FL_F+12)event="f"+std::to_string(key-FL_F);
        else if(Fl::event_state(FL_CTRL)){
            if(key>='A' && key<='Z')key+='a'-'A';
            if(key>='a' && key<='z')event="ctrl_"+string(1,(char)key);
        }
        if(event.empty())return false;
        int r,c,r2,c2;get_selection(r,c,r2,c2);
        if(r<0||c<0||r>=rows()||c>=cols())return false;
        auto& col=columns[c];
        if(first+r>=col.length() || !has_attribute(col.path,event.c_str()))return false;
        clicks.push_back({col.path,event,col.outer,col.index(first+r)});refresh_later();return true;
    }
    bool paste_text(const char *data,size_t n){
        if(modal_io)return false;
        Clipboard clip;
        if(!decode_tsv(data,n,clip)){report("Invalid or oversized rectangular clipboard");return false;}
        int r,c,r2,c2;get_selection(r,c,r2,c2);
        if(r<0||c<0||r>=rows()||c>=cols()||clip.width>(size_t)(cols()-c)){
            report("Paste outside table");return false;
        }
        vector<GuiEdit> edits;edits.reserve(clip.fields.size());
        for(size_t i=0;i<clip.fields.size();i++){
            auto& col=columns[c+i%clip.width];long long offset=(long long)(i/clip.width),row=first+r;
            if(row>=col.length() || offset>=col.length()-row){
                report("Paste outside existing cells");return false;
            }
            edits.push_back({col.path.c_str(),col.outer,col.index(row+offset),clip.fields[i].c_str()});
        }
        cancel();release_all();
        size_t completed=0;int ok=gui_paste_cells(edits.data(),edits.size(),&completed);
        if(ok){
            set_selection(r,c,std::min(rows()-1,r+(int)(clip.fields.size()/clip.width)-1),c+(int)clip.width-1);
            report("Pasted "+std::to_string(completed)+" cells");
        }else report("Paste: "+std::to_string(completed)+" successful; "+gui_error());
        refresh_later();return ok;
    }
    string selection_text() {
        int a,b,c,d;get_selection(a,b,c,d);
        if(a<0||b<0||c<0||d<0)return "";
        if(a>c)std::swap(a,c);if(b>d)std::swap(b,d);
        string s;
        for(int r=a;r<=c && r<rows();r++){
            if(r>a)s+='\n';
            for(int col=b;col<=d && col<cols();col++){
                if(col>b)s+='\t';
                string t=cell_text(r,col);
                if(t.find_first_of("\t\r\n\"")==string::npos)s+=t;
                else{s+='"';for(char ch:t){if(ch=='"')s+='"';s+=ch;}s+='"';}
                if(s.size()>1024*1024)return "";
            }
        }
        return s;
    }
protected:
    void draw_cell(TableContext ctx,int r,int c,int X,int Y,int W,int H) override {
        if(ctx==CONTEXT_RC_RESIZE)return;
        if(ctx!=CONTEXT_CELL && ctx!=CONTEXT_ROW_HEADER && ctx!=CONTEXT_COL_HEADER)return;
        fl_push_clip(X,Y,W,H);
        auto it=looks.find({r,c});
        Fl_Color background=FL_BACKGROUND_COLOR,foreground=FL_FOREGROUND_COLOR;
        if(ctx==CONTEXT_CELL){
            background=FL_WHITE;foreground=FL_BLACK;
            if(it!=looks.end()){
                if(it->second.bg)background=color_rgb(it->second.background);
                if(it->second.fg)foreground=color_rgb(it->second.foreground);
            }
            if(is_selected(r,c)){background=fl_rgb_color(220,235,250);foreground=FL_BLACK;}
        }
        fl_color(background);fl_rectf(X,Y,W,H);fl_color(FL_LIGHT2);fl_rect(X,Y,W,H);
        fl_color(foreground);fl_font(FL_HELVETICA,13);
        string label;
        if(ctx==CONTEXT_ROW_HEADER)label=std::to_string(first+r);
        else if(c>=0 && c<(int)columns.size())
            label=ctx==CONTEXT_COL_HEADER?columns[c].label:cell_text(r,c);
        fl_draw(label.c_str(),X+4,Y,W-8,H,FL_ALIGN_LEFT|FL_ALIGN_INSIDE);fl_pop_clip();
    }
    int handle(int ev) override {
        if(modal_io)return 0;
        if(ev==FL_MOUSEWHEEL && Fl::event_dy()){
            cancel();position(first+Fl::event_dy()*3);return 1;
        }
        if(ev==FL_KEYDOWN && Fl::event_key()==FL_Escape && editor->visible()){
            cancel();take_focus();return 1;
        }
        if(ev==FL_PASTE && !editor->visible()){
            paste_text(Fl::event_text(),(size_t)Fl::event_length());return 1;
        }
        if(ev==FL_KEYDOWN && !editor->visible()){
            int k=Fl::event_key();
            if(key_action(k))return 1;
            if((Fl::event_state(FL_CTRL)||Fl::event_state(FL_META)) && (k=='v'||k=='V')){Fl::paste(*this,1);return 1;}
            if(k==FL_Enter){int r,c,r2,c2;get_selection(r,c,r2,c2);begin_edit(r,c);return 1;}
            if((Fl::event_state(FL_CTRL)||Fl::event_state(FL_META)) && (k=='c'||k=='C')){
                string copy=selection_text();if(!copy.empty())Fl::copy(copy.data(),(int)copy.size(),1);return 1;
            }
            if((k==FL_Tab || !Fl::event_state(FL_SHIFT)) && (k==FL_Up||k==FL_Down||k==FL_Left||k==FL_Right||
                k==FL_Page_Up||k==FL_Page_Down||k==FL_Home||k==FL_End||k==FL_Tab)){navigate(k);return 1;}
        }
        int a,b,l,h;visible_cells(a,b,l,h);
        int rc=Fl_Table::handle(ev);
        int a2,b2,l2,h2;visible_cells(a2,b2,l2,h2);
        if(l!=l2||h!=h2)invalidate_style();
        return rc;
    }
public:
    Grid(int X,int Y,int W,int H):Fl_Table(X,Y,W,H),editor(nullptr),scroll(nullptr) {
        row_header(1);row_header_width(80);col_header(1);col_header_height(header_height);
        col_resize(1);when(FL_WHEN_NOT_CHANGED|FL_WHEN_RELEASE);
        callback(event_cb,this);
        editor=new Fl_Input(0,0,1,1);
        editor->when(FL_WHEN_ENTER_KEY_ALWAYS);editor->callback(input_cb,this);editor->hide();
        end();
    }
    void attach(Fl_Scrollbar *s){scroll=s;scroll->callback(scroll_cb,this);}
    void cancel(){if(editor){editor->hide();edit_row=edit_col=-1;edit_function=Value();}}
    void clear_values(){for(auto& c:columns)c.value=Value();}
    void bind(vector<Column> next) {
        if(edit_col>=0 && (edit_col>=(int)next.size() ||
           next[edit_col].path!=edit_path || next[edit_col].outer!=edit_outer || !unchanged(next[edit_col].value.v)))cancel();
        columns=std::move(next);total=0;looks.clear();
        for(auto& c:columns)total=std::max(total,c.length());
        int count=(int)std::min<size_t>(columns.size(),max_cols);
        if(cols()!=count){cols(count);col_width_all(145);}
        position(first);
    }
    void prepare(){
        looks.clear();if(!styled())return;
        int a,b,l,h;visible_cells(a,b,l,h);
        for(int r=std::max(0,a);r<=b && r<rows();r++)for(int c=std::max(0,l);c<=h && c<cols();c++){
            auto& col=columns[c];if(first+r>=col.length()||(!col.formatted&&!col.bg&&!col.fg))continue;
            Appearance p;long long i=col.index(first+r);
            if(col.formatted){char buf[4096];p.formatted=true;
                p.format_ok=gui_format(col.path.c_str(),col.outer,i,col.value.v,buf,sizeof buf);p.text=buf;}
            if(col.bg)p.bg=gui_color(col.path.c_str(),col.outer,i,col.value.v,"bg",&p.background);
            if(col.fg)p.fg=gui_color(col.path.c_str(),col.outer,i,col.value.v,"fg",&p.foreground);
            looks.emplace(std::make_pair(r,c),std::move(p));
        }
        redraw();
    }
    bool check_viewport(long long count){
        if(total!=count || rows()>page() || rows()>1000)return false;
        position(total-1);
        return first==std::max(0LL,total-page()) && first+rows()==total;
    }
    bool check_copy(){set_selection(0,0,1,1);return selection_text()=="1\t3\n2\t4";}
    bool check_paste(){
        set_selection(0,0,0,0);
        const char *s="10\t30\r\n20\t40\r\n";
        return paste_text(s,strlen(s));
    }
    void resize(int X,int Y,int W,int H) override {
        if(X==x() && Y==y() && W==w() && H==h())return;
        cancel();Fl_Table::resize(X,Y,W,H);if(editor){position(first);invalidate_style();}
    }
};

class Plot : public Fl_Widget {
    enum class Style {line,points,stem};
    struct Series {
        size_t y,x;string label;Fl_Color color;Style style;
        bool sorted,point_fg,point_bg;
    };
    struct Bucket {
        double lo=0,hi=0,first=0,last=0;
        long long start=-1,end=-1,lo_index=-1,hi_index=-1;
        bool contiguous=true;
        void add(double z,long long i){
            if(start<0){lo=hi=first=z;start=lo_index=hi_index=i;}
            else{if(z<lo){lo=z;lo_index=i;}if(z>hi){hi=z;hi_index=i;}if(i!=end+1)contiguous=false;}
            last=z;end=i;
        }
    };
    struct PointColor {Fl_Color fg=FL_BLACK,bg=FL_WHITE;bool has_bg=false;};
    struct BucketColors {PointColor point[4];};
    vector<Column> columns;
    vector<Series> series;
    string graph_path;
    vector<string> xlabels,ylabels;
    int x_ticks=0,y_ticks=0;
    double tick_left=0,tick_right=0;
    bool tick_ready=false;
    vector<vector<Bucket>> samples;
    vector<GuiPathCache> paths;
    // Allocate style storage only for series with point attributes.
    // Four representatives per pixel: first, last, min and max.
    vector<vector<BucketColors>> point_colors;
    unsigned long long styled_points=0;
    bool chart,valid=false,drag=false,values_available=false,layout_pending=false;
    Fl_Color background=FL_WHITE;
    unsigned long long scanned=0;
    double selected_x=0,selected_y=0;
    int drag_y=0;
    size_t selected=size_t(-1);long long selected_index=-1;
    string selected_path;long long selected_outer=-1,selected_middle=-1;
    double xmin=0,xmax=1,ymin=0,ymax=1,left=0,right=1,drag_left=0,drag_right=1;
    int sample_width=0,drag_x=0;
    static constexpr size_t no_x=size_t(-1);
    static double fraction(double v,double lo,double hi){
        if(lo==hi)return .5;
        double span=hi-lo;
        if(std::isfinite(span))return (v-lo)/span;
        return (v*.5-lo*.5)/(hi*.5-lo*.5);
    }
    static double interpolate(double lo,double hi,double f){return lo*(1-f)+hi*f;}
    bool coordinate(const Series& s,long long i,double& a)const{
        if(s.x==no_x){a=(double)i;return true;}
        return gui_number(columns[s.x].value.v,i,&a);
    }
    bool point(const Series& s,long long i,double& a,double& b)const{
        return coordinate(s,i,a)&&gui_number(columns[s.y].value.v,i,&b);
    }
    long long length(const Series& s)const{
        long long n=gui_count(columns[s.y].value.v);
        return s.x==no_x?n:std::min(n,gui_count(columns[s.x].value.v));
    }
    // Only monotonic, finite X columns qualify for a binary-search window.
    // Search in normalized coordinates, exactly as reduction does.
    long long bound(const Series& s,long long n,double edge,bool upper)const{
        long long low=0,high=n;
        while(low<high){
            long long mid=low+(high-low)/2;double a=0;
            coordinate(s,mid,a);
            double f=fraction(a,xmin,xmax);
            if(f<edge || (upper && f==edge))low=mid+1;else high=mid;
        }
        return low;
    }
    void reduce(int width){
        if(!values_available || !valid)return;
        width=std::max(1,std::min(4096,width));
        if(sample_width==width)return;
        sample_width=width;samples.clear();paths.clear();point_colors.clear();scanned=styled_points=0;
        // Keep the cache proportional to the screen rather than the data.
        for(auto& s:series){
            samples.emplace_back(width);paths.emplace_back();
            auto& cache=samples.back();auto& path=paths.back();long long n=length(s),begin=0,end=n;
            bool unordered_line=!s.sorted && s.style==Style::line;
            long long chunk=n>0?(n-1)/width+1:1,run=0;
            if(s.sorted){begin=bound(s,n,left,false);end=bound(s,n,right,true);}
            scanned+=(unsigned long long)(end-begin);
            for(long long i=begin;i<end;i++){
                double a,b;if(!point(s,i,a,b)){++run;continue;}
                double f=fraction(a,xmin,xmax);
                if(unordered_line)path.add(i/chunk,{f,fraction(b,ymin,ymax),i,run});
                if(f<left || f>right)continue;
                int px=std::min(width-1,std::max(0,(int)((f-left)/(right-left)*width)));
                cache[px].add(b,i);
            }
            path.finish();
            point_colors.emplace_back();
            if(!s.point_fg&&!s.point_bg)continue;
            auto& colors=point_colors.back();colors.resize(width);
            auto& col=columns[s.y];
            // Run callbacks only for retained, visible points after
            // reduction. Duplicate representatives share one result.
            for(int px=0;px<width;px++){
                const auto& b=cache[px];if(b.start<0)continue;
                long long indices[]={b.start,b.end,b.lo_index,b.hi_index};
                for(int j=0;j<4;j++){
                    auto& style=colors[px].point[j];
                    int duplicate=0;while(duplicate<j&&indices[duplicate]!=indices[j])++duplicate;
                    if(duplicate<j){style=colors[px].point[duplicate];continue;}
                    ++styled_points;style.fg=s.color;unsigned rgb;
                    if(s.point_fg&&gui_color_at(col.path.c_str(),col.outer,col.middle,indices[j],col.value.v,"fg",&rgb))
                        style.fg=color_rgb(rgb);
                    if(s.point_bg&&gui_color_at(col.path.c_str(),col.outer,col.middle,indices[j],col.value.v,"bg",&rgb)){
                        style.bg=color_rgb(rgb);style.has_bg=true;
                    }
                }
            }
        }
    }
    struct Area {int L,R,T,B;};
    Area area()const {return {x()+65,x()+w()-15,y()+28,y()+h()-35};}
    bool pixel_at(double q,double z,const Area& a,int& X,int& Y)const{
        double f=fraction(q,xmin,xmax);if(f<left||f>right)return false;
        X=a.L+(int)((f-left)/(right-left)*std::max(0,a.R-a.L-1));
        Y=a.B-(int)(fraction(z,ymin,ymax)*(a.B-a.T));return true;
    }
    bool pixel(const Series& s,long long i,const Area& a,int& X,int& Y)const{
        double q,z;return point(s,i,q,z)&&pixel_at(q,z,a,X,Y);
    }
    bool pick(int X,int Y,const char *event,bool notify=true){
        Area a=area();if(!values_available||!valid||a.R<=a.L||a.B<=a.T||X<a.L-4||X>a.R+4||Y<a.T-4||Y>a.B+4)return false;
        reduce(a.R-a.L);
        int px=(int)((long long)(X-a.L)*sample_width/std::max(1,a.R-a.L));
        int radius=2+(int)((long long)12*sample_width/std::max(1,a.R-a.L));
        int best=12*12+1;size_t chosen=size_t(-1);long long index=-1;
        for(size_t c=0;c<samples.size();c++){
            for(int j=std::max(0,px-radius);j<std::min(sample_width,px+radius+1);j++){
                const auto& b=samples[c][j];if(b.start<0)continue;
                for(long long i:{b.start,b.end,b.lo_index,b.hi_index}){
                    int q,z;if(!pixel(series[c],i,a,q,z))continue;
                    int dx=X-q,dy=Y-z;if(std::abs(dx)>12||std::abs(dy)>12)continue;
                    int distance=dx*dx+dy*dy;
                    if(distance<best){best=distance;chosen=c;index=i;}
                }
            }
        }
        if(chosen==size_t(-1)){selected=size_t(-1);selected_index=-1;selected_path.clear();redraw();return false;}
        selected=chosen;selected_index=index;
        const auto& col=columns[series[chosen].y];selected_path=col.path;selected_outer=col.outer;selected_middle=col.middle;
        point(series[chosen],index,selected_x,selected_y);
        char b[160];snprintf(b,sizeof b,"[%lld] x=%.8g y=%.8g",index,selected_x,selected_y);
        string popup;
        if(notify){
            string label=event?click_label(col.path,event):"";
            string detail=b;
            if(col.formatted){
                char formatted[4096];
                gui_format_at(col.path.c_str(),col.outer,col.middle,index,col.value.v,formatted,sizeof formatted);
                detail+=" "+string(formatted);
            }
            if(!label.empty())popup=label+" "+detail;
            else report(series[chosen].label+" "+detail);
        }
        redraw();
        if(notify && event && (!popup.empty() || has_attribute(col.path,event))){
            clicks.push_back({col.path,event,col.outer,col.index(index),col.middle,popup});refresh_later();return true;
        }
        return false;
    }
    void add_series(size_t y,size_t x,const string& default_style,const string& graph_path){
        const Fl_Color colors[]={FL_BLUE,FL_RED,FL_DARK_GREEN,FL_MAGENTA,FL_DARK_CYAN};
        auto& c=columns[y];Fl_Color color=colors[series.size()%5];
        Value fg(gui_attr(c.path.c_str(),"fg"));unsigned rgb;
        bool constant=fg.v && gui_type(fg.v)!=7 && gui_color_at(c.path.c_str(),c.outer,c.middle,-1,c.value.v,"fg",&rgb);
        if(constant)color=color_rgb(rgb);
        Value bg(gui_attr(c.path.c_str(),"bg"));
        bool point_fg=c.fg&&!constant;
        // A scalar graph background remains the canvas; child and
        // indexed/function backgrounds describe visible point markers.
        bool point_bg=c.bg&&(c.path!=graph_path||gui_type(bg.v)!=1);
        string configured=attribute(c.path,"style");
        if(configured.empty())configured=default_style;
        Style mode=x==no_x?Style::line:Style::points;
        if(configured=="line")mode=Style::line;
        else if(configured=="points")mode=Style::points;
        else if(configured=="stem")mode=Style::stem;
        series.push_back({y,x,c.label,color,mode,true,point_fg,point_bg});
    }
    void viewport(double l,double r){
        double span=std::max(1.e-9,std::min(1.,r-l));
        double next=std::max(0.,std::min(1.-span,l)),end=next+span;
        if(left==next && right==end)return;
        left=next;right=end;sample_width=0;prepare();
    }
public:
    Plot(int X,int Y,int W,int H,bool c):Fl_Widget(X,Y,W,H),chart(c){}
    void clear_values(){values_available=false;drag=false;for(auto& c:columns)c.value=Value();}
    void prepare(){
        layout_pending=false;
        Area a=area();
        if(a.R>a.L && a.B>a.T){
            reduce(a.R-a.L);
            int nx=(a.R-a.L)>=420?4:(a.R-a.L)>=220?2:1,ny=(a.B-a.T)>=120?4:1;
            if(values_available && valid && (!tick_ready || nx!=x_ticks || ny!=y_ticks || tick_left!=left || tick_right!=right)){
                x_ticks=nx;y_ticks=ny;tick_left=left;tick_right=right;tick_ready=true;
                auto labels=[&](vector<string>& out,int ticks,double lo,double hi,double l,double r,const char* name){
                    out.clear();bool custom=has_attribute(graph_path,name);
                    for(int i=0;i<=ticks;i++){
                        if(lo==hi && i!=0)break;
                        double f=lo==hi?.5:(double)i/ticks,v=interpolate(lo,hi,l+(r-l)*f);
                        char label[256];
                        if(!custom || !gui_axis_format(graph_path.c_str(),name,v,label,sizeof label))
                            snprintf(label,sizeof label,"%.5g",v);
                        out.emplace_back(label);
                    }
                };
                labels(xlabels,nx,xmin,xmax,left,right,"xf");
                labels(ylabels,ny,ymin,ymax,0,1,"yf");
            }
        }
        redraw();
    }
    void resize(int X,int Y,int W,int H) override{
        bool changed=W!=w() || H!=h();Fl_Widget::resize(X,Y,W,H);
        // During a data refresh Pane::prepare runs after final layout;
        // avoid reducing a large series at intermediate widget widths.
        if(changed && !layout_pending)prepare();
    }
    void bind(vector<Column> c,const string& path,bool independent){
        double old_min=xmin,old_max=xmax;bool old_valid=valid;
        columns=std::move(c);series.clear();samples.clear();paths.clear();point_colors.clear();valid=false;sample_width=0;
        graph_path=path;tick_ready=false;xlabels.clear();ylabels.clear();
        values_available=true;layout_pending=true;
        background=FL_WHITE;unsigned rgb;
        Value bg(gui_attr(path.c_str(),"bg"));
        if(gui_type(bg.v)==1 && gui_color(path.c_str(),-1,-1,nullptr,"bg",&rgb))background=color_rgb(rgb);
        string style=attribute(path,"style");
        if(independent){
            for(size_t i=0;i+1<columns.size() && series.size()<32;i+=2)add_series(i+1,i,style,path);
        }else if(!chart && columns.size()>=2){
            // (x;y) or (x;y1;y2;...) and dictionary columns in the same order.
            for(size_t i=1;i<std::min<size_t>(columns.size(),33);i++)add_series(i,0,style,path);
        }else for(size_t i=0;i<std::min<size_t>(columns.size(),32);i++)add_series(i,no_x,style,path);
        bool stem=false;
        for(auto& s:series){
            double previous=0;bool have_x=false;
            for(long long i=0,n=length(s);i<n;i++){
                double a,b;
                if(!coordinate(s,i,a)){s.sorted=false;continue;}
                if(have_x && a<previous)s.sorted=false;
                previous=a;have_x=true;
                if(!gui_number(columns[s.y].value.v,i,&b))continue;
                if(!valid){xmin=xmax=a;ymin=ymax=b;valid=true;}
                else{xmin=std::min(xmin,a);xmax=std::max(xmax,a);ymin=std::min(ymin,b);ymax=std::max(ymax,b);}
                if(s.style==Style::stem)stem=true;
            }
        }
        if(stem){ymin=std::min(ymin,0.);ymax=std::max(ymax,0.);}
        if(!old_valid || old_min!=xmin || old_max!=xmax){left=0;right=1;}
        selected=size_t(-1);
        for(size_t i=0;i<series.size();i++){
            auto& col=columns[series[i].y];
            if(col.path==selected_path && col.outer==selected_outer && col.middle==selected_middle &&
               point(series[i],selected_index,selected_x,selected_y)){selected=i;break;}
        }
        if(selected==size_t(-1)){selected_path.clear();selected_index=-1;}
        redraw();
    }
    bool check_cache(){
        if(!valid || series.size()!=1)return false;
        reduce(40);
        if(samples.size()!=1 || samples[0].size()!=40)return false;
        size_t used=0;for(auto& b:samples[0])if(b.start>=0)used++;
        if(used!=3)return false;
        // A second paint at the same width must reuse the reduced samples.
        auto *p=samples[0].data();reduce(40);
        if(p!=samples[0].data())return false;
        Area a=area();int X,Y;
        if(!pixel(series[0],1,a,X,Y))return false;
        pick(X,Y,nullptr,false);
        if(selected!=0 || selected_index!=1)return false;
        // A resize while the evaluator is suspended must preserve the cache
        // without consulting released values or rebuilding from empty data.
        auto count=scanned;auto *cache=samples[0].data();
        clear_values();resize(x(),y(),w()+40,h());
        return samples[0].data()==cache && scanned==count &&
               selected_index==1 && !pick(X,Y,nullptr,false);
    }
    bool check_independent(){
        if(!valid || series.size()!=2 || series[0].x!=0 || series[0].y!=1 ||
           series[1].x!=2 || series[1].y!=3 || series[0].label!="First" ||
           series[0].style!=Style::line || series[1].style!=Style::stem ||
           series[0].color!=color_rgb(0xff0000) || background!=color_rgb(0x333333) ||
           ymin!=0 || ymax!=50)return false;
        Area a=area();int X,Y;
        if(!pixel(series[0],1,a,X,Y))return false;
        if(!pick(X,Y,"k")||selected_path!=".k.named.a"||selected_outer!=1||selected_index!=1)return false;
        return true;
    }
    bool check_unnamed(){
        if(!valid||series.size()!=2||series[0].x!=0||series[0].y!=1||
           series[1].x!=2||series[1].y!=3||columns[series[1].y].outer!=1||
           columns[series[1].y].middle!=1||xmin!=0||xmax!=4||ymin!=10||ymax!=50)return false;
        Area a=area();int X,Y;
        if(!pixel(series[1],1,a,X,Y)||!pick(X,Y,"k")||
           selected_outer!=1||selected_middle!=1||selected_index!=1)return false;
        return true;
    }
    bool check_point_colors(){
        if(!valid||series.size()!=1||!series[0].point_fg||!series[0].point_bg)return false;
        // Force many source rows into a one-pixel bucket. Only its
        // distinct representatives may run the presentation callbacks.
        reduce(1);
        if(scanned!=10000||styled_points!=2||point_colors.size()!=1||point_colors[0].size()!=1)return false;
        auto& b=point_colors[0][0];
        if(b.point[0].fg!=color_rgb(0xff0000)||b.point[1].fg!=color_rgb(0x0000ff)||
           !b.point[0].has_bg||b.point[0].bg!=color_rgb(0xffffff))return false;
        auto *cache=point_colors[0].data();auto count=styled_points;
        clear_values();resize(x(),y(),w()+40,h());
        return point_colors[0].data()==cache&&styled_points==count;
    }
    bool check_zoom(){
        if(xlabels.empty()||xlabels.front()!="X"||ylabels.empty()||ylabels.front()!="0")return false;
        if(!valid || series.size()!=2 || !series[0].sorted || series[1].sorted ||
           series[0].style!=Style::line || series[1].style!=Style::line ||
           paths[1].points.size()!=3 || paths[1].points[0].index!=0 ||
           paths[1].points[1].index!=1 || paths[1].points[0].x<=paths[1].points[1].x)return false;
        viewport(.99,1);
        if(xlabels.empty()||xlabels.back()!="X"||scanned>1010||scanned<995)return false;
        long long start=-1,end=-1;
        for(auto& b:samples[0])if(b.start>=0){if(start<0)start=b.start;end=b.end;}
        return start==99000 && end==99999;
    }
    bool check_duplicates(){
        if(!valid||series.size()!=1||!series[0].sorted)return false;
        return bound(series[0],4,.5,false)==1 && bound(series[0],4,.5,true)==3;
    }
    bool check_gaps(){
        if(!valid || series.size()!=1 || series[0].style!=Style::line ||
           xmin!=0 || xmax!=4 || ymin!=1 || ymax!=4)return false;
        reduce(1);const auto& b=samples[0][0];
        return b.start==0 && b.end==4 && b.lo==1 && b.hi==4 && !b.contiguous;
    }
    int handle(int ev) override{
        if(modal_io || !values_available)return 0;
        if(!valid)return Fl_Widget::handle(ev);
        int L=x()+65,W=std::max(1,w()-80);
        if(ev==FL_MOUSEWHEEL){
            double f=std::max(0.,std::min(1.,(Fl::event_x()-L)/(double)W));
            double anchor=left+(right-left)*f;
            double span=std::max(1.e-9,std::min(1.,(right-left)*std::pow(1.25,Fl::event_dy())));
            viewport(anchor-span*f,anchor+span*(1-f));return 1;
        }
        if(ev==FL_PUSH && Fl::event_button()==FL_RIGHT_MOUSE){
            pick(Fl::event_x(),Fl::event_y(),"kr");return 1;
        }
        if(ev==FL_PUSH && Fl::event_button()==FL_LEFT_MOUSE){
            if(Fl::event_clicks()){
                if(!pick(Fl::event_x(),Fl::event_y(),"kk"))viewport(0,1);
                return 1;
            }
            drag=true;drag_x=Fl::event_x();drag_y=Fl::event_y();drag_left=left;drag_right=right;return 1;
        }
        if(ev==FL_DRAG && drag){
            if(std::abs(drag_x-Fl::event_x())<=4 && std::abs(drag_y-Fl::event_y())<=4)return 1;
            double shift=(drag_x-Fl::event_x())*(drag_right-drag_left)/W;
            viewport(drag_left+shift,drag_right+shift);return 1;
        }
        if(ev==FL_RELEASE && drag){
            drag=false;
            if(std::abs(drag_x-Fl::event_x())<=4 && std::abs(drag_y-Fl::event_y())<=4){
                viewport(drag_left,drag_right);pick(Fl::event_x(),Fl::event_y(),"k");
            }
            return 1;
        }
        return Fl_Widget::handle(ev);
    }
    void draw() override {
        fl_push_clip(x(),y(),w(),h());fl_color(background);fl_rectf(x(),y(),w(),h());
        int L=x()+65,R=x()+w()-15,T=y()+28,B=y()+h()-35;
        if(R<=L||B<=T){fl_pop_clip();return;}
        Fl_Color ink=fl_contrast(FL_BLACK,background);
        if(!valid){fl_color(ink);fl_draw("No numeric data",L,T);fl_pop_clip();return;}
        // No interpreter reads or sample rebuilds in paint, even if a
        // modal debugger prompt has released the owning K snapshots.
        auto py=[&](double v){return B-(int)(fraction(v,ymin,ymax)*(B-T));};
        fl_font(FL_HELVETICA,11);
        int ticks=y_ticks;
        for(int i=0;i<(int)ylabels.size();i++){
            if(ymin==ymax && i!=0)continue;
            double f=ymin==ymax?.5:(double)i/ticks;
            int Y=B-(int)(f*(B-T));
            fl_color(fl_color_average(ink,background,.17f));fl_line(L,Y,R,Y);
            fl_color(ink);
            fl_push_clip(x()+2,T-12,L-x()-4,B-T+24);
            fl_draw(ylabels[i].c_str(),x()+4,Y+(i==ticks?8:0));
            fl_pop_clip();
        }
        ticks=x_ticks;
        for(int i=0;i<(int)xlabels.size();i++){
            if(xmin==xmax && i!=0)continue;
            double f=xmin==xmax?.5:(double)i/ticks;
            int X=L+(int)(f*(R-L));
            fl_color(fl_color_average(ink,background,.17f));fl_line(X,T,X,B);
            fl_color(ink);const char* label=xlabels[i].c_str();
            int width=(int)fl_width(label);fl_draw(label,std::max(L,std::min(R-width,X-width/2)),B+18);
        }
        fl_color(ink);fl_line(L,T,L,B,R,B);
        int legend=L;
        for(size_t c=0;c<samples.size();c++){
            fl_color(series[c].color);
            if(legend<R-20){fl_draw(series[c].label.c_str(),legend,y()+16);legend+=(int)fl_width(series[c].label.c_str())+18;}
            bool unordered_line=!series[c].sorted && series[c].style==Style::line;
            if(unordered_line){
                const auto& points=paths[c].points;
                auto px=[&](double v){return L+(int)((v-left)/(right-left)*std::max(0,R-L-1));};
                auto norm_y=[&](double v){return B-(int)(v*(B-T));};
                fl_push_clip(L,T,R-L+1,B-T+1);
                for(size_t i=0;i<points.size();++i){
                    const auto& p=points[i];
                    if(p.x>=left&&p.x<=right)fl_rectf(px(p.x)-1,norm_y(p.y)-1,3,3);
                    if(!i||points[i-1].run!=p.run)continue;
                    double a=points[i-1].x,b=points[i-1].y,q=p.x,z=p.y;
                    if(gui_clip_path(left,right,a,b,q,z))fl_line(px(a),norm_y(b),px(q),norm_y(z));
                }
                fl_pop_clip();
            }
            int lastx=0,lasty=0;long long last=-2;
            for(int px=0;px<sample_width;px++){
                const auto& b=samples[c][px];if(b.start<0)continue;
                int X=L+(int)((long long)px*(R-L)/sample_width),Y=py(b.last);
                if(series[c].style==Style::stem)
                    fl_line(X,py(std::min(0.,b.lo)),X,py(std::max(0.,b.hi)));
                else if(!unordered_line){
                    if(b.lo==b.hi)fl_rectf(X-1,Y-1,3,3);
                    else fl_line(X,py(b.lo),X,py(b.hi));
                }
                // Connect adjacent original indices only on the ordered path.
                if(!unordered_line && series[c].style==Style::line && last+1==b.start)fl_line(lastx,lasty,X,py(b.first));
                if(c<point_colors.size()&&!point_colors[c].empty()){
                    double ys[]={b.first,b.last,b.lo,b.hi};
                    long long ids[]={b.start,b.end,b.lo_index,b.hi_index};
                    for(int j=0;j<4;j++){
                        int duplicate=0;while(duplicate<j&&ids[duplicate]!=ids[j])++duplicate;
                        if(duplicate<j)continue;
                        const auto& style=point_colors[c][px].point[j];int z=py(ys[j]);
                        if(series[c].style==Style::stem){fl_color(style.fg);fl_line(X,py(0),X,z);}
                        if(style.has_bg){fl_color(style.bg);fl_rectf(X-3,z-3,7,7);}
                        fl_color(style.fg);fl_rectf(X-1,z-1,3,3);
                    }
                    fl_color(series[c].color);
                }
                last=b.contiguous?b.end:-2;lastx=X;lasty=Y;
            }
        }
        if(selected<series.size()){
            int X,Y;if(pixel_at(selected_x,selected_y,area(),X,Y)){
                fl_color(ink);fl_rect(X-5,Y-5,11,11);
                fl_color(series[selected].color);fl_rectf(X-2,Y-2,5,5);
            }
        }
        fl_pop_clip();
    }
};

// A layout is a tree of alternating vertical/horizontal groups. Its leaves
// name immediate children only. Widget creation is bounded independently of
// the size of the underlying K values.
struct Arrangement {
    string name;
    vector<Arrangement> children;
    bool horizontal=false;
    string signature() const {
        if(!name.empty())return std::to_string(name.size())+":"+name;
        string s=horizontal?"H(":"V(";
        for(auto& child:children)s+=child.signature();
        return s+")";
    }
};
static bool arrange(GuiValue v,Arrangement& out,bool horizontal,
                    const std::set<string>& keys,std::set<string>& used,int depth){
    if(depth>32)return false;
    long long t=gui_type(v);
    if(t==4){
        out.name=text(v);
        return keys.count(out.name)&&used.insert(out.name).second;
    }
    if(t!=0 && t!=-4)return false;
    if(gui_count(v)>256)return false;
    out.horizontal=horizontal;
    for(long long i=0;i<gui_count(v);i++){
        Value item(gui_item(v,i));Arrangement child;
        if(!arrange(item.v,child,!horizontal,keys,used,depth+1))return false;
        out.children.push_back(std::move(child));
    }
    return true;
}
class Pane : public Fl_Group {
    static constexpr int gap=6;
    Fl_Box *heading=nullptr,*message=nullptr;
    Fl_Input *field=nullptr;
    bool scalar=false;
    Fl_Scrollbar *scroll=nullptr;
    vector<Fl_Button*> controls;
    vector<string> options,button_paths;
    std::map<string,Pane*> children_by_name;
    Arrangement layout;
    string layout_sig;
    int depth;
    int control_count=0;
    static int extent(const string& path,const char *attr,int fallback){
        Value v(gui_attr(path.c_str(),attr));double n;
        // Width and height are character/line units, bounded for desktop use.
        if(gui_type(v.v)==1 && gui_number(v.v,0,&n) && n>0)
            return std::max(fallback,(int)std::min(n,200.0)*(!strcmp(attr,"x")?8:24));
        return fallback;
    }
    void reset_widgets(){
        clear();heading=nullptr;message=nullptr;scroll=nullptr;grid=nullptr;plot=nullptr;field=nullptr;scalar=false;
        controls.clear();options.clear();button_paths.clear();children_by_name.clear();layout_sig.clear();control_count=0;
    }
    std::pair<int,int> measure(const Arrangement& a) const {
        if(!a.name.empty()){
            auto it=children_by_name.find(a.name);
            return it==children_by_name.end()?std::make_pair(0,0):std::make_pair(it->second->pref_w,it->second->pref_h);
        }
        int W=0,H=0;
        for(auto& c:a.children){
            auto d=measure(c);
            if(a.horizontal){W+=d.first;H=std::max(H,d.second);}
            else{W=std::max(W,d.first);H+=d.second;}
        }
        int extra=gap*std::max(0,(int)a.children.size()-1);
        return a.horizontal?std::make_pair(W+extra,H):std::make_pair(W,H+extra);
    }
    void place(const Arrangement& a,int X,int Y,int W,int H){
        if(!a.name.empty()){
            auto it=children_by_name.find(a.name);
            if(it!=children_by_name.end())it->second->resize(X,Y,W,H);
            return;
        }
        auto d=measure(a);int count=(int)a.children.size();
        if(!count)return;
        int extra=std::max(0,a.horizontal?W-d.first:H-d.second);
        int start=a.horizontal?X:Y;
        for(int i=0;i<count;i++){
            auto size=measure(a.children[i]);
            int length=(a.horizontal?size.first:size.second)+extra*(i+1)/count-extra*i/count;
            if(a.horizontal)place(a.children[i],start,Y,length,H);
            else place(a.children[i],X,start,W,length);
            start+=length+gap;
        }
    }
    vector<Column> columns(GuiValue root){
        vector<Column> result;
        if(gui_type(root)==5){
            for(long long i=0;i<std::min(4096LL,gui_count(root));i++){
                const char *k=gui_key(root,i);if(!k)continue;
                string p=path+"."+k;
                string label=label_for(p,k);
                result.emplace_back(p,label,gui_read(p.c_str()));
            }
        }else if(gui_type(root)==0){
            bool matrix=false;
            for(long long i=0;i<std::min(4096LL,gui_count(root));i++){
                Value v(gui_item(root,i));long long t=gui_type(v.v);
                if(t<=0 && t!=-3){matrix=true;break;}
            }
            if(matrix)for(long long i=0;i<std::min(4096LL,gui_count(root));i++)
                result.emplace_back(path,std::to_string(i),gui_item(root,i),i);
            else result.emplace_back(path,label_for(path,path),gui_read(path.c_str()));
        }else result.emplace_back(path,label_for(path,path),gui_read(path.c_str()));
        return result;
    }
    // Named pairs and unnamed lists of pairs have distinct source
    // paths: (1;row) for a child or (pair;1;row) for an unnamed trace.
    // Flat (x;y1;y2;...) remains the shared-X representation.
    bool independent_columns(GuiValue root,vector<Column>& result){
        long long t=gui_type(root);
        if((t!=5&&t!=0)||!gui_count(root))return false;
        // A flat matrix cannot be mistaken for a pair of coordinate vectors.
        for(long long i=0;i<std::min(32LL,gui_count(root));i++){
            string p=path,label=std::to_string(i);
            Value pair;
            if(t==5){
                const char *key=gui_key(root,i);if(!key){result.clear();return false;}
                p+="."+string(key);label=label_for(p,key);pair=Value(gui_read(p.c_str()));
            }else pair=Value(gui_item(root,i));
            if(gui_type(pair.v)!=0 || gui_count(pair.v)!=2){result.clear();return false;}
            Value xv(gui_item(pair.v,0)),yv(gui_item(pair.v,1));
            auto sequence=[](GuiValue v){long long t=gui_type(v);return t==0||t==-1||t==-2;};
            if(!sequence(xv.v)||!sequence(yv.v)){result.clear();return false;}
            result.emplace_back(p,label,xv.v,t==5?0:i,t==5?-1:0);xv.v=nullptr;
            result.emplace_back(p,label,yv.v,t==5?1:i,t==5?-1:1);yv.v=nullptr;
        }
        return true;
    }
    static void field_cb(Fl_Widget *w,void *p){
        auto *d=static_cast<Pane*>(p);
        if(modal_io)return;
        string value=static_cast<Fl_Input*>(w)->value();
        edit(d->path,-1,-1,value);
    }
    static void control_cb(Fl_Widget *w,void *p){
        auto *d=static_cast<Pane*>(p);
        auto it=std::find(d->controls.begin(),d->controls.end(),w);
        if(it==d->controls.end())return;
        if(d->kind=="button"){action(d->button_paths[it-d->controls.begin()]);return;}
        if(d->kind=="radio")edit(d->path,-1,-1,d->options[it-d->controls.begin()]);
        else edit(d->path,-1,d->control_count<0?-1:it-d->controls.begin(),
                  static_cast<Fl_Button*>(w)->value()?"1":"0");
    }
    int field_space() const {return std::max(1,w()-2*gap);}
    int field_label_width() const {
        if(!heading->visible())return 0;
        fl_font(FL_HELVETICA_BOLD,14);
        return (int)fl_width(heading->label())+12;
    }
    void layout_field(int label_width,int edit_width){
        int X=x()+gap,Y=y()+gap;
        if(heading->visible())heading->resize(X,Y,label_width,25);
        field->resize(X+label_width,Y,edit_width,25);
    }
    void align_fields(){
        // Placement is complete: use the narrowest scalar pane and the
        // widest label among this form's immediate scalar children. This
        // keeps both edges aligned in a vertical group and equal widths
        // even across horizontal groups or different ..x hints. A hidden
        // label reserves the same space; nested forms align independently.
        int count=0,width=INT_MAX,label=0;
        for(auto& child:children_by_name){
            Pane *p=child.second;
            if(!p->scalar||!p->field)continue;
            ++count;width=std::min(width,p->field_space());
            label=std::max(label,p->field_label_width());
        }
        if(count<2)return;
        label=std::min(width/2,label);
        for(auto& child:children_by_name){
            Pane *p=child.second;
            if(p->scalar&&p->field)p->layout_field(label,width-label);
        }
    }
    void layout_widgets(){
        int X=x()+gap,Y=y()+gap,W=std::max(1,w()-2*gap),H=std::max(1,h()-2*gap);
        if(scalar&&field){
            int lw=std::min(W/2,field_label_width());
            layout_field(lw,W-lw);
            return;
        }
        if(heading&&heading->visible()){heading->resize(X,Y,W,22);Y+=24;H=std::max(1,H-24);}
        if(grid){grid->resize(X,Y,std::max(1,W-20),H);scroll->resize(X+W-20,Y,20,H);}
        if(plot)plot->resize(X,Y,W,H);
        if(message)message->resize(X,Y,W,H);
        if(kind=="form"){place(layout,X,Y,W,H);align_fields();}
        for(size_t i=0;i<controls.size();i++)controls[i]->resize(X,Y+26*(int)i,W,25);
    }
public:
    string path,kind;
    Grid *grid=nullptr;Plot *plot=nullptr;
    int pref_w=180,pref_h=76;
    Pane(string p,int d):Fl_Group(0,0,180,76),depth(d),path(std::move(p)){end();resizable(nullptr);}
    void clear_values(){
        if(grid)grid->clear_values();if(plot)plot->clear_values();
        for(auto& p:children_by_name)p.second->clear_values();
    }
    void cancel_edits(){if(grid)grid->cancel();for(auto& p:children_by_name)p.second->cancel_edits();}
    void prepare(){if(grid)grid->prepare();if(plot)plot->prepare();for(auto& p:children_by_name)p.second->prepare();}
    bool check_buttons(){return controls.size()==2 && button_paths.size()==2 && button_paths[0]==path+".up" && button_paths[1]==path+".down";}
    bool check_color_label(bool colored){
        if(!heading||heading->visible()||strcmp(heading->label(),""))return false;
        if(kind=="form")return color()==(colored?color_rgb(0x333333):FL_BACKGROUND_COLOR);
        if(controls.size()!=1||strcmp(controls[0]->label(),""))return false;
        return controls[0]->color()==(colored?color_rgb(0x333333):FL_BACKGROUND_COLOR)&&
               controls[0]->labelcolor()==(colored?color_rgb(0xff0000):FL_FOREGROUND_COLOR);
    }
    Fl_Input* editbox() const {return scalar?field:nullptr;}
    Pane* child(const string& name){auto it=children_by_name.find(name);return it==children_by_name.end()?nullptr:it->second;}
    void update(){
        Value root(gui_read(path.c_str()));
        string k=root.v?gui_class(path.c_str()):"error";
        if(k=="form" && (depth>=24 || gui_type(root.v)!=5))k="unsupported";
        if(k!=kind){reset_widgets();kind=k;}
        auto *old=Fl_Group::current();Fl_Group::current(this);
        string label=label_for(path,path.substr(path.rfind('.')+1));
        if(!heading){heading=new Fl_Box(0,0,1,1);heading->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);heading->labelfont(FL_BOLD);}
        heading->copy_label(label.c_str());
        if(label.empty())heading->hide();else heading->show();
        copy_tooltip(attribute(path,"h").c_str());
        // Container and native control styling is prepared before paint.
        // Grid and plot numeric attributes retain their cell/series meaning.
        unsigned rgb;Fl_Color pane_bg=FL_BACKGROUND_COLOR,pane_fg=FL_FOREGROUND_COLOR;
        bool whole=kind=="form"||kind=="button"||kind=="check"||kind=="radio";
        // A check vector's attributes are indexed per control; only a
        // scalar background also applies to the surrounding pane.
        auto panel_color=[&](const char *name,Fl_Color fallback){
            Value a(gui_attr(path.c_str(),name));
            if(!whole||gui_type(a.v)!=1)return fallback;
            return gui_color(path.c_str(),-1,-1,root.v,name,&rgb)?color_rgb(rgb):fallback;
        };
        pane_bg=panel_color("bg",pane_bg);pane_fg=panel_color("fg",pane_fg);
        color(pane_bg);box(whole&&pane_bg!=FL_BACKGROUND_COLOR?FL_FLAT_BOX:FL_NO_BOX);
        heading->labelcolor(pane_fg);
        pref_w=180;pref_h=76;
        long long rt=gui_type(root.v);
        bool atom=kind=="data" && ((rt>=1 && rt<=4) || rt==-3);
        if(atom!=scalar){
            if(!atom){remove(field);delete field;field=nullptr;}
            scalar=atom;
            if(grid){remove(grid);delete grid;grid=nullptr;remove(scroll);delete scroll;scroll=nullptr;}
        }
        if(atom){
            // A scalar is a label and an edit box side by side, not a table.
            if(!field){
                field=new Fl_Input(0,0,1,1);field->when(FL_WHEN_ENTER_KEY_ALWAYS);
                field->callback(field_cb,this);
            }
            if(label.empty())heading->hide();else heading->show();
            string shown=text(root.v);
            if(has_attribute(path,"f")){
                char buf[4096];
                if(gui_format(path.c_str(),-1,-1,root.v,buf,sizeof buf))shown=buf;
            }
            if(Fl::focus()!=field)field->value(shown.c_str());
            field->readonly(!gui_static_editable(path.c_str(),-1,-1));
            Fl_Color bg=FL_WHITE,fg=FL_BLACK;
            if(gui_color(path.c_str(),-1,-1,root.v,"bg",&rgb))bg=color_rgb(rgb);
            if(gui_color(path.c_str(),-1,-1,root.v,"fg",&rgb))fg=color_rgb(rgb);
            field->color(bg);field->textcolor(fg);
            pref_w=260;pref_h=36;
        }else if(kind=="data"){
            if(!grid){grid=new Grid(0,0,180,100);scroll=new Fl_Scrollbar(180,0,20,100);scroll->type(FL_VERTICAL);grid->attach(scroll);}
            grid->bind(columns(root.v));
            pref_w=grid->cols()>1?310:220;pref_h=gui_count(root.v)>1||grid->cols()>1?180:90;
        }else if(kind=="chart"||kind=="plot"){
            if(!plot)plot=new Plot(0,0,340,220,kind=="chart");
            vector<Column> items;
            bool independent=kind=="plot" && independent_columns(root.v,items);
            if(!independent)items=columns(root.v);
            plot->bind(std::move(items),path,independent);pref_w=360;pref_h=260;
        }else if(kind=="form"){
            std::set<string> keys,used;Arrangement fallback;
            for(long long i=0;i<std::min(256LL,gui_count(root.v));i++){
                const char *key=gui_key(root.v,i);if(!key)continue;
                keys.insert(key);Arrangement leaf;leaf.name=key;fallback.children.push_back(std::move(leaf));
            }
            Value a(gui_attr(path.c_str(),"a"));Arrangement next;
            if(!a.v || gui_type(a.v)==6 || !arrange(a.v,next,false,keys,used,0))next=std::move(fallback);
            string sig=next.signature();
            if(sig!=layout_sig){
                for(auto& p:children_by_name){remove(p.second);delete p.second;}
                children_by_name.clear();layout=std::move(next);layout_sig=sig;
                std::vector<const Arrangement*> todo{&layout};
                while(!todo.empty()){
                    auto *part=todo.back();todo.pop_back();
                    if(!part->name.empty()){
                        Fl_Group::current(this);
                        children_by_name[part->name]=new Pane(path+"."+part->name,depth+1);
                    }else for(auto& c:part->children)todo.push_back(&c);
                }
            }
            for(auto& p:children_by_name)p.second->update();
            auto d=measure(layout);pref_w=std::max(180,d.first+2*gap);pref_h=std::max(76,d.second+36);
        }else if(kind=="button"||kind=="radio"||kind=="check"){
            vector<string> next,paths;int shape=0;
            if(kind=="button"){
                shape=-1;
                if(gui_type(root.v)==5){
                    for(long long i=0;i<std::min(512LL,gui_count(root.v));i++){
                        const char *key=gui_key(root.v,i);if(!key)continue;
                        string p=path+"."+key,l=label_for(p,key);
                        next.push_back(l);paths.push_back(p);
                    }
                }else{next.push_back(label);paths.push_back(path);}
            }
            else if(kind=="radio" && gui_type(root.v)==4){
                Value a(gui_attr(path.c_str(),"o"));
                if(gui_type(a.v)==-4)for(long long i=0;i<std::min(512LL,gui_count(a.v));i++)next.push_back(text(a.v,i));
            }else if(kind=="check" && gui_type(root.v)==1){next.push_back(label);shape=-1;}
            else if(kind=="check" && gui_type(root.v)==-1){
                shape=(int)std::min(512LL,gui_count(root.v));
                for(int i=0;i<shape;i++)next.push_back(std::to_string(i));
            }
            if(next!=options || paths!=button_paths || shape!=control_count){
                for(auto *b:controls){remove(b);delete b;}controls.clear();options=next;button_paths=paths;control_count=shape;
                for(auto& option:options){
                    Fl_Button *b=kind=="check"?static_cast<Fl_Button*>(new Fl_Check_Button(0,0,1,1)):
                        kind=="radio"?static_cast<Fl_Button*>(new Fl_Round_Button(0,0,1,1)):new Fl_Button(0,0,1,1);
                    if(kind=="radio")b->type(FL_RADIO_BUTTON);
                    b->copy_label(option.c_str());b->callback(control_cb,this);controls.push_back(b);
                }
            }
            for(size_t i=0;i<controls.size();i++){
                double n=0;
                if(kind=="check")controls[i]->value(gui_number(root.v,shape<0?0:i,&n)&&n!=0);
                if(kind=="radio")controls[i]->value(options[i]==text(root.v));
                string target=kind=="button"?button_paths[i]:path;
                Value child(target!=path?gui_read(target.c_str()):nullptr);
                GuiValue value=target!=path?child.v:root.v;
                long long row=kind=="check"&&shape>=0?(long long)i:-1;
                Fl_Color bg=target!=path?pane_bg:FL_BACKGROUND_COLOR,fg=target!=path?pane_fg:FL_FOREGROUND_COLOR;
                if(gui_color(target.c_str(),-1,row,value,"bg",&rgb))bg=color_rgb(rgb);
                if(gui_color(target.c_str(),-1,row,value,"fg",&rgb))fg=color_rgb(rgb);
                controls[i]->color(bg);controls[i]->labelcolor(fg);
                if(kind!="button")controls[i]->selection_color(fg);
            }
            pref_h=std::max(76,36+(int)controls.size()*26);
        }else{
            if(!message)message=new Fl_Box(0,0,1,1);
            message->copy_label(kind=="error"?"Value unavailable":"Unsupported display class");
        }
        pref_w=extent(path,"x",pref_w);pref_h=extent(path,"y",pref_h);
        Fl_Group::current(old);layout_widgets();redraw();
    }
    void resize(int X,int Y,int W,int H) override{
        if(X==x()&&Y==y()&&W==w()&&H==h())return;
        Fl_Group::resize(X,Y,W,H);layout_widgets();
    }
};
class Surface : public Fl_Scroll {
public:
    Pane *pane;
    Surface(int X,int Y,int W,int H,const string& path):Fl_Scroll(X,Y,W,H){
        pane=new Pane(path,0);end();type(Fl_Scroll::BOTH);
    }
    void fit(){
        int W=std::max(pane->pref_w,w()-20),H=std::max(pane->pref_h,h()-20);
        int sx=std::min(xposition(),std::max(0,W-w()+20)),sy=std::min(yposition(),std::max(0,H-h()+20));
        scroll_to(sx,sy);pane->resize(x()-sx,y()-sy,W,H);redraw();
    }
    void resize(int X,int Y,int W,int H) override{Fl_Scroll::resize(X,Y,W,H);fit();}
};
class Display {
public:
    string path;
    Fl_Double_Window *window;
    Surface *surface;
    Pane *pane;
    bool sized=false;
    explicit Display(string p):path(std::move(p)){
        window=new Fl_Double_Window(640,440);
        window->copy_label(path.c_str());
        surface=new Surface(0,0,640,440,path);pane=surface->pane;
        window->resizable(surface);
        window->callback([](Fl_Widget*,void *p){static_cast<Display*>(p)->hide();},this);
        window->end();
    }
    ~Display(){delete window;}
    void clear_values(){pane->clear_values();}
    void hide(){pane->cancel_edits();clear_values();window->hide();}
    void update(){
        pane->update();string label=label_for(path,path);
        window->copy_label(label.c_str());
        if(!sized){
            // Default size follows the contents once; later user resizes persist.
            sized=true;
            int W=std::min(1200,pane->pref_w+20),H=std::min(800,pane->pref_h+20);
            window->size(W,H);
        }
        surface->fit();pane->prepare();window->redraw();
    }
};
static void release_all(){for(auto *d:views)d->clear_values();}
static void refresh(){
    if(modal_io)return;
    vector<Click> events;events.swap(clicks);
    for(auto& e:events){
        release_all();
        if(!e.popup.empty()){
            // A nested FLTK event loop must not run K or drain requests
            // while the click's original index/action is pending.
            pause_desktop();modal_io=true;
            fl_message("%s",e.popup.c_str());
            modal_io=false;
        }
        if(!gui_click_at(e.path.c_str(),e.outer,e.middle,e.index,e.event.c_str()))report(gui_error());
    }
    release_all();
    // Formula reads may enqueue additional shows. Process each batch
    // outside evaluation and deduplicate by canonical path.
    vector<Request> names;names.swap(pending);
    for(const auto& request:names){
        auto it=std::find_if(views.begin(),views.end(),[&](Display *d){return d->path==request.path;});
        if(!request.show){
            if(it!=views.end())(*it)->hide();
        }else if(it==views.end()){
            auto *d=new Display(request.path);views.push_back(d);d->window->show();
        }else (*it)->window->show();
    }
    for(auto *d:views)if(d->window->shown())d->update();else d->clear_values();
    if(!pending.empty())refresh_later();
    flush_output();sync_timer();sync_ipc();
}
static void refresh_cb(void*){refresh();}
static void refresh_later(){
    if(modal_io)return;
    if(!Fl::has_timeout(refresh_cb))Fl::add_timeout(0,refresh_cb);
}
static long long timer_interval=0;
static void timer_cb(void*) {
    if(modal_io)return;
    release_all();
    if(!gui_timer_tick())report(gui_error());
    refresh();
}
static void sync_timer() {
    long long next=gui_timer_interval();
    if(timer_interval!=next){Fl::remove_timeout(timer_cb);timer_interval=next;}
    if(next>0 && !Fl::has_timeout(timer_cb))Fl::add_timeout(next*.001,timer_cb);
}
// FLTK 1.3's Windows add_fd accepts an int despite pointer-width SOCKETs.
// Use a zero-wait select on a short timer only while -i is enabled.
// No repaint or K evaluation on idle polls or incomplete frames.
static void sync_ipc(){
    if(!modal_io && gui_ipc_enabled() && !Fl::has_timeout(ipc_cb))
        Fl::add_timeout(.01,ipc_cb);
}
static void ipc_cb(void*){
    if(modal_io)return;
    int activity=gui_ipc_poll(release_all);
    if(activity){
        if(activity<0)report(gui_error());
        refresh();
    }else sync_ipc();
}

static void edit(const string& path,long long outer,long long index,const string& value){
    if(modal_io)return;
    release_all();int ok=gui_edit_cell(path.c_str(),outer,index,value.c_str());report(ok?"Updated":gui_error());refresh_later();
}
static void action(const string& path){
    if(modal_io)return;
    release_all();int ok=gui_action(path.c_str());report(ok?"Executed":gui_error());refresh_later();
}
// Keep output separate from widgets until K returns (or explicitly prompts).
static string output_pending;
static bool output_truncated=false;
static void console_output(const char *p,size_t n){
    const size_t limit=256*1024;
    size_t take=std::min(n,limit-output_pending.size());
    output_pending.append(p,take);
    if(take<n)output_truncated=true;
}
static string printable(const string& raw){
    const char hex[]="0123456789abcdef";
    string result;
    for(size_t i=0;i<raw.size();){
        unsigned char c=raw[i];
        if((c>=32&&c<127) || c=='\n'||c=='\t'){
            result+=char(c);++i;continue;
        }
        // Preserve valid UTF-8. Escape control bytes and malformed sequences.
        size_t n=c>=0xc2&&c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:0;
        bool valid=n&&i+n<=raw.size();
        if(valid){
            unsigned char b=raw[i+1];
            if((c==0xe0&&b<0xa0)||(c==0xed&&b>=0xa0)||(c==0xf0&&b<0x90)||(c==0xf4&&b>=0x90))valid=false;
            for(size_t j=1;j<n;j++)if((raw[i+j]&0xc0)!=0x80)valid=false;
        }
        if(valid){result.append(raw,i,n);i+=n;}
        else{result+="\\x";result+=hex[c>>4];result+=hex[c&15];++i;}
    }
    return result;
}
// A notebook is plain UTF-8 K source with output on comment lines.
// Never trim user text or keep K values in the editor.
static const size_t notebook_limit=32*1024*1024;
static string buffer_text(Fl_Text_Buffer& b,int first,int last){
    std::unique_ptr<char,decltype(&free)> bytes(b.text_range(first,last),free);
    return bytes?string(bytes.get()):string();
}
static bool notebook_read(const string& path,string& data){
    FILE *f=fl_fopen(path.c_str(),"rb");if(!f)return false;
    string raw;char block[8192];size_t n;bool ok=true;
    while((n=fread(block,1,sizeof block,f))){
        if(n>notebook_limit-raw.size()){ok=false;break;}raw.append(block,n);
    }
    if(ferror(f))ok=false;
    if(fclose(f))ok=false;
    if(!ok)return false;
    string normalized;normalized.reserve(raw.size());
    size_t i=raw.compare(0,3,"\xef\xbb\xbf")==0?3:0;
    for(;i<raw.size();++i){
        if(raw[i]=='\r'){normalized+='\n';if(i+1<raw.size()&&raw[i+1]=='\n')++i;}
        else normalized+=raw[i];
    }
    if(printable(normalized)!=normalized)return false;
    data.swap(normalized);return true;
}
static bool notebook_replace(const string& from,const string& to){
#ifdef _WIN32
    auto wide=[](const string& s){
        unsigned n=fl_utf8toUtf16(s.c_str(),(unsigned)s.size(),nullptr,0)+1;
        vector<unsigned short> w(n);fl_utf8toUtf16(s.c_str(),(unsigned)s.size(),w.data(),n);return w;
    };
    auto a=wide(from),b=wide(to);
    return MoveFileExW((LPCWSTR)a.data(),(LPCWSTR)b.data(),MOVEFILE_REPLACE_EXISTING)!=0;
#else
    return fl_rename(from.c_str(),to.c_str())==0;
#endif
}
// Write to an exclusively created sibling first. A failed write must
// not truncate the previous notebook. UTF-8 paths also work on Windows.
static bool notebook_write(const string& path,const string& data){
    if(data.size()>notebook_limit||printable(data)!=data)return false;
    int fd=-1;string temp;
    for(int i=0;i<100;++i){
        temp=path+".kona-tmp-"+std::to_string(i);
        int flags=O_WRONLY|O_CREAT|O_EXCL;
#ifdef _WIN32
        flags|=O_BINARY;
#endif
        fd=fl_open(temp.c_str(),flags,0600);
        if(fd>=0)break;if(errno!=EEXIST)return false;
    }
    if(fd<0)return false;
    FILE *f=fdopen(fd,"wb");bool ok=false;
    if(f){
        ok=fwrite(data.data(),1,data.size(),f)==data.size();
        if(fclose(f))ok=false;
    }else{
#ifdef _WIN32
        _close(fd);
#else
        close(fd);
#endif
    }
    if(ok)ok=notebook_replace(temp,path);
    if(!ok)fl_unlink(temp.c_str());
    return ok;
}
static void pause_desktop(){
    Fl::remove_timeout(refresh_cb);Fl::remove_timeout(timer_cb);Fl::remove_timeout(ipc_cb);
}
class Notebook {
    Fl_Text_Buffer document;
    Fl_Text_Editor *editor;
    int caret=0;
    Fl_Window *window(){return editor?editor->window():nullptr;}
    int insert_position(){return editor?editor->insert_position():caret;}
    void insert_position(int p){caret=p;if(editor)editor->insert_position(p);}
    string filename;
    bool modified=false,executing=false;
    int output_at=-1,prompt_at=-1,prompt_state=0;
    static void changed(int,int inserted,int deleted,int,const char*,void *p){
        if(inserted||deleted){auto *self=static_cast<Notebook*>(p);self->modified=true;self->title();}
    }
    void title(){
        if(!window())return;
        string label="Kona notebook";
        if(!filename.empty()){
            size_t slash=filename.find_last_of("/\\");
            label+=" - "+filename.substr(slash==string::npos?0:slash+1);
        }
        if(modified)label+=" *";
        window()->copy_label(label.c_str());
    }
    void reveal_cursor(){
        if(window()&&window()->shown())editor->show_insert_position();
    }
    // Return the position immediately after the physical line containing
    // the end of the source. Never insert into the remaining source text.
    int after_line(int end){
        if(end>0&&document.byte_at(end-1)=='\n')return end;
        int pos=document.line_end(end);
        return pos<document.length()?pos+1:pos;
    }
    void replace_document(const string& data,const string& path){
        document.unselect();document.canUndo(0);document.text(data.c_str());document.canUndo(1);
        filename=path;modified=false;title();insert_position(0);reveal_cursor();
    }
    bool choose(bool save,string& path){
        Fl_Native_File_Chooser chooser(save?Fl_Native_File_Chooser::BROWSE_SAVE_FILE:
                                            Fl_Native_File_Chooser::BROWSE_FILE);
        chooser.title(save?"Save notebook":"Open notebook");
        chooser.filter("K notebook (*.k)\t*.k\nText files (*.txt)\t*.txt");
        if(save){chooser.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);chooser.preset_file(filename.empty()?"notebook.k":filename.c_str());}
        int result=chooser.show();
        if(result<0)fl_alert("%s",chooser.errmsg());
        if(result)return false;
        path=chooser.filename();return !path.empty();
    }
    bool save(bool as){
        string path=filename;
        if((as||path.empty())&&!choose(true,path))return false;
        if(!save_path(path)){fl_alert("Could not save notebook: %s",path.c_str());return false;}
        return true;
    }
    bool discard(){
        if(!modified)return true;
        int choice=fl_choice("Save changes to the notebook?","Cancel","Save","Discard");
        return choice==2 || (choice==1&&save(false));
    }
public:
    explicit Notebook(Fl_Text_Editor *view=nullptr):editor(view){
        if(editor){editor->buffer(&document);editor->textfont(FL_COURIER);editor->textsize(14);}
        document.add_modify_callback(changed,this);
    }
    ~Notebook(){document.remove_modify_callback(changed,this);if(editor)editor->buffer(nullptr);}
    bool load_path(const string& path){
        string data;if(!notebook_read(path,data))return false;
        replace_document(data,path);return true;
    }
    bool save_path(const string& path){
        if(!notebook_write(path,buffer_text(document,0,document.length())))return false;
        filename=path;modified=false;title();return true;
    }
    void output(const string& raw){
        if(raw.empty())return;
        int pos=output_at<0?document.length():output_at;
        string out;if(pos>0&&document.byte_at(pos-1)!='\n')out+='\n';
        string safe=printable(raw);
        for(size_t i=0;i<safe.size();){
            size_t end=safe.find('\n',i);out+="/ ";
            if(end==string::npos){out.append(safe,i,string::npos);out+='\n';break;}
            out.append(safe,i,end-i+1);i=end+1;
        }
        // Keep asynchronous IPC/timer output at the end, not at the caret.
        if(out.size()>(size_t)(INT_MAX-document.length()))return;
        int caret=insert_position();document.insert(pos,out.c_str());
        if(output_at<0)insert_position(caret);
        if(output_at>=0){output_at+=out.size();insert_position(output_at);reveal_cursor();}
    }
    void evaluate();
    // Inline debugger/input prompt: the evaluator stays suspended while the
    // user types an answer on its own line of the notebook transcript.
    // Returns -1 when the notebook cannot host the prompt.
    int prompt(const string& label,string& answer){
        if(!editor||!window()||!window()->shown()||prompt_at>=0)return -1;
        bool async=output_at<0;
        output(label+"\n");
        int pos=output_at<0?document.length():output_at;
        if(pos>0&&document.byte_at(pos-1)!='\n'){document.insert(pos,"\n");++pos;}
        document.insert(pos,"\n");
        prompt_at=pos;prompt_state=0;
        insert_position(pos);reveal_cursor();Fl::focus(editor);
        while(prompt_state==0){
            if(!window()||!window()->shown()){prompt_state=2;break;}
            Fl::wait();
        }
        int end=document.line_end(prompt_at);
        answer=buffer_text(document,prompt_at,end);
        int ok=prompt_state==1;
        int next=std::min(document.length(),end+1);
        output_at=async?-1:next;
        insert_position(next);reveal_cursor();
        prompt_at=-1;
        return ok;
    }
    bool prompting()const{return prompt_at>=0;}
    // Returns true when the key was consumed by the prompt.
    bool prompt_key(int key,int state){
        if(prompt_at<0)return false;
        bool ctrl=state&(FL_CTRL|FL_COMMAND);
        if(key==FL_Escape){prompt_state=2;return true;}
        if(key==FL_Enter||key==FL_KP_Enter){if(!ctrl)prompt_state=1;return true;}
        int caret=insert_position(),end=document.line_end(prompt_at);
        if(caret<prompt_at||caret>end){insert_position(end);}
        else if(caret==prompt_at&&(key==FL_BackSpace||key==FL_Left||key==FL_Up||key==FL_Home))return key!=FL_Home&&key!=FL_Left;
        return false;
    }
    void file_command(int command){
        if(modal_io||executing)return;
        pause_desktop();modal_io=true;
        if(command==0){if(discard())replace_document("","");}
        else if(command==1){
            string path;if(discard()&&choose(false,path)&&!load_path(path))
                fl_alert("Could not open notebook (expected UTF-8 text up to 32 MiB): %s",path.c_str());
        }else if(command==2||command==3)save(command==3);
        else if(command==4&&discard()){
            for(auto *d:views)d->hide();
            if(window())window()->hide();
        }
        modal_io=false;
        if(window()&&window()->shown())refresh_later();
    }
    bool check();
    bool check_files(const string& path);
};
class NotebookEditor : public Fl_Text_Editor {
public:
    Notebook *book=nullptr;
    NotebookEditor(int x,int y,int w,int h):Fl_Text_Editor(x,y,w,h){}
    int handle(int ev)override{
        if(book&&ev==FL_KEYDOWN&&(Fl::event_state()&(FL_CTRL|FL_COMMAND))&&
            (Fl::event_key()==FL_Enter||Fl::event_key()==FL_KP_Enter)){
            if(!book->prompting())book->evaluate();
            return 1;
        }
        if(book&&book->prompting()&&ev==FL_KEYDOWN&&book->prompt_key(Fl::event_key(),Fl::event_state()))return 1;
        return Fl_Text_Editor::handle(ev);
    }
};
static Notebook *notebook=nullptr;
static void append_log(const string& s){if(notebook)notebook->output(s);}
static void report(const string& s){append_log(s);}
static void flush_output(){
    if(!output_pending.empty())append_log(output_pending);
    if(output_truncated)append_log("[console output truncated]\n");
    output_pending.clear();output_truncated=false;
}
static int console_prompt(int mode,int depth,char *line,size_t capacity){
    if(modal_io)return 0;
    flush_output();pause_desktop();modal_io=true;
    string label=mode==GUI_PROMPT_STEP?"Step: Return to continue, Cancel to abort":
       mode==GUI_PROMPT_DEBUG?"Debugger level "+std::to_string(depth)+": inspect, : resume, :expr replace, Cancel abort":"K input";
    string typed;int inline_ok=notebook?notebook->prompt(label,typed):-1;
    if(inline_ok>=0){
        modal_io=false;
        if(!inline_ok||typed.size()>=capacity){append_log("[cancelled]\n");return 0;}
        memcpy(line,typed.c_str(),typed.size()+1);return 1;
    }
    const char *answer=fl_input("%s","",label.c_str());
    modal_io=false;
    if(!answer||strlen(answer)>=capacity){append_log("[cancelled]\n");return 0;}
    memcpy(line,answer,strlen(answer)+1);
    append_log(string(line)+"\n");return 1;
}
void Notebook::evaluate(){
    if(modal_io||executing)return;
    int first,last;
    if(!document.selection_position(&first,&last)){
        first=document.line_start(insert_position());last=document.line_end(insert_position());
    }
    string source=buffer_text(document,first,last);
    if(source.find_first_not_of(" \t\n\r")==string::npos)return;
    executing=true;flush_output();
    output_at=after_line(last);document.unselect();
    release_all();
    if(!gui_eval_notebook(source.c_str())){string err=gui_error();flush_output();append_log("Error: "+err+"\n");}
    flush_output();
    if(output_at==document.length()&&output_at>0&&document.byte_at(output_at-1)!='\n'){
        document.insert(output_at,"\n");++output_at;
    }
    insert_position(output_at);reveal_cursor();output_at=-1;executing=false;
    if(window()&&window()->shown())refresh_later();
}
// Exercise the real editor buffer/evaluation path without opening a display.
bool Notebook::check(){
    notebook=this;gui_set_console(console_output,nullptr);
    auto contents=[&](){return buffer_text(document,0,document.length());};
    bool ok=true;
    auto expect=[&](bool pass,int line){
        if(!pass){fprintf(stderr,"Notebook test line %d, caret %d, document [%s]\n",line,insert_position(),contents().c_str());ok=false;}
    };
    replace_document("nb:40\nnb+2\nnb+3","");insert_position(2);evaluate();
    expect(contents()=="nb:40\nnb+2\nnb+3"&&insert_position()==6,__LINE__);
    insert_position(8);evaluate();
    expect(contents()=="nb:40\nnb+2\n/ 42\nnb+3"&&insert_position()==16,__LINE__);
    // A selected fragment does not change the remaining physical line.
    replace_document("100+2*3\nnext:1","");document.select(4,7);evaluate();
    expect(contents()=="100+2*3\n/ 6\nnext:1"&&insert_position()==12,__LINE__);
    // Selection may end at a newline. Execute exactly the selected text.
    replace_document("nb:5\nnb+1\nnext:1","");document.select(0,10);evaluate();
    expect(contents()=="nb:5\nnb+1\n/ 6\nnext:1",__LINE__);
    // A comment may be selected with code; native parser ignores it.
    replace_document("/ previous result\nnb+2","");document.select(0,document.length());evaluate();
    expect(contents()=="/ previous result\nnb+2\n/ 7\n",__LINE__);
    replace_document("nbf:{a:x+1\na*2}\nnbf[9]","");document.select(0,document.length());evaluate();
    expect(contents()=="nbf:{a:x+1\na*2}\nnbf[9]\n/ 20\n",__LINE__);
    replace_document("nb:3\nnb+\"abc\"\nnb:999","");document.select(0,document.length());evaluate();
    {Value v(gui_eval("nb"));expect(v.v&&text(v.v)=="3"&&contents().find("/ Error:")!=string::npos,__LINE__);}
    replace_document("  \\d","");evaluate();
    expect(contents()=="  \\d\n/ .k\n",__LINE__);
    // Native stdout and errors also become editable comments.
    replace_document("` 0:\"hi\\n\"\n","");insert_position(1);evaluate();
    expect(contents().find("/ hi")!=string::npos,__LINE__);
    replace_document("nb_missing_variable+1","");evaluate();
    expect(contents().find("/ Error:")!=string::npos,__LINE__);
    // Async output must not erase a selection or move the caret.
    replace_document("draft","");insert_position(2);document.select(1,3);
    output(string("remote\nsecond\n"));
    int a=0,b=0;
    expect(document.selection_position(&a,&b)&&a==1&&b==3&&insert_position()==2&&
        contents()=="draft\n/ remote\n/ second\n",__LINE__);
    gui_set_console(nullptr,nullptr);notebook=nullptr;
    if(!ok)fprintf(stderr,"Notebook line/selection/output test failed: %s\n",contents().c_str());
    return ok;
}
bool Notebook::check_files(const string& base){
    string path=base+"-\xc3\xa1rv\xc3\xad" "z.k";
    FILE *existing=fl_fopen(path.c_str(),"rb");if(existing){fclose(existing);return false;}
    replace_document("a:1\n/ result\n\xc3\xa9\n","");
    document.append("a+2");if(!modified||!save_path(path)||modified)return false;
    string expected=buffer_text(document,0,document.length());
    document.append("\nchanged");if(!modified||!load_path(path)||modified||
        buffer_text(document,0,document.length())!=expected)return false;
    // Opening a failed or binary file never destroys current text.
    if(load_path(path+".missing")||buffer_text(document,0,document.length())!=expected)return false;
    if(!notebook_write(path,"a:2\n")||!load_path(path)||buffer_text(document,0,document.length())!="a:2\n")return false;
    FILE *f=fl_fopen(path.c_str(),"wb");if(!f)return false;
    bool ok=fwrite("bad\0",1,4,f)==4; if(fclose(f))ok=false;
    if(!ok||load_path(path)||modified||buffer_text(document,0,document.length())!="a:2\n")return false;
    f=fl_fopen(path.c_str(),"wb");if(!f)return false;
    const char crlf[]="\xef\xbb\xbf""a:1\r\n/ text\r\n";
    ok=fwrite(crlf,1,sizeof(crlf)-1,f)==sizeof(crlf)-1;if(fclose(f))ok=false;
    if(!ok||!load_path(path)||buffer_text(document,0,document.length())!="a:1\n/ text\n")return false;
    // Failed save preserves document and dirty state.
    document.append("a");
    if(save_path(path+"/invalid")||!modified)return false;
    puts("Notebook UTF-8 save/open, overwrite, CRLF/BOM, failed I/O and dirty-state tests OK");
    return true;
}
static void menu_new(Fl_Widget*,void *p){static_cast<Notebook*>(p)->file_command(0);}
static void menu_open(Fl_Widget*,void *p){static_cast<Notebook*>(p)->file_command(1);}
static void menu_save(Fl_Widget*,void *p){static_cast<Notebook*>(p)->file_command(2);}
static void menu_save_as(Fl_Widget*,void *p){static_cast<Notebook*>(p)->file_command(3);}
static void menu_close(Fl_Widget*,void *p){static_cast<Notebook*>(p)->file_command(4);}
static void menu_run(Fl_Widget*,void *p){static_cast<Notebook*>(p)->evaluate();}

// Compare actual widget geometry, including the reserved label column.
// A horizontal arrangement has the same relative label/field geometry,
// while stacked panes must also have the same absolute field X position.
static bool check_editboxes(Pane *form,const vector<string>& names,bool vertical){
    int width=-1,offset=-1,x=-1;
    for(auto& name:names){
        Pane *p=form->child(name);
        Fl_Input *f=p?p->editbox():nullptr;
        if(!f||f->w()<1||f->x()<p->x()||f->x()+f->w()>p->x()+p->w())return false;
        int dx=f->x()-p->x();
        if(width<0){width=f->w();offset=dx;x=f->x();}
        else if(width!=f->w()||offset!=dx||(vertical&&x!=f->x()))return false;
    }
    return width>0;
}
static int layout_test(){
    const char *statements[]={"d.a:!10000000","d.b:1.0 2.0","d.c:\"abc\"",
        "flag:1","flag..c:`check","choice:`a","choice..o:`a`b","choice..c:`radio",
        "go:\"flag:0\"","go..c:`button","chart:1 2 3","chart..c:`chart",
        "plot:(1 3 8;1 4 2)","plot..c:`plot","matrix:(1 2;3 4)",
        "f.a:1","f.b:1","f.b..c:`check","f.c.sub:2","f.c..c:`form",
        "fields.a:1","fields.b:2.5","fields.c:\"text\"","fields.c..l:\"\"",
        "fields.b..l:\"Longer label\"","fields.b..x:50","fields.nested.p:3","fields.nested.q:4",
        "fields.nested.q..l:\"Nested label\"","fields.nested..c:`form","fields..c:`form",
        "f..a:(`a;`b`c)", "buttons.up:\".k.flag:1\"","buttons.down:\".k.flag:0\"","buttons..c:`button",
        "named.a:(0 2 4;10 20 30)","named.b:(1 3;40 50)","named..c:`plot","named..style:`line",
        "named..bg:202020","named.a..l:\"First\"","named.a..fg:0 990000","named.b..style:`stem",
        "named.a..k:\".k.clicked:_i\"","named.a..kl:\"Selected\"","named.a..klr:\"Inspect\"",
        "zoom.a:(!100000;!100000)","zoom.b:(3 1 2;7 8 9)","zoom..c:`plot","zoom..style:`line","zoom..xf:{[]\"X\"}","zoom..yf:{x}",
        "duplicates:(0 1 1 2;0 10 20 30)","duplicates..c:`plot",
        "gaps:(1;_n;2.5;_n;4)","gaps..c:`chart",
        "colored:1","colored..c:`check","colored..l:\"\"","colored..bg:202020","colored..fg:990000",
        "blankform.a:1","blankform..c:`form","blankform..l:\"\"","blankform..bg:202020",
        "unnamed:((0 2 4;10 20 30);(1 3;40 50))","unnamed..c:`plot","unnamed..k:\".k.clicked:_i\"",
        "styled:!10000","styled..c:`chart","styled..fg:{:[x=0;990000;99]}","styled..bg:{[]-1}"};
    for(auto *s:statements){Value v(gui_eval(s));if(!v.v){fprintf(stderr,"%s: %s\n",s,gui_error());return 1;}}
    Display data(".k.d");data.update();
    if(!data.pane->grid || data.pane->grid->cols()!=3 || !data.pane->grid->check_viewport(10000000)){
        fprintf(stderr,"GUI viewport test failed\n");return 1;
    }
    data.clear_values();
    for(const char *p:{".k.flag",".k.choice",".k.go",".k.chart",".k.plot",".k.f"}){
        Display d(p);d.update();if(d.pane->kind.empty() || !d.window->children())return 1;
    }
    Display matrix(".k.matrix");matrix.update();
    if(!matrix.pane->grid||matrix.pane->grid->cols()!=2||!matrix.pane->grid->check_copy()){
        fprintf(stderr,"GUI matrix/clipboard test failed\n");return 1;
    }
    if(!matrix.pane->grid->check_paste())return 1;
    matrix.update();
    Value pasted(gui_column(".k.matrix",1));
    if(text(pasted.v,1)!="40")return 1;
    Clipboard clip;
    const char *quoted="\"a\tb\"\t\"c\"\"d\"\r\n";
    if(!decode_tsv(quoted,strlen(quoted),clip)||clip.width!=2||clip.fields[0]!="a\tb"||clip.fields[1]!="c\"d"||
       decode_tsv("a\tb\nc",5,clip)||decode_tsv("\"bad",4,clip))return 1;
    Display buttons(".k.buttons");buttons.update();if(!buttons.pane->check_buttons())return 1;
    {Value r(gui_eval("`show$`flag;`hide$`flag;`show$`choice"));if(!r.v||pending.size()!=2||
       pending[0].path!=".k.flag"||pending[0].show||!pending[1].show)return 1;pending.clear();}
    Display form(".k.f");form.update();
    auto *a=form.pane->child("a"),*b=form.pane->child("b"),*c=form.pane->child("c");
    if(form.pane->kind!="form"||!a||!b||!c||!c->child("sub")||a->y()>=b->y()||
        b->y()!=c->y()||b->x()>=c->x()){
        fprintf(stderr,"GUI recursive arrangement test failed\n");return 1;
    }
    form.update();
    if(form.pane->child("b")!=b||form.pane->child("a")!=a){
        fprintf(stderr,"GUI form identity test failed\n");return 1;
    }
    Display fields(".k.fields");fields.update();
    auto *fp=fields.pane;
    auto *fa=fp->child("a"),*fb=fp->child("b"),*fc=fp->child("c"),*nested=fp->child("nested");
    if(!fa||!fb||!fc||!nested||!check_editboxes(fp,{"a","b","c"},true)||
       !check_editboxes(nested,{"p","q"},true)){
        fprintf(stderr,"GUI stacked editbox alignment test failed\n");return 1;
    }
    auto *input=fa->editbox();int old_width=input->w();
    fp->resize(fp->x(),fp->y(),fp->w()+160,fp->h());
    if(!check_editboxes(fp,{"a","b","c"},true)||input->w()<=old_width)return 1;
    // Same arrangement and geometry: changing a label must remeasure the
    // shared column without replacing an existing edit box.
    int old_offset=input->x()-fa->x();
    {Value r(gui_eval("fields.a..l:\"A much longer label\""));if(!r.v)return 1;}
    fp->update();
    if(fp->child("a")!=fa||fa->editbox()!=input||input->x()-fa->x()<=old_offset||
       !check_editboxes(fp,{"a","b","c"},true))return 1;
    {Value r(gui_eval("fields..a:(`a`b;`c;`nested)"));if(!r.v)return 1;}
    fields.update();fa=fp->child("a");fb=fp->child("b");fc=fp->child("c");
    if(!fa||!fb||!fc||fa->y()!=fb->y()||fa->w()==fb->w()||
       !check_editboxes(fp,{"a","b","c"},false)){
        fprintf(stderr,"GUI mixed arrangement editbox alignment test failed\n");return 1;
    }
    // A data child becoming a vector leaves the alignment cohort; changing
    // it back to a scalar restores alignment on the next refresh.
    {Value r(gui_eval("fields.b:1 2 3"));if(!r.v)return 1;}
    fields.update();
    if(fb->editbox()||!fb->grid||!check_editboxes(fp,{"a","c"},false))return 1;
    {Value r(gui_eval("fields.b:2.5"));if(!r.v)return 1;}
    fields.update();
    if(!check_editboxes(fp,{"a","b","c"},false))return 1;
    Display graph(".k.plot");graph.update();
    if(!graph.pane->plot || !graph.pane->plot->check_cache()){
        fprintf(stderr,"GUI coordinate/cache test failed\n");return 1;
    }
    Display named(".k.named");named.update();
    if(!named.pane->plot || !named.pane->plot->check_independent() || clicks.size()!=1 ||
       clicks[0].path!=".k.named.a" || clicks[0].outer!=1 || clicks[0].index!=1 ||
       clicks[0].popup.find("Selected [1]")!=0 ||
       click_label(".k.named.a","k")!="Selected" || click_label(".k.named.a","kr")!="Inspect"){
        fprintf(stderr,"GUI independent plot/style/index test failed\n");return 1;
    }
    auto click=clicks.back();clicks.clear();
    if(!gui_click(click.path.c_str(),click.outer,click.index,click.event.c_str()))return 1;
    {Value v(gui_read(".k.clicked"));if(text(v.v,0)!="1"||text(v.v,1)!="1")return 1;}
    Display colored(".k.colored");colored.update();
    Display blankform(".k.blankform");blankform.update();
    if(!colored.pane->check_color_label(true)||!blankform.pane->check_color_label(true)){
        fprintf(stderr,"GUI empty label/control color test failed\n");return 1;
    }
    {Value r(gui_eval("colored..fg:_n;colored..bg:_n;blankform..bg:_n"));if(!r.v)return 1;}
    colored.update();blankform.update();
    if(!colored.pane->check_color_label(false)||!blankform.pane->check_color_label(false))return 1;
    Display unnamed(".k.unnamed");unnamed.update();
    if(!unnamed.pane->plot||!unnamed.pane->plot->check_unnamed()||clicks.size()!=1||
       clicks[0].path!=".k.unnamed"||clicks[0].middle!=1||clicks[0].outer!=1||clicks[0].index!=1){
        fprintf(stderr,"GUI unnamed pair/index test failed\n");return 1;
    }
    click=clicks.back();clicks.clear();
    if(!gui_click_at(click.path.c_str(),click.outer,click.middle,click.index,click.event.c_str()))return 1;
    {Value v(gui_read(".k.clicked"));if(gui_count(v.v)!=3||text(v.v,0)!="1"||text(v.v,1)!="1"||text(v.v,2)!="1")return 1;}
    Display styled(".k.styled");styled.update();
    if(!styled.pane->plot||!styled.pane->plot->check_point_colors()){
        fprintf(stderr,"GUI bounded point style test failed\n");return 1;
    }
    Display zoom(".k.zoom");zoom.update();
    if(!zoom.pane->plot || !zoom.pane->plot->check_zoom()){
        fprintf(stderr,"GUI sorted plot zoom test failed\n");return 1;
    }
    Display duplicates(".k.duplicates");duplicates.update();
    if(!duplicates.pane->plot || !duplicates.pane->plot->check_duplicates())return 1;
    Display gaps(".k.gaps");gaps.update();
    if(!gaps.pane->plot || !gaps.pane->plot->check_gaps())return 1;
    {Notebook book;if(!book.check())return 1;}
    // No X server is needed to verify binary output escaping and bounds.
    if(printable(string("a\0\xff",3))!="a\\x00\\xff" || printable("\xc3\xa9")!="\xc3\xa9")return 1;
    string large(300*1024,'x');console_output(large.data(),large.size());
    if(output_pending.size()!=256*1024||!output_truncated)return 1;
    flush_output();if(!output_pending.empty()||output_truncated)return 1;
    puts("FLTK recursive forms, aligned scalar edit boxes, clipboard copy/paste, button groups, display requests, coordinate cache/picking, independent graph styles, empty labels/control colors, unnamed XY indices, bounded point styles, sorted zoom, notebook execution/output bounds and bounded 10M-row viewport OK");return 0;
}
}
static void queue_display(const char *path,bool show){
    if(!path)return;
    pending.erase(std::remove_if(pending.begin(),pending.end(),[&](const Request& r){return r.path==path;}),pending.end());
    pending.push_back({path,show});
}
extern "C" void gui_request(const char *path){queue_display(path,true);}
extern "C" void gui_hide(const char *path){queue_display(path,false);}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--gui-self-test")){gui_init(1,argv);return layout_test();}
    if(argc==3 && !strcmp(argv[1],"--gui-notebook-file-test")){Notebook book;return book.check_files(argv[2])?0:1;}
    gui_init(argc,argv);
    Fl::scheme("gtk+");
    Fl_Double_Window console(720,480,"Kona notebook");
    Fl_Menu_Bar menu(0,0,720,28);
    NotebookEditor editor(0,28,720,452);
    Notebook book(&editor);editor.book=&book;notebook=&book;
    menu.add("&File/&New",FL_COMMAND+'n',menu_new,&book);
    menu.add("&File/&Open...",FL_COMMAND+'o',menu_open,&book);
    menu.add("&File/&Save",FL_COMMAND+'s',menu_save,&book);
    menu.add("&File/Save &As...",FL_COMMAND+FL_SHIFT+'s',menu_save_as,&book,FL_MENU_DIVIDER);
    menu.add("&File/&Quit",FL_COMMAND+'q',menu_close,&book);
    menu.add("&Notebook/&Evaluate line or selection",FL_CTRL+FL_Enter,menu_run,&book);
    console.callback(menu_close,&book);
    console.resizable(editor);console.size_range(480,240);console.end();console.show();editor.take_focus();
    gui_set_console(console_output,console_prompt);
    refresh();
    int rc=Fl::run();pause_desktop();gui_ipc_stop();gui_set_console(nullptr,nullptr);notebook=nullptr;editor.book=nullptr;
    for(auto *v:views)delete v;views.clear();return rc;
}
