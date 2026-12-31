#pragma once
#include "DisplayList.h"
#include <memory>

namespace icarus::movie {
struct ClipNode {
    size_t id=0,parent=0;
    Placement placement;
    Placement authored;
    bool alive=true,sprite=false,textField=false,dynamic=false,playing=true;
    unsigned currentFrame=1,totalFrames=1;
    std::map<uint32_t,size_t> children;
    std::string text;
    bool resized=false; // a text field whose box follows its text
    std::array<int32_t,4> box{};
};
// Owns persistent instance state; stale handles never alias replacements.
class MovieScene {
    std::map<size_t,ClipNode> nodes; // key is stable ID minus one
    size_t nextId=2;
    size_t maxNodes=20000;
    size_t stringBytes=0;
    static constexpr size_t maxStringBytes=8000000;
    // Frames that were already worked out, since a playing clip repeats them. A scene
    // belongs to one movie and dictionary, both of which outlive it.
    using FramePlacements=std::map<uint16_t,Placement>;
    std::map<std::pair<const Timeline*,unsigned>,std::shared_ptr<const FramePlacements>> frames;
public:
    // Starts from the given timeline, or from the movie's own.
    bool initialize(const MovieFile&,const Dictionary&,std::string& error,size_t limit=20000,const Timeline* start=nullptr);
    const ClipNode* get(size_t id) const;
    size_t root() const{return nodes.empty()?0:1;}
    size_t child(size_t parent,const std::string& name) const;
    size_t find(const std::string& path,size_t start=1) const;
    bool setNumber(size_t,const std::string&,double,std::string& error);
    bool setName(size_t,const std::string&,std::string& error);
    bool setText(size_t,const std::string&,std::string& error);
    bool setBox(size_t,const std::array<int32_t,4>&,std::string& error);
    bool setPlaying(size_t,bool,std::string& error);
    bool gotoFirst(size_t,unsigned frame,bool play,std::string& error);
    bool gotoFrame(const MovieFile&,const Dictionary&,size_t,unsigned,bool,std::string& error);
    bool bounds(const Dictionary&,size_t,std::array<double,4>&,std::string& error,bool transform=true) const;
    bool setMatrix(size_t,const Matrix&,std::string& error);
    bool setColor(size_t,const ColorTransform&,std::string& error);
    bool createEmpty(size_t parent,const std::string&,uint32_t depth,size_t& id,std::string& error);
    bool attach(const MovieFile&,const Dictionary&,size_t parent,uint16_t character,const std::string&,uint32_t depth,size_t& id,std::string& error);
    bool remove(size_t,std::string& error);
    // Replaces what is in a clip with a shape, as for a loaded picture.
    bool showShape(const Dictionary&,size_t,uint16_t character,std::string& error);
    // Moves an instance to another depth and swaps with the one there. Both leave the timeline's control.
    bool swapDepths(size_t,uint32_t depth,std::string& error);
    bool snapshot(const Dictionary&,StaticFrame&,std::string& error) const;
};
}
