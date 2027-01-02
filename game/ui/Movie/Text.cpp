#include "Text.h"
#include "ParseDouble.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <tuple>
#include <charconv>

namespace icarus::movie {
namespace {
struct Invalid:std::runtime_error{using std::runtime_error::runtime_error;};
void need(bool valid,const std::string& reason){if(!valid)throw Invalid(reason);}
std::vector<uint16_t> unicode(const std::string& text,size_t limit){
    std::vector<uint16_t> out;for(size_t i=0;i<text.size();){uint32_t c=uint8_t(text[i++]);unsigned n=0;uint32_t minimum=0;
        if(c>=0xc2&&c<=0xdf){c&=31;n=1;minimum=128;}else if(c>=0xe0&&c<=0xef){c&=15;n=2;minimum=2048;}else need(c<128,"text requires supported BMP UTF-8");
        for(unsigned j=0;j<n;++j){need(i<text.size(),"truncated UTF-8 text");uint8_t b=uint8_t(text[i++]);need((b&0xc0)==0x80,"invalid UTF-8 continuation");c=(c<<6)|(b&63);}
        need(c>=minimum&&!(c>=0xd800&&c<=0xdfff),"invalid UTF-8 scalar");need(out.size()<limit,"text glyph budget");out.push_back(uint16_t(c));}return out;
}
Matrix compose(Matrix p,Matrix c){return {p.a*c.a+p.c*c.b,p.b*c.a+p.d*c.b,p.a*c.c+p.c*c.d,p.b*c.c+p.d*c.d,p.a*c.x+p.c*c.y+p.x,p.b*c.x+p.d*c.y+p.y};}
Shape rectangle(uint16_t id,std::array<int32_t,4> bounds){Shape s;s.id=id;s.bounds=s.edgeBounds=bounds;s.fills.push_back({});
    Point p[4]{{bounds[0],bounds[2]},{bounds[1],bounds[2]},{bounds[1],bounds[3]},{bounds[0],bounds[3]}};
    for(unsigned i=0;i<4;++i)s.edges.push_back({p[i],p[i],p[(i+1)%4],false,0,1,0});return s;
}
}
bool parseHtml(const TextField& definition,const std::string& html,HtmlText& output,std::string& error){
    error.clear();try{
        need(html.size()<=1000000,"HTML text byte budget");
        struct Style { std::string tag;TextField field;bool bold=false; };
        HtmlText parsed;parsed.field=definition;parsed.field.flags&=~2;
        TextField field=parsed.field;bool bold=false,hadText=false;std::vector<Style> stack;size_t tags=0;
        auto lower=[](std::string value){for(auto& c:value)if(c>='A'&&c<='Z')c+=32;return value;};
        auto space=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
        auto append=[&](const std::string& value){
            parsed.plain+=value;
            if(!value.empty()){
                if(parsed.runs.empty()||parsed.runs.back().color.r!=field.color.r||parsed.runs.back().color.g!=field.color.g||parsed.runs.back().color.b!=field.color.b||parsed.runs.back().color.a!=field.color.a||parsed.runs.back().bold!=bold)
                    parsed.runs.push_back({{},field.color,bold});
                parsed.runs.back().text+=value;
            }
            hadText|=!value.empty();
        };
        auto addNewline=[&](){if(parsed.plain.empty()||parsed.plain.back()!='\n')append("\n");};
        for(size_t i=0;i<html.size();){
            if(html[i]=='<'){
                need(++tags<=10000,"HTML tag budget");size_t end=html.find('>',i+1);need(end!=std::string::npos,"unterminated HTML tag");
                std::string tag=html.substr(i+1,end-i-1);size_t pos=0;while(pos<tag.size()&&space(tag[pos]))++pos;
                bool close=pos<tag.size()&&tag[pos]=='/';if(close)++pos;size_t begin=pos;while(pos<tag.size()&&!space(tag[pos])&&tag[pos]!='/'&&tag[pos]!='>')++pos;
                std::string name=lower(tag.substr(begin,pos-begin));need(name=="p"||name=="font"||name=="br"||name=="textformat"||name=="b","unsupported HTML tag: "+name);
                bool selfClosing=false;size_t tail=tag.size();while(tail&&space(tag[tail-1]))--tail;if(tail&&tag[tail-1]=='/'){selfClosing=true;--tail;}
                if(name=="br"){
                    need(!close,"closing br tag");while(pos<tail)need(space(tag[pos++]),"br tag attributes unsupported");addNewline();i=end+1;continue;
                }
                if(close){
                    while(pos<tail)need(space(tag[pos++]),"closing HTML tag attributes");
                    need(!stack.empty()&&stack.back().tag==name,"mismatched or unclosed HTML tag: "+name);
                    stack.pop_back();field=stack.empty()?parsed.field:stack.back().field;bold=!stack.empty()&&stack.back().bold;
                    if(name=="p")addNewline();i=end+1;continue;
                }
                need(!selfClosing,"self-closing style tag: "+name);
                if(name=="p"&&!parsed.plain.empty())addNewline();
                stack.push_back({name,field,bold});
                while(pos<tail){
                    while(pos<tail&&space(tag[pos]))++pos;if(pos==tail)break;begin=pos;while(pos<tail&&!space(tag[pos])&&tag[pos]!='=')++pos;std::string attribute=lower(tag.substr(begin,pos-begin));
                    while(pos<tail&&space(tag[pos]))++pos;need(pos<tail&&tag[pos++]=='=',"HTML attribute assignment");while(pos<tail&&space(tag[pos]))++pos;need(pos<tail,"HTML attribute value");
                    char quote=tag[pos]=='\''||tag[pos]=='"'?tag[pos++]:0;begin=pos;if(quote){while(pos<tail&&tag[pos]!=quote)++pos;need(pos<tail,"unterminated HTML attribute");}else while(pos<tail&&!space(tag[pos]))++pos;
                    std::string value=tag.substr(begin,pos-begin);if(quote)++pos;
                    if(name=="p"&&attribute=="align"){
                        auto align=lower(value);need(align=="left"||align=="right"||align=="center","HTML paragraph alignment");field.align=align=="left"?0:align=="right"?1:2;need(!hadText||field.align==parsed.field.align,"mixed HTML paragraph alignment pending");parsed.field.align=field.align;
                    }else if(name=="font"&&attribute=="size"){
                        double n=0;auto result=parseDouble(value.data(),value.data()+value.size(),n);need(result.ec==std::errc()&&result.ptr==value.data()+value.size()&&n>0&&n<=3276,"HTML font size range");field.height=uint16_t(std::lround(n*20));need(!hadText||field.height==parsed.field.height,"mixed HTML font sizes pending");parsed.field.height=field.height;
                    }else if(name=="font"&&attribute=="color"){
                        need(value.size()==7&&value[0]=='#',"HTML color syntax");uint32_t color=0;auto result=std::from_chars(value.data()+1,value.data()+value.size(),color,16);need(result.ec==std::errc()&&result.ptr==value.data()+value.size(),"HTML color digits");field.color={uint8_t(color>>16),uint8_t(color>>8),uint8_t(color),field.color.a};
                    }else if(name=="font"&&attribute=="face")need(value=="$HUDFont"||value==definition.fontClass||(!value.empty()&&value==definition.fontName),"HTML font family change pending");
                    else if(name=="font"&&attribute=="letterspacing"){double n=0;auto result=parseDouble(value.data(),value.data()+value.size(),n);need(result.ec==std::errc()&&result.ptr==value.data()+value.size()&&std::abs(n)<=1000,"HTML letter spacing range");need(!hadText||n*20==parsed.field.letterSpacing,"mixed HTML letter spacing pending");field.letterSpacing=n*20;parsed.field.letterSpacing=field.letterSpacing;}
                    else if(name=="font"&&attribute=="kerning"){need(value=="0"||value=="1","HTML kerning syntax");need(!hadText||(value=="1")==parsed.field.kerning,"mixed HTML kerning pending");field.kerning=value=="1";parsed.field.kerning=field.kerning;}
                    else throw Invalid("unsupported HTML attribute: "+attribute);
                }
                if(name=="b")bold=true;
                i=end+1;continue;
            }
            if(html[i]=='&'){
                size_t end=html.find(';',i+1);need(end!=std::string::npos&&end-i<16,"HTML entity syntax");auto entity=html.substr(i+1,end-i-1);std::string value;
                if(entity=="amp")value="&";else if(entity=="lt")value="<";else if(entity=="gt")value=">";else if(entity=="quot")value="\"";else if(entity=="apos")value="'";else if(entity=="nbsp")value="\xc2\xa0";
                else if(!entity.empty()&&entity[0]=='#'){size_t start=entity.size()>1&&(entity[1]=='x'||entity[1]=='X')?2:1;uint32_t code=0;auto result=std::from_chars(entity.data()+start,entity.data()+entity.size(),code,start==2?16:10);need(result.ec==std::errc()&&result.ptr==entity.data()+entity.size()&&code<=65535&&!(code>=0xd800&&code<=0xdfff),"HTML entity scalar");if(code<128)value+=char(code);else if(code<2048){value+=char(0xc0|(code>>6));value+=char(0x80|(code&63));}else{value+=char(0xe0|(code>>12));value+=char(0x80|((code>>6)&63));value+=char(0x80|(code&63));}}
                else throw Invalid("unsupported HTML entity: "+entity);
                append(value);i=end+1;continue;
            }
            append(std::string(1,html[i++]));
        }
        if(!stack.empty())throw Invalid("unclosed HTML tag: "+stack.back().tag);
        while(!parsed.plain.empty()&&parsed.plain.back()=='\n'){
            parsed.plain.pop_back();if(!parsed.runs.empty()){parsed.runs.back().text.pop_back();if(parsed.runs.back().text.empty())parsed.runs.pop_back();}
        }
        output=std::move(parsed);return true;
    }catch(const Invalid& invalid){error=invalid.what();return false;}
}
bool layoutText(const TextField& field,const FontData& font,const std::string& text,TextLayout& output,std::string& error,size_t limit){
    error.clear();try{TextLayout layout;if(text.empty()){output=std::move(layout);return true;}
        need(!(field.flags&2),"HTML text requires decoding");need(!(field.flags&0x1000),"password text layout pending");need(field.align<3,"justified text layout pending");
        need(field.height&&font.em&&(font.flags&0x80),"text font height/layout metrics missing");need(field.fontClass.empty(),"font-class text binding pending");
        auto codes=unicode(text,limit);need(!field.maxLength||codes.size()<=field.maxLength,"text exceeds field maximum length");
        std::map<uint16_t,size_t> indices;for(size_t i=0;i<font.glyphs.size();++i)need(indices.emplace(font.glyphs[i].code,i).second,"duplicate font character");
        // Fonts have no tab. TODO: tab stops, a tab is as wide as a space
        if(!indices.count(9)&&indices.count(32))std::replace(codes.begin(),codes.end(),uint16_t(9),uint16_t(32));
        double scale=double(field.height)/font.em;double lineHeight=(double(font.ascent)+font.descent+font.leading)*scale+field.leading;
        need(std::isfinite(lineHeight)&&lineHeight>0,"invalid text line height");
        const double left=field.bounds[0]+40.+field.leftMargin,right=field.bounds[1]-40.-field.rightMargin;
        need(right>=left,"text field margins exceed bounds");double y=field.bounds[2]+40.+font.ascent*scale;size_t begin=0;
        while(begin<=codes.size()){
            size_t end=begin;while(end<codes.size()&&codes[end]!=10&&codes[end]!=13)++end;
            bool wrapped=false;size_t nextBegin=0;if(field.flags&0x4000){double width=layout.lines?0:field.indent;size_t lastSpace=SIZE_MAX;uint16_t previous=0;for(size_t i=begin;i<end;++i){auto glyph=indices.find(codes[i]);need(glyph!=indices.end(),"font glyph missing: "+std::to_string(codes[i]));if(i>begin&&field.kerning){auto kern=font.kerning.find({previous,codes[i]});if(kern!=font.kerning.end())width+=kern->second*scale;}width+=font.glyphs[glyph->second].advance*scale+field.letterSpacing;if(width>right-left&&i>begin){size_t split=lastSpace!=SIZE_MAX?lastSpace:i;nextBegin=lastSpace!=SIZE_MAX?lastSpace+1:i;end=split;wrapped=true;break;}if(codes[i]==32)lastSpace=i;previous=codes[i];}}
            need(end==codes.size()||(field.flags&0x2000),"line break in single-line text field");
            size_t first=layout.glyphs.size();double x=layout.lines?0:field.indent;uint16_t previous=0;bool hasPrevious=false;
            for(size_t i=begin;i<end;++i){uint16_t c=codes[i];need(c>=32&&!(c>=0x590&&c<=0x8ff)&&!(c>=0x300&&c<=0x36f),"text shaping/control character pending");auto found=indices.find(c);need(found!=indices.end(),"font glyph missing: "+std::to_string(c));
                if(hasPrevious&&field.kerning){auto kern=font.kerning.find({previous,c});if(kern!=font.kerning.end())x+=kern->second*scale;}
                layout.glyphs.push_back({found->second,x,y,scale,field.color,false});x+=font.glyphs[found->second].advance*scale+field.letterSpacing;previous=c;hasPrevious=true;}
            double shift=left;if(field.align==1)shift=right-x;else if(field.align==2)shift=left+(right-left-x)/2;
            for(size_t i=first;i<layout.glyphs.size();++i)layout.glyphs[i].x+=shift;
            layout.width=std::max(layout.width,x);++layout.lines;layout.height=layout.lines*lineHeight;layout.textHeight=layout.height-field.leading; /* the last line has no space below it; the e-book adds it to get the distance of lines */y+=lineHeight;
            if(wrapped){begin=nextBegin;continue;}if(end==codes.size())break;begin=end+1;if(codes[end]==13&&begin<codes.size()&&codes[begin]==10)++begin;
        }output=std::move(layout);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
bool expandText(Dictionary& dictionary,StaticFrame& frame,const TextFonts& fonts,std::string& error,const std::map<size_t,std::string>& overrides,const std::map<size_t,TextField>& styles,const std::map<size_t,std::vector<TextRun>>& runs){
    error.clear();try{Dictionary next=dictionary;StaticFrame result;result.diagnostics=frame.diagnostics;std::set<uint16_t> used;
        for(const auto& item:next.shapes)used.insert(item.first);for(const auto& item:next.other)used.insert(item.first);for(const auto& item:next.sprites)used.insert(item.first);for(const auto& item:next.texts){used.insert(item.first);used.insert(item.second.font);}
        unsigned candidate=1;auto allocate=[&](){while(candidate<=65535&&used.count(uint16_t(candidate)))++candidate;need(candidate<=65535,"text geometry character budget");uint16_t id=uint16_t(candidate++);used.insert(id);return id;};
        auto emit=[&](DrawCommand command){need(result.commands.size()<100000,"expanded text command budget");result.commands.push_back(std::move(command));};
        std::map<std::tuple<uint16_t,size_t,uint32_t>,uint16_t> cache;size_t totalEdges=0;
        for(const auto& command:frame.commands){auto definition=next.texts.find(command.object.character);if(command.kind!=DrawCommand::Unsupported||definition==next.texts.end()){emit(command);continue;}
            auto style=styles.find(command.instance);const auto& field=style==styles.end()?definition->second:style->second;auto text=overrides.find(command.instance);const std::string& content=text==overrides.end()?field.initialText:text->second;if(content.empty())continue;
            auto bound=fonts.find(field.font);if(bound==fonts.end()||!bound->second){result.diagnostics.push_back("unbound text font: "+std::to_string(field.font));continue;}
            TextLayout layout;std::string reason;if(!layoutText(field,*bound->second,content,layout,reason)){result.diagnostics.push_back("text character "+std::to_string(field.id)+": "+reason);continue;}
            auto styled=runs.find(command.instance);if(styled!=runs.end()){
                size_t glyph=0;std::string joined;for(const auto& run:styled->second){joined+=run.text;auto codes=unicode(run.text,10000);for(uint16_t code:codes)if(code!=10&&code!=13){need(glyph<layout.glyphs.size(),"HTML run/glyph mismatch");layout.glyphs[glyph].color=run.color;layout.glyphs[glyph].bold=run.bold;++glyph;}}
                need(joined==content,"HTML run/text mismatch");
                need(glyph==layout.glyphs.size(),"HTML run/glyph mismatch");
            }
            uint16_t maskId=allocate();next.shapes.emplace(maskId,rectangle(maskId,field.bounds));DrawCommand mask=command;mask.kind=DrawCommand::BeginMask;emit(mask);mask.kind=DrawCommand::ShapeDraw;mask.object.character=maskId;emit(mask);mask.kind=DrawCommand::MaskContent;emit(mask);
            for(const auto& glyph:layout.glyphs){uint32_t color=uint32_t(glyph.color.r)|(uint32_t(glyph.color.g)<<8)|(uint32_t(glyph.color.b)<<16)|(uint32_t(glyph.color.a)<<24);auto key=std::make_tuple(field.font,glyph.glyph,color);auto found=cache.find(key);uint16_t id;
                if(found==cache.end()){const auto& source=bound->second->glyphs.at(glyph.glyph);Shape shape;bool valid=decodeGlyph(source.shape.data(),source.shape.size(),shape,reason);need(valid,"glyph outline: "+reason);need(shape.edges.size()<=1000000-totalEdges,"text edge budget");totalEdges+=shape.edges.size();id=allocate();shape.id=id;shape.fills[0].color=glyph.color;next.shapes.emplace(id,std::move(shape));cache.emplace(key,id);}else id=found->second;
                DrawCommand draw=command;draw.kind=DrawCommand::ShapeDraw;draw.object.character=id;
                auto emitAt=[&](double dx,double dy){draw.world=compose(command.world,{glyph.scale,0,0,glyph.scale,glyph.x+dx,glyph.y+dy});emit(draw);};
                emitAt(0,0);if(glyph.bold){constexpr double weight=2.5;emitAt(-weight,0);emitAt(weight,0);emitAt(0,-weight);emitAt(0,weight);}}
            mask.kind=DrawCommand::EndMask;emit(mask);
        }dictionary=std::move(next);frame=std::move(result);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
}
