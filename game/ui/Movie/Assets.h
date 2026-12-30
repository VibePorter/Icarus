#pragma once
#include "Requirements.h"
#include <map>

namespace icarus::movie {
struct NamedResource { std::string name; uint32_t id=0; };
struct MovieResources {
    uint8_t flags=0;
    std::vector<NamedResource> textures,other;
};
struct TexturePixels { unsigned width=0,height=0; std::vector<uint8_t> rgba; };
struct BoundImage { uint32_t resource=0; uint16_t width=0,height=0; };
using ImageBindings=std::map<uint16_t,BoundImage>;
// Original disk metadata only: pointer-relocated runtime bytes are not IDs.
bool readResources(const MovieFile&,MovieResources&,std::string& error);
bool bindImages(const Requirements&,const MovieResources&,ImageBindings&,std::string& error);
// Decode top mip only. Source bytes are copied into owned straight-alpha RGBA.
bool decodeTexture(const void*,size_t,TexturePixels&,std::string& error,size_t maxPixels=4000000);
struct GlyphData { uint16_t code=0; int16_t advance=0; std::vector<uint8_t> shape; };
struct FontData {
    uint16_t id=0; uint8_t flags=0,language=0; unsigned em=1024;
    std::string name; int16_t ascent=0,descent=0,leading=0;
    std::vector<GlyphData> glyphs;
    std::map<std::pair<uint16_t,uint16_t>,int16_t> kerning;
};
struct FontLibrary { std::map<uint16_t,FontData> fonts; std::map<std::string,uint16_t> exports; };
struct BoundFont { std::string library; uint16_t character=0; };
using FontBindings=std::map<uint16_t,BoundFont>;
using FontAliases=std::map<std::string,std::string>;
using LocalizedStrings=std::map<std::string,std::string>;
// Original unrelocated DRM and locals.bin data; outputs are transactional.
bool readMenuStrings(const void* drm,size_t,const void* locals,size_t,uint32_t movieId,LocalizedStrings&,std::string& error);
// Data ids of the sounds a movie starts by their position in this list, 0 for none.
bool readMenuSounds(const void* drm,size_t,uint32_t movieId,std::vector<uint32_t>& ids,std::string& error);
bool readGlobalStrings(const void* drm,size_t,const void* locals,size_t,LocalizedStrings&,std::string& error);
// Bounded disk offsets supplied by the owning DRM's same-section relocations.
bool readFontAliases(const void*,size_t,const std::map<size_t,size_t>& pointers,uint32_t language,uint32_t variant,FontAliases&,std::string& error);
bool readFontLibrary(const MovieFile&,FontLibrary&,std::string& error);
// Keys are exact import URLs, explicitly registered by the caller for locale.
bool bindFonts(const Requirements&,const std::map<std::string,FontLibrary>&,FontBindings&,std::string& error,const FontAliases& aliases={});
}
