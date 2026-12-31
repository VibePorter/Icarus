#include "NewsReader.h"

namespace icarus::movie {
static bool call(MoviePlayer& player,const char* method,const std::vector<MovieValue>& args,std::string& error){
    MovieValue ignored;if(player.runtime.invokeMethod(std::string("_root.newsReader_mc.")+method,args,ignored,player.report))return true;
    error=player.report.status;return false;
}
// Headlines end with a line break. The box behind the main one would cover the article if that counted as a line
static std::string headline(std::string text){while(!text.empty()&&(text.back()=='\n'||text.back()=='\r'))text.pop_back();return text;}
bool NewsReader::open(MoviePlayer& player,const Text* text,const std::vector<std::string>& headlinePictures,const std::vector<std::string>& ads,std::string& error){ // 0x7F7E70
    for(unsigned frame=0;frame<2;++frame)if(!player.advance(1./30,error))return false;
    if(!text)return call(player,"startNewspaper",{},error);
    if(!call(player,"setNewsData",{MovieValue(text->name),MovieValue(headline(text->headline)),MovieValue(text->article),MovieValue(headline(text->secondHeadline)),MovieValue(text->secondArticle)},error))return false;
    MovieValue pictures;pictures.type=MovieValue::Array;
    for(const auto* names:{&headlinePictures,&ads}){pictures.elements.emplace_back(double(names->size()));for(const auto& name:*names)pictures.elements.emplace_back(name);}
    return player.runtime.setVariable("_root.newsReader_mc.m_images_array",pictures,error)&&call(player,"IScaleformInterface_onControllerReady",{},error);
}
bool NewsReader::close(MoviePlayer& player,std::string& error){return call(player,"doOutro",{},error);}
}
