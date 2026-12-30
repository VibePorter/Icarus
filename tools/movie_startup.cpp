#include "game/ui/Movie/Startup.h"
#include "game/ui/Movie/MenuHost.h"
#include "cdcResource/DRMReader.h"
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
    if(argc!=2&&argc!=7){std::cerr<<"Usage: movie_startup <local movie> [--pc-menu raw-outershell.drm raw-globaldatabase.drm locals.bin font-movie]\n";return 2;}
    std::ifstream input(argv[1],std::ios::binary|std::ios::ate);auto size=input.tellg();if(!input||size<0||size>32*1024*1024)return 2;
    std::vector<char> bytes(static_cast<size_t>(size));input.seekg(0);if(!input.read(bytes.data(),bytes.size()))return 2;
    icarus::movie::MovieFile movie;std::string error;if(!icarus::movie::read(bytes.data(),bytes.size(),movie,error)){std::cerr<<error<<'\n';return 1;}
    icarus::movie::MovieRuntime runtime;if(!runtime.load(movie,error)){std::cerr<<error<<'\n';return 1;}
    icarus::movie::MenuHost host;
    if(argc==7){if(std::string(argv[2])!="--pc-menu")return 2;auto file=[](const char* path){std::ifstream input(path,std::ios::binary|std::ios::ate);auto size=input.tellg();if(!input||size<0||size>256*1024*1024)return std::vector<char>{};std::vector<char> bytes(static_cast<size_t>(size));input.seekg(0);if(!input.read(bytes.data(),bytes.size()))bytes.clear();return bytes;};auto outer=file(argv[3]),global=file(argv[4]),locals=file(argv[5]),fontBytes=file(argv[6]);
        using namespace icarus::movie;MovieFile fontMovie;FontLibrary library;FontAliases aliases;cdc::drm::Plan plan;Requirements requirements;
        if(!read(fontBytes.data(),fontBytes.size(),fontMovie,error)||!readFontLibrary(fontMovie,library,error)||!cdc::drm::decode(global.data(),global.size(),plan)||!analyze(movie,requirements,error)){std::cerr<<error<<'\n';return 1;}
        for(size_t i=0;i<plan.sections.size();++i)if(plan.sections[i].type==7&&plan.sections[i].id==86845){const auto& section=plan.sections[i];std::map<size_t,size_t> pointers;for(const auto& fixup:plan.fixups)if(fixup.source==i&&fixup.target==i&&fixup.kind==0)pointers.emplace(fixup.site,fixup.offset);if(!readFontAliases(global.data()+section.payload,section.size,pointers,0,0,aliases,error)){std::cerr<<error<<'\n';return 1;}}
        std::map<std::string,FontLibrary> libraries{{"gfxfontlib.swf",library},{"../../gfxfontlib.swf",library}};FontBindings bindings;TextFonts fonts;
        if(!bindFonts(requirements,libraries,bindings,error,aliases)){std::cerr<<error<<'\n';return 1;}for(auto item:bindings)fonts[item.first]=&library.fonts.at(item.second.character);
        if(!runtime.setFonts(fonts,error)||!readMenuStrings(outer.data(),outer.size(),locals.data(),locals.size(),87220,host.menuStrings,error)||!readGlobalStrings(global.data(),global.size(),locals.data(),locals.size(),host.globalStrings,error)||!host.bind(runtime,error)){std::cerr<<error<<'\n';return 1;}}
    icarus::movie::StartupReport report;bool complete=runtime.start(report);
    if(complete&&argc==7)complete=host.pump(report);
    if(complete&&argc==7)for(unsigned frame=0;frame<120&&complete;++frame){complete=runtime.advance(1./30,report);if(complete)complete=host.pump(report);}
    std::cout<<"Startup complete="<<complete<<" instructions="<<report.instructions<<" objects="<<report.objects<<" init="<<report.initBlocks<<" root="<<report.rootBlocks<<" offset="<<report.offset<<" opcode=0x"<<std::hex<<unsigned(report.opcode)<<std::dec<<" empty_discards="<<report.emptyDiscards<<" status="<<report.status<<'\n';
    for(const auto& name:report.registeredClasses)std::cout<<"class: "<<name<<'\n';
    for(const auto& value:report.traces)std::cout<<"trace: "<<value<<'\n';return complete?0:1;
}
