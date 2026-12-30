#pragma once
#include "Assets.h"
#include "DisplayList.h"

namespace icarus::movie {
struct PositionedGlyph { size_t glyph=0;double x=0,y=0,scale=1; };
struct TextLayout { std::vector<PositionedGlyph> glyphs;size_t lines=0;double width=0,height=0; };
// Plain UTF-8 BMP text, explicit lines, metrics, kerning, left/right/center.
// The caller sizes the box of autosize fields. HTML, wrapping, password, justification and shaping fail explicitly.
bool layoutText(const TextField&,const FontData&,const std::string&,TextLayout&,std::string& error,size_t maxGlyphs=10000);
bool plainHtml(const TextField&,const std::string&,TextField&,std::string&,std::string& error);
using TextFonts=std::map<uint16_t,const FontData*>;
// Transactionally expand text instances into ordinary glyph/mask shape draws.
// Fonts are borrowed for this call only. Overrides are keyed by persistent ID.
bool expandText(Dictionary&,StaticFrame&,const TextFonts&,std::string& error,const std::map<size_t,std::string>& overrides={},const std::map<size_t,TextField>& styles={});
}
