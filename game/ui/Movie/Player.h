#pragma once
#include "MenuHost.h"
#include "RasterPreview.h"
namespace icarus::movie {
class MoviePlayer {
    MovieFile movie;
    Dictionary dictionary;
    RasterAssets assets;
    FontLibrary fontLibrary;
    TextFonts fonts;
public:
    MovieRuntime runtime;
    MenuHost host;
    StartupReport report;
    std::vector<uint32_t> sounds; // data ids, in the order PlaySound counts them
    bool load(const std::vector<char>& outershell,const std::vector<char>& database,const std::vector<char>& locals,std::string& error,uint32_t movieId=87220);
    bool start(std::string& error);
    bool advance(double seconds,std::string& error);
    bool input(const MovieInput&,std::string& error);
    bool render(unsigned width,unsigned height,RasterImage&,std::string& error);
    bool frame(Dictionary&,StaticFrame&,std::string& error);
    const RasterAssets& boundAssets()const{return assets;}
    const MovieFile& file()const{return movie;}
};
}
