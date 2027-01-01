#include "game/ui/Movie/Startup.h"
#include "game/ui/Movie/Text.h"
#include "game/ui/Movie/RasterPreview.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace icarus::movie;
static void check(bool valid,int line){if(!valid){std::cerr<<"runtime check line "<<line<<'\n';std::exit(1);}}
#define CHECK(x) check(bool(x),__LINE__)
struct Writer{
    std::vector<uint8_t> bytes;size_t bit=0;
    void bits(uint32_t value,unsigned n){for(unsigned i=n;i;--i){if(bit%8==0)bytes.push_back(0);bytes.back()|=((value>>(i-1))&1)<<(7-bit%8);++bit;}}
    void byte(uint8_t v){bit=(bit+7)&~size_t(7);bits(v,8);}void word(uint16_t v){byte(uint8_t(v));byte(uint8_t(v>>8));}
    void text(const std::string& value){for(char c:value)byte(uint8_t(c));byte(0);}
    void rect(){bits(9,5);bits(0,9);bits(200,9);bits(0,9);bits(200,9);}
};
static void add(MovieFile& m,uint16_t code,const std::vector<uint8_t>& data,unsigned depth=0){m.tags.push_back({code,m.bytes.size(),data.size(),depth});m.bytes.insert(m.bytes.end(),data.begin(),data.end());}
static void str(std::vector<uint8_t>& b,const std::string& s){b.push_back(0x96);b.push_back(uint8_t(s.size()+2));b.push_back(0);b.push_back(0);b.insert(b.end(),s.begin(),s.end());b.push_back(0);}
static void integer(std::vector<uint8_t>& b,int32_t n){b.insert(b.end(),{0x96,5,0,7});for(unsigned i=0;i<4;++i)b.push_back(uint8_t(uint32_t(n)>>(i*8)));}
static void root(std::vector<uint8_t>& b){str(b,"_root");b.push_back(0x1c);}
static std::vector<uint8_t> glyph(){Writer w;w.bits(1,4);w.bits(0,4);w.bits(0,1);w.bits(3,5);w.bits(8,5);w.bits(0,8);w.bits(uint32_t(-80),8);w.bits(1,1);
    for(auto p:{Point{100,0},Point{0,80},Point{-100,0},Point{0,-80}}){w.bits(1,1);w.bits(1,1);w.bits(6,4);w.bits(1,1);w.bits(uint32_t(p.x),8);w.bits(uint32_t(p.y),8);}w.bits(0,6);return w.bytes;}
