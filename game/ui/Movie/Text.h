#pragma once
#include "Assets.h"
#include "DisplayList.h"

namespace icarus::movie {
struct TextRun { std::string text;Color color;bool bold=false; };
struct HtmlText { TextField field;std::string plain;std::vector<TextRun> runs; };
struct PositionedGlyph { size_t glyph=0;double x=0,y=0,scale=1;Color color;bool bold=false; };
struct TextLayout { std::vector<PositionedGlyph> glyphs;size_t lines=0;double width=0,height=0,textHeight=0; };
// Plain UTF-8 BMP text, explicit lines, metrics, kerning, left/right/center.
// The caller sizes the box of autosize fields. HTML, wrapping, password, justification and shaping fail explicitly.
bool layoutText(const TextField&,const FontData&,const std::string&,TextLayout&,std::string& error,size_t maxGlyphs=10000);
// HTML is decoded transactionally. Supported font colors and bold tags become
// explicit runs; unsupported or malformed markup returns an error.
bool parseHtml(const TextField&,const std::string&,HtmlText&,std::string& error);
using TextFonts=std::map<uint16_t,const FontData*>;
// Transactionally expand text instances into ordinary glyph/mask shape draws.
// Fonts are borrowed for this call only. Overrides are keyed by persistent ID.
bool expandText(Dictionary&,StaticFrame&,const TextFonts&,std::string& error,const std::map<size_t,std::string>& overrides={},const std::map<size_t,TextField>& styles={},const std::map<size_t,std::vector<TextRun>>& runs={});
}
