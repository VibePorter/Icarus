#pragma once
#include "MovieFile.h"
#include <map>

namespace icarus::movie {
struct Matrix { double a=1, b=0, c=0, d=1, x=0, y=0; };
struct Color { uint8_t r=0, g=0, b=0, a=255; };
struct ColorTransform {
    std::array<double,4> multiply{1,1,1,1}, add{};
};
struct GradientStop { uint8_t ratio; Color color; };
struct Fill {
    uint8_t type=0, spread=0, interpolation=0;
    Color color;
    Matrix matrix;
    uint16_t bitmap=0;
    double focal=0;
    std::vector<GradientStop> stops;
};
struct Stroke {
    uint16_t width=0, flags=0;
    double miter=0;
    Fill fill;
};
struct Point { int32_t x=0, y=0; };
struct Edge {
    Point start, control, end;
    bool curved=false;
    uint32_t fillLeft=0, fillRight=0, stroke=0; // 1-based indices; zero means absent.
};
struct Shape {
    uint16_t id=0;
    std::array<int32_t,4> bounds{}, edgeBounds{};
    uint8_t flags=0;
    std::vector<Fill> fills;
    std::vector<Stroke> strokes;
    std::vector<Edge> edges;
};
struct Placement {
    uint16_t character=0,ratio=0;
    uint32_t depth=0,clipDepth=0;
    Matrix matrix;
    ColorTransform color;
    std::string name;
    uint8_t blend=1;
    bool filters=false, visible=true, eventScripts=false;
    // Authored tag identities let timelines distinguish explicit updates from
    // script overrides, even when two tags carry identical numeric values.
    // Script that sets the parameters of a component before its constructor runs: offset in the movie and size.
    std::array<size_t,2> construct{};
    std::array<size_t,8> sources{}; // character,matrix,color,name,ratio,mask,effects,visible
};
struct Timeline { std::vector<Tag> tags; uint16_t frames=0; };
struct TextField {
    uint16_t id=0,flags=0,font=0,height=0,maxLength=0;
    std::array<int32_t,4> bounds{};
    Color color;
    uint8_t align=0;
    uint16_t leftMargin=0,rightMargin=0;
    int16_t indent=0;
    int16_t leading=0;
    double letterSpacing=0; // in twips, after each letter. Only HTML sets it
    bool kerning=true;
    std::string fontName; // of an imported font, for HTML that repeats it
    std::string fontClass,variable,initialText;
};
struct Dictionary {
    std::map<uint16_t,Shape> shapes;
    std::map<uint16_t,Timeline> sprites;
    std::map<uint16_t,uint16_t> other; // character ID -> tag kind (text, image, font, etc.).
    std::map<uint16_t,TextField> texts;
    std::map<uint16_t,std::array<int32_t,4>> grids; // clip to the middle part of its scaling grid
    std::map<uint16_t,std::array<unsigned,2>> videos; // the size of their boxes in pixels. Also shapes, filled with a picture of the same id
    Timeline root;
    uint8_t version=0;
};
Shape pictureShape(uint16_t id,unsigned width,unsigned height); // a box filled with the picture of that id
struct DisplayLimits {
    size_t maxEdges=1000000, maxStyles=100000, maxCommands=100000;
    unsigned maxDepth=64;
    size_t maxShapeRecords=2000000;
};
struct DrawCommand {
    enum Kind { ShapeDraw, Unsupported, BeginMask, MaskContent, EndMask, BeginLayer, EndLayer } kind;
    Placement object;
    Matrix world;
    ColorTransform color;
    unsigned nesting=0;
    size_t instance=0;
    // Set if the shape lies in a clip with a scaling grid.
    uint16_t grid=0;
    Matrix gridClip,gridShape; // clip to stage, shape to clip
    std::array<double,2> gridScale{1,1}; // the clip's own scale
};
struct StaticFrame {
    std::vector<DrawCommand> commands;
    std::vector<std::string> diagnostics;
};
// Transactional decoding. Dictionary owns geometry but timeline tag ranges refer
// to the immutable MovieFile supplied again to firstFrame. No scripts execute.
bool buildDictionary(const MovieFile&, Dictionary&, std::string& error, DisplayLimits limits={});
bool firstFrame(const MovieFile&, const Dictionary&, StaticFrame&, std::string& error, DisplayLimits limits={});
bool firstTimelineFrame(const MovieFile&,const Timeline&,std::map<uint16_t,Placement>&,std::string& error);
bool timelineFrame(const MovieFile&,const Timeline&,unsigned,std::map<uint16_t,Placement>&,std::string& error);
bool decodeGlyph(const void*,size_t,Shape&,std::string& error,DisplayLimits limits={});
}
