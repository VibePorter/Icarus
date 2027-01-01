#pragma once
#include "Startup.h"
#include "Assets.h"
#include "MenuSettings.h"
#include <deque>
#include <set>

namespace icarus::movie {
// Host protocol for the shipped PC outer-shell movie. Save games, DLC and
// credits are unavailable until their engine services are connected.
class MenuHost {
    MovieRuntime* runtime=nullptr;
    std::deque<std::pair<std::string,std::vector<MovieValue>>> pending;
    std::deque<MovieInput> inputActions;
    std::set<std::string> ready;
public:
    LocalizedStrings menuStrings,globalStrings;
    std::function<bool(const std::string&,const std::vector<MovieValue>&,MovieValue&,std::string&)> service;
    std::function<std::string(const std::string& code,bool isAction)> keyName; // empty if it has none
    // #V:9 $TO_VIEW gets the name of the key and the text. TODO: retail may show them in another way
    std::string textWithKeys(const std::string& text){
        std::string result;
        for(size_t at=0;at<text.size();){
            const bool action=text.compare(at,3,"#A:")==0,key=action||text.compare(at,3,"#V:")==0;
            if(!key&&text[at]!='$'){result+=text[at++];continue;}
            size_t end=at+=key?3:1;
            while(end<text.size()&&((text[end]>='0'&&text[end]<='9')||(text[end]>='A'&&text[end]<='Z')||(text[end]>='a'&&text[end]<='z')||text[end]=='_'))++end;
            const std::string name=text.substr(at,end-at);at=end;
            if(key){const std::string known=keyName?keyName(name,action):std::string();result+="["+(known.empty()?name:known)+"]";continue;}
            auto found=globalStrings.find(name);
            if(found==globalStrings.end()){found=menuStrings.find(name);if(found==menuStrings.end()){result+="$"+name;continue;}}
            result+=found->second;
        }
        return result;
    }
    std::vector<std::string> calls;
    size_t totalCalls=0;
    // Services nobody provides. The script gets undefined, as from a player
    // without that function, and each name is kept once to be reported.
    std::set<std::string> unsupported;
    std::deque<std::vector<MovieValue>> soundRequests;
    MenuSettings settings;
    MenuSettings* sharedSettings=nullptr;
    MenuSettings& currentSettings(){return sharedSettings?*sharedSettings:settings;}
    size_t invalidLocalizationRequests=0;
    bool bind(MovieRuntime& movie,std::string& error){
        runtime=&movie;
        if(!movie.setVariable("_global.gfxVersion",MovieValue(std::string("Icarus 0.1")),error)||!movie.setVariable("_global.isPC",MovieValue(true),error)||!movie.setVariable("_global.lang",MovieValue(std::string("english")),error)||!movie.setVariable("_global.pcBuildNumber",MovieValue(std::string("Icarus")),error))return false;
        if(!movie.setVariable("_global.isPCMouseKeyboard",MovieValue(true),error))return false;
        movie.setHost([this](const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,std::string& error){return external(name,args,result,error);});return true;
    }
    bool external(const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,std::string& error){
        ++totalCalls;if(calls.size()<4096)calls.push_back(name);
        if(name=="GetLocalizationTable"){
            if(args.size()!=1||args[0].type!=MovieValue::String||menuStrings.empty()){error="menu localization table/path missing";return false;}MovieValue table;table.type=MovieValue::Array;
            for(const auto& item:menuStrings){table.elements.emplace_back(item.first);table.elements.emplace_back(item.second);}return runtime->setArray(args[0].text,table.elements,error);
        }
        if(name=="LocalizeString"){
            if(args.size()!=2||args[1].type!=MovieValue::String){error="LocalizeString requires an identifier and method path";return false;}
            if(args[0].type!=MovieValue::String){++invalidLocalizationRequests;return true;} // a button without a text
            MovieValue localized;std::string lookupError;if(!external("getGloballyLocalizedString",{args[0]},localized,lookupError)){error=lookupError;return false;}MovieValue ignored;StartupReport report;if(!runtime->invokeMethod(args[1].text,{localized},ignored,report)){error=report.status;return false;}return true;
        }
        if(name=="getGloballyLocalizedString"){
            if(args.size()!=1){error="localized string argument count";return false;}if(args[0].type!=MovieValue::String){++invalidLocalizationRequests;return true;}auto key=args[0].text;if(!key.empty()&&key[0]=='$')key.erase(0,1);auto found=globalStrings.find(key);if(found!=globalStrings.end())result=MovieValue(found->second);else{auto local=menuStrings.find(key);result=MovieValue(local==menuStrings.end()?args[0].text:local->second);}return true;
        }
        if(name=="textWithKeys"){if(args.size()!=1||args[0].type!=MovieValue::String){error="text with keys";return false;}result=MovieValue(textWithKeys(args[0].text));return true;}
        const std::string suffix="_onASAPIReady";
        if(name.size()>=suffix.size()&&name.compare(name.size()-suffix.size(),suffix.size(),suffix)==0){ready.insert(name.substr(0,name.size()-suffix.size()));if(name=="MainMenu_onASAPIReady"||name=="PauseMenu_onASAPIReady")pending.push_back({name.substr(0,name.size()-suffix.size())+"_IScaleformInterface_onControllerStatusChanged",{}});return true;}
        if(name=="MainMenu_GetMenuInfo"){pending.push_back({"MainMenu_setMenuInfo",{MovieValue(false),MovieValue(false)}});return true;}
        if(name=="MainMenu_GetDLCInfo"){pending.push_back({"MainMenu_setDLCInfoDetails",{}});return true;}
        if(name.compare(0,7,"Config_")==0){if(currentSettings().call(name.substr(7),args,result,error))return true;if(!error.empty())return false;}
        if(name=="Config_GetFOVValues"){std::vector<MovieValue> degrees;for(const char* value:{"75","80","85","90","95","100"})degrees.emplace_back(std::string(value));MovieValue ignored;StartupReport called; // the list arrives during the request
            if(!runtime->invoke("Config_setFOVValues",degrees,ignored,called)){error=called.status;return false;}result=MovieValue(6.);return true;}
        // These movies cannot be loaded yet; the original also answers -1 for a movie it lacks.
        if(name=="getPopupSystemMovieId"){result=MovieValue(-1.);return true;}
        if(name=="Config_GetSaveLoadSystemMovieId"||name=="Config_GetTutorialViewerMovieId"||name=="Config_GetPopupSystemMovieId"){result=MovieValue(-1.);return true;}
        // The engine has no stereo display, no display spanning and no controller vibration.
        if(name=="Config_IsAMD3DAvailable"||name=="Config_IsEyefinityEnabled"||name=="Config_IsVibrationAllowed"){result=MovieValue(false);return true;}
        // Loading a finished game primes New Game+. None can be loaded, so nothing is ever primed.
        if(name=="MainMenu_UnprimeNewGamePlus")return true;
        if(name=="Config_isPopupShowing"){result=MovieValue(false);return true;}
        if(name=="PlaySound"){if(soundRequests.size()>=256){error="unconsumed menu sound request budget";return false;}soundRequests.push_back(args);return true;}
        if(name=="MainMenu_CanContinue"||name=="MainMenu_IsNewGamePlusAvailable"||name=="MainMenu_CanPlayCredits"||name=="MainMenu_IsDLCGameAvailable"||name=="MainMenu_IsOnliveDemo"||name=="MainMenu_IsStorageSelectionEnabled"||name=="MainMenu_IsLoadAllowed"){result=MovieValue(false);return true;}
        if(name=="Config_ActivateLogicInput"){if(args.size()!=1||args[0].type!=MovieValue::String||(args[0].text!="menuaccept"&&args[0].text!="menucancel")){error="logic input activation arguments";return false;}MovieInput input;input.kind=MovieInput::KeyDown;input.code=args[0].text=="menuaccept"?65:66;inputActions.push_back(input);input.kind=MovieInput::KeyUp;inputActions.push_back(input);return true;}
        if(service&&service(name,args,result,error))return true;
        if(!error.empty())return false;
        if(unsupported.size()<1024)unsupported.insert(name);
        return true;
    }
    bool pump(StartupReport& report){
        size_t work=0;while(!pending.empty()||!inputActions.empty()){if(++work>256){report.status="menu host callback budget";report.complete=false;return false;}if(!pending.empty()){auto next=std::move(pending.front());pending.pop_front();MovieValue result;if(!runtime->invoke(next.first,next.second,result,report))return false;}else{auto next=inputActions.front();inputActions.pop_front();if(!runtime->input(next,report))return false;}}return true;
    }
};
}
