#pragma once
#include "Startup.h"
#include <cmath>
#include <set>

namespace icarus::movie {
// Defers host exit requests until the authored Window_Popup confirms them.
// Calls into script only after the current event has returned.
class PauseSession {
public:
    enum class Action { None, ExitGame, ReturnToTitle };
private:
    MovieRuntime& runtime;
    const MovieFile& movie;
    Action requested=Action::None,confirmed=Action::None;
    size_t popup=0;
    bool opening=false,accepted=false;
    std::set<unsigned> heldAccept;
    std::vector<std::pair<size_t,double>> dimmed;
    size_t findPopup(size_t root)const {
        std::vector<size_t> work{root};
        while(!work.empty()){size_t id=work.back();work.pop_back();const auto* node=runtime.scene()->get(id);if(!node)continue;
            if(runtime.scene()->child(id,"popup_mc"))return id;
            for(const auto& child:node->children)work.push_back(child.second);
        }
        return 0;
    }
public:
    PauseSession(MovieRuntime& runtime,const MovieFile& movie):runtime(runtime),movie(movie){}
    bool allowInput(const MovieInput& input){
        if(input.kind!=MovieInput::KeyDown&&input.kind!=MovieInput::KeyUp)return true;
        if(input.code!=13&&input.code!=65)return true;
        bool held=!heldAccept.empty();
        if(input.kind==MovieInput::KeyUp)heldAccept.erase(input.code);else heldAccept.insert(input.code);
        return !(input.kind==MovieInput::KeyDown&&held&&showing());
    }
    void releaseInput(){heldAccept.clear();}
    bool request(const std::string& name){
        Action action=name=="PauseMenu_ExitGame"?Action::ExitGame:name=="PauseMenu_ExitToMainMenu"?Action::ReturnToTitle:Action::None;
        if(action==Action::None)return false;
        if(popup&&runtime.scene()->get(popup)&&requested==action&&!accepted){confirmed=action;accepted=true;}
        else if(requested==Action::None){requested=action;opening=true;}
        return true;
    }
    bool pump(StartupReport& report){
        if(popup&&!runtime.scene()->get(popup)){std::string ignored;runtime.setPointerRoot(0,ignored);for(auto item:dimmed)if(runtime.scene()->get(item.first))runtime.scene()->setNumber(item.first,"_alpha",item.second,ignored);dimmed.clear();popup=0;requested=Action::None;accepted=false;}
        if(!opening)return true;opening=false;
        MovieValue params;params.type=MovieValue::Object;
        params.members.emplace("actionIdOnConfirm",MovieValue(requested==Action::ExitGame?0.:1.));
        MovieValue ignored;
        if(!runtime.invokeMethod("_root.mainPauseMenu_mc.loadWindowId",{MovieValue(10.),params},ignored,report))return false;
        popup=findPopup(runtime.scene()->root());
        if(!popup){report.complete=false;report.status="authored pause confirmation window missing";return false;}
        const auto* parent=runtime.scene()->get(runtime.scene()->get(popup)->parent);
        for(auto child:parent->children)if(child.second!=popup){const auto* node=runtime.scene()->get(child.second);if(!node->dynamic)continue;double alpha=node->placement.color.multiply[3]*100;dimmed.push_back({child.second,alpha});std::string ignored;runtime.scene()->setNumber(child.second,"_alpha",alpha*0.15,ignored);}
        Dictionary dictionary;std::string error;std::array<double,4> box;
        if(!runtime.setPointerRoot(popup,error)){report.status=error;report.complete=false;return false;}
        if(!buildDictionary(movie,dictionary,error)||!runtime.scene()->bounds(dictionary,popup,box,error)){report.status=error;report.complete=false;return false;}
        double x=(double(movie.bounds[0])+movie.bounds[1])/2,y=(double(movie.bounds[2])+movie.bounds[3])/2;
        std::vector<size_t> ancestors;for(size_t id=runtime.scene()->get(popup)->parent;id;id=runtime.scene()->get(id)->parent)ancestors.push_back(id);
        for(auto i=ancestors.rbegin();i!=ancestors.rend();++i){auto m=runtime.scene()->get(*i)->placement.matrix;double determinant=m.a*m.d-m.b*m.c;if(std::abs(determinant)<1e-12){report.status="singular pause confirmation parent";report.complete=false;return false;}double dx=x-m.x,dy=y-m.y;x=(m.d*dx-m.c*dy)/determinant;y=(-m.b*dx+m.a*dy)/determinant;}
        auto matrix=runtime.scene()->get(popup)->placement.matrix;matrix.x+=x-(box[0]+box[1])/2;matrix.y+=y-(box[2]+box[3])/2;
        if(!runtime.scene()->setMatrix(popup,matrix,error)){report.status=error;report.complete=false;return false;}
        return true;
    }
    bool pointer(const MovieInput& input,StartupReport& report){
        if(!showing()||(input.kind!=MovieInput::MouseDown&&input.kind!=MovieInput::MouseMove))return true;
        std::vector<std::string> names;
        for(size_t id=popup;id&&id!=runtime.scene()->root();id=runtime.scene()->get(id)->parent){const auto* node=runtime.scene()->get(id);if(node->placement.name.empty()){report.status="unnamed pause popup path";report.complete=false;return false;}names.push_back(node->placement.name);}
        std::string path="_root";for(auto i=names.rbegin();i!=names.rend();++i)path+="."+*i;
        path+=input.kind==MovieInput::MouseDown?".doHitTestClick":".doMouseMove";
        MovieValue ignored;return runtime.invokeMethod(path,{},ignored,report);
    }
    bool showing()const{return popup&&runtime.scene()->get(popup);}
    Action takeConfirmed(){Action action=confirmed;confirmed=Action::None;return action;}
};
}
