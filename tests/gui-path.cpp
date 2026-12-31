#include "gui_path_cache.h"
#include <cassert>
#include <cstdio>

int main(){
    GuiPathCache exact;
    // Reversing and repeated X values remain in original order.
    double xs[]={0,1,.2,.2,.8,0};
    for(long long i=0;i<6;i++)exact.add(i,{xs[i],i/5.,i,i<3?0:1});
    exact.finish();
    assert(exact.points.size()==6);
    for(long long i=0;i<6;i++){
        assert(exact.points[i].index==i && exact.points[i].x==xs[i]);
        assert(exact.points[i].run==(i<3?0:1));
    }
    GuiPathCache dense;
    for(long long i=0;i<1000000;i++)dense.add(i/10000,{i%2?1.:0.,i%7?0.:1.,i,i/12500});
    dense.finish();
    assert(dense.points.size()<=600);
    assert(dense.points.front().index==0 && dense.points.back().index==999999);
    for(size_t i=1;i<dense.points.size();i++)assert(dense.points[i].index>dense.points[i-1].index);
    double a=1,b=1,c=0,d=0;
    assert(gui_clip_path(.25,.75,a,b,c,d)&&a==.75&&b==.75&&c==.25&&d==.25);
    a=0;b=0;c=1;d=1;
    assert(gui_clip_path(.25,.75,a,b,c,d)&&a==.25&&b==.25&&c==.75&&d==.75);
    a=c=.1;b=0;d=1;assert(!gui_clip_path(.25,.75,a,b,c,d));
    a=c=.5;assert(gui_clip_path(.25,.75,a,b,c,d));
    puts("GUI source-order path reduction, bounded cache and viewport clipping OK");
}
