#include "SelectionBox.h"
#include <algorithm>
#include <cmath>

namespace icarus::movie {
namespace {
const std::string dialog="_root.Dialog_mc",row=dialog+".Action0_mc";
std::string escaped(const std::string& text){
    std::string result;
    for(const char c:text)if(c=='&')result+="&amp;";else if(c=='<')result+="&lt;";else if(c=='>')result+="&gt;";else result+=c;
    return result;
}
}
bool SelectionBox::call(const std::string& path,const std::vector<MovieValue>& args,std::string& error){
    MovieValue ignored;if(runtime.invokeMethod(path,args,ignored,report))return true;
    error=report.status;return false;
}
bool SelectionBox::open(std::string& error){
    double titleTop=0,buttonLeft=0;
    if(!runtime.attachClip("_root","Dialog","Dialog_mc",1,error)||
        !visible(dialog+"._visible",false,error)||!set(dialog+"._xscale",85,error)||!set(dialog+"._yscale",85,error)||
        !runtime.attachClip(dialog,"Action","Action0_mc",1,error))return false;
    for(unsigned frame=0;frame<2;++frame)if(!runtime.advance(1./30,report)){error=report.status;return false;} // their code runs in the first one
    if(!runtime.getNumber(dialog+".title_mc._x",left,error)||!runtime.getNumber(dialog+".title_mc._y",titleTop,error)||
        !runtime.getNumber(row+".icon_mc._width",iconWidth,error)||!runtime.getNumber(row+".status_text_mc._height",statusHeight,error)||
        !runtime.getNumber(row+".progress_bar_mc._height",barHeight,error)||!runtime.getNumber(row+".button_mc._x",buttonLeft,error)||
        !visible(row+".icon_mc._visible",false,error)||!visible(row+".status_text_mc._visible",false,error)||
        !visible(row+".progress_bar_mc._visible",false,error)||!visible(row+".button_mc._visible",false,error)||
        !set(row+".button_text_mc._x",buttonLeft-iconWidth,error)||
        !call(row+".status_text_mc.SetLocalizedText",{MovieValue(std::string())},error))return false;
    rowTop=titleTop-8+33+2-4;
    opened=true;return true;
}
bool SelectionBox::arrange(std::string& error){ // 0x736D40
    double width=0,text=0,rowHeight=0,x=0,y=0;
    if(!runtime.getNumber(dialog+".title_mc._width",width,error)||!runtime.getNumber(row+".button_text_mc._width",text,error)||
        !runtime.getNumber(row+"._height",rowHeight,error)||!runtime.getNumber(dialog+".background_mc._x",x,error)||
        !runtime.getNumber(dialog+".background_mc._y",y,error))return false;
    width=std::max(100.,std::max(width,text)+52);
    const double height=std::max(76.,45+std::max(0.,rowHeight-statusHeight-barHeight)+4);
    offset=height+y+20;
    return set(row+"._x",left,error)&&set(row+"._y",rowTop,error)&&
        set(dialog+".background_mc._width",width,error)&&set(dialog+".background_mc._height",height,error)&&
        set(dialog+".outline_mc._width",width,error)&&set(dialog+".outline_mc._height",height,error)&&
        set(dialog+".techno_mc._x",width+x+4,error)&&
        set(dialog+".animation1_mc._x",x-20,error)&&set(dialog+".animation1_mc._y",offset,error);
}
bool SelectionBox::show(const std::string& name,const std::string& key,const std::string& text,double right,double top,std::string& error){
    if(!opened||!std::isfinite(right)||!std::isfinite(top)){error="selection box is not open or has no place";return false;}
    const std::string line=(key.empty()?std::string():"<font color=\"#CC841B\"><b>"+escaped(key)+"</b></font> ")+escaped(text); // 0x4B2B00
    if(!shown||name!=title||line!=action){
        if(!call(dialog+".title_mc.SetLocalizedText",{MovieValue(name)},error)||
            !runtime.setVariable(row+".button_text_mc.text_txt.htmlText",MovieValue(line),error)||!arrange(error))return false;
        title=name;action=line;
    }
    // 0x80D690
    if(!set(dialog+"._x",std::clamp(right*1280,0.,900.),error)||!set(dialog+"._y",std::clamp(top*720,280.,600.)-offset,error))return false;
    if(!shown&&!visible(dialog+"._visible",true,error))return false;
    shown=true;return true;
}
}
