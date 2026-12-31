#ifndef KONA_GUI_PATH_CACHE_H
#define KONA_GUI_PATH_CACHE_H
#include <algorithm>
#include <vector>

// The unordered line cache retains source order, not X order. For dense
// paths choose the first/last and X/Y extrema of each consecutive block.
// Missing samples increment the run ID; never connect different runs.
struct GuiPathPoint {
    double x,y;
    long long index,run;
};
class GuiPathCache {
    long long block=-1;
    GuiPathPoint reps[6]{};
    void flush(){
        if(block<0)return;
        std::sort(reps,reps+6,[](const GuiPathPoint& a,const GuiPathPoint& b){return a.index<b.index;});
        for(auto& p:reps)if(points.empty()||points.back().index!=p.index)points.push_back(p);
        block=-1;
    }
public:
    std::vector<GuiPathPoint> points;
    void add(long long group,GuiPathPoint p){
        if(group!=block){
            flush();block=group;for(auto& r:reps)r=p;return;
        }
        reps[1]=p;
        if(p.x<reps[2].x)reps[2]=p;
        if(p.x>reps[3].x)reps[3]=p;
        if(p.y<reps[4].y)reps[4]=p;
        if(p.y>reps[5].y)reps[5]=p;
    }
    void finish(){flush();}
};

// Clip a segment in normalized X before converting to display coordinates.
// This also retains a crossing with both endpoints outside the viewport.
inline bool gui_clip_path(double left,double right,double& a,double& b,double& c,double& d){
    if((a<left&&c<left)||(a>right&&c>right))return false;
    if(a<left||a>right){
        double x=a<left?left:right;
        b+=(d-b)*((x-a)/(c-a));a=x;
    }
    if(c<left||c>right){
        double x=c<left?left:right;
        d=b+(d-b)*((x-a)/(c-a));c=x;
    }
    return true;
}
#endif
