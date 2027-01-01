#pragma once
#include "Startup.h"
#include <functional>
namespace icarus::movie {
// The movie of tutorials (data 28524): a prompt at the side, and after Tab a box with a video, prompts for
// its keys and subtitles. Times are those of the video.
class Tutorial {
public:
    struct Cue { double seconds; std::string action,console,pc; };
    struct Line { double start,end; std::string text; };
    struct Content { std::string title,file; std::vector<Cue> cues; std::vector<Line> lines; }; // both in order
    struct Video {
        std::function<bool()> play; // whether it could be started
        std::function<void()> stop;
    };
    enum State { Prompt, Watching, Closed };
    Tutorial(MovieRuntime& runtime,Content content,Video video):runtime(runtime),content(std::move(content)),video(std::move(video)){}
    bool open(std::string& error); // after the movie has started
    bool service(const std::string& name,const std::vector<MovieValue>& args,MovieValue& result); // what the movie asks for
    bool watch(std::string& error); // the player wants to see it. Nothing happens before the prompt is there
    bool skip(std::string& error); // later than it was asked for if the box is still opening
    // Once per frame, before the movie goes on
    bool update(bool videoShown,bool videoEnded,double seconds,std::string& error);
    State state()const{return current;}
private:
    bool call(const char* method,const std::vector<MovieValue>& args,std::string& error);
    bool status(const char* level,const char* code,std::string& error);
    void finish();
    MovieRuntime& runtime;
    StartupReport report;
    Content content;
    Video video;
    State current=Prompt;
    bool promptReady=false,wantsSkip=false,closing=false,missing=false;
    bool playing=false,begun=false,stopped=false; // of the video: asked for, and what the movie knows
    size_t cue=0,line=0;
    bool lineShown=false;
};
}
