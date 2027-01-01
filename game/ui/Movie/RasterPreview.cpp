#include "RasterPreview.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace icarus::movie {
namespace {
struct Invalid:std::runtime_error{using std::runtime_error::runtime_error;};
void need(bool valid,const char* text){if(!valid)throw Invalid(text);}
Vertex apply(Matrix m,Vertex p){return {m.a*p.x+m.c*p.y+m.x,m.b*p.x+m.d*p.y+m.y};}
bool inverse(Matrix m,Matrix& out){
    if(!std::isfinite(m.a)||!std::isfinite(m.b)||!std::isfinite(m.c)||!std::isfinite(m.d)||!std::isfinite(m.x)||!std::isfinite(m.y))return false;
    double det=m.a*m.d-m.b*m.c;if(!std::isfinite(det)||std::abs(det)<1e-20)return false;
    out={m.d/det,-m.b/det,-m.c/det,m.a/det,0,0};out.x=-out.a*m.x-out.c*m.y;out.y=-out.b*m.x-out.d*m.y;
    return std::isfinite(out.a)&&std::isfinite(out.b)&&std::isfinite(out.c)&&std::isfinite(out.d)&&std::isfinite(out.x)&&std::isfinite(out.y);
}
double edge(Vertex a,Vertex b,Vertex p){return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);}
bool inside(Vertex a,Vertex b,Vertex p){
    double e=edge(a,b,p);bool topLeft=b.y<a.y||(b.y==a.y&&b.x>a.x);
    return e>1e-9||(std::abs(e)<=1e-9&&topLeft);
}
double unit(double v){return std::clamp(v,0.,1.);}
double linear(double s){return s<=.04045?s/12.92:std::pow((s+.055)/1.055,2.4);}
double srgb(double s){return s<=.0031308?s*12.92:1.055*std::pow(s,1./2.4)-.055;}
std::array<double,4> channels(Color c){return {double(c.r),double(c.g),double(c.b),double(c.a)};}
std::array<double,4> bitmap(const Fill& fill,const TexturePixels& image,Vertex p,unsigned logicalWidth,unsigned logicalHeight){
    Matrix inv;need(inverse(fill.matrix,inv),"singular bitmap matrix");p=apply(inv,p);need(std::isfinite(p.x)&&std::isfinite(p.y),"bitmap coordinate overflow");
    p.x*=double(image.width)/logicalWidth;p.y*=double(image.height)/logicalHeight;
    bool repeat=fill.type==0x40||fill.type==0x42,smooth=fill.type==0x40||fill.type==0x41;
    auto coordinate=[&](double v,unsigned size){if(repeat){v=std::fmod(v,double(size));if(v<0)v+=size;}else v=std::clamp(v,0.,double(size-1));return unsigned(std::floor(v));};
    auto sample=[&](double x,double y){size_t at=(size_t(coordinate(y,image.height))*image.width+coordinate(x,image.width))*4;std::array<double,4> value;for(unsigned i=0;i<4;++i)value[i]=image.rgba[at+i];return value;};
    if(!smooth)return sample(p.x,p.y);
    double x=p.x-.5,y=p.y-.5,fx=x-std::floor(x),fy=y-std::floor(y);auto a=sample(std::floor(x),std::floor(y)),b=sample(std::floor(x)+1,std::floor(y)),c=sample(std::floor(x),std::floor(y)+1),d=sample(std::floor(x)+1,std::floor(y)+1);
    // Interpolate premultiplied samples to avoid color fringes at alpha edges.
    double alpha=(a[3]*(1-fx)+b[3]*fx)*(1-fy)+(c[3]*(1-fx)+d[3]*fx)*fy;
    std::array<double,4> out{0,0,0,alpha};if(alpha>0)for(unsigned i=0;i<3;++i)out[i]=((a[i]*a[3]*(1-fx)+b[i]*b[3]*fx)*(1-fy)+(c[i]*c[3]*(1-fx)+d[i]*d[3]*fx)*fy)/alpha;return out;
}
std::array<double,4> paint(const Fill& f,Vertex p){
    if(f.type==0)return channels(f.color);
    Matrix inv;need(inverse(f.matrix,inv),"singular gradient matrix");p=apply(inv,p);
    need(std::isfinite(p.x)&&std::isfinite(p.y),"gradient coordinate overflow");
    double t=f.type==0x10?(p.x+16384)/32768:std::hypot(p.x,p.y)/16384;
    if(f.spread==1){t=std::fmod(t,2.);if(t<0)t+=2;if(t>1)t=2-t;}
    else if(f.spread==2){t-=std::floor(t);}else t=unit(t);
    double ratio=t*255.;const auto* a=&f.stops.front();const auto* b=a;
    for(const auto& stop:f.stops){b=&stop;if(stop.ratio>=ratio)break;a=&stop;}
    double mix=a->ratio==b->ratio?0:unit((ratio-a->ratio)/(b->ratio-a->ratio));
    auto ca=channels(a->color),cb=channels(b->color);
    for(unsigned i=0;i<4;++i){
        if(f.interpolation==1&&i<3)ca[i]=255*srgb(linear(ca[i]/255)*(1-mix)+linear(cb[i]/255)*mix);
        else ca[i]=ca[i]*(1-mix)+cb[i]*mix;
    }
    return ca;
}
struct MaskLayer{std::vector<uint8_t> pixels;bool building=true;};
struct IsolatedLayer{std::vector<uint8_t> pixels;ColorTransform color;};
struct Renderer {
    const MovieFile& movie;const Dictionary& dictionary;unsigned width,height;RasterLimits limits;const RasterAssets* assets;
    RasterImage result;std::set<std::string> pending;std::vector<MaskLayer> masks;std::vector<IsolatedLayer> layers;
    std::map<uint16_t,ShapeMesh> meshes;std::map<uint16_t,double> scales;size_t work=0,cachedVertices=0;
    void tick(){need(work<limits.maxWork,"raster work budget");++work;}
    std::vector<uint8_t>& currentPixels(){return layers.empty()?result.rgba:layers.back().pixels;}
    Vertex screen(Vertex p){return {(p.x-movie.bounds[0])*width/(double(movie.bounds[1])-movie.bounds[0]),(p.y-movie.bounds[2])*height/(double(movie.bounds[3])-movie.bounds[2])};}
    std::array<int,4> coverage(const FillMesh& fill,Matrix world,std::vector<uint8_t>& covered){
        std::array<int,4> bounds{int(width),int(height),0,0};
        for(const auto& tri:fill.triangles){
            tick();Vertex a=screen(apply(world,tri[0])),b=screen(apply(world,tri[1])),c=screen(apply(world,tri[2]));
            for(const auto& p:{a,b,c})need(std::isfinite(p.x)&&std::isfinite(p.y),"nonfinite screen vertex");
            double area=edge(a,b,c);need(std::isfinite(area),"screen triangle overflow");if(std::abs(area)<1e-12)continue;
            if(area<0)std::swap(b,c);
            double left=std::max(0.,std::min({a.x,b.x,c.x})),right=std::min(double(width),std::max({a.x,b.x,c.x}));
            double top=std::max(0.,std::min({a.y,b.y,c.y})),bottom=std::min(double(height),std::max({a.y,b.y,c.y}));
            if(left>=right||top>=bottom)continue;
            int x0=int(std::floor(left)),x1=int(std::ceil(right)),y0=int(std::floor(top)),y1=int(std::ceil(bottom));
            bounds[0]=std::min(bounds[0],x0);bounds[1]=std::min(bounds[1],y0);bounds[2]=std::max(bounds[2],x1);bounds[3]=std::max(bounds[3],y1);
            for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){tick();Vertex p{x+.5,y+.5};if(inside(a,b,p)&&inside(b,c,p)&&inside(c,a,p))covered[size_t(y)*width+x]=1;}
        }
        return bounds;
    }
    void draw(const DrawCommand& command){
        const auto shape=dictionary.shapes.find(command.object.character);need(shape!=dictionary.shapes.end(),"draw references missing shape");
        const Shape& s=shape->second;
        for(unsigned i=0;i<4;++i)need(std::isfinite(command.color.multiply[i])&&std::isfinite(command.color.add[i]),"nonfinite color transform");
        if(!s.strokes.empty())pending.insert("stroke rendering pending");
        auto found=meshes.find(s.id);
        if(found==meshes.end()){
            ShapeMesh mesh;std::string error;TessellationLimits tess;
            // Use the largest instance's screen scale before caching geometry.
            tess.curveTolerance=.25/std::max(scales[s.id],1e-12);
            bool valid=tessellate(s,mesh,error,tess);need(valid,error.c_str());
            for(const auto& fill:mesh.fills){
                need(fill.triangles.size()<=limits.maxTriangles-result.triangles,"preview triangle budget");result.triangles+=fill.triangles.size();
                for(const auto& contour:fill.contours){need(contour.points.size()<=limits.maxMeshVertices-cachedVertices,"preview mesh memory budget");cachedVertices+=contour.points.size();}
            }
            found=meshes.emplace(s.id,std::move(mesh)).first;
        }
        ++result.shapeDraws;
        Matrix invWorld; if(!inverse(command.world,invWorld))return;
        for(const auto& mesh:found->second.fills){
            need(mesh.fill&&mesh.fill<=s.fills.size(),"mesh fill range");const Fill& fill=s.fills[mesh.fill-1];
            int target=-1;for(size_t i=0;i<masks.size();++i)if(masks[i].building)target=int(i);
            const TexturePixels* texture=nullptr;
            unsigned logicalWidth=0,logicalHeight=0;
            if(target<0&&fill.type>=0x40&&fill.type<=0x43){
                if(assets){auto at=assets->images.find(fill.bitmap);if(at!=assets->images.end())texture=&at->second;}
                if(!texture&&dictionary.videos.count(fill.bitmap))continue; // nothing plays
                if(!texture){pending.insert("unbound bitmap "+std::to_string(fill.bitmap));continue;}
                need(texture->width&&texture->height&&size_t(texture->width)<=limits.maxPixels/texture->height&&texture->rgba.size()==size_t(texture->width)*texture->height*4,"invalid bitmap pixels");
                logicalWidth=texture->width;logicalHeight=texture->height;
                auto logical=assets->logicalSizes.find(fill.bitmap);if(logical!=assets->logicalSizes.end()){logicalWidth=logical->second.first;logicalHeight=logical->second.second;}
                need(logicalWidth&&logicalHeight,"empty logical bitmap size");
                Matrix test;if(!inverse(fill.matrix,test)){pending.insert("singular bitmap matrix");continue;}
            }else if(target<0 && fill.type!=0 && fill.type!=0x10 && fill.type!=0x12){pending.insert("focal-gradient rendering pending");continue;}
            if(target<0 && fill.type!=0&&!texture){
                if(fill.stops.empty()||fill.spread>2||fill.interpolation>1){pending.insert("unsupported gradient parameters");continue;}
                need(std::is_sorted(fill.stops.begin(),fill.stops.end(),[](const GradientStop& a,const GradientStop& b){return a.ratio<b.ratio;}),"unsorted gradient stops");
                Matrix test;if(!inverse(fill.matrix,test)){pending.insert("singular gradient matrix");continue;}
            }
            std::vector<uint8_t> covered(size_t(width)*height);auto bounds=coverage(mesh,command.world,covered);
            for(int y=bounds[1];y<bounds[3];++y)for(int x=bounds[0];x<bounds[2];++x){size_t pixel=size_t(y)*width+x;
                tick();if(!covered[pixel])continue;bool visible=true;
                for(const auto& mask:masks)if(!mask.building&&!mask.pixels[pixel]){visible=false;break;}
                if(!visible)continue;
                if(target>=0){masks[size_t(target)].pixels[pixel]=1;continue;}
                double px=(double(pixel%width)+.5)*(double(movie.bounds[1])-movie.bounds[0])/width+movie.bounds[0];
                double py=(double(pixel/width)+.5)*(double(movie.bounds[3])-movie.bounds[2])/height+movie.bounds[2];
                auto color=texture?bitmap(fill,*texture,apply(invWorld,{px,py}),logicalWidth,logicalHeight):paint(fill,apply(invWorld,{px,py}));
                for(unsigned channel=0;channel<4;++channel)color[channel]=std::clamp(color[channel]*command.color.multiply[channel]+command.color.add[channel],0.,255.);
                auto& pixels=currentPixels();double alpha=color[3]/255.,dest=pixels[pixel*4+3]/255.,out=alpha+dest*(1-alpha);
                if(out>0)for(unsigned channel=0;channel<3;++channel)pixels[pixel*4+channel]=uint8_t(std::lround((color[channel]*alpha+pixels[pixel*4+channel]*dest*(1-alpha))/out));
                pixels[pixel*4+3]=uint8_t(std::lround(out*255));
            }
        }
    }
    void beginLayer(const DrawCommand& command){
        const size_t bytes=size_t(width)*height*4;need(layers.size()<16&&bytes<=limits.maxLayerBytes/(layers.size()+1),"layer memory budget");
        layers.push_back({std::vector<uint8_t>(bytes),command.color});
    }
    void endLayer(){
        need(!layers.empty(),"invalid layer pop");IsolatedLayer source=std::move(layers.back());layers.pop_back();auto& destination=currentPixels();
        int maskTarget=-1;for(size_t i=0;i<masks.size();++i)if(masks[i].building)maskTarget=int(i);
        for(size_t pixel=0;pixel<size_t(width)*height;++pixel){
            tick();size_t at=pixel*4;double channels[4];for(unsigned c=0;c<4;++c)channels[c]=std::clamp(source.pixels[at+c]*source.color.multiply[c]+source.color.add[c],0.,255.);
            if(channels[3]<=0)continue;
            if(maskTarget>=0){masks[size_t(maskTarget)].pixels[pixel]=1;continue;}
            bool visible=true;for(const auto& mask:masks)if(!mask.building&&!mask.pixels[pixel]){visible=false;break;}if(!visible)continue;
            double alpha=channels[3]/255.,dest=destination[at+3]/255.,out=alpha+dest*(1-alpha);
            if(out>0)for(unsigned c=0;c<3;++c)destination[at+c]=uint8_t(std::lround((channels[c]*alpha+destination[at+c]*dest*(1-alpha))/out));
            destination[at+3]=uint8_t(std::lround(out*255));
        }
    }
};
}
bool rasterPreview(const MovieFile& movie,const Dictionary& dictionary,const StaticFrame& frame,unsigned width,unsigned height,RasterImage& output,std::string& error,RasterLimits limits,const RasterAssets* assets){
    error.clear();try{
        need(width&&height&&size_t(width)<=limits.maxPixels/height,"preview pixel budget");
        need(width<=16384&&height<=16384,"preview dimension limit");
        need(movie.bounds[1]>movie.bounds[0]&&movie.bounds[3]>movie.bounds[2],"empty stage");
        Renderer r{movie,dictionary,width,height,limits,assets};r.result.width=width;r.result.height=height;r.result.rgba.resize(size_t(width)*height*4);
        double sx=width/(double(movie.bounds[1])-movie.bounds[0]),sy=height/(double(movie.bounds[3])-movie.bounds[2]);
        for(const auto& cmd:frame.commands)if(cmd.kind==DrawCommand::ShapeDraw){
            double scale=std::hypot(std::hypot(cmd.world.a*sx,cmd.world.c*sx),std::hypot(cmd.world.b*sy,cmd.world.d*sy));
            need(std::isfinite(scale),"nonfinite preview scale");r.scales[cmd.object.character]=std::max(r.scales[cmd.object.character],scale);
        }
        for(const auto& message:frame.diagnostics)r.pending.insert(message);
        for(const auto& cmd:frame.commands){
            r.tick();switch(cmd.kind){
            case DrawCommand::BeginMask:need(r.masks.size()<32&&size_t(width)*height<=limits.maxMaskBytes/(r.masks.size()+1),"mask memory budget");r.masks.push_back({std::vector<uint8_t>(size_t(width)*height),true});break;
            case DrawCommand::MaskContent:need(!r.masks.empty()&&r.masks.back().building,"invalid mask activation");r.masks.back().building=false;break;
            case DrawCommand::EndMask:need(!r.masks.empty()&&!r.masks.back().building,"invalid mask pop");r.masks.pop_back();break;
            case DrawCommand::BeginLayer:r.beginLayer(cmd);break;
            case DrawCommand::EndLayer:r.endLayer();break;
            case DrawCommand::ShapeDraw:r.draw(cmd);break;
            case DrawCommand::Unsupported:r.pending.insert("text/image/unsupported character omitted");break;
            }
        }
        need(r.masks.empty(),"unclosed mask stack");need(r.layers.empty(),"unclosed isolated layer");r.result.diagnostics.assign(r.pending.begin(),r.pending.end());output=std::move(r.result);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
}
