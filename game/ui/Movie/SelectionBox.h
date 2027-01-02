#pragma once
#include "Startup.h"

namespace icarus::movie {
// The box with the name of what the player looks at and what the action key does to it, movie 87501. Its stage is
// empty: the game attaches the parts and arranges them, as ScaleformSelectionBoxComplete of retail (0x737890) does.
// One line with the key and the action so far, without icons, health and progress. Retail also turns it by 15 degrees.
class SelectionBox {
    MovieRuntime& runtime;
    StartupReport& report;
    bool opened=false,shown=false;
    std::string title,action;
    double offset=0; // how far the bottom is below the origin
    double left=0,rowTop=0,iconWidth=0,statusHeight=0,barHeight=0; // from the movie

    bool call(const std::string& path,const std::vector<MovieValue>& args,std::string& error);
    bool set(const std::string& path,double value,std::string& error){return runtime.setVariable(path,MovieValue(value),error);}
    bool visible(const std::string& path,bool value,std::string& error){return runtime.setVariable(path,MovieValue(value),error);}
    bool arrange(std::string& error);
public:
    SelectionBox(MovieRuntime& runtime,StartupReport& report):runtime(runtime),report(report){}
    bool open(std::string& error); // once the movie has started
    // `key` is the name of the key, empty for none. `right` and `top` are those of the thing in the picture, from 0 to 1
    bool show(const std::string& name,const std::string& key,const std::string& text,double right,double top,std::string& error);
};
}
