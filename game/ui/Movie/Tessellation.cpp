#include "Tessellation.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <utility>

namespace icarus::movie {
namespace {
struct Invalid:std::runtime_error{using std::runtime_error::runtime_error;};
void need(bool b,const char* text){if(!b)throw Invalid(text);}
Vertex vertex(Point p){return {double(p.x),double(p.y)};}
Vertex midpoint(Vertex a,Vertex b){return {(a.x+b.x)*.5,(a.y+b.y)*.5};}
double cross(Vertex a,Vertex b){return a.x*b.y-a.y*b.x;}
Vertex minus(Vertex a,Vertex b){return {a.x-b.x,a.y-b.y};}
using Key=std::pair<int32_t,int32_t>;
Key key(Point p){return {p.x,p.y};}
struct Segment{Vertex a,b;};
struct Builder {
    TessellationLimits limits;size_t segments=0,triangles=0,work=0;
    void tick(){need(work<limits.maxWork,"tessellation work budget");++work;}
    void append(std::vector<Vertex>& points,Vertex end){need(segments<limits.maxSegments,"flattened segment budget");++segments;points.push_back(end);}
    void curve(std::vector<Vertex>& points,Vertex a,Vertex c,Vertex b,unsigned depth){
        tick();
        // Distance to the chord midpoint bounds quadratic-to-line error, even
        // for degenerate chords and curves that double back along a line.
        Vertex delta=minus(c,midpoint(a,b));
        if(std::hypot(delta.x,delta.y)*.5<=limits.curveTolerance){append(points,b);return;}
        need(depth<limits.curveDepth,"curve subdivision limit");
        Vertex ac=midpoint(a,c),cb=midpoint(c,b),m=midpoint(ac,cb);
        curve(points,a,ac,m,depth+1);curve(points,m,cb,b,depth+1);
    }
    std::vector<Contour> contours(const std::vector<Edge>& edges){
        std::multimap<Key,size_t> pending;
        for(size_t i=0;i<edges.size();++i)pending.emplace(key(edges[i].start),i);
        std::vector<Contour> out;
        while(!pending.empty()){
            Contour contour;Key start=pending.begin()->first,current=start;
            contour.points.push_back({double(start.first),double(start.second)});
            do {
                tick();auto at=pending.find(current);need(at!=pending.end(),"open fill contour");
                const Edge& e=edges[at->second];pending.erase(at);
                if(e.curved)curve(contour.points,vertex(e.start),vertex(e.control),vertex(e.end),0);
                else append(contour.points,vertex(e.end));
                current=key(e.end);
            }while(current!=start);
            out.push_back(std::move(contour));
        }
        return out;
    }
    static double xAt(const Segment& e,double y){return e.a.x+(e.b.x-e.a.x)*((y-e.a.y)/(e.b.y-e.a.y));}
    void triangle(FillMesh& mesh,Vertex a,Vertex b,Vertex c){
        if(std::abs(cross(minus(b,a),minus(c,a)))<1e-10)return;
        need(triangles<limits.maxTriangles,"triangle budget");++triangles;mesh.triangles.push_back({a,b,c});
    }
    void mesh(FillMesh& mesh,bool nonzero){
        std::vector<Segment> edges;std::vector<double> ys;
        for(const auto& contour:mesh.contours)for(size_t i=1;i<contour.points.size();++i){
            Vertex a=contour.points[i-1],b=contour.points[i];
            if(a.y==b.y)continue;
            edges.push_back({a,b});ys.push_back(a.y);ys.push_back(b.y);
        }
        // Intersection ordinates split the sweep into bands in which edge
        // ordering cannot change. Pair and band work are explicitly bounded.
        for(size_t i=0;i<edges.size();++i)for(size_t j=i+1;j<edges.size();++j){
            tick();const auto& a=edges[i];const auto& b=edges[j];
            Vertex u=minus(a.b,a.a),v=minus(b.b,b.a),w=minus(b.a,a.a);double det=cross(u,v);
            if(std::abs(det)<1e-14)continue;
            double t=cross(w,v)/det,s=cross(w,u)/det;
            if(t>0&&t<1&&s>0&&s<1)ys.push_back(a.a.y+t*u.y);
        }
        std::sort(ys.begin(),ys.end());ys.erase(std::unique(ys.begin(),ys.end()),ys.end());
        for(size_t band=1;band<ys.size();++band){
            double lo=ys[band-1],hi=ys[band];if(hi-lo<1e-10)continue;double middle=(lo+hi)*.5;
            std::vector<std::pair<double,size_t>> active;
            for(size_t i=0;i<edges.size();++i){tick();const auto& e=edges[i];if(middle>std::min(e.a.y,e.b.y)&&middle<std::max(e.a.y,e.b.y))active.emplace_back(xAt(e,middle),i);}
            std::sort(active.begin(),active.end());int winding=0;bool parity=false;
            for(size_t i=0;i+1<active.size();++i){
                const auto& left=edges[active[i].second];const auto& right=edges[active[i+1].second];
                winding+=left.b.y>left.a.y?1:-1;parity=!parity;
                if(!(nonzero?winding!=0:parity) || active[i+1].first-active[i].first<1e-10)continue;
                Vertex a{xAt(left,lo),lo},b{xAt(right,lo),lo},c{xAt(right,hi),hi},d{xAt(left,hi),hi};
                triangle(mesh,a,b,c);triangle(mesh,a,c,d);
            }
        }
    }
};
}
bool tessellate(const Shape& shape,ShapeMesh& output,std::string& error,TessellationLimits limits){
    error.clear();try{
        need(std::isfinite(limits.curveTolerance)&&limits.curveTolerance>0&&limits.curveDepth<=32,"invalid curve tolerance/depth");
        Builder b{limits};ShapeMesh result;std::map<uint32_t,std::vector<Edge>> fills;size_t directed=0;
        for(const auto& edge:shape.edges){
            b.tick();need(edge.fillLeft<=shape.fills.size()&&edge.fillRight<=shape.fills.size(),"invalid fill reference");
            if(edge.fillLeft==edge.fillRight)continue;
            if(edge.fillRight){need(directed<limits.maxSegments,"directed edge budget");++directed;fills[edge.fillRight].push_back(edge);}
            if(edge.fillLeft){need(directed<limits.maxSegments,"directed edge budget");++directed;Edge reversed=edge;std::swap(reversed.start,reversed.end);fills[edge.fillLeft].push_back(reversed);}
        }
        for(auto& entry:fills){FillMesh mesh;mesh.fill=entry.first;mesh.contours=b.contours(entry.second);b.mesh(mesh,(shape.flags&4)!=0);result.fills.push_back(std::move(mesh));}
        output=std::move(result);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
}
