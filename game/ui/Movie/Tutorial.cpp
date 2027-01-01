#include "Tutorial.h"

namespace icarus::movie {
bool Tutorial::call(const char* method,const std::vector<MovieValue>& args,std::string& error){
    MovieValue ignored;if(runtime.invokeMethod(std::string("_root.Main.")+method,args,ignored,report))return true;
    error=report.status;return false;
}
bool Tutorial::status(const char* level,const char* code,std::string& error){
    MovieValue info;info.type=MovieValue::Object;info.members.emplace("level",MovieValue(std::string(level)));info.members.emplace("code",MovieValue(std::string(code)));
    if(runtime.streamEvent("onStatus",{info},report))return true;
    error=report.status;return false;
}
void Tutorial::finish(){if(current==Closed)return;current=Closed;if(playing&&video.stop)video.stop();playing=false;}
bool Tutorial::open(std::string& error){
    for(unsigned frame=0;frame<2;++frame)if(!runtime.advance(1./30,report)){error=report.status;return false;}
    return call("AddTutorial",{MovieValue(content.file),MovieValue(content.title)},error)&&call("IScaleformInterface_onControllerReady",{},error);
}
bool Tutorial::service(const std::string& name,const std::vector<MovieValue>&,MovieValue&){
    if(name=="Tutorials_OnPromptReady"){promptReady=true;return true;}
    if(name=="NetStream_play"){ // what it gets is the name given to AddTutorial
        begun=stopped=lineShown=false;cue=line=0;playing=video.play&&video.play();missing=!playing;return true;
    }
    if(name=="NetStream_close"){if(playing&&video.stop)video.stop();playing=false;return true;}
    if(name=="NetStream_pause"||name=="NetStream_seek")return true; // it only seeks to the start, after the start
    if(name=="Tutorials_Close"||name=="Tutorials_onStreamNotFound"){finish();return true;}
    return name=="Tutorials_OnVideoBoxReady"||name=="Tutorials_onVideoStart";
}
bool Tutorial::watch(std::string& error){
    if(current!=Prompt||!promptReady)return true;
    current=Watching;return call("StartTutorial",{},error);
}
bool Tutorial::skip(std::string&){if(current==Watching)wantsSkip=true;return true;}
bool Tutorial::update(bool videoShown,bool videoEnded,double seconds,std::string& error){
    if(current!=Watching)return true;
    if(missing){missing=false;if(!status("error","NetStream.Play.StreamNotFound",error))return false;finish();return true;}
    if(!playing||closing)return true;
    if(!begun&&(videoShown||videoEnded)){begun=true;if(!status("status","NetStream.Play.Start",error))return false;}
    if(!begun)return true;
    if(wantsSkip){closing=true;return call("Close",{},error);}
    // 0x8126E0: each line once, and one cue at a time there
    while(line<content.lines.size()){
        const auto& next=content.lines[line];
        if(!lineShown){if(seconds<=next.start)break;if(!call("setSubtitleText",{MovieValue(next.text)},error))return false;lineShown=true;}
        if(seconds<=next.end)break;
        if(!call("setSubtitleText",{MovieValue(std::string())},error))return false;
        lineShown=false;++line;
    }
    for(;cue<content.cues.size()&&seconds>content.cues[cue].seconds;++cue){
        const auto& next=content.cues[cue];const bool add=next.action=="add",change=next.action=="tap"||next.action=="hold"||next.action=="release";
        if(add&&next.pc.empty())continue; // only for gamepads
        const std::string none;
        if(!call("onCuePoint",{MovieValue(next.action),MovieValue(change?next.pc.empty()?next.console:next.pc:none),MovieValue(add?next.console:none),MovieValue(add?next.pc:none)},error))return false;
    }
    if(videoEnded&&!stopped){stopped=true;return status("status","NetStream.Play.Stop",error);}
    return true;
}
}