int main(){
    std::string error;MovieFile movie;movie.version=8;movie.frameCount=1;movie.bounds={0,200,0,200};
    Writer text;text.word(7);text.rect();text.byte(0x85);text.byte(0x21);text.word(9);text.word(100);for(unsigned i=0;i<4;++i)text.byte(255);text.byte(0);text.word(0);text.word(0);text.word(0);text.word(0);text.text("");text.text("A");
    add(movie,37,text.bytes);Writer place;place.byte(0x26);place.word(1);place.word(7);place.byte(0);place.text("label");add(movie,26,place.bytes);
    Dictionary dictionary;CHECK(buildDictionary(movie,dictionary,error));CHECK(dictionary.texts.at(7).initialText=="A"&&dictionary.texts.at(7).height==100&&dictionary.texts.at(7).font==9);
    auto negativeIndent=movie;negativeIndent.bytes[negativeIndent.tags[0].size-7]=0xfc;negativeIndent.bytes[negativeIndent.tags[0].size-6]=0xff;
    Dictionary signedDictionary;CHECK(buildDictionary(negativeIndent,signedDictionary,error)&&signedDictionary.texts.at(7).indent==-4);
    for(size_t n=0;n<text.bytes.size();++n){MovieFile bad;auto bytes=text.bytes;bytes.resize(n);add(bad,37,bytes);CHECK(!buildDictionary(bad,dictionary,error));}
    CHECK(buildDictionary(movie,dictionary,error));MovieScene scene;CHECK(scene.initialize(movie,dictionary,error));size_t label=scene.child(scene.root(),"label");CHECK(label&&scene.get(label)->text=="A");
    CHECK(scene.setText(label,"AA",error));CHECK(!scene.setText(scene.root(),"bad",error));CHECK(scene.setNumber(label,"_x",2,error));CHECK(!scene.setNumber(label,"_x",std::numeric_limits<double>::infinity(),error));
    StaticFrame frame;CHECK(scene.snapshot(dictionary,frame,error)&&frame.commands.size()==1&&frame.commands[0].instance==label&&frame.commands[0].world.x==40);
    size_t empty=0,replacement=0;CHECK(scene.createEmpty(1,"dynamic",16384,empty,error));CHECK(scene.createEmpty(1,"replacement",16384,replacement,error));CHECK(replacement!=empty&&!scene.get(empty));CHECK(scene.remove(replacement,error));CHECK(!scene.remove(1,error));
    CHECK(!scene.gotoFirst(1,2,true,error));CHECK(!scene.initialize(movie,dictionary,error,1)&&scene.get(label));
    // AVM1 modifies real instances and keeps the arena/scene after startup.
    std::vector<uint8_t> code;root(code);str(code,"label");code.push_back(0x4e);str(code,"text");str(code,"AA");code.push_back(0x4f);
    integer(code,3);str(code,"created");integer(code,2);root(code);str(code,"createEmptyMovieClip");code.push_back(0x52);code.push_back(0x17);
    root(code);str(code,"created");code.push_back(0x4e);str(code,"_x");integer(code,12);code.push_back(0x4f);code.push_back(0);
    add(movie,12,code);MovieRuntime runtime;StartupReport report;CHECK(runtime.load(movie,error)&&runtime.start(report));auto* retained=runtime.scene();CHECK(retained->get(retained->child(1,"label"))->text=="AA");
    MovieValue format;CHECK(runtime.invokeMethod("_root.label.getTextFormat",{},format,report)&&format.type==MovieValue::Object&&format.members.at("size").number==5);
    CHECK(retained->get(retained->child(1,"created"))->placement.matrix.x==240);CHECK(!runtime.start(report)&&report.status.find("already attempted")!=std::string::npos);CHECK(runtime.snapshot(frame,error));
    CHECK(runtime.setVariable("_root.label._width",MovieValue(12.),error));CHECK(runtime.setVariable("_root.label._height",MovieValue(15.),error));
    const auto* sized=runtime.scene()->get(runtime.scene()->child(1,"label"));CHECK(sized->placement.matrix.a==1&&sized->placement.matrix.d==1&&sized->resized&&sized->box[1]-sized->box[0]==240&&sized->box[3]-sized->box[2]==300);
    CHECK(runtime.setVariable("_root.label._width",MovieValue(-1.),error));CHECK(runtime.scene()->get(runtime.scene()->child(1,"label"))->box[1]-runtime.scene()->get(runtime.scene()->child(1,"label"))->box[0]==240);
    auto invalid=movie;invalid.tags[0].size=SIZE_MAX;CHECK(!runtime.load(invalid,error)&&runtime.scene()==retained);CHECK(runtime.load(movie,error)&&runtime.start(report));
    runtime.setHost([](const std::string& name,const std::vector<MovieValue>&,MovieValue& result,std::string& error){if(name!="HasMissionsCompleted"){error="unexpected host service";return false;}result=MovieValue(true);return true;});
    CHECK(runtime.bindHostServices("_root","controller",{{"HasMissionsCompleted","HasMissionsCompleted"}},error));MovieValue hostResult;
    CHECK(runtime.invokeMethod("_root.controller.HasMissionsCompleted",{},hostResult,report)&&hostResult.type==MovieValue::Boolean&&hostResult.number);
    CHECK(runtime.bindClipReference("_root","labelAlias","_root.label",error));CHECK(runtime.setVariable("_root.labelAlias._x",MovieValue(31.),error));
    CHECK(runtime.scene()->get(runtime.scene()->child(1,"label"))->placement.matrix.x==620);
    MovieRuntime prestart;CHECK(prestart.load(movie,error));prestart.setHost([](const std::string& name,const std::vector<MovieValue>&,MovieValue& result,std::string&){if(name!="HasMissionsCompleted")return false;result=MovieValue(true);return true;});
    CHECK(prestart.bindClipReference("_root","labelAlias","_root.label",error));CHECK(prestart.bindHostServices("_root","controller",{{"HasMissionsCompleted","HasMissionsCompleted"}},error));CHECK(prestart.start(report));
    CHECK(prestart.invokeMethod("_root.controller.HasMissionsCompleted",{},hostResult,report)&&hostResult.type==MovieValue::Boolean&&hostResult.number);CHECK(prestart.setVariable("_root.labelAlias._x",MovieValue(31.),error));
    CHECK(prestart.scene()->get(prestart.scene()->child(1,"label"))->placement.matrix.x==620);
    // Unsupported behavior halts but preserves preceding scene mutations.
    code.clear();root(code);str(code,"_x");integer(code,5);code.push_back(0x4f);code.push_back(0xff);code.push_back(0);code.push_back(0);
    auto halted=movie;halted.tags.pop_back();add(halted,12,code);CHECK(runtime.load(halted,error)&&!runtime.start(report)&&report.opcode==0xff);CHECK(runtime.scene()->get(1)->placement.matrix.x==100);
    FontData font;font.flags=0x80;font.em=100;font.ascent=80;font.descent=20;font.glyphs.push_back({'A',100,glyph()});font.kerning[{'A','A'}]=-10;
    Shape outline;CHECK(decodeGlyph(font.glyphs[0].shape.data(),font.glyphs[0].shape.size(),outline,error)&&outline.edges.size()==4&&outline.bounds[2]==-80);
    for(size_t n=0;n<glyph().size();++n)CHECK(!decodeGlyph(glyph().data(),n,outline,error));
    DisplayLimits edges;edges.maxEdges=3;CHECK(!decodeGlyph(glyph().data(),glyph().size(),outline,error,edges));
    TextLayout layout;auto field=dictionary.texts.at(7);CHECK(layoutText(field,font,"AA",layout,error)&&layout.glyphs.size()==2&&layout.glyphs[0].x==40&&layout.glyphs[1].x==130&&layout.glyphs[0].y==120);
    CHECK(layoutText(signedDictionary.texts.at(7),font,"A",layout,error)&&layout.glyphs[0].x==36);
    field.align=1;CHECK(layoutText(field,font,"A",layout,error)&&layout.glyphs[0].x==60);field.align=2;CHECK(layoutText(field,font,"A",layout,error)&&layout.glyphs[0].x==50);
    field.align=0;field.flags|=0x2000;CHECK(layoutText(field,font,"A\r\nA",layout,error)&&layout.lines==2&&layout.glyphs[1].y==220);
    // The height of a text has no space below its last line. A tab is as wide as a space
    field.leading=40;CHECK(layoutText(field,font,"A\nA",layout,error)&&layout.height==280&&layout.textHeight==240);field.leading=0;
    CHECK(!layoutText(field,font,"A\tA",layout,error));
    auto withSpace=font;withSpace.glyphs.push_back({' ',50,{}});CHECK(layoutText(field,withSpace,"A\tA",layout,error)&&layout.glyphs.size()==3&&layout.glyphs[2].x==190);
    CHECK(!layoutText(field,font,"B",layout,error));CHECK(!layoutText(field,font,"\xc0\x80",layout,error));CHECK(!layoutText(field,font,"\xed\xa0\x80",layout,error));CHECK(!layoutText(field,font,"\xe2",layout,error));CHECK(!layoutText(field,font,"AA",layout,error,1));
    field.flags|=2;CHECK(!layoutText(field,font,"A",layout,error));CHECK(layoutText(field,font,"",layout,error));
    HtmlText decoded;field.flags|=2;field.color={255,255,255,255};
    CHECK(parseHtml(field,"<font color=\"#CC841B\"><b>A</b></font>A",decoded,error));
    CHECK(decoded.plain=="AA"&&decoded.runs.size()==2&&decoded.runs[0].text=="A"&&decoded.runs[0].bold);
    CHECK(decoded.runs[0].color.r==0xcc&&decoded.runs[0].color.g==0x84&&decoded.runs[0].color.b==0x1b);
    CHECK(decoded.runs[1].text=="A"&&!decoded.runs[1].bold&&decoded.runs[1].color.r==255);
    for(const auto& malformed:{"<b>A","A</b>","<font color=\"#GGGGGG\">A</font>","<b><font color=\"#CC841B\">A</b></font>"})
        CHECK(!parseHtml(field,malformed,decoded,error));
    CHECK(parseHtml(field,"<p align=\"center\">A</p><p align=\"center\">A</p>",decoded,error)&&decoded.field.align==2);
    CHECK(!parseHtml(field,"<p align=\"center\">A</p><p align=\"right\">A</p>",decoded,error));
    CHECK(parseHtml(field,"<font color=\"#CC841B\"><b>F1</b></font> null",decoded,error));
    CHECK(decoded.plain=="F1 null"&&decoded.runs.size()==2&&decoded.runs[0].text=="F1"&&decoded.runs[0].bold&&decoded.runs[1].text==" null");
    // The font may be named, letters moved apart and kerning turned off
    auto spaced=field;spaced.fontName="$DigitalFont";spaced.align=0;
    CHECK(parseHtml(spaced,"<font face=\"$DigitalFont\" letterSpacing=\"2\" kerning=\"0\">AA</font>",decoded,error)&&decoded.field.letterSpacing==40&&!decoded.field.kerning);
    CHECK(!parseHtml(spaced,"<font face=\"$OtherFont\">A</font>",decoded,error));
    CHECK(!parseHtml(spaced,"<font letterSpacing=\"2000\">A</font>",decoded,error)&&!parseHtml(spaced,"<font letterSpacing=\"2x\">A</font>",decoded,error)&&!parseHtml(spaced,"<font kerning=\"2\">A</font>",decoded,error));
    {TextLayout near,far;auto plain=dictionary.texts.at(7);CHECK(layoutText(plain,font,"AA",near,error));plain.letterSpacing=40;plain.kerning=false;CHECK(layoutText(plain,font,"AA",far,error));
        CHECK(far.glyphs[1].x-far.glyphs[0].x==near.glyphs[1].x-near.glyphs[0].x+50);}
    // A real outline reaches the CPU renderer, bounded by its text-field mask.
    CHECK(scene.initialize(movie,dictionary,error)&&scene.snapshot(dictionary,frame,error));CHECK(expandText(dictionary,frame,{{9,&font}},error));CHECK(frame.commands.size()==5);
    RasterImage image;CHECK(rasterPreview(movie,dictionary,frame,20,20,image,error));CHECK(image.rgba[(5*20+5)*4+3]==255&&image.rgba[(5*20+2)*4+3]==0);
    auto badFont=font;badFont.glyphs[0].shape={0xff};Dictionary fresh;CHECK(buildDictionary(movie,fresh,error)&&scene.snapshot(fresh,frame,error));size_t original=frame.commands.size();CHECK(!expandText(fresh,frame,{{9,&badFont}},error)&&frame.commands.size()==original&&fresh.shapes.empty());
    Dictionary rich;StaticFrame richFrame;DrawCommand textCommand{};textCommand.kind=DrawCommand::Unsupported;textCommand.object.character=7;textCommand.instance=42;richFrame.commands.push_back(textCommand);
    CHECK(parseHtml(field,"<font color=\"#CC841B\"><b>A</b></font>A",decoded,error));rich.texts[7]=decoded.field;
    CHECK(expandText(rich,richFrame,{{9,&font}},error,{{42,decoded.plain}},{{42,decoded.field}},{{42,decoded.runs}}));CHECK(richFrame.commands.size()==10);
    CHECK(std::count_if(richFrame.commands.begin(),richFrame.commands.end(),[](const DrawCommand& c){return c.kind==DrawCommand::ShapeDraw;})==7);
    bool gold=false,white=false;for(const auto& item:rich.shapes){const auto& color=item.second.fills[0].color;gold|=color.r==0xcc&&color.g==0x84&&color.b==0x1b;white|=color.r==255&&color.g==255&&color.b==255;}CHECK(gold&&white);
    // Frame-one attachment clones instances; later removal invalidates descendants.
    MovieFile sprites;sprites.version=8;add(sprites,39,{2,0,1,0});add(sprites,26,place.bytes,1);add(sprites,1,{},1);Dictionary clips;CHECK(buildDictionary(sprites,clips,error)&&scene.initialize(sprites,clips,error));
    size_t attached=0;CHECK(scene.attach(sprites,clips,1,2,"attached",16385,attached,error));size_t descendant=scene.child(attached,"label");CHECK(descendant&&scene.get(descendant)->parent==attached);CHECK(scene.remove(attached,error)&&!scene.get(descendant));
    // A centered field grows to both sides, and _x is where its left edge is. Hints name keys.
    code.clear();code.push_back(0);auto fitted=movie;fitted.tags.pop_back();add(fitted,12,code);MovieRuntime centered;CHECK(centered.load(fitted,error)&&centered.setFonts({{9,&font}},error));
    centered.setHost([](const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,std::string&){if(name!="textWithKeys"||args.size()!=1||args[0].text!="#A:Jump")return false;result=MovieValue(std::string("AAAA"));return true;});
    CHECK(centered.start(report)&&centered.setVariable("_root.label.autoSize",MovieValue(std::string("center")),error));
    const auto edge=[&]{const auto* node=centered.scene()->get(centered.scene()->child(1,"label"));return (node->placement.matrix.x+node->box[0])/20;};
    for(const char* value:{"A","#A:Jump"}){
        CHECK(centered.setVariable("_root.label.text",MovieValue(std::string(value)),error)&&centered.setVariable("_root.label._x",MovieValue(10.),error));
        CHECK(std::abs(edge()-10)<1e-9);
    }
    CHECK(centered.scene()->get(centered.scene()->child(1,"label"))->text=="AAAA");
    std::cout<<"movie runtime/text checks passed\n";
}
