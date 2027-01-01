#include "game/ui/Movie/DisplayList.h"
#include <cstdlib>
#include <iostream>
#include <utility>
using namespace icarus::movie;
static void check(bool valid,int line){if(!valid){std::cerr<<"display check failed line "<<line<<'\n';std::exit(1);}}
#define CHECK(x) check(bool(x),__LINE__)
struct Writer {
    std::vector<uint8_t> bytes;size_t bit=0;
    void bits(uint32_t value,unsigned n){for(unsigned i=n;i;--i){if(bit%8==0)bytes.push_back(0);bytes.back()|=((value>>(i-1))&1)<<(7-bit%8);++bit;}}
    void align(){bit=(bit+7)&~size_t(7);}
    void byte(uint8_t v){align();bits(v,8);}
    void word(uint16_t v){byte(uint8_t(v));byte(uint8_t(v>>8));}
    void rect(){bits(8,5);bits(0,8);bits(100,8);bits(0,8);bits(100,8);align();}
    void matrix(int x=0,int y=0){bits(0,1);bits(0,1);bits(12,5);bits(uint32_t(x),12);bits(uint32_t(y),12);align();}
    void scaledMatrix(){bits(1,1);bits(19,5);bits(131072,19);bits(131072,19);bits(0,1);bits(12,5);bits(200,12);bits(0,12);align();}
    void colorTransform(int multiply,int add){bits(1,1);bits(1,1);bits(11,4);for(int i=0;i<4;++i)bits(uint32_t(multiply),11);for(int i=0;i<4;++i)bits(uint32_t(add),11);align();}
};
static std::vector<uint8_t> square(){
    Writer w;w.word(1);w.rect();w.byte(1);w.byte(0);w.byte(255);w.byte(0);w.byte(0);w.byte(0);
    w.bits(1,4);w.bits(0,4); // one fill bit, no line bits
    w.bits(0,1);w.bits(4,5);w.bits(1,1); // fill on the right
    for(auto delta:{std::pair<int,int>{100,0},{0,100},{-100,0},{0,-100}}){
        w.bits(1,1);w.bits(1,1);w.bits(6,4);w.bits(1,1);w.bits(uint32_t(delta.first),8);w.bits(uint32_t(delta.second),8);
    }
    w.bits(0,6);w.align();return w.bytes;
}
static void add(MovieFile& m,uint16_t code,std::vector<uint8_t> data,unsigned depth=0){
    m.tags.push_back({code,m.bytes.size(),data.size(),depth});m.bytes.insert(m.bytes.end(),data.begin(),data.end());
}
static std::vector<uint8_t> place(uint16_t id,uint16_t depth,int x=0,uint16_t clip=0){
    Writer w;w.byte(uint8_t(6|(clip?64:0)));w.word(depth);w.word(id);w.matrix(x);if(clip)w.word(clip);return w.bytes;
}
int main(){
    MovieFile m;m.version=8;m.frameCount=1;add(m,2,square());add(m,26,place(1,4,50));
    add(m,26,place(1,2,-100));add(m,1,{});add(m,26,place(1,9));add(m,0,{});
    Dictionary d;StaticFrame f;std::string error;
    CHECK(buildDictionary(m,d,error));CHECK(d.shapes.size()==1&&d.shapes.at(1).edges.size()==4);
    CHECK(d.shapes.at(1).fills[0].color.r==255);CHECK(d.shapes.at(1).edges[2].end.x==0);
    CHECK(firstFrame(m,d,f,error));CHECK(f.commands.size()==2);CHECK(f.commands[0].object.depth==2&&f.commands[0].world.x==-100);
    CHECK(f.commands[1].world.x==50);CHECK(f.diagnostics.empty());
    CHECK(!firstFrame(m,d,f,error,{100,100,1,10})&&f.commands.size()==2);
    CHECK(!buildDictionary(m,d,error,{3,100,100,10})&&d.shapes.size()==1);
    DisplayLimits records;records.maxShapeRecords=1;CHECK(!buildDictionary(m,d,error,records));
    auto invalid=m;add(invalid,2,square());CHECK(!buildDictionary(invalid,d,error));
    for(size_t n=0;n<square().size();++n){
        MovieFile truncated;auto bytes=square();bytes.resize(n);add(truncated,2,bytes);CHECK(!buildDictionary(truncated,d,error));
    }
    // A video is a box for a picture of its id
    MovieFile video;video.version=8;add(video,60,{6,0,1,0,40,0,30,0,0,0});add(video,26,place(6,1,20));add(video,1,{});
    CHECK(buildDictionary(video,d,error)&&firstFrame(video,d,f,error)&&f.commands.size()==1&&f.commands[0].kind==DrawCommand::ShapeDraw);
    CHECK((d.videos.at(6)==std::array<unsigned,2>{40,30})&&d.shapes.at(6).edges.size()==4);
    for(size_t n=0;n<8;++n){MovieFile truncated;add(truncated,60,std::vector<uint8_t>(video.bytes.begin(),video.bytes.begin()+n));CHECK(!buildDictionary(truncated,d,error));}
    // Updates preserve character identity, RemoveObject2 erases only its depth.
    m.tags.resize(3);m.bytes.resize(m.tags.back().offset+m.tags.back().size);
    Writer move;move.byte(5);move.word(4);move.matrix(75);add(m,26,move.bytes);add(m,28,{2,0});add(m,1,{});
    CHECK(buildDictionary(m,d,error)&&firstFrame(m,d,f,error));CHECK(f.commands.size()==1&&f.commands[0].world.x==75);
    // A sprite child inherits the root transform. A mask brackets its content.
    m={};m.version=8;add(m,2,square());add(m,39,{2,0,1,0});add(m,26,place(1,1,30),1);add(m,1,{},1);add(m,0,{},1);
    add(m,26,place(1,1,0,3));add(m,26,place(2,2,200));add(m,26,place(1,4,400));add(m,1,{});
    CHECK(buildDictionary(m,d,error)&&firstFrame(m,d,f,error));CHECK(f.commands.size()==6);
    CHECK(f.commands[0].kind==DrawCommand::BeginMask&&f.commands[2].kind==DrawCommand::MaskContent);
    CHECK(f.commands[3].world.x==230&&f.commands[3].nesting==1);
    CHECK(f.commands[4].kind==DrawCommand::EndMask&&f.commands[5].world.x==400);
    CHECK(!firstFrame(m,d,f,error,{100,100,100,0}));
    // Scale and color composition operate in twips / unpremultiplied RGBA units.
    m={};m.version=8;add(m,2,square());add(m,39,{2,0,1,0});
    Writer child;child.byte(14);child.word(1);child.word(1);child.matrix(30);child.colorTransform(128,10);
    add(m,26,child.bytes,1);add(m,1,{},1);add(m,0,{},1);
    Writer parent;parent.byte(14);parent.word(1);parent.word(2);parent.scaledMatrix();parent.colorTransform(512,5);
    add(m,26,parent.bytes);CHECK(buildDictionary(m,d,error)&&firstFrame(m,d,f,error));
    CHECK(f.commands[0].world.x==260&&f.commands[0].world.a==2);
    CHECK(f.commands[0].color.multiply[0]==1&&f.commands[0].color.add[0]==25);
    // Quadratic edges retain their control point, rather than flattening to lines.
    Writer curve;curve.word(1);curve.rect();curve.byte(1);curve.byte(0);curve.byte(0);curve.byte(255);curve.byte(0);curve.byte(0);
    curve.bits(1,4);curve.bits(0,4);curve.bits(0,1);curve.bits(4,5);curve.bits(1,1);
    curve.bits(1,1);curve.bits(0,1);curve.bits(6,4);
    curve.bits(50,8);curve.bits(0,8);curve.bits(50,8);curve.bits(100,8);curve.bits(0,6);curve.align();
    m={};add(m,2,curve.bytes);CHECK(buildDictionary(m,d,error));
    CHECK(d.shapes.at(1).edges[0].curved&&d.shapes.at(1).edges[0].control.x==50&&d.shapes.at(1).edges[0].end.y==100);
    // Crossing clip ranges are rejected instead of emitting an invalid mask stack.
    m={};m.version=8;add(m,2,square());add(m,26,place(1,1,0,3));add(m,26,place(1,2,0,4));
    CHECK(buildDictionary(m,d,error)&&!firstFrame(m,d,f,error));
    // Recursive sprite placement and moves at empty depth fail explicitly.
    m={};m.version=8;add(m,39,{2,0,1,0});add(m,26,place(2,1),1);add(m,1,{},1);add(m,0,{},1);add(m,26,place(2,1));
    CHECK(buildDictionary(m,d,error)&&!firstFrame(m,d,f,error));
    m={};m.version=8;add(m,26,move.bytes);CHECK(buildDictionary(m,d,error)&&!firstFrame(m,d,f,error));
    // Unknown characters remain visible as unsupported draw data, never invented geometry.
    m={};m.version=8;add(m,26,place(400,1));CHECK(buildDictionary(m,d,error)&&firstFrame(m,d,f,error));
    CHECK(f.commands[0].kind==DrawCommand::Unsupported&&!f.diagnostics.empty());
    m.tags[0].size=SIZE_MAX;CHECK(!buildDictionary(m,d,error));
    std::cout<<"movie display checks passed\n";
}
