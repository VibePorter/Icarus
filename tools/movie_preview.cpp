#include "game/ui/Movie/RasterPreview.h"
#include "game/ui/Movie/Text.h"
#include "game/ui/Movie/Startup.h"
#include "cdcResource/DRMReader.h"
#include <fstream>
#include <iostream>
#include <cmath>
extern "C" {
#include "miniz/miniz.h"
}
int main(int argc,char** argv){
    if(argc<3||argc>10){std::cerr<<"Usage: movie_preview <local movie> <output.png> [--resources raw.drm] [--font local-font-movie] [--font-config raw-globaldatabase.drm] [--startup]\n";return 2;}
    bool startup=false;std::vector<int> options;for(int i=3;i<argc;){if(std::string(argv[i])=="--startup"){startup=true;++i;}else{if(i+1>=argc)return 2;options.push_back(i);i+=2;}}
    std::ifstream input(argv[1],std::ios::binary|std::ios::ate);auto size=input.tellg();
    if(!input||size<0||size>32*1024*1024)return 2;
    std::vector<char> bytes(static_cast<size_t>(size));input.seekg(0);if(!input.read(bytes.data(),bytes.size()))return 2;
    using namespace icarus::movie;
    MovieFile movie;Dictionary dictionary;StaticFrame frame;RasterImage image;std::string error;
    if(!read(bytes.data(),bytes.size(),movie,error)||!buildDictionary(movie,dictionary,error)||!firstFrame(movie,dictionary,frame,error)){
        std::cerr<<error<<'\n';return 1;
    }
    RasterAssets assets;
    MovieRuntime runtime;MovieScene scene;MovieScene* instances=&scene;
    if(startup){StartupReport report;if(!runtime.load(movie,error))return 1;runtime.start(report);instances=runtime.scene();std::cout<<"Startup complete="<<report.complete<<" instructions="<<report.instructions<<" offset="<<report.offset<<" status="<<report.status<<'\n';if(!runtime.snapshot(frame,error))return 1;}
    else if(!scene.initialize(movie,dictionary,error)||!scene.snapshot(dictionary,frame,error)){std::cerr<<error<<'\n';return 1;}
    std::map<std::string,FontLibrary> libraries;TextFonts textFonts;
    size_t texturePixels=0;
    FontAliases aliases;
    Requirements requirements;if(!analyze(movie,requirements,error)){std::cerr<<error<<'\n';return 1;}
    for(unsigned pass=0;pass<2;++pass)for(int option:options){
        bool config=std::string(argv[option])=="--font-config";if(config!=(pass==0))continue;
        std::ifstream source(argv[option+1],std::ios::binary|std::ios::ate);auto length=source.tellg();
        if(!source||length<0||length>256*1024*1024)return 2;
        std::vector<char> resourceBytes(static_cast<size_t>(length));source.seekg(0);if(!source.read(resourceBytes.data(),resourceBytes.size()))return 2;
        if(config){
            cdc::drm::Plan plan;if(!cdc::drm::decode(resourceBytes.data(),resourceBytes.size(),plan))return 1;
            bool found=false;for(size_t i=0;i<plan.sections.size();++i)if(plan.sections[i].type==7&&plan.sections[i].id==86845){const auto& section=plan.sections[i];std::map<size_t,size_t> pointers;
                for(const auto& fixup:plan.fixups)if(fixup.source==i&&fixup.target==i&&fixup.kind==0)pointers.emplace(fixup.site,fixup.offset);
                if(!readFontAliases(resourceBytes.data()+section.payload,section.size,pointers,0,0,aliases,error)){std::cerr<<"font config: "<<error<<'\n';return 1;}found=true;break;}
            if(!found){std::cerr<<"font configuration DTP missing\n";return 1;}
            std::cout<<"Font aliases="<<aliases.size()<<" language=0 variant=0\n";
        }else if(std::string(argv[option])=="--resources"){
            MovieResources resources;ImageBindings bindings;cdc::drm::Plan plan;
            if(!readResources(movie,resources,error)||!bindImages(requirements,resources,bindings,error)||!cdc::drm::decode(resourceBytes.data(),resourceBytes.size(),plan)){std::cerr<<"asset bindings: "<<error<<'\n';return 1;}
            for(const auto& item:bindings){
                const cdc::drm::Section* found=nullptr;
                for(const auto& section:plan.sections)if(section.type==5&&section.id==item.second.resource&&(section.languages&0xbfff0001)==0xbfff0001){found=&section;break;}
                if(!found){std::cerr<<"texture missing: "<<item.second.resource<<'\n';return 1;}
                TexturePixels pixels;if(!decodeTexture(resourceBytes.data()+found->payload,found->size,pixels,error)){std::cerr<<"texture "<<found->id<<": "<<error<<'\n';return 1;}
                if(size_t(pixels.width)*pixels.height>32000000-texturePixels){std::cerr<<"aggregate texture memory budget\n";return 1;}texturePixels+=size_t(pixels.width)*pixels.height;
                assets.logicalSizes.emplace(item.first,std::make_pair(item.second.width,item.second.height));
                assets.images.emplace(item.first,std::move(pixels));
            }
            std::cout<<"Bound texture images="<<assets.images.size()<<'\n';
        }else if(std::string(argv[option])=="--font"){
            MovieFile fontMovie;FontLibrary library;
            if(!read(resourceBytes.data(),resourceBytes.size(),fontMovie,error)||!readFontLibrary(fontMovie,library,error)){std::cerr<<"font: "<<error<<'\n';return 1;}
            for(const auto& item:requirements.imports)if(item.library=="gfxfontlib.swf"||item.library=="../../gfxfontlib.swf")libraries.emplace(item.library,library);
            FontBindings bindings;if(!bindFonts(requirements,libraries,bindings,error,aliases)){std::cerr<<"font bindings: "<<error<<'\n';return 1;}
            size_t glyphs=0;for(const auto& item:library.fonts)for(const auto& glyph:item.second.glyphs){Shape outline;if(!decodeGlyph(glyph.shape.data(),glyph.shape.size(),outline,error)){std::cerr<<"font outline: "<<error<<'\n';return 1;}++glyphs;}
            for(const auto& binding:bindings)textFonts.emplace(binding.first,&libraries.at(binding.second.library).fonts.at(binding.second.character));
            std::cout<<"Bound font imports="<<bindings.size()<<" library fonts="<<library.fonts.size()<<" decoded glyph outlines="<<glyphs<<'\n';
        }else return 2;
    }
    std::map<size_t,std::string> textOverrides;for(const auto& command:frame.commands){const auto* node=instances->get(command.instance);if(node&&node->textField)textOverrides.emplace(node->id,node->text);}
    if(!expandText(dictionary,frame,textFonts,error,textOverrides)){std::cerr<<error<<'\n';return 1;}
    double stageWidth=double(movie.bounds[1])-movie.bounds[0],stageHeight=double(movie.bounds[3])-movie.bounds[2];
    if(stageWidth<=0||stageHeight<=0||stageHeight/stageWidth>20)return 2;
    const unsigned width=640,height=std::max(1u,unsigned(std::lround(width*stageHeight/stageWidth)));
    if(!rasterPreview(movie,dictionary,frame,width,height,image,error,{},&assets)){std::cerr<<error<<'\n';return 1;}
    size_t encodedSize=0;void* encoded=tdefl_write_image_to_png_file_in_memory(image.rgba.data(),int(width),int(height),4,&encodedSize);
    if(!encoded)return 1;
    std::ofstream output(argv[2],std::ios::binary);output.write(static_cast<const char*>(encoded),encodedSize);mz_free(encoded);
    if(!output)return 1;
    size_t visible=0,colored=0;
    for(size_t i=0;i<image.rgba.size();i+=4){visible+=image.rgba[i+3]!=0;colored+=image.rgba[i+3]!=0&&(image.rgba[i]||image.rgba[i+1]||image.rgba[i+2]);}
    std::cout<<"Partial static preview: "<<width<<'x'<<height<<" shapes="<<image.shapeDraws<<" triangles="<<image.triangles<<" nontransparent="<<visible<<" nonblack="<<colored<<'\n';
    for(const auto& message:image.diagnostics)std::cout<<"pending: "<<message<<'\n';
    return 0;
}
