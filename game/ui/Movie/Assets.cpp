#include "Assets.h"
#include "cdcResource/DRMReader.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>
#include <set>
#include <utility>

namespace icarus::movie {
namespace {
struct StringSource {
    const char* data;size_t bytes;const char* locals;size_t localBytes;cdc::drm::Plan plan;
    void initialize(){if(bytes>256*1024*1024||localBytes>32*1024*1024||!cdc::drm::decode(data,bytes,plan)||localBytes<8)throw std::runtime_error("invalid localization inputs");uint32_t count=cdc::drm::word(locals+4);if(count>(localBytes-8)/4)throw std::runtime_error("localization offset table bounds");}
    uint32_t word(size_t section,size_t offset){const auto& s=plan.sections.at(section);if(offset>s.size||s.size-offset<4)throw std::runtime_error("localization field bounds");return cdc::drm::word(data+s.payload+offset);}
    std::pair<size_t,size_t> pointer(size_t section,size_t offset){for(const auto& f:plan.fixups)if(f.source==section&&f.site==offset&&f.kind<2)return {f.target,f.offset};throw std::runtime_error("localization relocation missing");}
    std::string name(size_t section,size_t offset){const auto& s=plan.sections.at(section);if(offset>=s.size)throw std::runtime_error("localization name bounds");size_t length=0;while(length<s.size-offset&&data[s.payload+offset+length])++length;if(length==s.size-offset||length>65536)throw std::runtime_error("localization name terminator/budget");return std::string(data+s.payload+offset,length);}
    std::string text(uint32_t id){uint32_t count=cdc::drm::word(locals+4);if(id>=count)throw std::runtime_error("localization string ID bounds");size_t offset=cdc::drm::word(locals+8+size_t(id)*4);if(!offset)return {};if(offset<8+size_t(count)*4||offset>=localBytes)throw std::runtime_error("localized string offset bounds");size_t length=0;while(length<localBytes-offset&&locals[offset+length])++length;if(length==localBytes-offset||length>1000000)throw std::runtime_error("localized string terminator/budget");return std::string(locals+offset,length);}
    void table(size_t section,size_t offset,uint32_t count,bool menu,LocalizedStrings& out){if(count>100000)throw std::runtime_error("localization entry budget");const auto& s=plan.sections.at(section);if(offset>s.size||size_t(count)*8>s.size-offset)throw std::runtime_error("localization entries bounds");size_t total=0;for(size_t i=0;i<count;++i){size_t at=offset+i*8;auto p=pointer(section,at+(menu?4:0));auto key=name(p.first,p.second);uint32_t id=word(section,at+(menu?0:4));if(menu)id&=0xffff;auto value=text(id);total+=key.size()+value.size();if(total>8000000)throw std::runtime_error("localization string budget");if(!out.emplace(std::move(key),std::move(value)).second)throw std::runtime_error("duplicate localization identifier");}}
};
}
bool readMenuStrings(const void* drm,size_t size,const void* locals,size_t localSize,uint32_t movieId,LocalizedStrings& output,std::string& error){
    error.clear();try{if(!drm||!locals)throw std::runtime_error("null localization input");StringSource source{static_cast<const char*>(drm),size,static_cast<const char*>(locals),localSize};source.initialize();LocalizedStrings next;bool found=false;
        // A movie can be placed several times, as the subtitles are. Its tables have to agree then.
        for(const auto& f:source.plan.fixups)if(f.kind>=2&&f.target==7&&f.site>=0x94&&source.word(f.source,f.site)==movieId){size_t base=f.site-0x94;LocalizedStrings strings;uint32_t count=source.word(f.source,base+0xb4);if(count){auto p=source.pointer(f.source,base+0xb0);source.table(p.first,p.second,count,true,strings);}if(found&&strings!=next)throw std::runtime_error("ambiguous movie localization descriptor");next=std::move(strings);found=true;}
        if(!found)throw std::runtime_error("movie localization descriptor missing");output=std::move(next);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool readMenuSounds(const void* drm,size_t size,uint32_t movieId,std::vector<uint32_t>& output,std::string& error){
    error.clear();try{if(!drm||size>256*1024*1024)throw std::runtime_error("invalid menu sound input");
        const char* data=static_cast<const char*>(drm);cdc::drm::Plan plan;if(!cdc::drm::decode(data,size,plan))throw std::runtime_error("invalid menu sound DRM");
        auto word=[&](size_t section,size_t offset){const auto& s=plan.sections.at(section);if(offset>s.size||s.size-offset<4)throw std::runtime_error("menu sound field bounds");return cdc::drm::word(data+s.payload+offset);};
        std::vector<uint32_t> next;bool found=false;
        for(const auto& movie:plan.fixups)if(movie.kind>=2&&movie.target==7&&movie.site>=0x94&&word(movie.source,movie.site)==movieId){
            const uint32_t count=word(movie.source,movie.site-0x94+8);if(count>4096)throw std::runtime_error("menu sound budget");std::vector<uint32_t> ids(count);
            if(count){const cdc::drm::Fixup* list=nullptr;for(const auto& f:plan.fixups)if(f.source==movie.source&&f.site==movie.site-0x94+0xc&&f.kind<2)list=&f;if(!list)throw std::runtime_error("menu sound list missing");
                for(uint32_t i=0;i<count;++i)ids[i]=word(list->target,size_t(list->offset)+size_t(i)*4);} // ids, not relocated
            if(found&&ids!=next)throw std::runtime_error("ambiguous movie descriptor");
            next=std::move(ids);found=true;
        }
        if(!found)throw std::runtime_error("movie descriptor missing");
        output=std::move(next);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
bool readGlobalStrings(const void* drm,size_t size,const void* locals,size_t localSize,LocalizedStrings& output,std::string& error){
    error.clear();try{if(!drm||!locals)throw std::runtime_error("null localization input");StringSource source{static_cast<const char*>(drm),size,static_cast<const char*>(locals),localSize};source.initialize();if(source.plan.root>=source.plan.sections.size())throw std::runtime_error("global database root missing");uint32_t dtp=source.word(source.plan.root,0);size_t index=source.plan.sections.size();for(size_t i=0;i<source.plan.sections.size();++i)if(source.plan.sections[i].type==7&&source.plan.sections[i].id==dtp){index=i;break;}if(index==source.plan.sections.size())throw std::runtime_error("global database object data missing");auto data=source.pointer(index,0xbc);auto p=source.pointer(data.first,data.second+0x8c);LocalizedStrings next;source.table(p.first,p.second,source.word(data.first,data.second+0x90),false,next);output=std::move(next);return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
namespace {
struct Invalid:std::runtime_error{using std::runtime_error::runtime_error;};
void need(bool valid,const char* text){if(!valid)throw Invalid(text);}
struct Reader{
    const uint8_t* p;size_t size,pos=0;
    uint8_t byte(){need(pos<size,"truncated asset field");return p[pos++];}
    uint16_t word(){uint16_t a=byte();return a|(uint16_t(byte())<<8);}
    uint32_t dword(){uint32_t a=word();return a|(uint32_t(word())<<16);}
    void skip(size_t n){need(n<=size-pos,"asset range outside payload");pos+=n;}
    std::string text(size_t n){need(n<=size-pos,"asset string outside payload");std::string out(reinterpret_cast<const char*>(p+pos),n);pos+=n;return out;}
};
std::vector<NamedResource> table(Reader& r){
    uint32_t count=r.dword();need(count<=65535 && count<=(r.size-r.pos)/260,"resource table bounds");
    std::vector<NamedResource> result;std::map<std::string,uint32_t> ids;
    for(uint32_t i=0;i<count;++i){auto raw=r.text(256);auto end=raw.find('\0');need(end!=std::string::npos,"unterminated resource name");raw.resize(end);
        uint32_t id=r.dword();need(!raw.empty(),"empty resource name");auto previous=ids.emplace(raw,id);need(previous.second||previous.first->second==id,"conflicting resource name");result.push_back({std::move(raw),id});}
    return result;
}
std::string imageKey(std::string s){
    for(char& c:s){if(c=='\\')c='/';c=char(std::tolower(static_cast<unsigned char>(c)));}
    if(s.size()>4&&s.compare(s.size()-4,4,".tga")==0)s.resize(s.size()-4);
    return s;
}
std::array<uint8_t,4> rgb565(uint16_t c){return {uint8_t(((c>>11)&31)*255/31),uint8_t(((c>>5)&63)*255/63),uint8_t((c&31)*255/31),255};}
void block(const uint8_t* p,unsigned format,std::array<std::array<uint8_t,4>,16>& pixels){
    const uint8_t* colors=p+(format==1?0:8);Reader c{colors,8};uint16_t a=c.word(),b=c.word();uint32_t codes=c.dword();
    std::array<std::array<uint8_t,4>,4> palette{rgb565(a),rgb565(b),{}, {}};
    if(a>b||format!=1){for(unsigned k=0;k<3;++k){palette[2][k]=uint8_t((2*palette[0][k]+palette[1][k])/3);palette[3][k]=uint8_t((palette[0][k]+2*palette[1][k])/3);}palette[2][3]=palette[3][3]=255;}
    else {for(unsigned k=0;k<3;++k)palette[2][k]=uint8_t((palette[0][k]+palette[1][k])/2);palette[2][3]=255;palette[3]={0,0,0,0};}
    std::array<uint8_t,8> alpha{};uint64_t alphaCodes=0;
    if(format==5){alpha[0]=p[0];alpha[1]=p[1];for(unsigned i=0;i<6;++i)alphaCodes|=uint64_t(p[2+i])<<(8*i);
        if(alpha[0]>alpha[1])for(unsigned i=2;i<8;++i)alpha[i]=uint8_t(((8-i)*alpha[0]+(i-1)*alpha[1])/7);
        else {for(unsigned i=2;i<6;++i)alpha[i]=uint8_t(((6-i)*alpha[0]+(i-1)*alpha[1])/5);alpha[6]=0;alpha[7]=255;}}
    for(unsigned i=0;i<16;++i){pixels[i]=palette[(codes>>(2*i))&3];if(format==3)pixels[i][3]=uint8_t(((p[i/2]>>((i%2)*4))&15)*17);if(format==5)pixels[i][3]=alpha[(alphaCodes>>(3*i))&7];}
}
void skipRect(Reader& r){
    need(r.pos<r.size,"missing font bounds");unsigned bits=r.p[r.pos]>>3;need(bits!=0,"invalid font bounds");r.skip((5+4*bits+7)/8);
}
FontData font(Reader r,bool font3){
    FontData f;f.id=r.word();f.flags=r.byte();f.language=r.byte();uint8_t nameLength=r.byte();f.name=r.text(nameLength);if(!f.name.empty()&&f.name.back()=='\0')f.name.pop_back();uint16_t n=r.word();
    f.em=font3?20480:1024;size_t base=r.pos;
    std::vector<uint32_t> offsets;offsets.reserve(n);bool wide=f.flags&8;
    for(unsigned i=0;i<n;++i)offsets.push_back(wide?r.dword():r.word());
    uint32_t codeOffset=wide?r.dword():r.word();need(codeOffset<=r.size-base,"font code table bounds");
    size_t minimum=r.pos-base;need(codeOffset>=minimum,"font table overlap");
    for(unsigned i=0;i<n;++i){size_t end=i+1<n?offsets[i+1]:codeOffset;need(offsets[i]>=minimum&&offsets[i]<=end&&end<=codeOffset,"font glyph bounds");
        GlyphData glyph;glyph.shape.assign(r.p+base+offsets[i],r.p+base+end);need(!glyph.shape.empty(),"empty glyph record");f.glyphs.push_back(std::move(glyph));}
    r.pos=base+codeOffset;bool wideCodes=f.flags&4;
    std::set<uint16_t> codes;
    for(auto& glyph:f.glyphs){glyph.code=wideCodes?r.word():r.byte();need(codes.insert(glyph.code).second,"duplicate font character");}
    if(f.flags&128){f.ascent=int16_t(r.word());f.descent=int16_t(r.word());f.leading=int16_t(r.word());
        for(auto& glyph:f.glyphs)glyph.advance=int16_t(r.word());for(unsigned i=0;i<n;++i)skipRect(r);
        uint16_t count=r.word();for(unsigned i=0;i<count;++i){uint16_t a=wideCodes?r.word():r.byte(),b=wideCodes?r.word():r.byte();int16_t value=int16_t(r.word());need(f.kerning.emplace(std::make_pair(a,b),value).second,"duplicate kerning pair");}}
    need(r.pos==r.size,"trailing font data");return f;
}
}
bool readResources(const MovieFile& movie,MovieResources& output,std::string& error){
    error.clear();try{MovieResources result;if(!movie.containerTail.empty()){Reader r{movie.containerTail.data(),movie.containerTail.size()};need(movie.containerPadding<=3,"resource alignment range");for(size_t i=0;i<movie.containerPadding;++i)need(r.byte()==0,"nonzero resource alignment");result.textures=table(r);result.other=table(r);need(r.pos==r.size,"unknown movie resource metadata");}output=std::move(result);return true;}catch(const Invalid& e){error=e.what();return false;}
}
bool bindImages(const Requirements& requirements,const MovieResources& resources,ImageBindings& output,std::string& error){
    error.clear();try{ImageBindings result;std::map<std::string,uint32_t> names;
        for(const auto& item:resources.textures)need(names.emplace(imageKey(item.name),item.id).second,"ambiguous texture resource name");
        for(const auto& image:requirements.images){need(image.id&&image.id<=65535&&image.width&&image.height,"image character ID/dimension range");auto found=names.find(imageKey(image.file));need(found!=names.end(),"unresolved movie texture");need(found->second!=0,"null texture resource");need(result.emplace(uint16_t(image.id),BoundImage{found->second,image.width,image.height}).second,"duplicate image binding");}
        output=std::move(result);return true;}catch(const Invalid& e){error=e.what();return false;}
}
bool decodeTexture(const void* data,size_t size,TexturePixels& output,std::string& error,size_t maxPixels){
    error.clear();try{need(data&&size>=28,"missing texture header");Reader r{static_cast<const uint8_t*>(data),size};need(r.dword()==0x39444350,"texture magic");uint32_t format=r.dword(),declared=r.dword();r.skip(4);unsigned width=r.word(),height=r.word();r.skip(4);uint16_t flags=r.word();r.skip(2);
        need(!(flags&0xc000),"volume/cube texture unsupported");need(width&&height&&size_t(width)<=maxPixels/height,"texture pixel budget");need(declared<=size-28,"texture payload length");
        TexturePixels result;result.width=width;result.height=height;result.rgba.resize(size_t(width)*height*4);
        unsigned kind=format==0x31545844?1:format==0x33545844?3:format==0x35545844?5:0;
        if(kind){size_t blocksX=(width+3)/4,blocksY=(height+3)/4,bytes=kind==1?8:16;need(blocksX*blocksY*bytes<=declared,"truncated BC texture");
            for(size_t y=0;y<blocksY;++y)for(size_t x=0;x<blocksX;++x){std::array<std::array<uint8_t,4>,16> pixels;block(r.p+28+(y*blocksX+x)*bytes,kind,pixels);
                for(unsigned j=0;j<4;++j)for(unsigned i=0;i<4;++i)if(x*4+i<width&&y*4+j<height){size_t dest=((y*4+j)*width+x*4+i)*4;std::copy(pixels[j*4+i].begin(),pixels[j*4+i].end(),result.rgba.begin()+dest);}}}
        else if(format==21||format==22||format==32){need(size_t(width)*height*4<=declared,"truncated RGBA texture");
            for(size_t i=0;i<size_t(width)*height;++i){const auto* p=r.p+28+i*4;auto* d=result.rgba.data()+i*4;d[0]=p[format==32?0:2];d[1]=p[1];d[2]=p[format==32?2:0];d[3]=format==22?255:p[3];}}
        else throw Invalid("unsupported texture format");output=std::move(result);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
bool readFontLibrary(const MovieFile& movie,FontLibrary& output,std::string& error){
    error.clear();try{FontLibrary result;Requirements requirements;need(analyze(movie,requirements,error),"font movie analysis failed");
        for(const auto& tag:movie.tags)if(tag.code==48||tag.code==75){need(tag.offset<=movie.bytes.size()&&tag.size<=movie.bytes.size()-tag.offset,"font tag bounds");auto value=font({movie.bytes.data()+tag.offset,tag.size},tag.code==75);need(result.fonts.emplace(value.id,std::move(value)).second,"duplicate font definition");}
        for(const auto& item:requirements.exports)if(result.fonts.count(item.id))need(result.exports.emplace(item.name,item.id).second,"duplicate font export");output=std::move(result);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
bool readFontAliases(const void* data,size_t size,const std::map<size_t,size_t>& pointers,uint32_t language,uint32_t variant,FontAliases& output,std::string& error){
    error.clear();try{need(data&&size>=8,"missing font configuration");const auto* bytes=static_cast<const uint8_t*>(data);
        auto wordAt=[&](size_t at){need(at<=size&&size-at>=4,"font configuration word bounds");Reader r{bytes+at,4};return r.dword();};
        auto pointer=[&](size_t at){auto found=pointers.find(at);need(found!=pointers.end()&&found->second<size,"missing font configuration relocation");return found->second;};
        auto textAt=[&](size_t at){need(at<size,"font alias string bounds");size_t end=at;while(end<size&&bytes[end])++end;need(end<size&&end-at<=4096,"font alias string length");return std::string(reinterpret_cast<const char*>(bytes+at),end-at);};
        uint32_t count=wordAt(0);size_t entries=pointer(4);need(count<=64&&count<=(size-entries)/28,"font language table bounds");FontAliases result;bool selected=false;
        for(unsigned i=0;i<count;++i){size_t entry=entries+i*28;if(wordAt(entry)!=language||wordAt(entry+4)!=variant)continue;need(!selected,"ambiguous font language configuration");selected=true;
            uint32_t n=wordAt(entry+20);size_t aliases=pointer(entry+24);need(n<=1024&&n<=(size-aliases)/24,"font alias table bounds");
            for(unsigned j=0;j<n;++j){size_t record=aliases+j*24;need(wordAt(record+8)==0&&wordAt(record+12)==0&&wordAt(record+16)==0&&wordAt(record+20)==0x3f800000,"font alias transform/style unsupported");auto name=textAt(pointer(record)),target=textAt(pointer(record+4));need(!name.empty()&&!target.empty()&&result.emplace(name,target).second,"duplicate/empty font alias");}}
        need(selected,"font language configuration missing");output=std::move(result);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
bool bindFonts(const Requirements& requirements,const std::map<std::string,FontLibrary>& libraries,FontBindings& output,std::string& error,const FontAliases& aliases){
    error.clear();try{FontBindings result;for(const auto& item:requirements.imports){auto library=libraries.find(item.library);need(library!=libraries.end(),"unregistered import library");auto found=library->second.exports.find(item.name);uint16_t id=0;
        if(found!=library->second.exports.end())id=found->second;
        else{auto alias=aliases.find(item.name);need(alias!=aliases.end(),"unresolved font export/alias");for(const auto& font:library->second.fonts)if(font.second.name==alias->second){need(id==0,"ambiguous font family");id=font.first;}need(id!=0,"font alias family missing");}
        need(result.emplace(item.id,BoundFont{item.library,id}).second,"duplicate font import");}output=std::move(result);return true;}catch(const Invalid& e){error=e.what();return false;}
}
}
