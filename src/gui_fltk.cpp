#include "gui.h"
#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Table.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Output.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Round_Button.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Fl_Box.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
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
static vector<string> pending;
class Display;
static vector<Display*> views;
static Fl_Output *status;
static void refresh();
static void refresh_later();
static void sync_timer();
static void release_all();
static void report(const string& s){if(status)status->value(s.c_str());}
static void edit(const string&,long long,const string&);
static void action(const string&);

struct Column {
    string path,label;
    Value value;
    Column(string p,string l,GuiValue v):path(p),label(l),value(v){}
    long long length() const {
        long long t=gui_type(value.v);
        return (t<=0 && t!=-3)?gui_count(value.v):1;
    }
    long long index(long long r)const {
        long long t=gui_type(value.v);return t<=0 && t!=-3?r:-1;
    }
};

class Grid : public Fl_Table {
    Fl_Input *editor;
    Fl_Scrollbar *scroll;
    vector<Column> columns;
    long long total=0,first=0;
    int edit_row=-1,edit_col=-1;
    long long edit_index=-1,edit_type=99;
    string edit_path,edit_origin;
    static constexpr int cell_height=24;
    static constexpr int header_height=26;
    static constexpr int max_cols=4096;
    int page() const {return std::max(1,(h()-header_height-20)/cell_height);}
    void position(long long p) {
        first=std::max(0LL,std::min(p,std::max(0LL,total-page())));
        int n=(int)std::min<long long>(page(),std::max(0LL,total-first));
        if(rows()!=n){rows(n);row_height_all(cell_height);}
        if(scroll){
            if(total<=page()){scroll->value(0,page(),0,page());scroll->deactivate();return redraw();}
            scroll->activate();
            // Fl_Scrollbar's range is int in FLTK 1.3. Map very long
            // vectors proportionally without truncating the data index.
            long long range=std::max(1LL,total-page());
            int limit=(int)std::min<long long>(INT_MAX-1,range);
            int pos=(int)((long double)first*limit/range);
            int thumb=(int)std::max(1.0L,(long double)page()*limit/range);
            if(thumb>INT_MAX-limit)thumb=INT_MAX-limit;
            scroll->value(pos,thumb,0,limit+thumb);
            scroll->redraw();
        }
        redraw();
    }
    void cancel(){if(editor){editor->hide();edit_row=edit_col=-1;}}
    static long long cell_type(GuiValue v,long long i){
        long long t=gui_type(v);
        if(i<0)return t;
        if(t==0){Value item(gui_item(v,i));return gui_type(item.v);}
        return t<0?-t:99;
    }
    bool unchanged(GuiValue v)const {
        char b[4096];
        return cell_type(v,edit_index)==edit_type &&
               gui_text(v,edit_index,b,sizeof b) && edit_origin==b;
    }
    void begin_edit(int r,int c) {
        cancel();
        if(r<0||c<0||c>=(int)columns.size()||first+r>=columns[c].length())return;
        auto& col=columns[c];char b[4096];
        if(!gui_text(col.value.v,col.index(first+r),b,sizeof b))return;
        int X,Y,W,H;if(find_cell(CONTEXT_CELL,r,c,X,Y,W,H))return;
        edit_row=r;edit_col=c;edit_path=col.path;edit_index=col.index(first+r);
        edit_type=cell_type(col.value.v,edit_index);edit_origin=b;
        editor->resize(X,Y,W,H);editor->value(b);editor->position(0,editor->size());
        editor->show();editor->take_focus();
    }
    static void event_cb(Fl_Widget*,void *p) {
        auto *g=static_cast<Grid*>(p);
        if(g->callback_context()==CONTEXT_CELL &&
           (Fl::event()==FL_PUSH && Fl::event_button()==FL_LEFT_MOUSE && Fl::event_clicks()))
            g->begin_edit(g->callback_row(),g->callback_col());
    }
    static void input_cb(Fl_Widget*,void *p) {
        auto *g=static_cast<Grid*>(p);
        if(g->edit_col<0||g->edit_row<0)return;
        string path=g->edit_path,value=g->editor->value();
        long long i=g->edit_index;
        // A timer or another console command may have changed the binding
        // since this editor opened. Never overwrite a different cell.
        Value current(gui_read(path.c_str()));
        bool ok=g->unchanged(current.v);current=Value();g->cancel();
        if(ok)edit(path,i,value);
        else {report("Cell changed during editing; edit discarded");refresh_later();}
    }
    static void scroll_cb(Fl_Widget*,void *p) {
        auto *g=static_cast<Grid*>(p);g->cancel();
        long long range=std::max(0LL,g->total-g->page());
        double max=g->scroll->maximum();
        g->position(max>0?(long long)std::llround((long double)g->scroll->value()*range/max):0);
    }
protected:
    void draw_cell(TableContext ctx,int r,int c,int X,int Y,int W,int H) override {
        if(ctx==CONTEXT_RC_RESIZE){cancel();return;}
        if(ctx!=CONTEXT_CELL && ctx!=CONTEXT_ROW_HEADER && ctx!=CONTEXT_COL_HEADER)return;
        fl_push_clip(X,Y,W,H);
        fl_color(ctx==CONTEXT_CELL?(is_selected(r,c)?fl_rgb_color(220,235,250):FL_WHITE):FL_BACKGROUND_COLOR);
        fl_rectf(X,Y,W,H);fl_color(FL_LIGHT2);fl_rect(X,Y,W,H);
        fl_color(FL_FOREGROUND_COLOR);fl_font(FL_HELVETICA,13);
        string label;
        if(ctx==CONTEXT_ROW_HEADER)label=std::to_string(first+r);
        else if(c>=0 && c<(int)columns.size()){
            auto& col=columns[c];
            if(ctx==CONTEXT_COL_HEADER)label=col.label;
            else if(first+r<col.length())label=text(col.value.v,col.index(first+r));
        }
        fl_draw(label.c_str(),X+4,Y,W-8,H,FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
        fl_pop_clip();
    }
    int handle(int ev) override {
        if(ev==FL_MOUSEWHEEL && Fl::event_dy()){
            cancel();position(first+Fl::event_dy()*3);return 1;
        }
        if(ev==FL_KEYDOWN && Fl::event_key()==FL_Escape && editor->visible()){
            cancel();take_focus();return 1;
        }
        if(ev==FL_KEYDOWN && !editor->visible() && Fl::event_key()==FL_Enter){
            int r,c,r2,c2;get_selection(r,c,r2,c2);begin_edit(r,c);return 1;
        }
        return Fl_Table::handle(ev);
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
    void clear_values(){for(auto& c:columns)c.value=Value();}
    void bind(vector<Column> next) {
        if(edit_col>=0 && (edit_col>=(int)next.size() ||
           next[edit_col].path!=edit_path || !unchanged(next[edit_col].value.v)))cancel();
        columns=std::move(next);total=0;
        for(auto& c:columns)total=std::max(total,c.length());
        int count=(int)std::min<size_t>(columns.size(),max_cols);
        if(cols()!=count){cols(count);col_width_all(145);}
        position(first);
    }
    bool check_viewport(long long count){
        if(total!=count || rows()>page() || rows()>1000)return false;
        position(total-1);
        return first==std::max(0LL,total-page()) && first+rows()==total;
    }
    void resize(int X,int Y,int W,int H) override {
        Fl_Table::resize(X,Y,W,H);if(editor)position(first);
    }
};

class Plot : public Fl_Widget {
    vector<Column> columns;
    bool bars;
public:
    Plot(int X,int Y,int W,int H,bool b):Fl_Widget(X,Y,W,H),bars(b){}
    void clear_values(){for(auto& c:columns)c.value=Value();}
    void bind(vector<Column> c){columns=std::move(c);redraw();}
    void draw() override {
        fl_push_clip(x(),y(),w(),h());fl_color(FL_WHITE);fl_rectf(x(),y(),w(),h());
        int L=x()+65,R=x()+w()-15,T=y()+18,B=y()+h()-35;
        if(R<=L||B<=T){fl_pop_clip();return;}
        double lo=0,hi=0,z;bool valid=false;long long n=0;
        for(auto& c:columns){
            long long m=gui_count(c.value.v);n=std::max(n,m);
            for(long long i=0;i<m;i++)if(gui_number(c.value.v,i,&z)){
                if(!valid){lo=hi=z;valid=true;}else{lo=std::min(lo,z);hi=std::max(hi,z);}
            }
        }
        if(!valid){fl_pop_clip();return;}
        if(bars){lo=std::min(lo,0.0);hi=std::max(hi,0.0);}
        long double low=lo,high=hi;
        if(low==high){long double d=std::max(1.L,std::abs(low)*.01L);low-=d;high+=d;}
        auto py=[&](double v){return B-(int)(((long double)v-low)/(high-low)*(B-T));};
        fl_color(FL_DARK3);fl_line(L,T,L,B,R,B);
        fl_font(FL_HELVETICA,11);char label[64];
        snprintf(label,sizeof label,"%.5g",hi);fl_draw(label,x()+4,T+8);
        snprintf(label,sizeof label,"%.5g",lo);fl_draw(label,x()+4,B);
        snprintf(label,sizeof label,"%lld",n-1);fl_draw(label,R-40,B+18);fl_draw("0",L,B+18);
        const Fl_Color colors[]={FL_BLUE,FL_RED,FL_DARK_GREEN,FL_MAGENTA,FL_DARK_CYAN};
        int width=R-L;
        for(size_t c=0;c<columns.size();c++){
            GuiValue v=columns[c].value.v;long long m=gui_count(v);
            fl_color(colors[c%5]);int lastx=0,lasty=0;bool last=false;
            // Each pixel bucket gets a minimum and maximum, preserving
            // spikes without issuing one line command per K element.
            for(int px=0;px<width;px++){
                long long a=(long long)((long double)px*n/width),b=(long long)((long double)(px+1)*n/width);
                if(a>=m)break;
                if(b<=a){if(n<width && px>0 && a==(long long)((long double)(px-1)*n/width))continue;b=a+1;}
                b=std::min(b,m);double mn=0,mx=0,final=0;bool seen=false;
                for(long long i=a;i<b;i++)if(gui_number(v,i,&z)){
                    if(!seen)mn=mx=z;else{mn=std::min(mn,z);mx=std::max(mx,z);}final=z;seen=true;
                }
                if(!seen){last=false;continue;}
                int X=L+px,Y=py(final);
                if(bars)fl_line(X,py(0),X,py(mx>=0?mx:mn));
                else {fl_line(X,py(mn),X,py(mx));if(last)fl_line(lastx,lasty,X,Y);}
                last=true;lastx=X;lasty=Y;
            }
        }
        fl_pop_clip();
    }
};

class Display {
public:
    string path,kind;
    Fl_Double_Window *window;
    Grid *grid=nullptr;Plot *plot=nullptr;
    explicit Display(string p):path(std::move(p)) {
        window=new Fl_Double_Window(640,440);window->copy_label(path.c_str());window->callback([](Fl_Widget *w,void *p){static_cast<Display*>(p)->clear_values();w->hide();},this);window->end();
    }
    ~Display(){delete window;}
    void clear_values(){if(grid)grid->clear_values();if(plot)plot->clear_values();}
    vector<Column> columns(GuiValue root) {
        vector<Column> result;
        if(gui_type(root)==5){
            long long count=std::min(4096LL,gui_count(root));
            for(long long i=0;i<count;i++){
                const char *k=gui_key(root,i);if(!k)continue;
                string p=path+"."+k;
                result.emplace_back(p,k,gui_read(p.c_str()));
            }
        }else result.emplace_back(path,path,gui_read(path.c_str()));
        return result;
    }
    static void check_cb(Fl_Widget *w,void *p){
        auto *d=static_cast<Display*>(p);edit(d->path,-1,static_cast<Fl_Check_Button*>(w)->value()?"1":"0");
    }
    static void radio_cb(Fl_Widget *w,void *p){
        auto *d=static_cast<Display*>(p);string option=w->label();edit(d->path,-1,option);
    }
    static void button_cb(Fl_Widget*,void *p){action(static_cast<Display*>(p)->path);}
    static void form_cb(Fl_Widget *w,void *p){
        auto *d=static_cast<Display*>(p);gui_request((d->path+"."+w->label()).c_str());refresh_later();
    }
    void update(){
        Value root(gui_read(path.c_str()));
        if(!root.v){window->clear();grid=nullptr;plot=nullptr;kind.clear();
            window->begin();auto *b=new Fl_Box(10,10,window->w()-20,40);b->copy_label(gui_error());window->end();window->redraw();return;}
        string k=attribute(path,"c");if(k.empty())k="data";
        string label=attribute(path,"l");window->copy_label(label.empty()?path.c_str():label.c_str());
        if(k!=kind || (!grid&&!plot)){
            window->clear();grid=nullptr;plot=nullptr;kind=k;window->begin();
            if(k=="data"){
                grid=new Grid(5,5,window->w()-30,window->h()-10);
                auto *s=new Fl_Scrollbar(window->w()-25,5,20,window->h()-10);
                s->type(FL_VERTICAL);grid->attach(s);window->resizable(grid);
            }else if(k=="chart"||k=="plot"){
                plot=new Plot(5,5,window->w()-10,window->h()-10,k=="chart");window->resizable(plot);
            }else if(k=="check" && gui_type(root.v)==1){
                auto *b=new Fl_Check_Button(15,15,window->w()-30,30);
                double number=0;gui_number(root.v,0,&number);b->value(number!=0);
                b->copy_label(label.empty()?path.c_str():label.c_str());b->callback(check_cb,this);
            }else if(k=="radio" && gui_type(root.v)==4){
                Value a(gui_attr(path.c_str(),"o"));
                if(gui_type(a.v)==-4)for(long long i=0;i<std::min(1000LL,gui_count(a.v));i++){
                    string option=text(a.v,i);auto *b=new Fl_Round_Button(15,15+25*(int)i,window->w()-30,25);
                    b->type(FL_RADIO_BUTTON);b->copy_label(option.c_str());b->value(option==text(root.v));b->callback(radio_cb,this);
                }
            }else if(k=="button"){
                auto *b=new Fl_Button(15,15,window->w()-30,35);
                b->copy_label(label.empty()?path.c_str():label.c_str());b->callback(button_cb,this);
            }else if(k=="form" && gui_type(root.v)==5){
                // First form tier: a directory's children are launchable
                // displays. Recursive in-window arrangement is a later tier.
                for(long long i=0;i<std::min(1000LL,gui_count(root.v));i++){
                    const char *name=gui_key(root.v,i);if(!name)continue;
                    auto *b=new Fl_Button(15,15+28*(int)i,window->w()-30,26);
                    b->copy_label(name);b->callback(form_cb,this);
                }
            }else{
                auto *b=new Fl_Box(15,15,window->w()-30,35);b->copy_label("Unsupported display class");
            }
            window->end();
        }
        if(grid)grid->bind(columns(root.v));
        if(plot)plot->bind(columns(root.v));
        window->redraw();
    }
};
static void release_all(){for(auto *d:views)d->clear_values();}
static void refresh(){
    // Formula reads may enqueue additional shows. Process each batch
    // outside evaluation and deduplicate by canonical path.
    vector<string> names;names.swap(pending);
    for(const auto& name:names){
        auto it=std::find_if(views.begin(),views.end(),[&](Display *d){return d->path==name;});
        if(it==views.end()){auto *d=new Display(name);views.push_back(d);d->window->show();}
        else (*it)->window->show();
    }
    for(auto *d:views)if(d->window->shown())d->update();else d->clear_values();
    if(!pending.empty())refresh_later();
    sync_timer();
}
static void refresh_cb(void*){refresh();}
static void refresh_later(){
    if(!Fl::has_timeout(refresh_cb))Fl::add_timeout(0,refresh_cb);
}
static long long timer_interval=0;
static void timer_cb(void*) {
    release_all();
    if(!gui_timer_tick())report(gui_error());
    refresh();
}
static void sync_timer() {
    long long next=gui_timer_interval();
    if(timer_interval!=next){Fl::remove_timeout(timer_cb);timer_interval=next;}
    if(next>0 && !Fl::has_timeout(timer_cb))Fl::add_timeout(next*.001,timer_cb);
}
static void edit(const string& path,long long index,const string& value){
    release_all();int ok=gui_edit(path.c_str(),index,value.c_str());report(ok?"Updated":gui_error());refresh_later();
}
static void action(const string& path){
    release_all();int ok=gui_action(path.c_str());report(ok?"Executed":gui_error());refresh_later();
}
static void evaluate(Fl_Widget*,void *p){
    auto *input=static_cast<Fl_Input*>(p);string source=input->value();
    release_all();Value result(gui_eval(source.c_str()));
    if(!result.v)report(gui_error());
    else if(gui_type(result.v)<=0 && gui_type(result.v)!=-3)
        report("Result: "+std::to_string(gui_count(result.v))+" items");
    else report(text(result.v));
    result=Value();refresh_later();
}
static void open_display(Fl_Widget*,void *p){
    auto *input=static_cast<Fl_Input*>(p);const char *name=gui_path(input->value());
    if(!name){report(gui_error());return;}gui_request(name);refresh_later();
}
static int layout_test(){
    const char *statements[]={"d.a:!10000000","d.b:1.0 2.0","d.c:\"abc\"",
        "flag:1","flag..c:`check","choice:`a","choice..o:`a`b","choice..c:`radio",
        "go:\"flag:0\"","go..c:`button","chart:1 2 3","chart..c:`chart",
        "plot:1 3 2","plot..c:`plot","f.a:1","f..c:`form"};
    for(auto *s:statements){Value v(gui_eval(s));if(!v.v){fprintf(stderr,"%s: %s\n",s,gui_error());return 1;}}
    Display data(".k.d");data.update();
    if(!data.grid || data.grid->cols()!=3 || !data.grid->check_viewport(10000000)){
        fprintf(stderr,"GUI viewport test failed\n");return 1;
    }
    data.clear_values();
    for(const char *p:{".k.flag",".k.choice",".k.go",".k.chart",".k.plot",".k.f"}){
        Display d(p);d.update();if(d.kind.empty() || !d.window->children())return 1;
    }
    puts("FLTK layout construction and bounded 10M-row viewport OK");return 0;
}
}
extern "C" void gui_request(const char *path){if(path && std::find(pending.begin(),pending.end(),path)==pending.end())pending.emplace_back(path);}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--gui-self-test")){gui_init(1,argv);return layout_test();}
    gui_init(argc,argv);
    Fl::scheme("gtk+");
    Fl_Double_Window console(720,126,"Kona desktop");
    Fl_Input command(74,10,550,28,"K:");
    Fl_Button run(632,10,78,28,"Run");
    Fl_Input name(74,48,550,28,"Display:");
    Fl_Button open(632,48,78,28,"Show");
    Fl_Output result(74,86,636,28,"Result:");
    status=&result;
    command.when(FL_WHEN_ENTER_KEY_ALWAYS);command.callback(evaluate,&command);run.callback(evaluate,&command);
    name.when(FL_WHEN_ENTER_KEY_ALWAYS);name.callback(open_display,&name);open.callback(open_display,&name);
    console.resizable(command);console.end();console.show();
    refresh();
    int rc=Fl::run();for(auto *v:views)delete v;views.clear();return rc;
}
