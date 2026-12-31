#include "Player.h"
#include "ScalingGrid.h"
#include "cdcResource/DRMReader.h"

#include <algorithm>
#include <array>
#include <map>

namespace icarus::movie {
namespace {
// Most of the animated background of the menus, debris and light beams, is beside the stage.
// Neither renderer can show that, so it is dropped before they spend a draw call on it.
void dropOffstage(const std::array<int32_t,4>& stage,const Dictionary& dictionary,StaticFrame& frame){
    std::map<uint16_t,std::array<double,4>> boxes; // left, right, top, bottom
    auto offstage=[&](const DrawCommand& command){
        if(command.kind!=DrawCommand::ShapeDraw)return false;
        const auto shape=dictionary.shapes.find(command.object.character);
        if(shape==dictionary.shapes.end()||shape->second.edges.empty())return false;
        const auto [at,added]=boxes.try_emplace(shape->first);auto& box=at->second;
        if(added){
            const auto& first=shape->second.edges.front().start;box={double(first.x),double(first.x),double(first.y),double(first.y)};
            auto add=[&](const Point& p){box[0]=std::min(box[0],double(p.x));box[1]=std::max(box[1],double(p.x));box[2]=std::min(box[2],double(p.y));box[3]=std::max(box[3],double(p.y));};
            for(const auto& edge:shape->second.edges){add(edge.start);add(edge.end);if(edge.curved)add(edge.control);} // a curve stays within its three points
        }
        const Matrix& m=command.world;double left=0,right=0,top=0,bottom=0;
        for(unsigned i=0;i<4;++i){
            const double px=box[i&1],py=box[2+(i>>1)],x=m.a*px+m.c*py+m.x,y=m.b*px+m.d*py+m.y;
            if(!i){left=right=x;top=bottom=y;}else{left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}
        }
        return right<=stage[0]||left>=stage[1]||bottom<=stage[2]||top>=stage[3];
    };
    frame.commands.erase(std::remove_if(frame.commands.begin(),frame.commands.end(),offstage),frame.commands.end());
}
}
bool MoviePlayer::load(const std::vector<char>& outer,const std::vector<char>& database,const std::vector<char>& locals,std::string& error,uint32_t movieId){
    error.clear();cdc::drm::Plan outerPlan,databasePlan;if(outer.size()>256*1024*1024||database.size()>256*1024*1024||!cdc::drm::decode(outer.data(),outer.size(),outerPlan)||!cdc::drm::decode(database.data(),database.size(),databasePlan)){error="invalid original UI DRM";return false;}
    bool found=false;for(const auto& section:outerPlan.sections)if(section.type==7&&section.id==movieId){if(!read(outer.data()+section.payload,section.size,movie,error))return false;found=true;break;}if(!found){error="UI movie missing: "+std::to_string(movieId);return false;}
    MovieFile fontMovie;found=false;for(const auto& section:databasePlan.sections)if(section.type==7&&section.id==86895){if(!read(database.data()+section.payload,section.size,fontMovie,error)||!readFontLibrary(fontMovie,fontLibrary,error))return false;found=true;break;}if(!found){error="English UI font movie missing";return false;}
    Requirements requirements;MovieResources resources;ImageBindings bindings;FontAliases aliases;FontBindings fontBindings;
    if(!analyze(movie,requirements,error)||!readResources(movie,resources,error)||!bindImages(requirements,resources,bindings,error)||!buildDictionary(movie,dictionary,error))return false;
    assets={};size_t pixels=0;for(auto item:bindings){const cdc::drm::Section* selected=nullptr;for(const auto& section:outerPlan.sections)if(section.type==5&&section.id==item.second.resource&&(section.languages&0xbfff0001)==0xbfff0001){selected=&section;break;}if(!selected){error="UI texture missing: "+std::to_string(item.second.resource);return false;}TexturePixels image;if(!decodeTexture(outer.data()+selected->payload,selected->size,image,error))return false;size_t count=size_t(image.width)*image.height;if(count>32000000-pixels){error="UI aggregate texture budget";return false;}pixels+=count;assets.images.emplace(item.first,std::move(image));assets.logicalSizes.emplace(item.first,std::make_pair(item.second.width,item.second.height));}
    found=false;for(size_t i=0;i<databasePlan.sections.size();++i){const auto& section=databasePlan.sections[i];if(section.type==7&&section.id==86845){std::map<size_t,size_t> pointers;for(const auto& f:databasePlan.fixups)if(f.source==i&&f.target==i&&f.kind==0)pointers.emplace(f.site,f.offset);if(!readFontAliases(database.data()+section.payload,section.size,pointers,0,0,aliases,error))return false;found=true;break;}}if(!found){error="UI font aliases missing";return false;}
    if(!bindFonts(requirements,{{"gfxfontlib.swf",fontLibrary},{"../../gfxfontlib.swf",fontLibrary},{"../../../gfxfontlib.swf",fontLibrary},{"../../../../gfxfontlib.swf",fontLibrary}},fontBindings,error,aliases))return false;fonts.clear();for(const auto& item:fontBindings)fonts[item.first]=&fontLibrary.fonts.at(item.second.character);
    if(!readMenuStrings(outer.data(),outer.size(),locals.data(),locals.size(),movieId,host.menuStrings,error)||!readGlobalStrings(database.data(),database.size(),locals.data(),locals.size(),host.globalStrings,error))return false;
    if(!readMenuSounds(outer.data(),outer.size(),movieId,sounds,error))return false;
    // Movie-local translated text (the movie tail's second resource table).
    if(locals.size()<8){error="UI localization header missing";return false;}uint32_t count=cdc::drm::word(locals.data()+4);if(count>(locals.size()-8)/4){error="UI localization offsets truncated";return false;}
    for(const auto& item:resources.other){if(item.id>=count){error="movie-local string ID out of bounds";return false;}size_t offset=cdc::drm::word(locals.data()+8+size_t(item.id)*4);if(!offset||offset>=locals.size()){error="movie-local string offset out of bounds";return false;}size_t end=offset;while(end<locals.size()&&locals[end])++end;if(end==locals.size()){error="movie-local string terminator missing";return false;}auto key=item.name;if(!key.empty()&&key[0]=='$')key.erase(0,1);host.menuStrings[key]=std::string(locals.data()+offset,end-offset);}
    return runtime.load(movie,error)&&runtime.setFonts(fonts,error)&&host.bind(runtime,error);
}
bool MoviePlayer::addPicture(const std::string& name,TexturePixels pixels,std::string& error){
    if(!pixels.width||!pixels.height||pixels.width>4096||pixels.height>4096||pixels.rgba.size()!=size_t(pixels.width)*pixels.height*4){error="invalid movie picture";return false;}
    uint32_t id=65535;while(id&&(dictionary.shapes.count(uint16_t(id))||dictionary.sprites.count(uint16_t(id))||dictionary.texts.count(uint16_t(id))||dictionary.other.count(uint16_t(id))||assets.images.count(uint16_t(id))))--id;
    const int32_t width=int32_t(pixels.width*20),height=int32_t(pixels.height*20);
    Shape shape;shape.id=uint16_t(id);shape.bounds=shape.edgeBounds={0,width,0,height};
    Fill fill;fill.type=0x41;fill.bitmap=uint16_t(id);fill.matrix.a=fill.matrix.d=20;shape.fills.push_back(fill);
    const Point corners[]={{0,0},{width,0},{width,height},{0,height}};
    for(unsigned i=0;i<4;++i){Edge edge;edge.start=corners[i];edge.end=corners[(i+1)%4];edge.fillRight=1;shape.edges.push_back(edge);}
    if(!runtime.addPicture(name,uint16_t(id),shape,error))return false;
    dictionary.shapes.emplace(uint16_t(id),std::move(shape));assets.logicalSizes[uint16_t(id)]={pixels.width,pixels.height};assets.images[uint16_t(id)]=std::move(pixels);return true;
}
bool MoviePlayer::start(std::string& error){if(!runtime.start(report)||!host.pump(report)){error=report.status;return false;}return true;}
bool MoviePlayer::advance(double seconds,std::string& error){if(!runtime.advance(seconds,report)||!host.pump(report)){error=report.status;return false;}return true;}
bool MoviePlayer::input(const MovieInput& input,std::string& error){MovieInput translated=input;if(input.kind==MovieInput::KeyDown||input.kind==MovieInput::KeyUp){if(input.code==13)translated.code=65;else if(input.code==27)translated.code=66;}if(!runtime.input(translated,report)||!host.pump(report)){error=report.status;return false;}return true;}
bool MoviePlayer::render(unsigned width,unsigned height,RasterImage& image,std::string& error){
    Dictionary expanded;StaticFrame commands;if(!frame(expanded,commands,error))return false;return rasterPreview(movie,expanded,commands,width,height,image,error,{},&assets);
}
bool MoviePlayer::frame(Dictionary& expanded,StaticFrame& commands,std::string& error){
    if(!runtime.snapshot(commands,error))return false;expanded=dictionary;std::map<size_t,std::string> overrides;for(const auto& command:commands.commands){const auto* node=runtime.scene()->get(command.instance);if(node&&node->textField)overrides.emplace(node->id,node->text);}if(!expandText(expanded,commands,fonts,error,overrides,runtime.textStyles(),runtime.textRuns())||!expandScalingGrids(expanded,commands,error))return false;
    dropOffstage(movie.bounds,expanded,commands);return true;
}
}
