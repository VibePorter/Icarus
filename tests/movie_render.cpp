#include "game/ui/Movie/RasterPreview.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace icarus::movie;
static void check(bool valid,int line){if(!valid){std::cerr<<"render check failed line "<<line<<'\n';std::exit(1);}}
#define CHECK(x) check(bool(x),__LINE__)
static void contour(Shape& shape,std::initializer_list<Point> points,bool left=false){
    std::vector<Point> list(points);for(size_t i=0;i<list.size();++i){Edge e;e.start=list[i];e.end=list[(i+1)%list.size()];if(left)e.fillLeft=1;else e.fillRight=1;shape.edges.push_back(e);}
}
static Shape square(int width=100,int height=100){
    Shape s;s.id=1;s.fills.push_back({});s.fills[0].color={255,0,0,128};contour(s,{{0,0},{width,0},{width,height},{0,height}});return s;
}
static double area(const ShapeMesh& mesh){double a=0;for(const auto& fill:mesh.fills)for(const auto& t:fill.triangles)a+=std::abs((t[1].x-t[0].x)*(t[2].y-t[0].y)-(t[1].y-t[0].y)*(t[2].x-t[0].x))*.5;return a;}
static DrawCommand draw(uint16_t id=1){DrawCommand c{};c.kind=DrawCommand::ShapeDraw;c.object.character=id;return c;}
int main(){
    ShapeMesh mesh;std::string error;auto s=square();
    CHECK(tessellate(s,mesh,error));CHECK(area(mesh)==10000&&mesh.fills[0].contours.size()==1);
    contour(s,{{25,25},{75,25},{75,75},{25,75}});
    CHECK(tessellate(s,mesh,error)&&area(mesh)==7500);
    s.flags=4;CHECK(tessellate(s,mesh,error)&&area(mesh)==10000);
    s=square();contour(s,{{25,25},{75,25},{75,75},{25,75}},true);s.flags=4;
    CHECK(tessellate(s,mesh,error)&&area(mesh)==7500);
    s=square();s.edges.clear();contour(s,{{0,0},{100,0},{100,50},{50,50},{50,100},{0,100}});
    CHECK(tessellate(s,mesh,error)&&area(mesh)==7500);
    s.edges.clear();contour(s,{{0,0},{100,100},{0,100},{100,0}});
    CHECK(tessellate(s,mesh,error)&&area(mesh)==5000);
    // Curve area is known analytically: integral of 200t(1-t) dx = 10000/3.
    s.edges.clear();Edge curve;curve.start={0,0};curve.control={50,100};curve.end={100,0};curve.curved=true;curve.fillRight=1;s.edges.push_back(curve);
    Edge closing;closing.start={100,0};closing.end={0,0};closing.fillRight=1;s.edges.push_back(closing);
    TessellationLimits precise;precise.curveTolerance=.1;
    CHECK(tessellate(s,mesh,error,precise)&&std::abs(area(mesh)-10000./3)<15);
    auto oldArea=area(mesh);s.edges.pop_back();CHECK(!tessellate(s,mesh,error)&&area(mesh)==oldArea);
    s=square();TessellationLimits budget;budget.maxTriangles=1;CHECK(!tessellate(s,mesh,error,budget));
    budget={};budget.maxWork=1;CHECK(!tessellate(s,mesh,error,budget));
    budget={};budget.maxSegments=3;CHECK(!tessellate(s,mesh,error,budget));
    budget={};budget.curveTolerance=0;CHECK(!tessellate(s,mesh,error,budget));
    s.edges[0].fillRight=2;CHECK(!tessellate(s,mesh,error));
    MovieFile movie;movie.bounds={0,100,0,100};Dictionary dictionary;dictionary.shapes[1]=square();
    StaticFrame frame;frame.commands.push_back(draw());RasterImage image;
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));
    // Coverage is unioned before compositing: shared triangle diagonals must not double alpha.
    for(size_t p=0;p<400;++p)CHECK(image.rgba[p*4]==255&&image.rgba[p*4+3]==128);
    contour(dictionary.shapes[1],{{25,25},{75,25},{75,75},{25,75}});
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[(10*20+10)*4+3]==0&&image.rgba[3]==128);
    dictionary.shapes[1]=square();frame.commands.push_back(draw());
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[3]==192);
    auto translucentBlue=square();translucentBlue.id=2;translucentBlue.fills[0].color={0,0,255,128};dictionary.shapes[2]=translucentBlue;
    DrawCommand layer{};layer.kind=DrawCommand::BeginLayer;layer.color.multiply[3]=.5;DrawCommand layerEnd=layer;layerEnd.kind=DrawCommand::EndLayer;
    frame.commands={layer,draw(1),draw(2),layerEnd};CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));
    CHECK(image.rgba[3]==96&&image.rgba[0]>=84&&image.rgba[0]<=86&&image.rgba[2]>=169&&image.rgba[2]<=171);
    dictionary.shapes[1]=square();dictionary.shapes[1].fills[0].color={200,20,10,128};
    layer.color=ColorTransform{};layer.color.multiply[0]=.5;layer.color.add[0]=10;layer.color.multiply[3]=.5;
    DrawCommand nested=layer;nested.color.multiply[0]=.5;nested.color.add[0]=20;nested.color.multiply[3]=.5;
    DrawCommand nestedEnd=nested;nestedEnd.kind=DrawCommand::EndLayer;layerEnd=layer;layerEnd.kind=DrawCommand::EndLayer;
    frame.commands={layer,nested,draw(1),nestedEnd,layerEnd};CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));
    CHECK(image.rgba[3]==32&&image.rgba[0]==70&&image.rgba[1]==20&&image.rgba[2]==10);
    // A bitmap-filled mask still contributes geometry, without requiring texture pixels.
    auto mask=square(50,100);mask.id=2;mask.fills[0].type=0x40;dictionary.shapes[2]=mask;
    DrawCommand begin=draw(2);begin.kind=DrawCommand::BeginMask;DrawCommand activate=begin;activate.kind=DrawCommand::MaskContent;
    DrawCommand end=begin;end.kind=DrawCommand::EndMask;frame.commands={begin,draw(2),activate,draw(),end};
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[3]==128&&image.rgba[(19*4)+3]==0);
    // Nested masks intersect.
    auto top=square(100,50);top.id=3;dictionary.shapes[3]=top;
    frame.commands={begin,draw(2),activate,begin,draw(3),activate,draw(),end,end};
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[3]==128&&image.rgba[(19*20)*4+3]==0);
    frame.commands={draw()};auto& gradient=dictionary.shapes[1].fills[0];gradient.type=0x10;
    gradient.matrix.a=100./32768;gradient.matrix.x=50;gradient.stops={{0,{255,0,0,255}},{255,{0,0,255,255}}};
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[0]>240&&image.rgba[2]<15&&image.rgba[19*4+2]>240);
    frame.commands[0].color.multiply[0]=0;frame.commands[0].color.add[1]=255;
    CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[0]==0&&image.rgba[1]==255);
    gradient.type=0x40;CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[3]==0&&!image.diagnostics.empty());
    auto pixels=image.rgba;RasterLimits rasterLimits;rasterLimits.maxWork=0;
    CHECK(!rasterPreview(movie,dictionary,frame,20,20,image,error,rasterLimits)&&image.rgba==pixels);
    CHECK(!rasterPreview(movie,dictionary,frame,0,20,image,error));
    frame.commands={end};CHECK(!rasterPreview(movie,dictionary,frame,20,20,image,error));
    frame.commands={begin};CHECK(!rasterPreview(movie,dictionary,frame,20,20,image,error));
    frame.commands={draw()};frame.commands[0].world.a=std::numeric_limits<double>::quiet_NaN();
    CHECK(!rasterPreview(movie,dictionary,frame,20,20,image,error));
    // At an exact shared edge, adjacent translucent fills cover a sample once.
    dictionary.shapes[1]=square(50,100);auto right=square(50,100);right.id=2;dictionary.shapes[2]=right;
    frame.commands={draw(),draw(2)};frame.commands[1].world.x=50;
    CHECK(rasterPreview(movie,dictionary,frame,19,19,image,error));
    for(size_t p=0;p<19*19;++p)CHECK(image.rgba[p*4+3]==128);
    // Bitmap fills retain logical dimensions when physical textures are reduced.
    RasterAssets assets;TexturePixels texture;texture.width=2;texture.height=1;texture.rgba={255,0,0,255,0,0,255,255};assets.images[7]=texture;
    assets.logicalSizes[7]={100,100};dictionary.shapes[1]=square();auto& imageFill=dictionary.shapes[1].fills[0];imageFill.type=0x43;imageFill.bitmap=7;
    frame.commands={draw()};CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error,{},&assets));
    CHECK(image.rgba[0]==255&&image.rgba[19*4+2]==255);
    // Clipped sampling extends the edge; repeating sampling tiles the image.
    imageFill.matrix.x=100;CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error,{},&assets));CHECK(image.rgba[19*4]==255);
    imageFill.type=0x42;CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error,{},&assets));CHECK(image.rgba[19*4+2]==255);
    imageFill.type=0x41;imageFill.matrix={};assets.images[7].rgba={255,0,0,255,0,0,255,0};
    CHECK(rasterPreview(movie,dictionary,frame,21,21,image,error,{},&assets));
    CHECK(image.rgba[10*4]==255&&image.rgba[10*4+2]==0&&image.rgba[10*4+3]==128);
    std::cout<<"movie tessellation and raster checks passed\n";
}
