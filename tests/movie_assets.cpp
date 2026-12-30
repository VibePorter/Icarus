#include "game/ui/Movie/Assets.h"
#include <cstdlib>
#include <iostream>
#include <cstring>
using namespace icarus::movie;
static void check(bool valid,int line){if(!valid){std::cerr<<"asset check line "<<line<<'\n';std::exit(1);}}
#define CHECK(x) check(bool(x),__LINE__)
static void word(std::vector<uint8_t>& b,size_t at,uint32_t n){for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(n>>(8*i));}
int main(){
    MovieFile movie;movie.containerTail.resize(5+260+4);word(movie.containerTail,1,1);
    std::memcpy(movie.containerTail.data()+5,"textures/icon",14);word(movie.containerTail,261,123);
    MovieResources resources;std::string error;CHECK(readResources(movie,resources,error)&&resources.textures[0].id==123);
    for(size_t padding=0;padding<4;++padding){MovieFile aligned;aligned.containerPadding=padding;aligned.containerTail.assign(padding+8,0);CHECK(readResources(aligned,resources,error));if(padding){aligned.containerTail[0]=1;CHECK(!readResources(aligned,resources,error));}}
    CHECK(readResources(movie,resources,error));
    Requirements requirements;requirements.images.push_back({7,0,4,4,"icon","Textures\\icon.tga"});ImageBindings images;
    CHECK(bindImages(requirements,resources,images,error)&&images.at(7).resource==123);
    requirements.images[0].file="other/icon.tga";CHECK(!bindImages(requirements,resources,images,error)&&images.at(7).resource==123);
    for(size_t n=1;n<movie.containerTail.size();++n){MovieFile bad;bad.containerTail.assign(movie.containerTail.begin(),movie.containerTail.begin()+n);CHECK(!readResources(bad,resources,error));}
    std::vector<uint8_t> texture(36);word(texture,0,0x39444350);word(texture,4,0x31545844);word(texture,8,8);texture[16]=texture[18]=4;
    texture[28]=0;texture[29]=0xf8;texture[30]=0xe0;texture[31]=7; // red/green RGB565.
    TexturePixels pixels;CHECK(decodeTexture(texture.data(),texture.size(),pixels,error));CHECK(pixels.width==4&&pixels.rgba[0]==255&&pixels.rgba[3]==255);
    texture[32]=0xff;CHECK(decodeTexture(texture.data(),texture.size(),pixels,error)&&pixels.rgba[0]==85&&pixels.rgba[1]==170);
    texture[28]=0;texture[29]=0;texture[30]=255;texture[31]=255;CHECK(decodeTexture(texture.data(),texture.size(),pixels,error)&&pixels.rgba[3]==0);
    texture.assign(44,0);word(texture,0,0x39444350);word(texture,4,0x35545844);word(texture,8,16);texture[16]=texture[18]=4;texture[28]=255;texture[29]=0;texture[36]=0;texture[37]=0xf8;
    CHECK(decodeTexture(texture.data(),texture.size(),pixels,error)&&pixels.rgba[0]==255&&pixels.rgba[3]==255);
    word(texture,4,0x33545844);texture[28]=0xf0;CHECK(decodeTexture(texture.data(),texture.size(),pixels,error)&&pixels.rgba[3]==0&&pixels.rgba[7]==255);
    CHECK(!decodeTexture(texture.data(),texture.size()-1,pixels,error));CHECK(!decodeTexture(texture.data(),texture.size(),pixels,error,1));
    MovieFile fontMovie;std::vector<uint8_t> f{1,0,0x84,0,1,'F',1,0, 4,0,6,0,0,0,65,0, 0x20,3,200,0,0,0, 0x58,2, 8,0, 0,0};
    fontMovie.bytes=f;fontMovie.tags.push_back({75,0,f.size(),0});size_t offset=f.size();
    fontMovie.bytes.insert(fontMovie.bytes.end(),{1,0,1,0,'F',0});fontMovie.tags.push_back({56,offset,6,0});
    FontLibrary library;CHECK(readFontLibrary(fontMovie,library,error));CHECK(library.exports.at("F")==1&&library.fonts.at(1).glyphs[0].code==65&&library.fonts.at(1).glyphs[0].advance==600&&library.fonts.at(1).em==20480);
    for(size_t n=0;n<f.size();++n){MovieFile bad;bad.bytes.assign(f.begin(),f.begin()+n);bad.tags.push_back({75,0,n,0});CHECK(!readFontLibrary(bad,library,error));}
    requirements={};requirements.imports.push_back({75,"gfxfontlib.swf","F"});FontBindings fonts;
    CHECK(bindFonts(requirements,{{"gfxfontlib.swf",library}},fonts,error)&&fonts.at(75).character==1);
    CHECK(!bindFonts(requirements,{},fonts,error)&&fonts.at(75).character==1);
    std::vector<uint8_t> config(90);word(config,0,1);word(config,52,1);word(config,80,0x3f800000);std::memcpy(config.data()+84,"$H",3);std::memcpy(config.data()+88,"F",2);
    std::map<size_t,size_t> pointers{{4,32},{56,60},{60,84},{64,88}};FontAliases aliases;
    CHECK(readFontAliases(config.data(),config.size(),pointers,0,0,aliases,error)&&aliases.at("$H")=="F");
    requirements.imports[0].name="$H";CHECK(bindFonts(requirements,{{"gfxfontlib.swf",library}},fonts,error,aliases));
    CHECK(!readFontAliases(config.data(),config.size(),pointers,1,0,aliases,error)&&aliases.at("$H")=="F");
    word(config,68,1);CHECK(!readFontAliases(config.data(),config.size(),pointers,0,0,aliases,error));
    fontMovie.bytes[8]=0xff;CHECK(!readFontLibrary(fontMovie,library,error));
    std::cout<<"movie asset checks passed\n";
}
