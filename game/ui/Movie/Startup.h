#pragma once
#include "MovieFile.h"
#include "Scene.h"
#include "Text.h"
#include <memory>
#include <functional>

namespace icarus::movie {
struct StartupLimits { size_t instructions=200000,objects=20000,properties=100000,stringBytes=8000000,stack=4096;unsigned callDepth=64; };
struct StartupReport {
    bool complete=false;
    size_t instructions=0,objects=0,initBlocks=0,rootBlocks=0,offset=0;
    uint8_t opcode=0;
    size_t emptyDiscards=0,droppedTraces=0;
    size_t ignoredPrimitiveWrites=0;
    std::vector<std::string> absentScriptCallbacks;
    size_t uncaughtErrors=0; // scripts that ended with an error nobody caught
    std::vector<std::string> missingCallables; // functions, methods and classes this player lacks
    std::vector<std::string> missingMovies; // files a MovieClipLoader asked for
    std::vector<std::string> missingLabels; // frame labels a script went to that its clip lacks
    std::string status;
    std::vector<std::string> registeredClasses;
    std::vector<std::string> traces;
};
struct MovieValue {
    enum Type { Undefined,Null,Boolean,Number,String,Array,Object } type=Undefined;
    double number=0;
    std::string text;
    std::vector<MovieValue> elements;
    std::map<std::string,MovieValue> members;
    MovieValue()=default;
    explicit MovieValue(bool value):type(Boolean),number(value){}
    explicit MovieValue(double value):type(Number),number(value){}
    explicit MovieValue(std::string value):type(String),text(std::move(value)){}
};
// Synchronous, thread-confined host calls. Return false with an explicit error
// for unsupported requests. Values are copied; neither side borrows VM handles.
using MovieHost=std::function<bool(const std::string&,const std::vector<MovieValue>&,MovieValue&,std::string&)>;
struct MovieInput {
    enum Kind { KeyDown,KeyUp,MouseMove,MouseDown,MouseUp,MouseWheel } kind=MouseMove;
    unsigned code=0,ascii=0;
    double x=0,y=0;
    int wheel=0;
};
// Runs DoInitAction, then the DoAction of the root, and ends. This is for tests and
// diagnosis: MovieRuntime below keeps the movie and runs events and timers.
// Unknown opcodes, damaged code and exceeded limits stop with their byte offset.
// Functions and classes we lack give undefined and are named in missingCallables.
bool runStartup(const MovieFile&,StartupReport&,StartupLimits limits={});
class MovieRuntime {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    MovieRuntime();~MovieRuntime();
    MovieRuntime(const MovieRuntime&)=delete;MovieRuntime& operator=(const MovieRuntime&)=delete;
    bool load(const MovieFile&,std::string& error,StartupLimits limits={});
    bool start(StartupReport&);
    void setHost(MovieHost);
    // A picture that a MovieClipLoader finds as img://name. `character` is a free one. Before startup only.
    bool addPicture(const std::string& name,uint16_t character,const Shape&,std::string& error);
    bool setVariable(const std::string&,const MovieValue&,std::string& error);
    bool getNumber(const std::string&,double& value,std::string& error); // such as _root.clip._width
    bool setArray(const std::string&,const std::vector<MovieValue>&,std::string& error);
    // Install a host-owned object of callable services on a movie object.
    bool bindHostServices(const std::string& receiverPath,const std::string& property,const std::map<std::string,std::string>& services,std::string& error);
    // What attachMovie of the clip does. Its code runs in the next frame.
    bool attachClip(const std::string& parentPath,const std::string& linkage,const std::string& name,int depth,std::string& error);
    // Give a script property a reference to an existing display clip.
    bool bindClipReference(const std::string& receiverPath,const std::string& property,const std::string& clipPath,std::string& error);
    bool invoke(const std::string&,const std::vector<MovieValue>&,MovieValue&,StartupReport&);
    bool advance(double seconds,StartupReport&);
    bool setFonts(const TextFonts&,std::string& error);
    bool input(const MovieInput&,StartupReport&);
    // Pointer targets stay within this modal subtree; zero restores the whole scene.
    bool setPointerRoot(size_t,std::string& error);
    bool invokeMethod(const std::string&,const std::vector<MovieValue>&,MovieValue&,StartupReport&);
    std::map<size_t,TextField> textStyles()const;
    std::map<size_t,std::vector<TextRun>> textRuns()const;
    MovieScene* scene();
    // An event of the NetStream that plays, for example onStatus. The host plays it: it gets NetStream_play with
    // the name of the file, and NetStream_close, _pause and _seek. Nothing happens if none plays or nobody listens.
    bool streamEvent(const std::string& name,const std::vector<MovieValue>& args,StartupReport& report);
    bool snapshot(StaticFrame&,std::string& error) const;
};
}
