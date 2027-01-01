#include "DisplayList.h"
#include <algorithm>
#include <limits>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace icarus::movie {
namespace {
struct Invalid : std::runtime_error { using std::runtime_error::runtime_error; };
void need(bool valid, const char* text) { if (!valid) throw Invalid(text); }
struct Reader {
    const uint8_t* p; size_t size, bit=0;
    uint32_t bits(unsigned n) {
        need(n<=32 && bit<=size*8 && n<=size*8-bit, "truncated movie field");
        uint32_t v=0;
        for(unsigned i=0;i<n;++i,++bit) v=(v<<1)|((p[bit/8]>>(7-bit%8))&1);
        return v;
    }
    int32_t signedBits(unsigned n) {
        need(n<=31,"signed field width");
        uint32_t v=bits(n);
        return n && (v & (1u<<(n-1))) ? int32_t(int64_t(v)-(int64_t(1)<<n)) : int32_t(v);
    }
    void align() { bit=(bit+7)&~size_t(7); }
    uint8_t byte() { align(); return uint8_t(bits(8)); }
    uint16_t word() { uint16_t a=byte(); return a|(uint16_t(byte())<<8); }
    void skip(size_t n) { align(); need(bit/8<=size && n<=size-bit/8,"truncated byte field"); bit+=n*8; }
    std::string text() {
        std::string value;
        for(uint8_t c=byte();c;c=byte()) { need(value.size()<65536,"instance name limit"); value.push_back(char(c)); }
        return value;
    }
    bool done() { align(); return bit/8==size; }
};
Reader reader(const MovieFile& movie, const Tag& tag) {
    need(tag.offset<=movie.bytes.size() && tag.size<=movie.bytes.size()-tag.offset,"invalid timeline tag range");
    need(tag.size<=std::numeric_limits<size_t>::max()/8,"tag size limit");
    return {movie.bytes.data()+tag.offset,tag.size};
}
std::array<int32_t,4> rect(Reader& r) {
    unsigned n=r.bits(5); need(n!=0,"empty RECT width");
    std::array<int32_t,4> v;
    for(auto& c:v) c=r.signedBits(n);
    r.align(); need(v[0]<=v[1] && v[2]<=v[3],"inverted shape bounds"); return v;
}
Matrix matrix(Reader& r) {
    Matrix m;
    if(r.bits(1)) { unsigned n=r.bits(5); m.a=r.signedBits(n)/65536.; m.d=r.signedBits(n)/65536.; }
    if(r.bits(1)) { unsigned n=r.bits(5); m.b=r.signedBits(n)/65536.; m.c=r.signedBits(n)/65536.; }
    unsigned n=r.bits(5); m.x=r.signedBits(n); m.y=r.signedBits(n); r.align(); return m;
}
Color color(Reader& r,bool alpha) {
    Color c; c.r=r.byte(); c.g=r.byte(); c.b=r.byte(); if(alpha)c.a=r.byte(); return c;
}
ColorTransform transform(Reader& r,bool alpha) {
    ColorTransform c; bool add=r.bits(1)!=0, mult=r.bits(1)!=0; unsigned n=r.bits(4);
    if(mult)for(unsigned i=0;i<(alpha?4u:3u);++i)c.multiply[i]=r.signedBits(n)/256.;
    if(add)for(unsigned i=0;i<(alpha?4u:3u);++i)c.add[i]=r.signedBits(n);
    r.align(); return c;
}
Fill fill(Reader& r,unsigned shapeVersion) {
    Fill f; f.type=r.byte();
    if(f.type==0)f.color=color(r,shapeVersion>=3);
    else if(f.type==0x10 || f.type==0x12 || f.type==0x13) {
        f.matrix=matrix(r); f.spread=uint8_t(r.bits(2)); f.interpolation=uint8_t(r.bits(2)); unsigned n=r.bits(4);
        need(n!=0,"empty gradient");
        for(unsigned i=0;i<n;++i) { uint8_t ratio=r.byte(); f.stops.push_back({ratio,color(r,shapeVersion>=3)}); }
        if(f.type==0x13)f.focal=int16_t(r.word())/256.;
    } else if(f.type>=0x40 && f.type<=0x43) { f.bitmap=r.word(); f.matrix=matrix(r); }
    else throw Invalid("unsupported fill encoding");
    return f;
}
unsigned count(Reader& r,unsigned version) {
    unsigned n=r.byte(); return n==255 && version>=2 ? r.word():n;
}
void styles(Reader& r,unsigned version,Shape& shape,size_t& total,const DisplayLimits& limits) {
    unsigned fills=count(r,version); need(fills<=limits.maxStyles-total,"style budget"); total+=fills;
    for(unsigned i=0;i<fills;++i)shape.fills.push_back(fill(r,version));
    unsigned lines=count(r,version); need(lines<=limits.maxStyles-total,"style budget"); total+=lines;
    for(unsigned i=0;i<lines;++i) {
        Stroke line; line.width=r.word();
        if(version==4) {
            // LINESTYLE2 flags are MSB-first fields across two bytes.
            unsigned start=r.bits(2),join=r.bits(2),hasFill=r.bits(1),noH=r.bits(1),noV=r.bits(1),pixel=r.bits(1);
            unsigned reserved=r.bits(5),noClose=r.bits(1),end=r.bits(2);
            need(!reserved,"reserved line flags");
            line.flags=uint16_t((start<<14)|(join<<12)|(hasFill<<11)|(noH<<10)|(noV<<9)|(pixel<<8)|(noClose<<2)|end);
            if(join==2)line.miter=r.word()/256.;
            if(hasFill)line.fill=fill(r,version); else line.fill.color=color(r,true);
        } else line.fill.color=color(r,version>=3);
        shape.strokes.push_back(std::move(line));
    }
}
Point plus(Point p,int32_t dx,int32_t dy) {
    int64_t x=int64_t(p.x)+dx,y=int64_t(p.y)+dy;
    need(x>=INT32_MIN && x<=INT32_MAX && y>=INT32_MIN && y<=INT32_MAX,"shape coordinate overflow");
    return {int32_t(x),int32_t(y)};
}
Shape shape(Reader r,unsigned version,size_t& edges,size_t& styleCount,size_t& records,const DisplayLimits& limits) {
    Shape s; s.id=r.word(); s.bounds=rect(r); s.edgeBounds=s.bounds;
    if(version==4) { s.edgeBounds=rect(r); s.flags=r.byte(); need(!(s.flags&0xf8),"reserved shape flags"); }
    styles(r,version,s,styleCount,limits);
    unsigned fb=r.bits(4),lb=r.bits(4); uint32_t f0=0,f1=0,line=0,fillBase=0,lineBase=0;
    Point pen;
    while(true) {
        need(records<limits.maxShapeRecords,"shape record budget");++records;
        if(r.bits(1)) {
            need(edges<limits.maxEdges,"edge budget"); ++edges;
            Edge edge; edge.start=pen; edge.fillLeft=f0;edge.fillRight=f1;edge.stroke=line;
            bool straight=r.bits(1)!=0;unsigned n=r.bits(4)+2;
            if(straight) {
                int32_t dx=0,dy=0;
                if(r.bits(1)) { dx=r.signedBits(n);dy=r.signedBits(n); }
                else if(r.bits(1))dy=r.signedBits(n);else dx=r.signedBits(n);
                pen=plus(pen,dx,dy);edge.control=edge.start;
            } else {
                int32_t dx=r.signedBits(n),dy=r.signedBits(n);edge.control=plus(pen,dx,dy);
                dx=r.signedBits(n);dy=r.signedBits(n);pen=plus(edge.control,dx,dy);edge.curved=true;
            }
            edge.end=pen;s.edges.push_back(edge);
        } else {
            unsigned flags=r.bits(5); if(!flags)break;
            if(flags&1) { unsigned n=r.bits(5); pen.x=r.signedBits(n);pen.y=r.signedBits(n); }
            auto index=[&](unsigned n,uint32_t base,size_t size) {
                uint32_t id=r.bits(n); if(id) { need(id<=size-base,"invalid shape style index");id+=base; } return id;
            };
            if(flags&2)f0=index(fb,fillBase,s.fills.size());
            if(flags&4)f1=index(fb,fillBase,s.fills.size());
            if(flags&8)line=index(lb,lineBase,s.strokes.size());
            if(flags&16) {
                need(version>=2,"new styles in DefineShape1");r.align();
                fillBase=uint32_t(s.fills.size());lineBase=uint32_t(s.strokes.size());
                styles(r,version,s,styleCount,limits);fb=r.bits(4);lb=r.bits(4);
            }
        }
    }
    need(r.done(),"trailing shape bytes"); return s;
}
Matrix compose(Matrix p,Matrix c) {
    Matrix out{p.a*c.a+p.c*c.b,p.b*c.a+p.d*c.b,p.a*c.c+p.c*c.d,p.b*c.c+p.d*c.d,
            p.a*c.x+p.c*c.y+p.x,p.b*c.x+p.d*c.y+p.y};
    need(std::isfinite(out.a)&&std::isfinite(out.b)&&std::isfinite(out.c)&&std::isfinite(out.d)&&std::isfinite(out.x)&&std::isfinite(out.y),"matrix overflow");
    return out;
}
TextField textField(Reader r){
    TextField t;t.id=r.word();t.bounds=rect(r);t.flags=uint16_t(r.bits(16));
    need((t.flags&0x180)!=0x180,"conflicting text font flags");
    if(t.flags&0x100)t.font=r.word();if(t.flags&0x80)t.fontClass=r.text();if(t.flags&0x180)t.height=r.word();
    if(t.flags&0x400)t.color=color(r,true);if(t.flags&0x200)t.maxLength=r.word();
    if(t.flags&0x20){t.align=r.byte();need(t.align<=3,"invalid text alignment");t.leftMargin=r.word();t.rightMargin=r.word();t.indent=int16_t(r.word());t.leading=int16_t(r.word());}
    t.variable=r.text();if(t.flags&0x8000)t.initialText=r.text();need(r.done(),"trailing text field bytes");return t;
}
ColorTransform compose(ColorTransform p,ColorTransform c) {
    ColorTransform out;for(unsigned i=0;i<4;++i) {out.multiply[i]=p.multiply[i]*c.multiply[i];out.add[i]=p.multiply[i]*c.add[i]+p.add[i];}return out;
}
uint32_t dword(Reader& r) { uint32_t a=r.word(); return a|(uint32_t(r.word())<<16); }
void filters(Reader& r) {
    unsigned n=r.byte();
    for(unsigned i=0;i<n;++i)switch(r.byte()) {
    case 0:r.skip(23);break; case 1:r.skip(9);break;case 2:r.skip(15);break;case 3:r.skip(27);break;
    case 4:case 7:{unsigned count=r.byte();r.skip(5*count+19);break;}
    case 5:{unsigned x=r.byte(),y=r.byte();r.skip(13+4*x*y);break;}
    case 6:r.skip(80);break;default:throw Invalid("unknown filter encoding");
    }
}
std::map<uint16_t,Placement> frame(const MovieFile& movie,const Timeline& timeline,uint8_t version,unsigned target=1) {
    std::map<uint16_t,Placement> list;
    unsigned current=1;need(target>0,"invalid frame number");
    for(const auto& tag:timeline.tags) {
        if(tag.code==0)break;if(tag.code==1){if(current++==target)break;continue;}
        if(tag.code!=4 && tag.code!=5 && tag.code!=26 && tag.code!=28 && tag.code!=70)continue;
        Reader r=reader(movie,tag);
        if(tag.code==5 || tag.code==28) {
            uint16_t character=0;if(tag.code==5)character=r.word();uint16_t depth=r.word();
            need(r.done(),"trailing remove bytes");auto at=list.find(depth);
            if(at!=list.end() && (tag.code==28 || at->second.character==character))list.erase(at);
            continue;
        }
        if(tag.code==4) {
            Placement p;p.sources.fill(tag.offset+1);p.character=r.word();p.depth=r.word();p.matrix=matrix(r);
            if(!r.done())p.color=transform(r,false);need(r.done(),"trailing placement bytes");list[p.depth]=p;continue;
        }
        uint8_t flags=r.byte(),extra=tag.code==70?r.byte():0;uint16_t depth=r.word();
        need(!(extra&128),"reserved placement flags");
        bool move=(flags&1)!=0; auto at=list.find(depth);
        need(!move || at!=list.end(),"move at empty depth");need(move || (flags&2),"placement has no character");
        Placement p=move?at->second:Placement{};p.depth=depth;
        for(unsigned field=0;field<6;++field)if(flags&(field==3?32u:field==4?16u:2u<<field))p.sources[field]=tag.offset+1;
        if(extra&7)p.sources[6]=tag.offset+1;if(extra&32)p.sources[7]=tag.offset+1;
        if((extra&8) || ((extra&16)&&(flags&2)))r.text();
        if(flags&2)p.character=r.word();
        if(flags&4)p.matrix=matrix(r);
        if(flags&8)p.color=transform(r,true);
        if(flags&16)p.ratio=r.word();
        if(flags&32)p.name=r.text();
        if(flags&64)p.clipDepth=r.word();
        if(extra&1){filters(r);p.filters=true;}
        if(extra&2)p.blend=r.byte();
        if(extra&4)r.byte();
        if(extra&32)p.visible=r.byte()!=0;
        if(extra&64)color(r,true);
        if(flags&128) {
            // Only the construct event is known. The others are a gap that is reported, not guessed.
            need(version>=5,"clip actions in old movie");
            p.eventScripts=false;p.construct={};
            auto events=[&]{return version>=6?dword(r):uint32_t(r.word());};
            r.word();events();
            for(;;){
                const uint32_t event=events();if(!event)break;
                size_t size=dword(r);need(size<=tag.size,"clip action size");
                if(event==0x40000&&!p.construct[1])p.construct={tag.offset+r.bit/8,size};else p.eventScripts=true;
                r.skip(size);
            }
        } else need(r.done(),"trailing placement bytes");
        list[depth]=std::move(p);
    }
    return list;
}
struct Flatten {
    const MovieFile& movie;const Dictionary& dictionary; DisplayLimits limits;StaticFrame out;std::set<uint16_t> active;size_t visited=0;
    void emit(DrawCommand::Kind kind,const Placement& p,Matrix m,ColorTransform c,unsigned nesting) {
        need(out.commands.size()<limits.maxCommands,"draw command budget");out.commands.push_back({kind,p,m,c,nesting});
    }
    void walk(const Timeline& timeline,Matrix parent,ColorTransform color,unsigned nesting) {
        need(nesting<=limits.maxDepth,"display list depth budget");
        const auto objects=frame(movie,timeline,dictionary.version);
        std::vector<Placement> masks;
        for(const auto& [depth,p]:objects) {
            need(visited<limits.maxCommands,"display instance budget");++visited;
            while(!masks.empty() && depth>masks.back().clipDepth) {emit(DrawCommand::EndMask,masks.back(),parent,color,nesting);masks.pop_back();}
            if(!p.visible)continue;
            Matrix m=compose(parent,p.matrix);ColorTransform c=compose(color,p.color);
            if(p.clipDepth) {need(p.clipDepth>depth,"invalid mask depth");need(masks.empty()||p.clipDepth<=masks.back().clipDepth,"crossing mask ranges");emit(DrawCommand::BeginMask,p,m,c,nesting);}
            if(p.filters)out.diagnostics.push_back("filter rendering required for character "+std::to_string(p.character));
            if(p.eventScripts)out.diagnostics.push_back("clip event scripts not executed for character "+std::to_string(p.character));
            auto sprite=dictionary.sprites.find(p.character);
            const bool drawable=sprite!=dictionary.sprites.end()||dictionary.shapes.count(p.character);
            if(p.blend==2&&drawable){
                emit(DrawCommand::BeginLayer,p,m,c,nesting);
                if(sprite!=dictionary.sprites.end()){
                    need(active.insert(p.character).second,"recursive sprite placement");walk(sprite->second,m,ColorTransform{},nesting+1);active.erase(p.character);
                }else{Placement content=p;content.blend=1;emit(DrawCommand::ShapeDraw,content,m,ColorTransform{},nesting);}
                emit(DrawCommand::EndLayer,p,m,c,nesting);
            }else if(p.blend!=1&&p.blend!=0)out.diagnostics.push_back("blend mode required: "+std::to_string(p.blend));
            else if(sprite!=dictionary.sprites.end()) {
                need(active.insert(p.character).second,"recursive sprite placement");walk(sprite->second,m,c,nesting+1);active.erase(p.character);
            } else if(dictionary.shapes.count(p.character))emit(DrawCommand::ShapeDraw,p,m,c,nesting);
            else {emit(DrawCommand::Unsupported,p,m,c,nesting);out.diagnostics.push_back("unrendered character "+std::to_string(p.character));}
            if(p.clipDepth){emit(DrawCommand::MaskContent,p,m,c,nesting);masks.push_back(p);}
        }
        while(!masks.empty()){emit(DrawCommand::EndMask,masks.back(),parent,color,nesting);masks.pop_back();}
    }
};
}
bool buildDictionary(const MovieFile& movie,Dictionary& output,std::string& error,DisplayLimits limits) {
    error.clear();try {
        Dictionary d;d.version=movie.version;d.root.frames=movie.frameCount;
        size_t edges=0,styleCount=0,records=0;std::set<uint16_t> ids;std::map<uint16_t,std::string> imported;
        for(size_t i=0;i<movie.tags.size();++i) {
            const auto& tag=movie.tags[i];Reader r=reader(movie,tag);
            if(!tag.depth)d.root.tags.push_back(tag);
            if(tag.code==2 || tag.code==22 || tag.code==32 || tag.code==83) {
                unsigned version=tag.code==2?1:tag.code==22?2:tag.code==32?3:4;
                auto s=shape(r,version,edges,styleCount,records,limits);need(s.id && ids.insert(s.id).second,"duplicate character ID");d.shapes.emplace(s.id,std::move(s));
            } else if(tag.code==39) {
                uint16_t id=r.word();Timeline t;t.frames=r.word();need(id && ids.insert(id).second,"duplicate sprite ID");
                for(size_t j=i+1;j<movie.tags.size() && movie.tags[j].depth>tag.depth;++j)
                    if(movie.tags[j].depth==tag.depth+1)t.tags.push_back(movie.tags[j]);
                d.sprites.emplace(id,std::move(t));
            } else if(tag.code==78) {
                uint16_t id=r.word();d.grids[id]=rect(r);
            } else if(tag.code==37) {
                auto text=textField(r);need(text.id&&ids.insert(text.id).second,"duplicate text ID");d.other[text.id]=37;d.texts.emplace(text.id,std::move(text));
            } else if(tag.code==57 || tag.code==71) {
                r.text();if(tag.code==71)r.word();for(unsigned count=r.word();count;--count){uint16_t id=r.word();imported[id]=r.text();}
            } else if(tag.code==1009) {
                uint32_t id=r.word();id|=uint32_t(r.word())<<16;
                need(id && id<=65535 && ids.insert(uint16_t(id)).second,"invalid external image ID");d.other[uint16_t(id)]=tag.code;
            } else if(tag.code==60) {
                uint16_t id=r.word();r.word();const unsigned width=r.word(),height=r.word();need(id && ids.insert(id).second,"duplicate character ID");
                d.videos[id]={width,height};d.shapes.emplace(id,pictureShape(id,width,height));
            } else if(tag.code==37 || tag.code==11 || tag.code==33 || tag.code==7 || tag.code==34 || tag.code==46 || tag.code==84 || tag.code==48 || tag.code==75) {
                uint16_t id=r.word();need(id && ids.insert(id).second,"duplicate character ID");d.other[id]=tag.code;
            }
        }
        for(auto& text:d.texts){auto name=imported.find(text.second.font);if(name!=imported.end())text.second.fontName=name->second;}
        output=std::move(d);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
Shape pictureShape(uint16_t id,unsigned pixelsWide,unsigned pixelsHigh){
    const int32_t width=int32_t(pixelsWide*20),height=int32_t(pixelsHigh*20);
    Shape shape;shape.id=id;shape.bounds=shape.edgeBounds={0,width,0,height};
    Fill fill;fill.type=0x41;fill.bitmap=id;fill.matrix.a=fill.matrix.d=20;shape.fills.push_back(fill);
    const Point corners[]={{0,0},{width,0},{width,height},{0,height}};
    for(unsigned i=0;i<4;++i){Edge edge;edge.start=corners[i];edge.end=corners[(i+1)%4];edge.fillRight=1;shape.edges.push_back(edge);}
    return shape;
}
bool firstFrame(const MovieFile& movie,const Dictionary& dictionary,StaticFrame& output,std::string& error,DisplayLimits limits) {
    error.clear();try {
        Flatten f{movie,dictionary,limits};f.walk(dictionary.root,{}, {},0);output=std::move(f.out);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
bool firstTimelineFrame(const MovieFile& movie,const Timeline& timeline,std::map<uint16_t,Placement>& output,std::string& error){
    error.clear();try{auto value=frame(movie,timeline,movie.version);output=std::move(value);return true;}catch(const Invalid& e){error=e.what();return false;}
}
bool timelineFrame(const MovieFile& movie,const Timeline& timeline,unsigned target,std::map<uint16_t,Placement>& output,std::string& error){
    error.clear();try{need(target&&target<=std::max(1u,unsigned(timeline.frames)),"frame outside timeline");auto value=frame(movie,timeline,movie.version,target);output=std::move(value);return true;}catch(const Invalid& e){error=e.what();return false;}
}
bool decodeGlyph(const void* data,size_t size,Shape& output,std::string& error,DisplayLimits limits){
    error.clear();try{
        need(data&&size&&size<=4000000,"invalid glyph size");
        // A glyph is SHAPE, with one implicit fill and no line styles. Reuse the
        // shape record decoder with a synthetic SHAPEWITHSTYLE prefix.
        std::vector<uint8_t> bytes{1,0,8,0,1,0,255,255,255,0};
        const auto* p=static_cast<const uint8_t*>(data);bytes.insert(bytes.end(),p,p+size);
        size_t edges=0,styles=0,records=0;Shape s=shape({bytes.data(),bytes.size()},1,edges,styles,records,limits);
        bool first=true;for(const auto& edge:s.edges)for(Point point:{edge.start,edge.control,edge.end}){
            if(first){s.bounds={point.x,point.x,point.y,point.y};first=false;}
            else{s.bounds[0]=std::min(s.bounds[0],point.x);s.bounds[1]=std::max(s.bounds[1],point.x);s.bounds[2]=std::min(s.bounds[2],point.y);s.bounds[3]=std::max(s.bounds[3],point.y);}}
        s.edgeBounds=s.bounds;output=std::move(s);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
}
