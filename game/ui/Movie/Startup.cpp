#include "Startup.h"
#include "ParseDouble.h"
#include "Tessellation.h"
#include <optional>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>
#include <random>
#include <deque>

namespace icarus::movie {
namespace {
struct Halt:std::runtime_error{using std::runtime_error::runtime_error;};
void need(bool valid,const std::string& reason){if(!valid)throw Halt(reason);}
struct Value {
    enum Type{Undefined,Null,Boolean,Number,String,Object} type=Undefined;
    double number=0;std::string text;size_t object=0;
    static Value num(double n){Value v;v.type=Number;v.number=n;return v;}
    static Value str(std::string s){Value v;v.type=String;v.text=std::move(s);return v;}
    static Value obj(size_t id){Value v;v.type=Object;v.object=id;return v;}
    static Value boolean(bool b){Value v;v.type=Boolean;v.number=b;return v;}
};
std::u16string utf16(const std::string& text){std::u16string out;for(size_t i=0;i<text.size();){uint32_t c=uint8_t(text[i++]);unsigned n=0;uint32_t min=0;if(c>=0xc2&&c<=0xdf){c&=31;n=1;min=128;}else if(c>=0xe0&&c<=0xef){c&=15;n=2;min=2048;}else if(c>=0xf0&&c<=0xf4){c&=7;n=3;min=65536;}else need(c<128,"invalid UTF-8 string");for(unsigned j=0;j<n;++j){need(i<text.size(),"truncated UTF-8 string");uint8_t b=uint8_t(text[i++]);need((b&0xc0)==0x80,"invalid UTF-8 continuation");c=(c<<6)|(b&63);}need(c>=min&&c<=0x10ffff&&!(c>=0xd800&&c<=0xdfff),"invalid UTF-8 scalar");if(c>65535){c-=65536;out.push_back(char16_t(0xd800+(c>>10)));out.push_back(char16_t(0xdc00+(c&1023)));}else out.push_back(char16_t(c));}return out;}
std::string utf8(const std::u16string& text){std::string out;for(size_t i=0;i<text.size();++i){uint32_t c=text[i];if(c>=0xd800&&c<=0xdbff){need(i+1<text.size()&&text[i+1]>=0xdc00&&text[i+1]<=0xdfff,"isolated UTF-16 surrogate pending");c=0x10000+((c-0xd800)<<10)+(text[++i]-0xdc00);}else need(c<0xdc00||c>0xdfff,"isolated UTF-16 surrogate pending");if(c<128)out.push_back(char(c));else if(c<2048){out.push_back(char(0xc0|(c>>6)));out.push_back(char(0x80|(c&63)));}else if(c<65536){out.push_back(char(0xe0|(c>>12)));out.push_back(char(0x80|((c>>6)&63)));out.push_back(char(0x80|(c&63)));}else{out.push_back(char(0xf0|(c>>18)));out.push_back(char(0x80|((c>>12)&63)));out.push_back(char(0x80|((c>>6)&63)));out.push_back(char(0x80|(c&63)));}}return out;}
// StringNumericLiteral (ECMA-262 edition 3, 9.3.1), independent of the C locale.
// This player stores strings as UTF-8; trim the supported whitespace sequences.
double numericString(const std::string& text){
    std::string s;size_t first=0,last=text.size();
    auto whitespace=[&](size_t at){
        unsigned char c=text[at];if(c==' '||(c>=9&&c<=13))return size_t(1);
        for(const auto* space:{"\xc2\xa0","\xe1\x9a\x80","\xe2\x80\x80","\xe2\x80\x81","\xe2\x80\x82","\xe2\x80\x83","\xe2\x80\x84","\xe2\x80\x85","\xe2\x80\x86","\xe2\x80\x87","\xe2\x80\x88","\xe2\x80\x89","\xe2\x80\x8a","\xe2\x80\xa8","\xe2\x80\xa9","\xe2\x80\xaf","\xe3\x80\x80"}){
            size_t n=std::strlen(space);if(text.compare(at,n,space)==0)return n;
        }return size_t(0);
    };
    while(first<last){size_t n=whitespace(first);if(!n)break;first+=n;}
    while(last>first){size_t at=last-1;while(at>first&&(uint8_t(text[at])&0xc0)==0x80)--at;size_t n=whitespace(at);if(!n||at+n!=last)break;last=at;}
    if(first==last)return 0;s=text.substr(first,last-first);
    const double nan=std::numeric_limits<double>::quiet_NaN(),infinity=std::numeric_limits<double>::infinity();
    if(s.size()>2&&s[0]=='0'&&(s[1]=='x'||s[1]=='X')){for(size_t i=2;i<s.size();++i){unsigned char c=s[i];if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return nan;}
        double n=0;auto result=parseDouble(s.data()+2,s.data()+s.size(),n,std::chars_format::hex);if(result.ec==std::errc::result_out_of_range)return infinity;return result.ec==std::errc()&&result.ptr==s.data()+s.size()?n:nan;}
    size_t at=0;bool negative=s[0]=='-';if(s[0]=='+'||negative)++at;
    if(s.compare(at,std::string::npos,"Infinity")==0)return negative?-infinity:infinity;
    auto digit=[](char c){return c>='0'&&c<='9';};
    size_t digits=0,before=0,significant=std::string::npos;
    auto scan=[&](){while(at<s.size()&&digit(s[at])){if(s[at]!='0'&&significant==std::string::npos)significant=digits;++digits;++at;}};
    scan();before=digits;if(at<s.size()&&s[at]=='.'){++at;scan();}if(!digits)return nan;
    int exponent=0;if(at<s.size()&&(s[at]=='e'||s[at]=='E')){++at;bool minus=at<s.size()&&s[at]=='-';if(at<s.size()&&(s[at]=='+'||minus))++at;size_t start=at;while(at<s.size()&&digit(s[at])){exponent=std::min(100000000,exponent*10+(s[at]-'0'));++at;}if(at==start)return nan;if(minus)exponent=-exponent;}
    if(at!=s.size())return nan;
    if(significant==std::string::npos)return negative?-0.0:0.0;
    const char* begin=s.data()+(s[0]=='+'?1:0);double n=0;auto result=parseDouble(begin,s.data()+s.size(),n);
    if(result.ec==std::errc::result_out_of_range){int64_t order=int64_t(before)-int64_t(significant)-1+exponent;n=order>=0?infinity:0;return negative?-n:n;}
    return result.ec==std::errc()&&result.ptr==s.data()+s.size()?n:nan;
}
struct Reader{
    const MovieFile& movie;size_t pos,end;
    uint8_t byte(){need(pos<end,"truncated AVM1 operand");return movie.bytes[pos++];}
    uint16_t word(){uint16_t lo=byte();return lo|(uint16_t(byte())<<8);}
    uint32_t dword(){uint32_t lo=word();return lo|(uint32_t(word())<<16);}
    std::string text(){std::string out;for(uint8_t c=byte();c;c=byte())out.push_back(char(c));return out;}
};
struct Code {size_t start=0,end=0;};
struct Function{Code code;std::vector<std::string> params;std::vector<uint8_t> registers;uint16_t flags=0;std::shared_ptr<std::vector<std::string>> pool;std::vector<size_t> scopes;};
struct Property {
    enum Flag:uint8_t { DontEnum=1,DontDelete=2,ReadOnly=4 };
    Value value,getter,setter;
    bool accessor=false;
    uint8_t flags=0;
    uint64_t order=0; // when it was added to its object; for..in depends on it
};
struct Object{
    enum Native{None,ObjectConstructor,ArrayConstructor,RegisterClass,MovieClipConstructor,CreateEmpty,AttachMovie,RemoveClip,Play,Stop,GetDepth,NextDepth,GotoPlay,GotoStop,AddProperty,SetPropFlags,AddListener,RemoveListener,Broadcast,InitBroadcaster,SetFocus,GetFocus,SuperConstructor,ExternalCallback,ExternalCall,HostService,ObjectValueOf,ObjectToString,ArrayJoin,FunctionCall,FunctionApply,FunctionToString,ClipToString,MathFunction,PrimitiveFunction,GetTimer,ArrayMethod,LocalToGlobal,GlobalToLocal,StringMethod,PrimitiveToString,ColorTransformConstructor,TransformConstructor,MatrixConstructor,KeyCode,KeyAscii,KeyIsDown,MouseShow,MouseHide,HitTest,GetTextFormat,ClipLoaderConstructor,LoadClip,UnloadClip,SwapDepths,SetTimer,ClearTimer,MediaConstructor,MediaMethod} native=None;
    std::map<std::string,Property> props;size_t prototype=0;
    bool array=false;
    std::vector<size_t> interfaces;
    size_t clip=0;
    size_t superThis=0,superConstructor=0;
    std::unique_ptr<Function> function;
    std::string nativeName;
    enum Kind{Plain,TransformValue,ColorTransformValue,MatrixValue} kind=Plain;
    size_t transformClip=0;
    std::unique_ptr<Value> boxed; // the primitive inside Object(primitive)
};
struct Instruction{size_t at=0;uint8_t op=0;size_t operand=0,size=0,next=0;Code body,caught,finally;};
using Instructions=std::vector<Instruction>; // in file order
struct Machine {
    const MovieFile& movie;StartupLimits limits;StartupReport report;
    std::vector<std::unique_ptr<Object>> arena;size_t properties=0,strings=0,global=0,root=0,decodedRecords=0,objectPrototype=0,arrayPrototype=0;
    std::vector<size_t> freeObjects;
    size_t sliceInstructions=0,traceBytes=0;
    void beginSlice(){
        need(!activeCalls&&!activeExecutions,"reentrant movie event");propertyWork=0;sliceInstructions=0;std::vector<bool> live(arena.size()+1);std::vector<size_t> work{root,global};
        auto retain=[&](Value v){if(v.type==Value::Object&&v.object)work.push_back(v.object);};for(const auto& item:classConstructors)retain(item.second);for(auto item:callbacks){retain(item.second.first);retain(item.second.second);}retain(focus);retain(stream);for(const auto& load:failedLoads){retain(load.first);retain(load.second);}for(const auto& load:pictureLoads){retain(load.loader);retain(load.target);}for(const auto& timer:timers){retain(timer.second.self);retain(timer.second.function);for(const auto& arg:timer.second.args)retain(arg);}
        for(auto i=clipObjects.begin();i!=clipObjects.end();){if(scene&&scene->get(i->first)){work.push_back(i->second);++i;}else i=clipObjects.erase(i);}
        for(auto i=textFields.begin();i!=textFields.end();)if(!scene||!scene->get(i->first)){htmlSources.erase(i->first);textRuns.erase(i->first);autoSizes.erase(i->first);i=textFields.erase(i);}else ++i;
        for(auto i=initializedClips.begin();i!=initializedClips.end();)if(!scene||!scene->get(*i))i=initializedClips.erase(i);else ++i;
        while(!work.empty()){size_t id=work.back();work.pop_back();if(!id||live[id])continue;live[id]=true;const auto& obj=object(Value::obj(id));if(obj.prototype)work.push_back(obj.prototype);if(obj.superThis)work.push_back(obj.superThis);if(obj.superConstructor)work.push_back(obj.superConstructor);for(auto interfaceId:obj.interfaces)work.push_back(interfaceId);for(const auto& item:obj.props){retain(item.second.value);retain(item.second.getter);retain(item.second.setter);}if(obj.function)for(size_t scope:obj.function->scopes)work.push_back(scope);}
        strings=0;properties=0;freeObjects.clear();std::set<const void*> pools;
        for(size_t i=0;i<arena.size();++i){if(!live[i+1]){if(arena[i]){arena[i].reset();interfaceNames.erase(i+1);}freeObjects.push_back(i+1);continue;}const auto& obj=*arena[i];properties+=obj.props.size()+obj.interfaces.size();strings+=obj.nativeName.size();if(obj.boxed)strings+=obj.boxed->text.size();for(const auto& item:obj.props){strings+=item.first.size();for(const Value* v:{&item.second.value,&item.second.getter,&item.second.setter})if(v->type==Value::String)strings+=v->text.size();}if(obj.function){for(const auto& name:obj.function->params)strings+=name.size();if(pools.insert(obj.function->pool.get()).second)for(const auto& name:*obj.function->pool)strings+=name.size();}}
        need(strings<=limits.stringBytes,"retained VM string budget");need(properties<=limits.properties,"retained VM property budget");
    }
    std::set<std::string> classes,exports;
    std::map<std::string,Value> classConstructors;
    std::map<size_t,std::string> interfaceNames;
    bool optionalInterfaceCallback(Value receiver,const std::string& method){
        size_t underscore=method.find("_on");if(underscore==std::string::npos)return false;std::string name=method.substr(0,underscore);size_t prototype=object(receiver).prototype;unsigned hops=0;while(prototype){need(++hops<=limits.callDepth,"interface callback prototype budget");const auto& obj=object(Value::obj(prototype));for(size_t id:obj.interfaces){auto found=interfaceNames.find(id);if(found!=interfaceNames.end()&&found->second==name)return true;}prototype=obj.prototype;}return false;
    }
    MovieHost host;
    std::map<uint16_t,FontData> fonts;
    std::map<size_t,TextField> textFields;
    std::map<size_t,std::vector<TextRun>> textRuns;
    std::set<size_t> constructedClips;
    bool drainingLoads=false;
    struct PendingHostServices{std::string receiverPath,property;std::map<std::string,std::string> services;};
    struct PendingClipReference{std::string receiverPath,property,clipPath;};
    std::vector<PendingHostServices> pendingHostServices;
    std::vector<PendingClipReference> pendingClipReferences;
    std::map<size_t,uint8_t> autoSizes; // fields whose box follows the text; the value is the edge that stays: 0 left, 1 right, 2 center
    void fitText(size_t id){
        auto mode=autoSizes.find(id);if(mode==autoSizes.end())return;auto& field=textFields.at(id);const auto* node=scene->get(id);
        auto font=fonts.find(field.font);need(font!=fonts.end(),"TextField measurement font not bound");
        auto measured=field;const bool wraps=(field.flags&0x4000)!=0;if(!wraps)measured.bounds[1]=std::max(measured.bounds[1],measured.bounds[0]+80+measured.leftMargin+measured.rightMargin);
        TextLayout layout;std::string error;bool valid=layoutText(measured,font->second,node->text,layout,error);need(valid,error);need(layout.width<1e8&&layout.height<1e8,"text field size");
        auto& box=field.bounds;if(!wraps){const int32_t width=int32_t(std::ceil(layout.width))+80+field.leftMargin+field.rightMargin;
            if(mode->second==1)box[0]=box[1]-width;else if(mode->second==2){box[0]=(box[0]+box[1]-width)/2;box[1]=box[0]+width;}else box[1]=box[0]+width;}
        if(!node->text.empty())box[3]=box[2]+int32_t(std::ceil(layout.height))+80;
        valid=scene->setBox(id,box,error);need(valid,error);
    }
    // _x is where the left edge is, which a fitted field moves here without its matrix. In pixels
    double fittedEdge(size_t id){
        const auto mode=autoSizes.find(id);if(mode==autoSizes.end()||!mode->second)return 0;const auto* node=scene->get(id);
        return double(textFields.at(id).bounds[0]-dictionary->texts.at(node->placement.character).bounds[0])*node->placement.matrix.a/20;
    }
    std::map<size_t,std::string> htmlSources;
    std::map<std::string,std::pair<Value,Value>> callbacks;
    std::map<std::string,MovieValue> initialVariables;
    Value importValue(const MovieValue& input,unsigned depth=0){
        need(depth<limits.callDepth,"host value nesting budget");switch(input.type){case MovieValue::Undefined:return {};case MovieValue::Null:{Value value;value.type=Value::Null;return value;}case MovieValue::Boolean:return Value::boolean(input.number!=0);case MovieValue::Number:return Value::num(input.number);case MovieValue::String:return string(input.text);default:break;}
        Value value=Value::obj(create());if(input.type==MovieValue::Array){object(value).array=true;object(value).prototype=arrayPrototype;need(input.elements.size()<=limits.properties,"host array budget");for(size_t i=0;i<input.elements.size();++i)defineValue(value,std::to_string(i),importValue(input.elements[i],depth+1));defineValue(value,"length",Value::num(double(input.elements.size())),Property::DontEnum);}
        else for(const auto& item:input.members)defineValue(value,item.first,importValue(item.second,depth+1));return value;
    }
    MovieValue exportValue(Value input,unsigned depth=0,std::set<size_t> seen={}){
        need(depth<limits.callDepth,"host value nesting budget");MovieValue value;value.type=MovieValue::Type(input.type);value.number=input.number;value.text=input.text;
        if(input.type!=Value::Object)return value;need(seen.insert(input.object).second,"cyclic host value");auto& obj=object(input);need(!obj.clip&&!callable(input),"native object cannot cross host boundary");
        if(obj.array){value.type=MovieValue::Array;size_t length=count(get(input,"length"),limits.properties);for(size_t i=0;i<length;++i){propertyStep();value.elements.push_back(exportValue(get(input,std::to_string(i)),depth+1,seen));}}
        else{value.type=MovieValue::Object;auto names=enumerate(input);for(const auto& name:names)value.members.emplace(name,exportValue(get(input,name),depth+1,seen));}return value;
    }
    void assignPath(const std::string& path,Value value){
        need(!path.empty(),"empty variable path");Value receiver=Value::obj(root);size_t start=0;if(path.rfind("_global.",0)==0){receiver=Value::obj(global);start=8;}else if(path.rfind("_root.",0)==0||path.rfind("_level0.",0)==0)start=path[1]=='r'?6:8;
        while(true){size_t end=path.find('.',start);std::string name=path.substr(start,end==std::string::npos?end:end-start);need(!name.empty(),"empty variable path member");if(end==std::string::npos){set(receiver,name,value);return;}Value next=get(receiver,name);if(next.type==Value::Undefined){next=Value::obj(create());set(receiver,name,next);}need(next.type==Value::Object,"variable path crosses non-object");receiver=next;start=end+1;}
    }
    MovieScene* scene=nullptr;Dictionary* dictionary=nullptr;
    size_t clipPrototype=0,videoPrototype=0,functionPrototype=0,stringPrototype=0;std::map<size_t,size_t> clipObjects;std::map<std::string,uint16_t> symbols;
    unsigned activeCalls=0,activeExecutions=0;
    std::set<size_t> initializedClips;
    std::deque<size_t> loadQueue;
    void drainLoads(){size_t work=0;drainingLoads=true;while(!loadQueue.empty()){need(++work<=limits.objects,"clip load event budget");size_t id=loadQueue.front();loadQueue.pop_front();if(scene->get(id)){Value receiver=clipValue(id),load=get(receiver,"onLoad");if(callable(load))call(load,receiver,{});}applyInitialBindings();}drainingLoads=false;}
    struct Timer{double due=0,period=0;bool repeat=true;Value self,function;std::string method;std::vector<Value> args;};
    std::map<unsigned,Timer> timers;unsigned nextTimer=1;
    // Each timer runs at most once per step, so a long frame cannot pile up calls.
    void runTimers(){
        std::vector<unsigned> due;for(const auto& item:timers)if(item.second.due<=milliseconds)due.push_back(item.first);
        std::sort(due.begin(),due.end(),[&](unsigned a,unsigned b){return timers.at(a).due!=timers.at(b).due?timers.at(a).due<timers.at(b).due:a<b;});
        for(unsigned id:due){auto found=timers.find(id);if(found==timers.end())continue; // cleared by an earlier one
            Timer timer=found->second;if(timer.repeat)found->second.due=std::max(timer.due+timer.period,milliseconds);else timers.erase(found);
            if(timer.self.type==Value::Object&&object(timer.self).clip&&!scene->get(object(timer.self).clip)){timers.erase(id);continue;}
            Value function=timer.method.empty()?timer.function:get(timer.self,timer.method);if(callable(function))call(function,timer.self.type==Value::Object?timer.self:Value::obj(root),timer.args);}
    }
    Value stream; // the NetStream that plays
    std::deque<std::pair<Value,Value>> failedLoads; // MovieClipLoader and target
    struct PictureLoad{Value loader,target;uint16_t character;};
    std::deque<PictureLoad> pictureLoads;std::map<std::string,uint16_t> pictures;
    size_t loadTarget(const Value& target){size_t id=target.type==Value::Object?object(target).clip:target.type==Value::String&&scene?scene->find(target.text):0;return id&&scene&&scene->get(id)&&scene->get(id)->sprite?id:0;}
    void finishPictureLoads(){for(size_t n=pictureLoads.size();n;--n){auto load=std::move(pictureLoads.front());pictureLoads.pop_front();const size_t id=loadTarget(load.target);if(!id){broadcast(load.loader,"onLoadError",{load.target,string("LoadNeverCompleted"),Value::num(0)});continue;}
        broadcast(load.loader,"onLoadStart",{load.target});if(!scene->get(id))continue;std::string error;bool valid=scene->showShape(*dictionary,id,load.character,error);need(valid,error);for(const char* event:{"onLoadComplete","onLoadInit"})broadcast(load.loader,event,{load.target});}}
    // Other movie files cannot be loaded yet. The loader says so through its error event.
    void reportFailedLoads(){for(size_t n=failedLoads.size();n;--n){auto load=std::move(failedLoads.front());failedLoads.pop_front();broadcast(load.first,"onLoadError",{load.second,string("URLNotFound"),Value::num(0)});}}
    size_t propertyWork=0;
    std::mt19937 random{5489};
    double milliseconds=0,frameClock=0,mouseX=0,mouseY=0;
    unsigned lastKey=0,lastAscii=0;
    std::set<unsigned> pressedKeys;
    size_t hoverClip=0,pressedClip=0,pointerRoot=0;
    bool mouseVisible=true;
    bool pointInClip(size_t id,double x,double y){Matrix world=worldMatrix(id);if(std::abs(world.a*world.d-world.b*world.c)<1e-12)return false;Matrix inv=inverse(world);double px=inv.a*x*20+inv.c*y*20+inv.x,py=inv.b*x*20+inv.d*y*20+inv.y;std::array<double,4> box;std::string error;bool valid=scene->bounds(*dictionary,id,box,error,false);need(valid,error);return px>=box[0]&&px<=box[1]&&py>=box[2]&&py<=box[3];}
    std::map<uint16_t,std::shared_ptr<const ShapeMesh>> hitMeshes;
    // Whether something visible is drawn there, for hitTest with the shape flag. Masks cut what is above them.
    // Lines do not count, and a text field is its box.
    bool pointInShapes(size_t id,double x,double y,unsigned depth=0){
        need(depth<=64,"shape hit-test nesting budget");const auto* node=scene->get(id);if(!node)return false;
        if(node->sprite){
            int64_t cutUntil=-1; /* depths start at 0 */const auto children=node->children;
            for(const auto& item:children){
                const auto* child=scene->get(item.second);if(!child||int64_t(item.first)<=cutUntil)continue;
                if(child->placement.clipDepth){if(!pointInShapes(item.second,x,y,depth+1))cutUntil=std::max(cutUntil,int64_t(child->placement.clipDepth));continue;}
                if(child->placement.visible&&pointInShapes(item.second,x,y,depth+1))return true;
            }
            return false;
        }
        auto shape=dictionary->shapes.find(node->placement.character);
        if((shape==dictionary->shapes.end()&&!node->textField)||!pointInClip(id,x,y))return false;
        if(node->textField)return true;
        auto& mesh=hitMeshes[shape->first];
        if(!mesh){auto made=std::make_shared<ShapeMesh>();std::string error;bool valid=tessellate(shape->second,*made,error);need(valid,error);mesh=made;}
        const Matrix inv=inverse(worldMatrix(id));const double px=inv.a*x*20+inv.c*y*20+inv.x,py=inv.b*x*20+inv.d*y*20+inv.y;
        auto side=[&](const Vertex& a,const Vertex& b){return (b.x-a.x)*(py-a.y)-(b.y-a.y)*(px-a.x);};
        for(const auto& fill:mesh->fills)for(const auto& tri:fill.triangles){const double a=side(tri[0],tri[1]),b=side(tri[1],tri[2]),c=side(tri[2],tri[0]);if((a>=0&&b>=0&&c>=0)||(a<=0&&b<=0&&c<=0))return true;}
        return false;
    }
    size_t pointerTarget(){
        std::function<size_t(size_t,unsigned)> find=[&](size_t id,unsigned depth)->size_t{need(depth<=64,"pointer hit-test nesting budget");const auto* node=scene->get(id);if(!node||!node->placement.visible)return 0;auto children=node->children;for(auto i=children.rbegin();i!=children.rend();++i){size_t hit=find(i->second,depth+1);if(hit)return hit;}if(!node->sprite)return 0;Value receiver=clipValue(id);Value enabled=get(receiver,"enabled");if(enabled.type!=Value::Undefined&&!truth(enabled))return 0;if(!callable(get(receiver,"onPress"))&&!callable(get(receiver,"onRelease"))&&!callable(get(receiver,"onRollOver")))return 0;return pointInClip(id,mouseX,mouseY)?id:0;};return find(pointerRoot&&scene->get(pointerRoot)?pointerRoot:scene->root(),0);
    }
    void clipEvent(size_t id,const std::string& name){if(!id||!scene->get(id))return;Value receiver=clipValue(id),method=get(receiver,name);if(callable(method))call(method,receiver,{});}
    void input(const MovieInput& input){
        if(input.kind==MovieInput::KeyDown||input.kind==MovieInput::KeyUp){need(input.code<=255&&input.ascii<=65535,"key input range");lastKey=input.code;lastAscii=input.ascii;bool down=input.kind==MovieInput::KeyDown;if(down)pressedKeys.insert(lastKey);else pressedKeys.erase(lastKey);broadcast(get(Value::obj(global),"Key"),down?"onKeyDown":"onKeyUp",{});drainLoads();return;}
        need(std::isfinite(input.x)&&std::isfinite(input.y),"nonfinite pointer input");mouseX=input.x;mouseY=input.y;Value mouse=get(Value::obj(global),"Mouse");size_t target=pointerTarget();
        if(input.kind==MovieInput::MouseMove){if(target!=hoverClip){size_t previous=hoverClip;hoverClip=target;clipEvent(previous,pressedClip?"onDragOut":"onRollOut");clipEvent(target,pressedClip?"onDragOver":"onRollOver");}broadcast(mouse,"onMouseMove",{});std::vector<size_t> ids;for(const auto& item:clipObjects)if(scene->get(item.first))ids.push_back(item.first);for(size_t id:ids){bool allowed=!pointerRoot;size_t ancestor=id;for(unsigned hops=0;!allowed&&ancestor&&hops<64;++hops){if(ancestor==pointerRoot){allowed=true;break;}const auto* node=scene->get(ancestor);ancestor=node?node->parent:0;}if(allowed)clipEvent(id,"onMouseMove");}}
        else if(input.kind==MovieInput::MouseDown){pressedClip=target;clipEvent(target,"onPress");broadcast(mouse,"onMouseDown",{});}
        else if(input.kind==MovieInput::MouseUp){size_t pressed=pressedClip;pressedClip=0;clipEvent(pressed,target==pressed?"onRelease":"onReleaseOutside");broadcast(mouse,"onMouseUp",{});}
        else if(input.kind==MovieInput::MouseWheel)broadcast(mouse,"onMouseWheel",{Value::num(input.wheel)});drainLoads();
    }
    void advance(double seconds){
        need(std::isfinite(seconds)&&seconds>=0&&seconds<=1,"movie time step outside 0..1 seconds");milliseconds+=seconds*1000;set(Value::obj(global),"internalTimer",Value::num(milliseconds));set(Value::obj(global),"internalTime",Value::num(milliseconds));reportFailedLoads();finishPictureLoads();runTimers();double rate=movie.frameRate?movie.frameRate/256.:30.;frameClock+=seconds*rate;unsigned steps=0;
        while(frameClock>=1){need(++steps<=120,"movie frame advance budget");frameClock-=1;std::vector<size_t> ids;std::function<void(size_t)> gather=[&](size_t id){const auto* node=scene->get(id);if(!node)return;if(node->sprite)ids.push_back(id);auto children=node->children;for(auto item:children)gather(item.second);};gather(scene->root());
            // Flash runs the newest clip first. Ids only grow, so they tell the age.
            auto newest=ids;std::sort(newest.begin(),newest.end(),std::greater<size_t>());
            for(size_t id:newest)if(scene->get(id)){Value receiver=clipValue(id),method=get(receiver,"onEnterFrame");if(callable(method))call(method,receiver,{});}
            for(size_t id:ids){const auto* node=scene->get(id);if(node&&node->playing&&node->totalFrames>1)navigate(id,node->currentFrame%node->totalFrames+1,true);}drainLoads();
        }
    }
    Matrix worldMatrix(size_t id){Matrix world;std::vector<Matrix> chain;while(id){need(chain.size()<limits.callDepth,"transform parent chain budget");const auto* node=scene->get(id);need(node,"dead display transform");chain.push_back(node->placement.matrix);id=node->parent;}for(auto i=chain.rbegin();i!=chain.rend();++i){auto c=*i,p=world;world={p.a*c.a+p.c*c.b,p.b*c.a+p.d*c.b,p.a*c.c+p.c*c.d,p.b*c.c+p.d*c.d,p.a*c.x+p.c*c.y+p.x,p.b*c.x+p.d*c.y+p.y};}return world;}
    Matrix inverse(Matrix m){double det=m.a*m.d-m.b*m.c;need(std::isfinite(det)&&std::abs(det)>1e-20,"singular display transform");return {m.d/det,-m.b/det,-m.c/det,m.a/det,(m.c*m.y-m.d*m.x)/det,(m.b*m.x-m.a*m.y)/det};}
    Value focus;
    Value native(Object::Native kind){Value value=Value::obj(create());object(value).native=kind;if(functionPrototype)object(value).prototype=functionPrototype;return value;}
    Value colorValue(const ColorTransform& color){Value value=Value::obj(create());object(value).kind=Object::ColorTransformValue;for(unsigned i=0;i<4;++i){std::string channel=i==0?"red":i==1?"green":i==2?"blue":"alpha";defineValue(value,channel+"Multiplier",Value::num(color.multiply[i]));defineValue(value,channel+"Offset",Value::num(color.add[i]));}return value;}
    ColorTransform colorFrom(Value value){ColorTransform color;for(unsigned i=0;i<4;++i){std::string channel=i==0?"red":i==1?"green":i==2?"blue":"alpha";color.multiply[i]=number(get(value,channel+"Multiplier"));color.add[i]=number(get(value,channel+"Offset"));}return color;}
    void broadcaster(Value receiver){
        Value listeners=Value::obj(create());object(listeners).array=true;object(listeners).prototype=arrayPrototype;defineValue(listeners,"length",Value::num(0),Property::DontEnum);
        defineValue(receiver,"_listeners",listeners,Property::DontEnum);
        for(auto pair:{std::pair<const char*,Object::Native>{"addListener",Object::AddListener},{"removeListener",Object::RemoveListener},{"broadcastMessage",Object::Broadcast}})defineValue(receiver,pair.first,native(pair.second),Property::DontEnum);
    }
    void broadcast(Value receiver,const std::string& event,const std::vector<Value>& args){
        Value listeners=get(receiver,"_listeners");size_t length=count(get(listeners,"length"),limits.properties);std::vector<Value> snapshot;
        for(size_t i=0;i<length;++i){propertyStep();snapshot.push_back(get(listeners,std::to_string(i)));}
        for(auto listener:snapshot){propertyStep();Value method=get(listener,event);if(callable(method))call(method,listener,args);}
    }
    void propertyStep(){need(propertyWork<limits.instructions,"AVM1 property work budget");++propertyWork;}
    Value clipValue(size_t id){
        need(scene&&scene->get(id),"dead MovieClip handle");auto found=clipObjects.find(id);if(found!=clipObjects.end())return Value::obj(found->second);
        const auto* node=scene->get(id);if(node->textField){TextField field=dictionary->texts.at(node->placement.character);std::string plain=node->text,error;if(field.flags&2){HtmlText html;bool valid=parseHtml(field,node->text,html,error);need(valid,error);field=html.field;plain=std::move(html.plain);textRuns[id]=std::move(html.runs);htmlSources[id]=node->text;}if(host&&!plain.empty()&&plain[0]=='$'){MovieValue result;bool valid=host("getGloballyLocalizedString",{MovieValue(plain)},result,error);need(valid,error);if(result.type==MovieValue::String){plain=result.text;textRuns.erase(id);}}bool valid=scene->setText(id,plain,error);need(valid,error);if(field.flags&0x40)autoSizes[id]=field.align;textFields[id]=std::move(field);fitText(id);}
        size_t objectId=create();auto& value=object(Value::obj(objectId));value.clip=id;if(scene->get(id)->sprite)value.prototype=clipPrototype;else if(dictionary->videos.count(scene->get(id)->placement.character))value.prototype=videoPrototype;clipObjects.emplace(id,objectId);return Value::obj(objectId);
    }
    std::string textWithKeys(std::string value){ // #V:9 stands for a key and #A:Jump for that of an action
        if(!host||(value.rfind("#V:",0)!=0&&value.rfind("#A:",0)!=0))return value;
        MovieValue result;std::string error;const bool valid=host("textWithKeys",{MovieValue(value)},result,error);need(valid,error);return result.type==MovieValue::String?result.text:value;
    }
    void setParameters(size_t id,const Value& receiver){const auto* node=scene->get(id);if(!node||!node->placement.construct[1])return;const auto code=node->placement.construct;need(code[0]<=movie.bytes.size()&&code[1]<=movie.bytes.size()-code[0],"clip action bounds");Frame frame;frame.locals=receiver.object;frame.thisObject=receiver.object;execute({code[0],code[0]+code[1]},frame);}
    void initializeClip(size_t id){
        if(!scene||!scene->get(id)||!initializedClips.insert(id).second)return;
        Value receiver=clipValue(id);uint16_t character=scene->get(id)->placement.character;bool parameters=false;
        for(const auto& symbol:symbols)if(symbol.second==character){auto found=classConstructors.find(symbol.first);if(found!=classConstructors.end()){Value constructor=found->second;Value prototype=get(constructor,"prototype");need(prototype.type==Value::Object,"registered clip class prototype");object(receiver).prototype=prototype.object;setParameters(id,receiver);parameters=true;call(constructor,receiver,{});break;}}
        if(!parameters)setParameters(id,receiver);
        constructedClips.insert(id);applyInitialBindings();
        const auto* node=scene->get(id);if(!node)return;std::vector<size_t> children;for(auto item:node->children)children.push_back(item.second);
        for(size_t child:children)initializeClip(child);
        node=scene->get(id);if(!node)return;const Timeline* timeline=nullptr;if(id==scene->root())timeline=&dictionary->root;else{auto found=dictionary->sprites.find(character);if(found!=dictionary->sprites.end())timeline=&found->second;}
        if(timeline){Frame frame;frame.locals=receiver.object;frame.thisObject=receiver.object;for(const auto& tag:timeline->tags){if(tag.code==1||tag.code==0)break;if(tag.code==12){execute({tag.offset,tag.offset+tag.size},frame);if(id==scene->root())++report.rootBlocks;}}}
        loadQueue.push_back(id);
    }
    const Timeline* clipTimeline(size_t id){const auto* node=scene?scene->get(id):nullptr;need(node,"dead MovieClip handle");if(id==scene->root())return &dictionary->root;auto found=dictionary->sprites.find(node->placement.character);return found==dictionary->sprites.end()?nullptr:&found->second;}
    // 0 for a label the clip does not have. Flash then stays where it is.
    unsigned frameNumber(size_t id,Value value){
        if(value.type!=Value::String){const double n=number(value);return n>=1?unsigned(std::min(n,65535.)):0;}const Timeline* timeline=clipTimeline(id);unsigned frame=1,other=0;
        auto same=[](const std::string& a,const std::string& b){return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](char x,char y){auto lower=[](char c){return c>='A'&&c<='Z'?char(c+32):c;};return lower(x)==lower(y);});};
        if(timeline)for(const auto& tag:timeline->tags){if(tag.code==1)++frame;else if(tag.code==43){Reader r{movie,tag.offset,tag.offset+tag.size};auto label=r.text();if(label==value.text)return frame;if(!other&&same(label,value.text))other=frame;}}
        if(other)return other; // labels ignore case
        double numeric=number(value);if(std::isfinite(numeric)&&numeric>=1&&numeric<=65535&&std::floor(numeric)==numeric)return unsigned(numeric);
        auto& labels=report.missingLabels;if(labels.size()<256&&std::find(labels.begin(),labels.end(),value.text)==labels.end())labels.push_back(value.text);return 0;
    }
    void navigate(size_t id,unsigned frame,bool play){
        const auto* node=scene->get(id);need(node,"dead MovieClip handle");if(node->currentFrame==frame){std::string error;bool valid=scene->setPlaying(id,play,error);need(valid,error);return;}
        std::string error;bool valid=scene->gotoFrame(movie,*dictionary,id,frame,play,error);need(valid,error);
        std::vector<size_t> children;for(auto item:scene->get(id)->children)children.push_back(item.second);for(size_t child:children)initializeClip(child);
        const Timeline* timeline=clipTimeline(id);if(!timeline)return;Frame context;Value receiver=clipValue(id);context.locals=receiver.object;context.thisObject=receiver.object;unsigned current=1;
        for(const auto& tag:timeline->tags){if(tag.code==1){if(current++==frame)break;}else if(tag.code==12&&current==frame)execute({tag.offset,tag.offset+tag.size},context);}
    }
    size_t create(){if(!freeObjects.empty()){size_t id=freeObjects.back();freeObjects.pop_back();arena[id-1]=std::make_unique<Object>();arena[id-1]->prototype=objectPrototype;return id;}need(arena.size()<limits.objects,"startup object budget");arena.push_back(std::make_unique<Object>());arena.back()->prototype=objectPrototype;return arena.size();}
    Object& object(Value value){need(value.type==Value::Object&&value.object&&value.object<=arena.size()&&arena[value.object-1],"object operation on non-object");return *arena[value.object-1];}
    std::string text(Value v){
        switch(v.type){case Value::Undefined:return "undefined";case Value::Null:return "null";case Value::String:return v.text;case Value::Boolean:return v.number?"true":"false";case Value::Number:if(std::isnan(v.number))return "NaN";if(std::isinf(v.number))return v.number<0?"-Infinity":"Infinity";if(v.number==0)return "0";{char buffer[128];auto result=std::to_chars(buffer,buffer+sizeof(buffer),v.number);need(result.ec==std::errc(),"numeric string conversion");return std::string(buffer,result.ptr);}default:return text(primitive(v,true));}
    }
    double number(Value v){if(v.type==Value::Number||v.type==Value::Boolean)return v.number;if(v.type==Value::Null)return 0;if(v.type==Value::Undefined)return std::nan("");
        if(v.type==Value::Object)return number(primitive(v,false));need(v.type==Value::String,"numeric conversion type");return numericString(v.text);}
    bool equal(Value a,Value b,bool strict){
        if(a.type==b.type){switch(a.type){case Value::String:return a.text==b.text;case Value::Object:return a.object==b.object;case Value::Number:case Value::Boolean:return a.number==b.number;default:return true;}}
        if(strict)return false;
        if((a.type==Value::Undefined&&b.type==Value::Null)||(a.type==Value::Null&&b.type==Value::Undefined))return true;
        if(a.type==Value::Boolean)a=Value::num(a.number);if(b.type==Value::Boolean)b=Value::num(b.number);
        if((a.type==Value::Number&&b.type==Value::String)||(a.type==Value::String&&b.type==Value::Number)||
           (a.type==Value::Number&&b.type==Value::Number))return number(a)==number(b);
        if(a.type==Value::Object&&(b.type==Value::String||b.type==Value::Number))return equal(equalityPrimitive(a),b,false);
        if(b.type==Value::Object&&(a.type==Value::String||a.type==Value::Number))return equal(a,equalityPrimitive(b),false);
        return false;
    }
    Value equalityPrimitive(Value receiver){
        return primitive(receiver,false);
    }
    Value primitive(Value receiver,bool stringHint){
        // Resolve each hook immediately before calling it: getters/valueOf can
        // mutate the subsequent toString descriptor. Calls retain the receiver.
        for(const auto* name:{stringHint?"toString":"valueOf",stringHint?"valueOf":"toString"}){propertyStep();Value method=get(receiver,name);if(!callable(method))continue;Value result=call(method,receiver,{});if(result.type!=Value::Object)return result;}
        throw Halt("equality object-to-primitive conversion requires supported valueOf/toString");
    }
    bool instanceOf(Value value,Value constructor){
        if(value.type!=Value::Object||!callable(constructor))return false;Value prototype=get(constructor,"prototype");if(prototype.type!=Value::Object)return false;
        size_t current=object(value).prototype;std::set<size_t> seen;std::vector<size_t> work;if(current)work.push_back(current);
        while(!work.empty()){propertyStep();size_t id=work.back();work.pop_back();if(id==prototype.object)return true;if(!seen.insert(id).second)continue;const auto& obj=object(Value::obj(id));if(obj.prototype)work.push_back(obj.prototype);for(size_t interfaceId:obj.interfaces){Value p=get(Value::obj(interfaceId),"prototype");if(p.type==Value::Object)work.push_back(p.object);}}
        return false;
    }
    bool truth(Value v){if(v.type==Value::Object&&object(v).boxed)v=*object(v).boxed;switch(v.type){case Value::Undefined:case Value::Null:return false;case Value::Number:case Value::Boolean:return v.number!=0&&!std::isnan(v.number);case Value::String:return !v.text.empty();default:return true;}}
    uint32_t unsignedNumber(Value value){double n=number(value);if(!std::isfinite(n)||n==0)return 0;double reduced=std::fmod(std::trunc(n),4294967296.);if(reduced<0)reduced+=4294967296.;return uint32_t(reduced);}
    Value signedNumber(uint32_t value){return Value::num(value<=0x7fffffffu?double(value):double(value)-4294967296.);}
    void charge(const std::string& s){need(s.size()<=limits.stringBytes-strings,"startup string budget");strings+=s.size();}
    Value string(std::string s){charge(s);return Value::str(std::move(s));}
    const Property* findProperty(Value receiver,const std::string& name){
        const auto* current=&object(receiver);unsigned hops=0;
        while(true){auto found=current->props.find(name);if(found!=current->props.end())return &found->second;
            if(!current->prototype)return nullptr;need(++hops<=limits.callDepth,"prototype chain budget");current=&object(Value::obj(current->prototype));}
    }
    uint64_t propertyOrder=0;
    bool defineProperty(Value receiver,const std::string& name,Property property){
        auto& props=object(receiver).props;auto existing=props.find(name);
        if(existing!=props.end()){if(existing->second.flags&Property::ReadOnly)return false;property.flags=existing->second.flags;property.order=existing->second.order;}
        else{property.order=++propertyOrder;need(properties<limits.properties,"startup property budget");charge(name);++properties;}
        if(property.value.type==Value::String)charge(property.value.text);props[name]=std::move(property);return true;
    }
    void defineValue(Value receiver,const std::string& name,Value value,uint8_t flags=0){if(name.size()>1&&name[0]=='I'&&value.type==Value::Object&&object(value).function)interfaceNames[value.object]=name;Property property;property.value=std::move(value);property.flags=flags;defineProperty(receiver,name,std::move(property));}
    bool callable(Value value){return value.type==Value::Object&&(object(value).function||object(value).native!=Object::None);}
    bool nativeDisplayProperty(Value receiver,const std::string& name){
        auto& obj=object(receiver);if(!obj.clip)return false;const auto* node=scene->get(obj.clip);need(node,"dead display instance");
        return name=="_parent"||name=="_root"||name=="_name"||name=="_x"||name=="_y"||name=="_alpha"||name=="_visible"||name=="_currentframe"||name=="_totalframes"||name=="_xscale"||name=="_yscale"||name=="_rotation"||
            (node->textField&&(name=="text"||name=="htmlText"||name=="textWidth"||name=="textHeight"));
    }
    Value get(Value v,const std::string& name){
        if(v.type==Value::String){if(name=="length")return Value::num(double(utf16(v.text).size()));return stringPrototype?get(Value::obj(stringPrototype),name):Value{};}
        if(v.type==Value::Number||v.type==Value::Boolean){if(name=="toString")return native(Object::PrimitiveToString);if(name=="valueOf")return native(Object::ObjectValueOf);return {};}
        if(v.type==Value::Undefined||v.type==Value::Null)return {};
        auto* current=&object(v);
        if(current->kind==Object::ColorTransformValue&&name=="rgb"){uint32_t color=0;for(auto channel:{"redOffset","greenOffset","blueOffset"}){double n=number(get(v,channel));need(std::isfinite(n),"nonfinite RGB channel");color=(color<<8)|(uint32_t(int64_t(n))&255);}return Value::num(color);}
        if(current->kind==Object::TransformValue){const auto* node=scene->get(current->transformClip);need(node,"dead transform clip");if(name=="colorTransform")return colorValue(node->placement.color);if(name=="matrix"){Value matrix=Value::obj(create());object(matrix).kind=Object::MatrixValue;const auto& m=node->placement.matrix;unsigned index=0;for(const auto* key:{"a","b","c","d","tx","ty"}){double values[]{m.a,m.b,m.c,m.d,m.x/20,m.y/20};defineValue(matrix,key,Value::num(values[index++]));}return matrix;}}
        if(current->clip){const auto* node=scene->get(current->clip);need(node,"dead MovieClip handle");
            if(name=="_parent")return node->parent?clipValue(node->parent):Value{};
            if(name=="_root")return Value::obj(root);if(name=="_name")return string(node->placement.name);
            if(name=="_x")return Value::num(node->placement.matrix.x/20+fittedEdge(current->clip));if(name=="_y")return Value::num(node->placement.matrix.y/20);
            if(name=="_visible")return Value::boolean(node->placement.visible);if(name=="_alpha")return Value::num(node->placement.color.multiply[3]*100);
            if(name=="_currentframe")return Value::num(node->currentFrame);if(name=="_totalframes")return Value::num(node->totalFrames);
            if(name=="_xmouse"||name=="_ymouse"){Matrix m=inverse(worldMatrix(node->id));return Value::num((name=="_xmouse"?m.a*mouseX*20+m.c*mouseY*20+m.x:m.b*mouseX*20+m.d*mouseY*20+m.y)/20);}
            if(name=="_width"||name=="_height"){std::array<double,4> box;std::string error;bool valid=scene->bounds(*dictionary,node->id,box,error);need(valid,error);return Value::num((name=="_width"?box[1]-box[0]:box[3]-box[2])/20);}
            const auto& m=node->placement.matrix;if(name=="_xscale")return Value::num(std::hypot(m.a,m.b)*100);if(name=="_yscale")return Value::num(std::hypot(m.c,m.d)*100);if(name=="_rotation")return Value::num(std::atan2(m.b,m.a)*180/3.141592653589793);
            if(node->textField&&name=="text")return string(node->text);
            if(node->textField&&name=="getTextFormat")return native(Object::GetTextFormat);
            if(node->textField&&(name=="textWidth"||name=="textHeight")){TextField field=textFields.at(node->id);auto font=fonts.find(field.font);need(font!=fonts.end(),"TextField measurement font not bound");TextLayout layout;std::string error;bool valid=layoutText(field,font->second,node->text,layout,error);need(valid,error);return Value::num((name=="textWidth"?layout.width:layout.textHeight)/20);}
            if(node->textField&&name=="htmlText"){auto html=htmlSources.find(node->id);return string(html==htmlSources.end()?node->text:html->second);}
        }
        const auto* property=findProperty(v,name);if(!property){if(current->clip){size_t child=scene->child(current->clip,name);if(child)return clipValue(child);}return {};}
        if(!property->accessor)return property->value;
        // Copy before invoking script: it may replace this very descriptor.
        Value getter=property->getter;return call(getter,current->superThis?Value::obj(current->superThis):v,{});
    }
    void set(Value v,const std::string& name,Value value){if(v.type!=Value::Object){++report.ignoredPrimitiveWrites;return;}auto& obj=object(v);
        if(obj.kind==Object::ColorTransformValue&&name=="rgb"){double n=number(value);need(std::isfinite(n)&&n>=0&&n<=0xffffff,"RGB color range");uint32_t color=uint32_t(n);for(unsigned i=0;i<3;++i){std::string channel=i==0?"red":i==1?"green":"blue";set(v,channel+"Multiplier",Value::num(0));set(v,channel+"Offset",Value::num((color>>(16-i*8))&255));}return;}
        if(obj.kind==Object::TransformValue&&(name=="matrix"||name=="colorTransform")){std::string error;bool valid;if(name=="matrix"){Matrix m;unsigned i=0;double numbers[6];for(auto key:{"a","b","c","d","tx","ty"})numbers[i++]=number(get(value,key));m={numbers[0],numbers[1],numbers[2],numbers[3],numbers[4]*20,numbers[5]*20};valid=scene->setMatrix(obj.transformClip,m,error);}else valid=scene->setColor(obj.transformClip,colorFrom(value),error);need(valid,error);return;}
        if(obj.clip){std::string error;bool handled=false,valid=true;
            need(scene&&scene->get(obj.clip),"dead display instance");
            // Flash keeps the old value if the new one is not a number.
            if((name=="_x"||name=="_y"||name=="_alpha"||name=="_xscale"||name=="_yscale"||name=="_rotation"||name=="_width"||name=="_height")&&!std::isfinite(number(value)))return;
            if(name=="_x"||name=="_y"||name=="_alpha"||name=="_visible"){handled=true;valid=scene->setNumber(obj.clip,name,name=="_visible"?double(truth(value)):number(value)-(name=="_x"?fittedEdge(obj.clip):0),error);}
            else if(name=="_name"){handled=true;valid=scene->setName(obj.clip,text(value),error);}
            else if(scene->get(obj.clip)->textField&&name=="text"){handled=true;valid=scene->setText(obj.clip,textWithKeys(text(value)),error);htmlSources.erase(obj.clip);textRuns.erase(obj.clip);textFields.at(obj.clip).flags&=~2;if(valid)fitText(obj.clip);}
            else if(scene->get(obj.clip)->textField&&name=="htmlText"){std::string html=textWithKeys(text(value));HtmlText decoded;valid=parseHtml(textFields.at(obj.clip),html,decoded,error);if(valid)valid=scene->setText(obj.clip,decoded.plain,error);if(valid){htmlSources[obj.clip]=std::move(html);textFields[obj.clip]=std::move(decoded.field);textRuns[obj.clip]=std::move(decoded.runs);fitText(obj.clip);}handled=true;}
            else if(scene->get(obj.clip)->textField&&(name=="_width"||name=="_height")){
                // TextField dimensions resize its layout box; sprite dimensions scale the matrix.
                handled=true;
                auto& field=textFields.at(obj.clip);const auto& matrix=scene->get(obj.clip)->placement.matrix;
                const bool horizontal=name=="_width";const double axis=horizontal?std::hypot(matrix.a,matrix.b):std::hypot(matrix.c,matrix.d);
                const double twips=axis?number(value)*20/axis:0;
                if(twips>=0&&twips<=10000000){auto box=field.bounds;const int edge=horizontal?1:3;
                    const int64_t end=int64_t(box[edge-1])+std::llround(twips);
                    if(end<=INT32_MAX){box[edge]=int32_t(end);valid=scene->setBox(obj.clip,box,error);if(valid)field.bounds=box;}
                }
            }
            else if(name=="_currentframe"||name=="_totalframes"||name=="_parent"||name=="_root")return;
            else if(name=="_xscale"||name=="_yscale"||name=="_rotation"||name=="_width"||name=="_height"){
                double n=number(value);need(std::isfinite(n),"nonfinite transform property");Matrix m=scene->get(obj.clip)->placement.matrix;double x=std::hypot(m.a,m.b),y=std::hypot(m.c,m.d);
                if(name=="_rotation"){double delta=n*3.141592653589793/180-std::atan2(m.b,m.a),c=std::cos(delta),s=std::sin(delta);double a=m.a*c-m.b*s,b=m.a*s+m.b*c,cc=m.c*c-m.d*s,d=m.c*s+m.d*c;m.a=a;m.b=b;m.c=cc;m.d=d;}
                else{bool horizontal=name=="_xscale"||name=="_width";double scale=n/100;if(name=="_width"||name=="_height"){double previous=number(get(v,name));scale=previous?n/previous:0;}else scale=(horizontal?x:y)?scale/(horizontal?x:y):0;if(horizontal){m.a*=scale;m.b*=scale;if(!x)m.a=n/100;}else{m.c*=scale;m.d*=scale;if(!y)m.d=n/100;}}
                handled=true;valid=scene->setMatrix(obj.clip,m,error);
            }
            else if(scene->get(obj.clip)->textField&&name=="autoSize"){
                const std::string mode=value.type==Value::Boolean?(truth(value)?"left":"none"):text(value);
                if(mode=="none")autoSizes.erase(obj.clip);else if(mode=="left"||mode=="right"||mode=="center"){autoSizes[obj.clip]=mode=="right"?1:mode=="center"?2:0;fitText(obj.clip);}
            }
            if(handled){need(valid,error+" ("+name+" on "+scene->get(obj.clip)->placement.name+")");return;}}
        const auto* property=findProperty(v,name);if(property&&(property->flags&Property::ReadOnly))return;
        if(property&&property->accessor){Value setter=property->setter;if(setter.type!=Value::Null)call(setter,v,{value});return;}
        if(obj.array){size_t index=0;auto parsed=std::from_chars(name.data(),name.data()+name.size(),index);bool numeric=parsed.ec==std::errc()&&parsed.ptr==name.data()+name.size()&&std::to_string(index)==name;
            if(name=="length"){size_t length=count(value,limits.properties);std::vector<std::string> remove;for(const auto& item:obj.props){propertyStep();size_t i=0;auto result=std::from_chars(item.first.data(),item.first.data()+item.first.size(),i);if(result.ec==std::errc()&&result.ptr==item.first.data()+item.first.size()&&std::to_string(i)==item.first&&i>=length)remove.push_back(item.first);}for(const auto& key:remove)eraseProperty(v,key);value=Value::num(double(length));}
            else if(numeric){need(index<limits.properties,"array index budget");size_t length=count(get(v,"length"),limits.properties);if(index>=length)defineValue(v,"length",Value::num(double(index+1)),Property::DontEnum);}
        }
        defineValue(v,name,std::move(value));}
    bool eraseProperty(Value receiver,const std::string& name){
        auto& obj=object(receiver);auto found=obj.props.find(name);
        if(found!=obj.props.end()){if(found->second.flags&Property::DontDelete)return false;obj.props.erase(found);return true;}
        if(nativeDisplayProperty(receiver,name))return false;
        if(obj.clip&&scene->child(obj.clip,name))throw Halt("display child deletion not implemented: "+name);
        return true;
    }
    std::vector<std::string> enumerate(Value receiver){
        std::vector<std::string> names;std::set<std::string> seen;auto* current=&object(receiver);unsigned hops=0;
        auto add=[&](const std::string& name,bool visible){propertyStep();if(seen.insert(name).second){charge(name);if(visible){need(names.size()<limits.stack,"AVM1 enumeration budget");names.push_back(name);}}};
        // Oldest first. The loop pops the names from the stack, so it gets the
        // newest property first, as in Flash. Lists of the game rely on that.
        while(true){std::vector<std::pair<uint64_t,const std::string*>> own;own.reserve(current->props.size());for(const auto& item:current->props)own.emplace_back(item.second.order,&item.first);std::sort(own.begin(),own.end());
            for(const auto& item:own)add(*item.second,!(current->props.at(*item.second).flags&Property::DontEnum));
            if(current->clip){const auto* node=scene->get(current->clip);need(node,"dead display instance");for(auto item:node->children){const auto* child=scene->get(item.second);need(child,"dead child instance");if(!child->placement.name.empty())add(child->placement.name,true);}}
            if(!current->prototype)break;need(++hops<=limits.callDepth,"prototype chain budget");current=&object(Value::obj(current->prototype));
        }return names;
    }
    void setPropFlags(const std::vector<Value>& args){
        need(args.size()==3||args.size()==4,"ASSetPropFlags arguments");Value receiver=args[0];object(receiver);
        auto mask=[&](Value v){double n=number(v);if(v.type==Value::Undefined)n=0;need(std::isfinite(n)&&n>=0&&n<=7&&std::floor(n)==n,"unsupported ASSetPropFlags mask (only bits 1/2/4 supported)");return uint8_t(n);};
        uint8_t setFlags=mask(args[2]),clearFlags=args.size()==4?mask(args[3]):0;
        std::vector<std::string> names;auto select=[&](std::string name){propertyStep();charge(name);need(names.size()<limits.properties,"ASSetPropFlags selection budget");names.push_back(std::move(name));};
        if(args[1].type==Value::String){size_t start=0;while(true){size_t end=args[1].text.find(',',start);select(args[1].text.substr(start,end==std::string::npos?end:end-start));if(end==std::string::npos)break;start=end+1;}}
        else if(args[1].type==Value::Object){need(object(args[1]).array,"ASSetPropFlags selector must be an array, string or null");size_t length=count(get(args[1],"length"),limits.properties);for(size_t i=0;i<length;++i){auto name=get(args[1],std::to_string(i));need(name.type==Value::String,"ASSetPropFlags array element must be a string");select(name.text);}}
        else need(args[1].type==Value::Null,"ASSetPropFlags selector must be an array, string or null");
        auto update=[&](Property& property){propertyStep();property.flags=uint8_t((property.flags&~clearFlags)|setFlags);};
        if(args[1].type==Value::Null){for(auto& item:object(receiver).props)update(item.second);}
        else for(const auto& name:names){auto& props=object(receiver).props;auto found=props.find(name);if(found!=props.end())update(found->second);else need(!nativeDisplayProperty(receiver,name),"native display property flags not implemented: "+name);}
    }
    struct Thrown{Value value;};
    struct Frame{size_t locals=0,thisObject=0;bool returned=false;unsigned tryDepth=0;std::optional<size_t> jump; // a branch that leaves a try block
    std::vector<Value> stack;std::vector<Value> registers=std::vector<Value>(256);std::vector<size_t> scopes;std::shared_ptr<std::vector<std::string>> pool=std::make_shared<std::vector<std::string>>();};
    void applyInitialBindings(){
        Frame frame;frame.locals=root;frame.thisObject=root;std::vector<PendingClipReference> remainingClips;std::vector<PendingHostServices> remainingServices;
        for(const auto& binding:pendingClipReferences){Value receiver=variable(frame,binding.receiverPath),clip=variable(frame,binding.clipPath);if(receiver.type!=Value::Object||clip.type!=Value::Object||!object(receiver).clip||!constructedClips.count(object(receiver).clip)||!object(clip).clip){remainingClips.push_back(binding);continue;}set(receiver,binding.property,clip);}
        for(const auto& binding:pendingHostServices){Value receiver=variable(frame,binding.receiverPath);if(receiver.type!=Value::Object||!object(receiver).clip||(!constructedClips.count(object(receiver).clip)&&!drainingLoads)){remainingServices.push_back(binding);continue;}Value controller=Value::obj(create());for(const auto& item:binding.services){need(!item.first.empty()&&!item.second.empty(),"empty host service binding");Value method=native(Object::HostService);object(method).nativeName=item.second;set(controller,item.first,method);}set(receiver,binding.property,controller);}
        pendingClipReferences=std::move(remainingClips);pendingHostServices=std::move(remainingServices);
    }
    Value variable(Frame& f,const std::string& name){
        size_t dot=name.find('.');if(dot!=std::string::npos){Value value=variable(f,name.substr(0,dot));size_t start=dot+1;while(true){size_t end=name.find('.',start);value=get(value,name.substr(start,end==std::string::npos?end:end-start));if(end==std::string::npos)return value;start=end+1;}}
        if(name=="_global")return Value::obj(global);if(name=="_root"||name=="_level0")return Value::obj(root);if(name=="this")return Value::obj(f.thisObject);
        auto& locals=arena[f.locals-1]->props;auto at=locals.find(name);if(at!=locals.end())return get(Value::obj(f.locals),name);
        for(size_t scope:f.scopes){Value receiver=Value::obj(scope);if(findProperty(receiver,name))return get(receiver,name);if(object(receiver).clip){Value child=get(receiver,name);if(child.type!=Value::Undefined)return child;}}
        if(f.locals!=root&&object(Value::obj(f.locals)).clip){Value child=get(Value::obj(f.locals),name);if(child.type!=Value::Undefined)return child;}
        if(f.locals==root&&findProperty(Value::obj(root),name))return get(Value::obj(root),name);
        if(f.locals==root&&scene){Value value=get(Value::obj(root),name);if(value.type!=Value::Undefined)return value;}return get(Value::obj(global),name);
    }
    void assignVariable(Frame& frame,const std::string& name,Value value){
        size_t dot=name.find_last_of('.');if(dot!=std::string::npos){set(variable(frame,name.substr(0,dot)),name.substr(dot+1),value);return;}
        Value local=Value::obj(frame.locals);if(findProperty(local,name)){set(local,name,value);return;}for(size_t scope:frame.scopes){Value receiver=Value::obj(scope);if(findProperty(receiver,name)){set(receiver,name,value);return;}}
        for(size_t scope:frame.scopes)if(object(Value::obj(scope)).clip){set(Value::obj(scope),name,value);return;}set(frame.locals==root||object(local).clip?local:Value::obj(global),name,value);
    }
    void push(Frame& f,Value v){need(f.stack.size()<limits.stack,"AVM1 operand stack budget");if(v.type==Value::String)charge(v.text);f.stack.push_back(std::move(v));}
    Value pop(Frame& f){need(!f.stack.empty(),"AVM1 operand stack underflow");Value v=std::move(f.stack.back());f.stack.pop_back();return v;}
    size_t count(Value v,size_t maximum){double n=number(v);need(std::isfinite(n)&&n>=0&&std::floor(n)==n&&n<=maximum,"invalid AVM1 count");return size_t(n);}
    // Functions run many times a frame, so their instructions are kept.
    std::map<std::pair<size_t,size_t>,std::shared_ptr<const Instructions>> decoded;
    std::shared_ptr<const Instructions> decode(Code code){
        auto known=decoded.find({code.start,code.end});if(known!=decoded.end())return known->second;
        need(code.start<=code.end&&code.end<=movie.bytes.size(),"AVM1 code range");Reader r{movie,code.start,code.end};auto instructions=std::make_shared<Instructions>();auto& result=*instructions;
        while(r.pos<r.end){size_t at=r.pos;Instruction i;i.at=at;i.op=r.byte();i.size=i.op>=128?r.word():0;i.operand=r.pos;need(i.size<=r.end-r.pos,"AVM1 record length");r.pos+=i.size;
            if(i.op==0x9b||i.op==0x8e||i.op==0x94){need(i.size>=2,"AVM1 block header");Reader tail{movie,r.pos-2,r.pos};size_t n=tail.word();need(n<=r.end-r.pos,"AVM1 function/with length");i.body={r.pos,r.pos+n};r.pos+=n;}
            else if(i.op==0x8f){need(i.size>=7,"AVM1 try header");Reader sizes{movie,i.operand+1,i.operand+i.size};size_t n=0;for(auto* part:{&i.body,&i.caught,&i.finally}){size_t length=sizes.word();part->start=r.pos+n;n+=length;part->end=r.pos+n;}need(n<=r.end-r.pos,"AVM1 try lengths");r.pos+=n;}
            i.next=r.pos;need(result.size()<limits.instructions,"AVM1 decode budget");result.push_back(i);
        }
        if(decodedRecords+result.size()>limits.instructions){decoded.clear();decodedRecords=0;}
        decodedRecords+=result.size();decoded.emplace(std::make_pair(code.start,code.end),instructions);return instructions;
    }
    Value call(Value functionValue,Value self,const std::vector<Value>& args){
        auto& fn=object(functionValue);need(activeCalls<limits.callDepth,"AVM1 call depth budget");
        ++activeCalls;struct CallGuard{unsigned& calls;~CallGuard(){--calls;}} guard{activeCalls};
        // Native dispatch has many independent local values. Keep its larger
        // compiler/ASan stack frame out of ordinary recursive script calls.
        if(fn.native!=Object::None)return callNative(functionValue,self,args);
        if(self.type==Value::Object&&object(self).superThis)self=Value::obj(object(self).superThis);
        need(bool(fn.function),"call of unsupported/non-function object");const auto& function=*fn.function;
        Frame frame;frame.locals=create();need(self.type==Value::Object,"function this binding not implemented");frame.thisObject=self.object;frame.pool=function.pool;frame.scopes=function.scopes;
        unsigned preload=1;
        if(function.flags&1)frame.registers[preload++]=self;
        Value arguments=Value::obj(create());object(arguments).array=true;object(arguments).prototype=arrayPrototype;for(size_t i=0;i<args.size();++i)defineValue(arguments,std::to_string(i),args[i]);defineValue(arguments,"length",Value::num(double(args.size())));
        if(function.flags&4)frame.registers[preload++]=arguments;
        if((function.flags&0x10)||!(function.flags&0x20)){
            size_t owner=object(self).prototype;unsigned hops=0;while(owner){need(++hops<=limits.callDepth,"super owner chain budget");bool found=false;for(const auto& item:object(Value::obj(owner)).props)if(item.first!="__constructor__"&&!item.second.accessor&&item.second.value.type==Value::Object&&item.second.value.object==functionValue.object){found=true;break;}if(found)break;owner=object(Value::obj(owner)).prototype;}
            size_t base=owner?object(Value::obj(owner)).prototype:0;Value super=native(Object::SuperConstructor);auto& proxy=object(super);proxy.superThis=self.object;proxy.prototype=base;
            Value ctor=base?get(Value::obj(base),"constructor"):Value{};if(ctor.type==Value::Object)proxy.superConstructor=ctor.object;
            if(function.flags&0x10)frame.registers[preload++]=super;if(!(function.flags&0x20))defineValue(Value::obj(frame.locals),"super",super);
        }
        if(function.flags&0x40)frame.registers[preload++]=Value::obj(root);
        if(function.flags&0x80)frame.registers[preload++]=get(self,"_parent");
        if(function.flags&0x100)frame.registers[preload++]=Value::obj(global);
        if(!(function.flags&8))defineValue(Value::obj(frame.locals),"arguments",arguments);
        for(size_t i=0;i<function.params.size();++i){Value v=i<args.size()?args[i]:Value{};if(function.registers[i])frame.registers[function.registers[i]]=v;else defineValue(Value::obj(frame.locals),function.params[i],v);}
        return execute(function.code,frame);
    }
    Value callNative(Value functionValue,Value self,const std::vector<Value>& args){
        auto& fn=object(functionValue);
        if(fn.native==Object::SuperConstructor){need(fn.superConstructor,"super constructor missing");return call(Value::obj(fn.superConstructor),Value::obj(fn.superThis),args);}
        if(self.type==Value::Object&&object(self).superThis)self=Value::obj(object(self).superThis);
        if(fn.native==Object::AddProperty){
            if(args.size()!=3||args[0].type!=Value::String||args[0].text.empty()||!callable(args[1])||(args[2].type!=Value::Null&&!callable(args[2])))return Value::boolean(false);
            need(!nativeDisplayProperty(self,args[0].text),"native display accessor replacement not implemented: "+args[0].text);
            Property property;property.accessor=true;property.getter=args[1];property.setter=args[2];return Value::boolean(defineProperty(self,args[0].text,std::move(property)));
        }
        if(fn.native==Object::SetPropFlags){setPropFlags(args);return {};}
        if(fn.native==Object::PrimitiveFunction){const auto name=fn.nativeName;Value value=args.empty()?Value{}:args[0];if(name=="Boolean")return Value::boolean(truth(value));if(name=="String")return string(args.empty()?"":text(value));if(name=="Number")return Value::num(args.empty()?0:number(value));if(name=="isNaN")return Value::boolean(std::isnan(number(value)));if(name=="isFinite")return Value::boolean(std::isfinite(number(value)));throw Halt("primitive builtin missing: "+name);}
        if(fn.native==Object::SetTimer){
            // Either (function, milliseconds, arguments) or (object, "method", milliseconds, arguments).
            Timer timer;size_t next=1;if(args.empty())return {};
            if(args[0].type==Value::Object&&!callable(args[0])){if(args.size()<3)return {};timer.self=args[0];timer.method=text(args[1]);charge(timer.method);next=2;}else{if(args.size()<2||!callable(args[0]))return {};timer.function=args[0];}
            double period=number(args[next]);if(!std::isfinite(period))period=0;timer.period=std::max(period,1.);timer.due=milliseconds+timer.period;timer.repeat=fn.nativeName=="setInterval";timer.args.assign(args.begin()+next+1,args.end());
            need(timers.size()<1024&&nextTimer<UINT32_MAX,"script timer budget");timers.emplace(nextTimer,std::move(timer));return Value::num(nextTimer++);
        }
        if(fn.native==Object::ClearTimer){if(!args.empty()){double id=number(args[0]);if(id>=1&&id<nextTimer)timers.erase(unsigned(id));}return {};}
        if(fn.native==Object::GetTimer)return Value::num(milliseconds);
        if(fn.native==Object::KeyCode)return Value::num(lastKey);if(fn.native==Object::KeyAscii)return Value::num(lastAscii);if(fn.native==Object::KeyIsDown){need(args.size()==1,"Key.isDown arguments");return Value::boolean(pressedKeys.count(unsigned(count(args[0],255)))!=0);}
        if(fn.native==Object::MouseShow||fn.native==Object::MouseHide){bool previous=mouseVisible;mouseVisible=fn.native==Object::MouseShow;return Value::num(previous?1:0);}
        if(fn.native==Object::HitTest){need(args.size()==2||args.size()==3,"hitTest point arguments");size_t id=object(self).clip;need(id,"hitTest receiver");const double x=number(args[0]),y=number(args[1]);return Value::boolean(args.size()==3&&truth(args[2])?pointInShapes(id,x,y):pointInClip(id,x,y));}
        if(fn.native==Object::GetTextFormat){
            // The iReader asks only for size to count lines; other TextFormat fields are pending.
            need(args.size()<=2&&self.type==Value::Object,"getTextFormat arguments");
            size_t id=object(self).clip;
            need(id&&scene->get(id)&&scene->get(id)->textField,"getTextFormat receiver");
            Value format=Value::obj(create());
            defineValue(format,"size",Value::num(textFields.at(id).height/20.));
            return format;
        }
        if(fn.native==Object::ColorTransformConstructor){need(args.size()<=8,"ColorTransform arguments");ColorTransform color;for(size_t i=0;i<args.size();++i)(i<4?color.multiply[i]:color.add[i-4])=number(args[i]);return colorValue(color);}
        if(fn.native==Object::TransformConstructor){need(args.size()==1&&args[0].type==Value::Object&&object(args[0]).clip,"Transform requires a display instance");Value value=Value::obj(create());object(value).kind=Object::TransformValue;object(value).transformClip=object(args[0]).clip;return value;}
        if(fn.native==Object::MatrixConstructor){need(args.size()<=6,"Matrix arguments");Value value=Value::obj(create());object(value).kind=Object::MatrixValue;unsigned i=0;for(const auto* key:{"a","b","c","d","tx","ty"}){defineValue(value,key,i<args.size()?args[i]:Value::num(i==0||i==3?1:0));++i;}return value;}
        if(fn.native==Object::PrimitiveToString){need(args.empty()||number(args[0])==10,"non-decimal number formatting pending");return string(text(self));}
        if(fn.native==Object::StringMethod){auto name=fn.nativeName;if(self.type==Value::Object&&object(self).boxed)self=*object(self).boxed;auto source=utf16(text(self));size_t size=source.size();
            auto integer=[&](size_t index,double fallback){if(index>=args.size()||args[index].type==Value::Undefined)return fallback;double n=number(args[index]);return std::isnan(n)?0:std::trunc(n);};auto position=[&](double n){return size_t(std::clamp(n,0.,double(size)));};
            if(name=="toString"||name=="valueOf")return string(text(self));
            if(name=="concat"){auto joined=text(self);for(const auto& arg:args){auto part=text(arg);charge(part);joined+=part;}return string(joined);}
            if(name=="toUpperCase"||name=="toLowerCase"){bool upper=name=="toUpperCase";for(auto& c:source){if(upper&&((c>='a'&&c<='z')||(c>=0xe0&&c<=0xf6)||(c>=0xf8&&c<=0xfe)))c-=32;else if(!upper&&((c>='A'&&c<='Z')||(c>=0xc0&&c<=0xd6)||(c>=0xd8&&c<=0xde)))c+=32;}return string(utf8(source));}
            if(name=="charAt"||name=="charCodeAt"){double n=integer(0,0);if(n<0||n>=size)return name=="charAt"?string(""):Value::num(std::nan(""));return name=="charAt"?string(utf8(source.substr(size_t(n),1))):Value::num(source[size_t(n)]);}
            if(name=="substr"||name=="substring"||name=="slice"){double start=integer(0,0),end=integer(1,name=="substr"?double(size):double(size));size_t a,b;if(name=="substring"){a=position(start);b=position(end);if(a>b)std::swap(a,b);}else{a=position(start<0?double(size)+start:start);b=name=="substr"?a+size_t(std::clamp(end,0.,double(size-a))):position(end<0?double(size)+end:end);if(b<a)b=a;}return string(utf8(source.substr(a,b-a)));}
            if(name=="indexOf"||name=="lastIndexOf"){auto needle=utf16(text(args.empty()?Value{}:args[0]));size_t p=position(integer(1,name=="indexOf"?0:double(size)));size_t found=name=="indexOf"?source.find(needle,p):source.rfind(needle,p);return Value::num(found==std::u16string::npos?-1:double(found));}
            if(name=="split"){Value result=Value::obj(create());object(result).array=true;object(result).prototype=arrayPrototype;defineValue(result,"length",Value::num(0),Property::DontEnum);size_t maximum=args.size()<2||args[1].type==Value::Undefined?limits.properties:count(args[1],limits.properties),next=0;auto append=[&](std::u16string part){if(next>=maximum)return;set(result,std::to_string(next++),string(utf8(part)));};if(!maximum)return result;if(args.empty()||args[0].type==Value::Undefined){append(source);return result;}auto separator=utf16(text(args[0]));if(separator.empty()){for(size_t i=0;i<size&&next<maximum;++i)append(source.substr(i,1));}else{size_t start=0;while(next<maximum){size_t end=source.find(separator,start);append(source.substr(start,end==std::u16string::npos?end:end-start));if(end==std::u16string::npos)break;start=end+separator.size();}}return result;}
            throw Halt("string method missing: "+name);
        }
        if(fn.native==Object::LocalToGlobal||fn.native==Object::GlobalToLocal){need(args.size()==1&&args[0].type==Value::Object,"point transform arguments");size_t id=object(self).clip;need(scene&&scene->get(id),"point transform receiver");double x=number(get(args[0],"x"))*20,y=number(get(args[0],"y"))*20;Matrix m=worldMatrix(id);if(fn.native==Object::GlobalToLocal)m=inverse(m);set(args[0],"x",Value::num((m.a*x+m.c*y+m.x)/20));set(args[0],"y",Value::num((m.b*x+m.d*y+m.y)/20));return {};}
        if(fn.native==Object::ArrayMethod){need(object(self).array,"array method on non-array");auto name=fn.nativeName;size_t length=count(get(self,"length"),limits.properties);
            auto array=[&](){Value value=Value::obj(create());object(value).array=true;object(value).prototype=arrayPrototype;defineValue(value,"length",Value::num(0),Property::DontEnum);return value;};
            if(name=="push"){need(args.size()<=limits.properties-length,"array push budget");for(size_t i=0;i<args.size();++i)set(self,std::to_string(length+i),args[i]);return get(self,"length");}
            if(name=="pop"){if(!length)return {};Value value=get(self,std::to_string(length-1));set(self,"length",Value::num(double(length-1)));return value;}
            if(name=="concat"){Value result=array();size_t next=0;auto append=[&](Value value){if(value.type==Value::Object&&object(value).array){size_t countItems=count(get(value,"length"),limits.properties);need(countItems<=limits.properties-next,"array concat budget");for(size_t i=0;i<countItems;++i){propertyStep();if(findProperty(value,std::to_string(i)))set(result,std::to_string(next+i),get(value,std::to_string(i)));}next+=countItems;}else{need(next<limits.properties,"array concat budget");set(result,std::to_string(next++),value);}};append(self);for(auto value:args)append(value);set(result,"length",Value::num(double(next)));return result;}
            auto position=[&](Value value){double n=number(value);if(std::isnan(n))n=0;double p=n<0?std::max(0.,double(length)+std::ceil(n)):std::min(double(length),std::floor(n));return size_t(p);};
            if(name=="slice"){size_t begin=args.empty()?0:position(args[0]),end=args.size()<2||args[1].type==Value::Undefined?length:position(args[1]);Value result=array();size_t size=end>begin?end-begin:0;for(size_t i=0;i<size;++i){propertyStep();if(findProperty(self,std::to_string(begin+i)))set(result,std::to_string(i),get(self,std::to_string(begin+i)));}set(result,"length",Value::num(double(size)));return result;}
            if(name=="reverse"){for(size_t i=0;i<length/2;++i){propertyStep();size_t j=length-1-i;bool a=findProperty(self,std::to_string(i)),b=findProperty(self,std::to_string(j));Value x=get(self,std::to_string(i)),y=get(self,std::to_string(j));if(b)set(self,std::to_string(i),y);else eraseProperty(self,std::to_string(i));if(a)set(self,std::to_string(j),x);else eraseProperty(self,std::to_string(j));}return self;}
            size_t begin=0,removed=0;std::vector<Value> inserted;
            if(name=="shift")removed=length?1:0;else if(name=="unshift")inserted=args;else if(name=="splice"){begin=args.empty()?0:position(args[0]);double n=args.size()<2?double(length-begin):number(args[1]);if(std::isnan(n)||n<0)n=0;removed=size_t(std::min(double(length-begin),std::floor(n)));if(args.size()>2)inserted.assign(args.begin()+2,args.end());}else throw Halt("array method missing: "+name);
            need(inserted.size()<=limits.properties-(length-removed),"array splice budget");Value result=array();std::vector<std::pair<bool,Value>> tail;
            for(size_t i=begin;i<length;++i){propertyStep();bool exists=findProperty(self,std::to_string(i));Value value=get(self,std::to_string(i));if(i<begin+removed){if(exists)set(result,std::to_string(i-begin),value);}else tail.push_back({exists,value});}
            set(result,"length",Value::num(double(removed)));for(size_t i=0;i<inserted.size();++i)set(self,std::to_string(begin+i),inserted[i]);for(size_t i=0;i<tail.size();++i){auto key=std::to_string(begin+inserted.size()+i);if(tail[i].first)set(self,key,tail[i].second);else eraseProperty(self,key);}set(self,"length",Value::num(double(length-removed+inserted.size())));if(name=="shift")return removed?get(result,"0"):Value{};if(name=="unshift")return get(self,"length");return result;
        }
        if(fn.native==Object::MathFunction){const auto name=fn.nativeName;double x=args.empty()?std::nan(""):number(args[0]),y=args.size()<2?std::nan(""):number(args[1]);
            if(name=="random")return Value::num(std::generate_canonical<double,53>(random));if(name=="abs")return Value::num(std::abs(x));if(name=="floor")return Value::num(std::floor(x));if(name=="ceil")return Value::num(std::ceil(x));if(name=="round")return Value::num(x>=-0.5&&x<0?std::copysign(0.,x):std::floor(x+0.5));if(name=="sqrt")return Value::num(std::sqrt(x));if(name=="sin")return Value::num(std::sin(x));if(name=="cos")return Value::num(std::cos(x));if(name=="tan")return Value::num(std::tan(x));if(name=="asin")return Value::num(std::asin(x));if(name=="acos")return Value::num(std::acos(x));if(name=="atan")return Value::num(std::atan(x));if(name=="atan2")return Value::num(std::atan2(x,y));if(name=="pow")return Value::num(std::pow(x,y));if(name=="exp")return Value::num(std::exp(x));if(name=="log")return Value::num(std::log(x));
            double result=name=="min"?std::numeric_limits<double>::infinity():-std::numeric_limits<double>::infinity();if(args.size()==1)return Value::num(number(args[0]));
            // As in DXHRDC.exe, the second value wins when either is NaN. Menu spinners rely on it before they have options.
            for(size_t i=0;i<args.size();++i){double n=number(args[i]);result=i&&(name=="min"?result<n:result>n)?result:n;}return Value::num(result);
        }
        if(fn.native==Object::ExternalCallback){need(args.size()==3&&args[0].type==Value::String,"ExternalInterface.addCallback arguments");if(!callable(args[2])||args[1].type!=Value::Object)return Value::boolean(false);charge(args[0].text);need(callbacks.size()<limits.properties,"external callback budget");callbacks[args[0].text]={args[1],args[2]};return Value::boolean(true);}
        if(fn.native==Object::ExternalCall){need(!args.empty()&&args[0].type==Value::String,"ExternalInterface.call arguments");need(bool(host),"missing host call: "+args[0].text);std::vector<MovieValue> values;for(size_t i=1;i<args.size();++i)values.push_back(exportValue(args[i]));MovieValue result;std::string error;bool valid=host(args[0].text,values,result,error);need(valid,error.empty()?"unsupported host call: "+args[0].text:error);return importValue(result);}
        if(fn.native==Object::HostService){need(bool(host),"missing host service: "+fn.nativeName);std::vector<MovieValue> values;for(const auto& arg:args)values.push_back(exportValue(arg));MovieValue result;std::string error;bool valid=host(fn.nativeName,values,result,error);need(valid,error.empty()?"unsupported host service: "+fn.nativeName:error);return importValue(result);}
        if(fn.native==Object::ObjectValueOf)return self.type==Value::Object&&object(self).boxed?*object(self).boxed:self;
        if(fn.native==Object::ObjectToString&&self.type==Value::Object&&object(self).boxed)return string(text(*object(self).boxed));
        // A clip is its path, also if its class does not extend MovieClip
        const bool clipPath=fn.native==Object::ObjectToString&&self.type==Value::Object&&object(self).clip&&scene&&scene->get(object(self).clip);
        if(fn.native==Object::ObjectToString&&!clipPath)return string("[object Object]");
        if(fn.native==Object::FunctionToString)return string("[type Function]");
        if(fn.native==Object::ClipToString||clipPath){size_t id=object(self).clip;need(scene&&scene->get(id),"dead MovieClip handle");std::vector<std::string> names;while(id!=scene->root()){const auto* node=scene->get(id);names.push_back(node->placement.name);id=node->parent;}std::string path="_level0";for(auto i=names.rbegin();i!=names.rend();++i)path+='.'+*i;return string(path);}
        if(fn.native==Object::ArrayJoin){need(object(self).array,"join on non-array");size_t length=count(get(self,"length"),limits.properties);std::string separator=args.empty()||args[0].type==Value::Undefined?",":text(args[0]),out;for(size_t i=0;i<length;++i){propertyStep();if(i){charge(separator);out+=separator;}Value item=get(self,std::to_string(i));if(item.type!=Value::Null&&item.type!=Value::Undefined){auto part=text(item);charge(part);out+=part;}}return string(out);}
        if(fn.native==Object::FunctionCall||fn.native==Object::FunctionApply){need(callable(self),"Function.call/apply receiver");Value receiver=args.empty()||args[0].type==Value::Null||args[0].type==Value::Undefined?Value::obj(global):args[0];need(receiver.type==Value::Object,"primitive this boxing pending");std::vector<Value> values;if(fn.native==Object::FunctionCall){if(args.size()>1)values.assign(args.begin()+1,args.end());}else if(args.size()>1&&args[1].type!=Value::Null&&args[1].type!=Value::Undefined){size_t length=count(get(args[1],"length"),limits.stack);for(size_t i=0;i<length;++i)values.push_back(get(args[1],std::to_string(i)));}return call(self,receiver,values);}
        if(fn.native==Object::InitBroadcaster){need(args.size()==1,"ASBroadcaster.initialize arguments");object(args[0]);broadcaster(args[0]);return {};}
        if(fn.native==Object::AddListener||fn.native==Object::RemoveListener){
            need(args.size()==1&&args[0].type==Value::Object,"listener argument must be an object");Value listeners=get(self,"_listeners");size_t length=count(get(listeners,"length"),limits.properties),found=length;
            for(size_t i=0;i<length;++i){propertyStep();Value listener=get(listeners,std::to_string(i));if(listener.type==Value::Object&&listener.object==args[0].object){found=i;break;}}
            if(fn.native==Object::AddListener){if(found==length){need(length<limits.properties,"listener budget");set(listeners,std::to_string(length),args[0]);set(listeners,"length",Value::num(double(length+1)));}return Value::boolean(true);}
            if(found==length)return Value::boolean(false);for(size_t i=found;i+1<length;++i){propertyStep();set(listeners,std::to_string(i),get(listeners,std::to_string(i+1)));}eraseProperty(listeners,std::to_string(length-1));set(listeners,"length",Value::num(double(length-1)));return Value::boolean(true);
        }
        if(fn.native==Object::Broadcast){need(!args.empty(),"broadcastMessage arguments");broadcast(self,text(args[0]),std::vector<Value>(args.begin()+1,args.end()));return {};}
        if(fn.native==Object::SetFocus){need(!args.empty(),"Selection.setFocus arguments"); // Scaleform also takes a controller
            Value target=args[0];if(target.type==Value::String){size_t id=scene?scene->find(target.text):0;if(!id)return Value::boolean(false);target=clipValue(id);}if(target.type!=Value::Null&&target.type!=Value::Undefined){if(target.type!=Value::Object||!object(target).clip)return Value::boolean(false);}
            Value previous=focus;focus=target;if(previous.object!=target.object||previous.type!=target.type)broadcast(self,"onSetFocus",{previous,target});return Value::boolean(true);}
        if(fn.native==Object::GetFocus){if(focus.type!=Value::Object){Value value;value.type=Value::Null;return value;}return get(focus,"_name");}
        if(fn.native==Object::ObjectConstructor){if(!args.empty()&&args[0].type==Value::Object)return args[0];Value value=Value::obj(create());if(args.empty()||args[0].type==Value::Undefined||args[0].type==Value::Null)return value;auto& obj=object(value);obj.boxed=std::make_unique<Value>(args[0]);if(args[0].type==Value::String){charge(args[0].text);obj.prototype=stringPrototype;defineValue(value,"length",get(args[0],"length"),Property::DontEnum|Property::ReadOnly);}return value;}
        if(fn.native==Object::ArrayConstructor){Value array=Value::obj(create());object(array).prototype=arrayPrototype;object(array).array=true;size_t length=args.size();if(args.size()==1&&args[0].type==Value::Number)length=count(args[0],limits.properties);else for(size_t i=0;i<args.size();++i)defineValue(array,std::to_string(i),args[i]);defineValue(array,"length",Value::num(double(length)),Property::DontEnum);return array;}
        if(fn.native==Object::RegisterClass){need(args.size()==2&&args[0].type==Value::String,"registerClass arguments");if(!exports.count(args[0].text))return Value::boolean(false);if(args[1].type==Value::Null){classes.erase(args[0].text);classConstructors.erase(args[0].text);return Value::boolean(true);}need(callable(args[1]),"registerClass constructor must be callable");classes.insert(args[0].text);classConstructors[args[0].text]=args[1];return Value::boolean(true);}
        // NetConnection, NetStream, Sound and what shows them. The host has the files, the picture and the volumes
        if(fn.native==Object::MediaConstructor)return {};
        if(fn.native==Object::MediaMethod){
            if(fn.nativeName=="connect")return Value::boolean(true);
            if(fn.nativeName.rfind("NetStream_",0)!=0)return {}; // attachVideo, attachAudio, setVolume
            if(fn.nativeName=="NetStream_play")stream=self;
            else if(stream.type!=Value::Object||self.type!=Value::Object||stream.object!=self.object)return {};
            if(fn.nativeName=="NetStream_close")stream={};
            if(!host)return {};
            std::vector<MovieValue> values;for(const auto& arg:args)values.push_back(exportValue(arg));
            MovieValue ignored;std::string error;const std::string name=fn.nativeName;const bool valid=host(name,values,ignored,error);need(valid,error.empty()?"unsupported video request: "+name:error);return {};
        }
        if(fn.native==Object::ClipLoaderConstructor){broadcaster(self);return {};}
        if(fn.native==Object::LoadClip){
            need(args.size()==2,"loadClip arguments");auto url=text(args[0]);
            auto picture=pictures.find(url.rfind("img://",0)==0?url.substr(6):url);if(picture!=pictures.end()){need(pictureLoads.size()<limits.stack,"pending movie load budget");pictureLoads.push_back({self,args[1],picture->second});return Value::boolean(true);}
            if(std::find(report.missingMovies.begin(),report.missingMovies.end(),url)==report.missingMovies.end()&&report.missingMovies.size()<256)report.missingMovies.push_back(url);
            need(failedLoads.size()<limits.stack,"pending movie load budget");failedLoads.push_back({self,args[1]});return Value::boolean(true);
        }
        if(fn.native==Object::UnloadClip)return Value::boolean(false); // nothing is ever loaded
        if(fn.native==Object::SwapDepths){
            need(args.size()==1&&scene&&object(self).clip,"swapDepths arguments");uint32_t depth;
            if(args[0].type==Value::Object){size_t other=object(args[0]).clip;const auto* node=scene->get(other);if(!node||node->parent!=scene->get(object(self).clip)->parent)return {};depth=node->placement.depth;}
            else depth=uint32_t(count(args[0],1048575)+16384);
            std::string error;bool valid=scene->swapDepths(object(self).clip,depth,error);need(valid,error);return {};
        }
        if(fn.native==Object::MovieClipConstructor){need(object(self).clip,"MovieClip construction requires a timeline instance or attachMovie");return {};}
        if(fn.native>=Object::CreateEmpty&&fn.native<=Object::GotoStop){
            size_t id=object(self).clip;need(scene&&scene->get(id)&&scene->get(id)->sprite,"MovieClip method on non-clip");std::string error;
            if(fn.native==Object::GetDepth){need(args.empty(),"getDepth arguments");return Value::num(int(scene->get(id)->placement.depth)-16384);}
            if(fn.native==Object::NextDepth){need(args.empty(),"getNextHighestDepth arguments");int next=0;for(auto item:scene->get(id)->children)next=std::max(next,int(item.first)-16384+1);return Value::num(next);}
            if(fn.native==Object::Play||fn.native==Object::Stop){need(args.empty(),"play/stop arguments");bool valid=scene->setPlaying(id,fn.native==Object::Play,error);need(valid,error);return {};}
            if(fn.native==Object::GotoPlay||fn.native==Object::GotoStop){need(args.size()==1,"goto arguments");if(args[0].type==Value::Undefined||args[0].type==Value::Null)return {};if(unsigned target=frameNumber(id,args[0]))navigate(id,target,fn.native==Object::GotoPlay);return {};}
            if(fn.native==Object::RemoveClip){need(args.empty(),"removeMovieClip arguments");need(scene->get(id)->dynamic,"removeMovieClip on timeline-owned clip not implemented");bool valid=scene->remove(id,error);need(valid,error);return {};}
            if(fn.native==Object::CreateEmpty){need(args.size()==2,"createEmptyMovieClip arguments");size_t child=0;uint32_t depthSlot=uint32_t(count(args[1],1048575)+16384);bool valid=scene->createEmpty(id,text(args[0]),depthSlot,child,error);need(valid,error);return clipValue(child);}
            need(args.size()==3||args.size()==4,"attachMovie arguments");auto symbol=symbols.find(text(args[0]));need(symbol!=symbols.end(),"attachMovie symbol missing: "+text(args[0]));size_t child=0;bool valid=scene->attach(movie,*dictionary,id,symbol->second,text(args[1]),uint32_t(count(args[2],1048575)+16384),child,error);need(valid,error);Value receiver=clipValue(child);
            if(args.size()==4&&args[3].type!=Value::Null&&args[3].type!=Value::Undefined){object(args[3]);for(const auto& name:enumerate(args[3]))set(receiver,name,get(args[3],name));}initializeClip(child);return receiver;
        }
        throw Halt("unsupported native function");
    }
    // An error nobody catches ends the script that threw it, not the movie.
    Value execute(Code code,Frame& frame){
        if(activeExecutions||activeCalls>1)return executeBody(code,frame);
        try{return executeBody(code,frame);}catch(const Thrown&){++report.uncaughtErrors;return {};}
    }
    Value executeBody(Code code,Frame& frame){
        need(activeExecutions<limits.callDepth*2,"AVM1 execution depth budget");++activeExecutions;struct ExecutionGuard{unsigned& depth;~ExecutionGuard(){--depth;}}executionGuard{activeExecutions};
        const auto kept=decode(code);const auto& instructions=*kept;size_t pc=code.start,index=0;
        auto find=[&](size_t at){return size_t(std::lower_bound(instructions.begin(),instructions.end(),at,[](const Instruction& i,size_t at){return i.at<at;})-instructions.begin());};
        auto go=[&](size_t target){index=find(target);need(target==code.end||(index<instructions.size()&&instructions[index].at==target),"AVM1 branch into operand");pc=target;};
        while(pc<code.end){need(index<instructions.size()&&instructions[index].at==pc,"AVM1 branch into record body");const auto& i=instructions[index++];report.offset=pc;report.opcode=i.op;need(sliceInstructions<limits.instructions,"AVM1 instruction budget");++sliceInstructions;++report.instructions;pc=i.next;Reader r{movie,i.operand,i.operand+i.size};
            switch(i.op){
            case 0:return {};
            case 0x06:case 0x07:{need(scene,"timeline operation without scene");std::string error;bool valid=scene->setPlaying(object(Value::obj(frame.thisObject)).clip,i.op==0x06,error);need(valid,error);break;}
            case 0x81:{unsigned target=unsigned(r.word())+1;need(scene,"goto without scene");navigate(object(Value::obj(frame.thisObject)).clip,target,false);break;}
            case 0x8c:{auto label=r.text();need(scene,"goto without scene");size_t id=object(Value::obj(frame.thisObject)).clip;if(unsigned target=frameNumber(id,string(label)))navigate(id,target,false);break;}
            case 0x9f:{uint8_t flags=r.byte();unsigned bias=flags&2?r.word():0;need(!(flags&~3),"GotoFrame2 flags");need(scene,"goto without scene");size_t id=object(Value::obj(frame.thisObject)).clip;unsigned target=frameNumber(id,pop(frame));if(!target)break;need(target<=65535-bias,"GotoFrame2 frame overflow");navigate(id,target+bias,flags&1);break;}
            case 0x88:{auto pool=std::make_shared<std::vector<std::string>>();unsigned n=r.word();for(unsigned j=0;j<n;++j){auto s=r.text();charge(s);pool->push_back(std::move(s));}frame.pool=pool;break;}
            case 0x96:while(r.pos<r.end){uint8_t type=r.byte();switch(type){
                case 0:push(frame,string(r.text()));break;case 1:{uint32_t bits=r.dword();float n;std::memcpy(&n,&bits,4);push(frame,Value::num(n));break;}
                case 2:{Value v;v.type=Value::Null;push(frame,v);break;}case 3:push(frame,{});break;
                case 4:push(frame,frame.registers[r.byte()]);break;case 5:push(frame,Value::boolean(r.byte()!=0));break;
                case 6:{uint64_t hi=r.dword(),lo=r.dword(),bits=(hi<<32)|lo;double n;std::memcpy(&n,&bits,8);push(frame,Value::num(n));break;}
                case 7:push(frame,Value::num(int32_t(r.dword())));break;
                case 8:case 9:{size_t index=type==8?r.byte():r.word();need(index<frame.pool->size(),"constant pool index");push(frame,string(frame.pool->at(index)));break;}
                default:throw Halt("unsupported Push value type");}}break;
            case 0x87:frame.registers[r.byte()]=frame.stack.empty()?Value{}:frame.stack.back();need(!frame.stack.empty(),"StoreRegister underflow");break;
            case 0x17:if(frame.stack.empty())++report.emptyDiscards;else pop(frame);break;case 0x4c:need(!frame.stack.empty(),"duplicate underflow");push(frame,frame.stack.back());break;
            case 0x4d:{Value a=pop(frame),b=pop(frame);push(frame,a);push(frame,b);break;}
            case 0x1c:{auto name=text(pop(frame));push(frame,variable(frame,name));break;}
            case 0x1d:case 0x3c:{Value value=pop(frame);auto name=text(pop(frame));if(i.op==0x3c)defineValue(Value::obj(frame.locals),name,value);else assignVariable(frame,name,value);break;}
            case 0x41:{auto name=text(pop(frame));if(!object(Value::obj(frame.locals)).props.count(name))defineValue(Value::obj(frame.locals),name,{});break;}
            case 0x4e:{auto name=text(pop(frame));Value value=pop(frame);push(frame,get(value,name));break;}
            case 0x4f:{Value value=pop(frame);auto name=text(pop(frame));set(pop(frame),name,value);break;}
            case 0x3a:{auto name=text(pop(frame));Value receiver=pop(frame);push(frame,Value::boolean(eraseProperty(receiver,name)));break;}
            case 0x3b:{auto name=text(pop(frame));Value receiver=Value::obj(frame.locals);if(!findProperty(receiver,name))receiver=Value::obj(global);push(frame,Value::boolean(eraseProperty(receiver,name)));break;}
            case 0x46:case 0x55:{Value receiver=pop(frame);if(i.op==0x46)receiver=variable(frame,text(receiver));auto names=receiver.type==Value::Null||receiver.type==Value::Undefined?std::vector<std::string>{}:enumerate(receiver);need(frame.stack.size()<limits.stack&&names.size()<=limits.stack-frame.stack.size()-1,"AVM1 operand stack budget");Value end;end.type=Value::Null;push(frame,end);for(const auto& name:names)push(frame,string(name));break;}
            case 0x44:{Value v=pop(frame);std::string type=v.type==Value::Undefined?"undefined":v.type==Value::Boolean?"boolean":v.type==Value::Number?"number":v.type==Value::String?"string":"object";if(v.type==Value::Object&&(object(v).function||object(v).native!=Object::None))type="function";push(frame,string(type));break;}
            case 0x12:push(frame,Value::boolean(!truth(pop(frame))));break;
            case 0x14:push(frame,Value::num(double(utf16(text(pop(frame))).size())));break; // StringLength, in UTF-16 code units
            case 0x34:push(frame,Value::num(milliseconds));break;
            case 0x18:push(frame,signedNumber(unsignedNumber(pop(frame))));break;
            case 0x60:case 0x61:case 0x62:case 0x63:case 0x64:case 0x65:{uint32_t b=unsignedNumber(pop(frame)),a=unsignedNumber(pop(frame)),n=b&31,result=0;if(i.op==0x60)result=a&b;else if(i.op==0x61)result=a|b;else if(i.op==0x62)result=a^b;else if(i.op==0x63)result=a<<n;else if(i.op==0x65)result=a>>n;else result=n?(a>>n)|((a&0x80000000u)?(~uint32_t(0)<<(32-n)):0):a;push(frame,i.op==0x65?Value::num(result):signedNumber(result));break;}
            case 0x3f:{double b=number(pop(frame)),a=number(pop(frame));push(frame,Value::num(std::fmod(a,b)));break;}
            case 0x4a:push(frame,Value::num(number(pop(frame))));break;case 0x4b:push(frame,string(text(pop(frame))));break;
            case 0x47:case 0x0b:case 0x0c:case 0x0d:case 0x48:case 0x67:case 0x49:case 0x66:{Value b=pop(frame),a=pop(frame);Value value;
                if(i.op==0x47||i.op==0x48||i.op==0x67){if(a.type==Value::Object)a=primitive(a,false);if(b.type==Value::Object)b=primitive(b,false);}
                if(i.op==0x47&&(a.type==Value::String||b.type==Value::String))value=string(text(a)+text(b));
                else if(i.op==0x66||i.op==0x49)value=Value::boolean(equal(a,b,i.op==0x66));
                else if((i.op==0x48||i.op==0x67)&&a.type==Value::String&&b.type==Value::String)value=Value::boolean(i.op==0x48?a.text<b.text:a.text>b.text);
                else{double x=number(a),y=number(b);if(i.op==0x48||i.op==0x67)value=Value::boolean(i.op==0x48?x<y:x>y);else value=Value::num(i.op==0x47?x+y:i.op==0x0b?x-y:i.op==0x0c?x*y:x/y);}push(frame,value);break;}
            case 0x50:case 0x51:{double n=number(pop(frame));push(frame,Value::num(n+(i.op==0x50?1:-1)));break;}
            case 0x42:case 0x43:{size_t n=count(pop(frame),limits.properties);Value objectValue=Value::obj(create());if(i.op==0x42){object(objectValue).array=true;object(objectValue).prototype=arrayPrototype;}for(size_t j=0;j<n;++j){Value v=pop(frame);auto name=i.op==0x42?std::to_string(j):text(pop(frame));defineValue(objectValue,name,v);}if(i.op==0x42)defineValue(objectValue,"length",Value::num(double(n)),Property::DontEnum);push(frame,objectValue);break;}
            case 0x8e:case 0x9b:{auto name=r.text();charge(name);unsigned n=r.word();auto function=std::make_unique<Function>();if(i.op==0x8e){r.byte();function->flags=r.word();}for(unsigned j=0;j<n;++j){function->registers.push_back(i.op==0x8e?r.byte():0);auto param=r.text();charge(param);function->params.push_back(std::move(param));}need(r.word()==i.body.end-i.body.start,"function code size");function->code=i.body;function->pool=frame.pool;function->scopes=frame.scopes;function->scopes.insert(function->scopes.begin(),frame.locals);Value callable=Value::obj(create());object(callable).prototype=functionPrototype?functionPrototype:objectPrototype;object(callable).function=std::move(function);Value prototype=Value::obj(create());defineValue(callable,"prototype",prototype,Property::DontEnum);defineValue(prototype,"constructor",callable,Property::DontEnum);if(name.empty())push(frame,callable);else defineValue(Value::obj(frame.locals),name,callable);break;}
            case 0x3d:case 0x52:case 0x40:case 0x53:{Value name=pop(frame),self=Value::obj(global),callable;
                if(i.op==0x52||i.op==0x53){self=pop(frame);callable=(name.type==Value::Undefined||(name.type==Value::String&&name.text.empty()))?self:get(self,text(name));}
                else callable=name.type==Value::Object?name:variable(frame,text(name));
                size_t n=count(pop(frame),limits.stack);std::vector<Value> args;for(size_t j=0;j<n;++j)args.push_back(pop(frame));
                // AS2 interface event callbacks can be intentionally absent in
                // a concrete movie class. Keep their names visible in reports;
                // unresolved native/player methods still halt below.
                if(i.op==0x52&&callable.type==Value::Undefined&&name.type==Value::String&&name.text.rfind("I",0)==0&&self.type==Value::Object&&optionalInterfaceCallback(self,name.text)){if(std::find(report.absentScriptCallbacks.begin(),report.absentScriptCallbacks.end(),name.text)==report.absentScriptCallbacks.end()){need(report.absentScriptCallbacks.size()<256,"absent interface callback budget");report.absentScriptCallbacks.push_back(name.text);}push(frame,{});break;}
                // ActionScript 2 gives undefined for a call to something that is not there.
                if(callable.type!=Value::Object||!this->callable(callable)){
                    std::string missing=name.type==Value::String?name.text:"<unnamed>";if(i.op==0x40||i.op==0x53)missing="new "+missing;else if(i.op==0x52)missing=std::string(self.type==Value::Object?object(self).clip?"clip":object(self).array?"array":"object":self.type==Value::String?"string":self.type==Value::Undefined?"undefined":"primitive")+"."+missing;
                    if(report.missingCallables.size()<256&&std::find(report.missingCallables.begin(),report.missingCallables.end(),missing)==report.missingCallables.end())report.missingCallables.push_back(std::move(missing));
                    push(frame,{});break;}
                if(i.op==0x40||i.op==0x53){Value instance=Value::obj(create());Value prototype=get(callable,"prototype");if(prototype.type==Value::Object)object(instance).prototype=prototype.object;Value result=call(callable,instance,args);push(frame,result.type==Value::Object?result:instance);}
                else push(frame,call(callable,self,args));break;}
            case 0x3e:frame.returned=true;return pop(frame);
            case 0x2a:throw Thrown{pop(frame)};
            case 0x8f:{
                const unsigned flags=r.byte();r.pos+=6;std::string name;unsigned index=0;if(flags&4)index=r.byte();else name=r.text();
                Value result;std::optional<Thrown> pending;const size_t stack=frame.stack.size(),scopes=frame.scopes.size();
                ++frame.tryDepth;auto run=[&](Code part){try{result=execute(part,frame);}catch(Thrown& thrown){pending=std::move(thrown);frame.stack.resize(std::min(stack,frame.stack.size()));frame.scopes.resize(scopes);}};
                run(i.body);
                if(pending&&(flags&1)){Value value=std::move(pending->value);pending.reset();if(flags&4)frame.registers[index]=std::move(value);else defineValue(Value::obj(frame.locals),name,std::move(value));run(i.caught);}
                if(flags&2){bool returned=frame.returned;Value kept=result;auto jump=frame.jump;frame.returned=false;frame.jump.reset();auto earlier=std::move(pending);pending.reset();run(i.finally);if(!frame.returned&&!pending&&!frame.jump){frame.returned=returned;result=kept;frame.jump=jump;pending=std::move(earlier);}}
                --frame.tryDepth;if(pending)throw std::move(*pending);if(frame.returned)return result;
                if(frame.jump){const size_t target=*frame.jump;if(target<code.start||target>code.end){need(frame.tryDepth>0,"AVM1 branch outside block");return {};}frame.jump.reset();go(target);}
                break;}
            case 0x45:{Value target=pop(frame);if(target.type==Value::Object&&object(target).clip){Value path=native(Object::ClipToString);push(frame,call(path,target,{}));}else push(frame,{});break;}
            case 0x23:{Value value=pop(frame);double index=number(pop(frame));Value target=pop(frame);
                if(target.type!=Value::Object){auto path=text(target);if(path.empty()){target={};for(size_t scope:frame.scopes)if(object(Value::obj(scope)).clip){target=Value::obj(scope);break;}}else target=variable(frame,path);}
                static const char* const names[]{"_x","_y","_xscale","_yscale","_currentframe","_totalframes","_alpha","_visible","_width","_height","_rotation",nullptr,nullptr,"_name"};
                if(!(index>=0&&index<14)||!names[size_t(index)])throw Halt("SetProperty index not implemented: "+std::to_string(index));
                if(target.type==Value::Object&&object(target).clip)set(target,names[size_t(index)],value);break;}
            case 0x2c:{Value constructor=pop(frame);need(callable(constructor),"implements constructor");Value prototype=get(constructor,"prototype");size_t n=count(pop(frame),limits.properties);for(size_t j=0;j<n;++j){Value interfaceValue=pop(frame);need(callable(interfaceValue),"implements interface");need(properties<limits.properties,"startup property budget");++properties;object(prototype).interfaces.push_back(interfaceValue.object);}break;}
            case 0x54:{Value constructor=pop(frame),value=pop(frame);push(frame,Value::boolean(instanceOf(value,constructor)));break;}
            case 0x2b:{Value value=pop(frame),constructor=pop(frame);if(!instanceOf(value,constructor)){value={};value.type=Value::Null;}push(frame,value);break;}
            case 0x26:{auto value=text(pop(frame));if(report.traces.size()<4096&&traceBytes+value.size()<=1000000){traceBytes+=value.size();report.traces.push_back(std::move(value));}else ++report.droppedTraces;break;}
            case 0x69:{Value super=pop(frame),sub=pop(frame);need(super.type==Value::Object,"missing superclass constructor (MovieClip/player classes are not installed)");object(sub);Value superPrototype=get(super,"prototype");need(superPrototype.type==Value::Object,"superclass has no prototype");Value prototype=Value::obj(create());object(prototype).prototype=superPrototype.object;defineValue(prototype,"__constructor__",super,Property::DontEnum);defineValue(prototype,"constructor",sub,Property::DontEnum);set(sub,"prototype",prototype);break;}
            case 0x99:case 0x9d:{int16_t offset=int16_t(r.word());bool branch=i.op==0x99||truth(pop(frame));if(branch){int64_t target=int64_t(i.next)+offset;const bool inside=target>=int64_t(code.start)&&target<=int64_t(code.end);if(!inside&&target>=0&&frame.tryDepth){frame.jump=size_t(target);return {};}need(inside,"AVM1 branch outside block");go(size_t(target));}break;}
            default:throw Halt("unsupported AVM1 opcode "+std::to_string(i.op));
            }
            need(r.pos==r.end,"unexpected AVM1 operand bytes");
        }return {};
    }
    void bootstrap(){global=create();root=create();set(Value::obj(global),"_root",Value::obj(root));
        for(auto pair:{std::pair<const char*,Object::Native>{"Object",Object::ObjectConstructor},{"Array",Object::ArrayConstructor}}){Value ctor=Value::obj(create());object(ctor).native=pair.second;Value prototype=Value::obj(create());set(ctor,"prototype",prototype);set(Value::obj(global),pair.first,ctor);if(pair.second==Object::ObjectConstructor){objectPrototype=prototype.object;object(Value::obj(global)).prototype=objectPrototype;object(Value::obj(root)).prototype=objectPrototype;Value method=Value::obj(create());object(method).native=Object::RegisterClass;set(ctor,"registerClass",method);}else arrayPrototype=prototype.object;}
        Value addProperty=Value::obj(create());object(addProperty).native=Object::AddProperty;defineValue(Value::obj(objectPrototype),"addProperty",addProperty);
        Value flags=Value::obj(create());object(flags).native=Object::SetPropFlags;defineValue(Value::obj(global),"ASSetPropFlags",flags);
        defineValue(Value::obj(global),"internalTimer",Value::num(0),Property::DontEnum);defineValue(Value::obj(global),"internalTime",Value::num(0),Property::DontEnum);
        defineValue(Value::obj(objectPrototype),"valueOf",native(Object::ObjectValueOf),Property::DontEnum);defineValue(Value::obj(objectPrototype),"toString",native(Object::ObjectToString),Property::DontEnum);
        defineValue(Value::obj(arrayPrototype),"join",native(Object::ArrayJoin),Property::DontEnum);defineValue(Value::obj(arrayPrototype),"toString",native(Object::ArrayJoin),Property::DontEnum);
        for(const auto* name:{"push","pop","shift","unshift","splice","slice","concat","reverse"}){Value method=native(Object::ArrayMethod);object(method).nativeName=name;defineValue(Value::obj(arrayPrototype),name,method,Property::DontEnum);}
        functionPrototype=create();defineValue(Value::obj(functionPrototype),"call",native(Object::FunctionCall),Property::DontEnum);defineValue(Value::obj(functionPrototype),"apply",native(Object::FunctionApply),Property::DontEnum);defineValue(Value::obj(functionPrototype),"toString",native(Object::FunctionToString),Property::DontEnum);
        stringPrototype=create();for(const auto* name:{"toString","valueOf","toUpperCase","toLowerCase","charAt","charCodeAt","substr","substring","slice","indexOf","lastIndexOf","split","concat"}){Value method=native(Object::StringMethod);object(method).nativeName=name;defineValue(Value::obj(stringPrototype),name,method,Property::DontEnum);}
        Value math=Value::obj(create());for(const auto* name:{"random","abs","floor","ceil","round","min","max","pow","sqrt","sin","cos","tan","asin","acos","atan","atan2","exp","log"}){Value method=native(Object::MathFunction);object(method).nativeName=name;defineValue(math,name,method,Property::DontEnum);}defineValue(math,"PI",Value::num(3.141592653589793),Property::DontEnum|Property::ReadOnly);defineValue(Value::obj(global),"Math",math);
        for(const auto* name:{"Boolean","String","Number","isNaN","isFinite"}){Value function=native(Object::PrimitiveFunction);object(function).nativeName=name;if(std::string(name)=="String")defineValue(function,"prototype",Value::obj(stringPrototype),Property::DontEnum);defineValue(Value::obj(global),name,function);}defineValue(Value::obj(global),"getTimer",native(Object::GetTimer));
        for(const auto* name:{"setInterval","setTimeout","clearInterval","clearTimeout"}){Value function=native(name[0]=='s'?Object::SetTimer:Object::ClearTimer);object(function).nativeName=name;defineValue(Value::obj(global),name,function);}
        Value functions=Value::obj(create());defineValue(functions,"prototype",Value::obj(functionPrototype),Property::DontEnum);defineValue(Value::obj(global),"Function",functions);
        defineValue(Value::obj(global),"NaN",Value::num(std::nan("")),Property::DontEnum|Property::ReadOnly);defineValue(Value::obj(global),"Infinity",Value::num(std::numeric_limits<double>::infinity()),Property::DontEnum|Property::ReadOnly);
        Value selection=Value::obj(create());broadcaster(selection);defineValue(selection,"setFocus",native(Object::SetFocus));defineValue(selection,"getFocus",native(Object::GetFocus));defineValue(Value::obj(global),"Selection",selection);
        Value loader=native(Object::ClipLoaderConstructor),loaderPrototype=Value::obj(create());defineValue(loaderPrototype,"loadClip",native(Object::LoadClip));defineValue(loaderPrototype,"unloadClip",native(Object::UnloadClip));defineValue(loader,"prototype",loaderPrototype);defineValue(Value::obj(global),"MovieClipLoader",loader);
        auto media=[&](const char* name,std::initializer_list<std::pair<const char*,const char*>> methods){
            Value constructor=native(Object::MediaConstructor),prototype=Value::obj(create());
            for(const auto& entry:methods){Value method=native(Object::MediaMethod);object(method).nativeName=entry.second;defineValue(prototype,entry.first,method);}
            defineValue(constructor,"prototype",prototype);defineValue(Value::obj(global),name,constructor);return prototype.object;
        };
        media("NetConnection",{{"connect","connect"}});media("Sound",{{"setVolume","setVolume"}});
        media("NetStream",{{"play","NetStream_play"},{"close","NetStream_close"},{"pause","NetStream_pause"},{"seek","NetStream_seek"}});
        videoPrototype=media("Video",{{"attachVideo","attachVideo"}});
        Value asBroadcaster=Value::obj(create());defineValue(asBroadcaster,"initialize",native(Object::InitBroadcaster));defineValue(Value::obj(global),"ASBroadcaster",asBroadcaster);
        Value flash=Value::obj(create()),external=Value::obj(create()),api=Value::obj(create());defineValue(Value::obj(global),"flash",flash);defineValue(flash,"external",external);defineValue(external,"ExternalInterface",api);defineValue(api,"available",Value::boolean(bool(host)));defineValue(api,"addCallback",native(Object::ExternalCallback));defineValue(api,"call",native(Object::ExternalCall));Value geom=Value::obj(create());defineValue(flash,"geom",geom);defineValue(geom,"Transform",native(Object::TransformConstructor));defineValue(geom,"ColorTransform",native(Object::ColorTransformConstructor));defineValue(geom,"Matrix",native(Object::MatrixConstructor));
        for(const auto* name:{"Key","Mouse","Stage"}){Value value=Value::obj(create());broadcaster(value);defineValue(Value::obj(global),name,value);if(std::string(name)=="Stage"){defineValue(value,"width",Value::num((double(movie.bounds[1])-movie.bounds[0])/20));defineValue(value,"height",Value::num((double(movie.bounds[3])-movie.bounds[2])/20));}}
        Value key=get(Value::obj(global),"Key"),mouse=get(Value::obj(global),"Mouse");defineValue(key,"getCode",native(Object::KeyCode));defineValue(key,"getAscii",native(Object::KeyAscii));defineValue(key,"isDown",native(Object::KeyIsDown));for(auto entry:{std::pair<const char*,unsigned>{"ENTER",13},{"ESCAPE",27},{"LEFT",37},{"UP",38},{"RIGHT",39},{"DOWN",40},{"TAB",9},{"SPACE",32},{"SHIFT",16},{"CONTROL",17}})defineValue(key,entry.first,Value::num(entry.second),Property::DontEnum|Property::ReadOnly);defineValue(mouse,"show",native(Object::MouseShow));defineValue(mouse,"hide",native(Object::MouseHide));
        if(scene){Value constructor=Value::obj(create());object(constructor).native=Object::MovieClipConstructor;clipPrototype=create();set(constructor,"prototype",Value::obj(clipPrototype));defineValue(Value::obj(clipPrototype),"constructor",constructor,Property::DontEnum);set(Value::obj(global),"MovieClip",constructor);object(Value::obj(root)).clip=scene->root();object(Value::obj(root)).prototype=clipPrototype;clipObjects[scene->root()]=root;
            for(auto entry:{std::pair<const char*,Object::Native>{"createEmptyMovieClip",Object::CreateEmpty},{"attachMovie",Object::AttachMovie},{"removeMovieClip",Object::RemoveClip},{"play",Object::Play},{"stop",Object::Stop},{"getDepth",Object::GetDepth},{"getNextHighestDepth",Object::NextDepth},{"gotoAndPlay",Object::GotoPlay},{"gotoAndStop",Object::GotoStop},{"toString",Object::ClipToString},{"localToGlobal",Object::LocalToGlobal},{"globalToLocal",Object::GlobalToLocal},{"swapDepths",Object::SwapDepths}}){Value method=native(entry.second);set(Value::obj(clipPrototype),entry.first,method);}}
        if(scene){defineValue(Value::obj(clipPrototype),"hitTest",native(Object::HitTest));Value sound=native(Object::MediaMethod);object(sound).nativeName="attachAudio";defineValue(Value::obj(clipPrototype),"attachAudio",sound);}for(auto& obj:arena)if(obj->native!=Object::None||obj->function)obj->prototype=functionPrototype;
        for(auto& obj:arena)for(auto& item:obj->props)item.second.flags|=Property::DontEnum;
    }
};
}
namespace {
bool startMachine(Machine& m,StartupReport& output){
    const MovieFile& movie=m.movie;try{need(m.limits.callDepth>0&&m.limits.callDepth<=128,"unsupported AVM1 call depth limit");m.bootstrap();for(const auto& item:m.initialVariables)m.assignPath(item.first,m.importValue(item.second));m.applyInitialBindings();Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;
        for(const auto& tag:movie.tags)if(tag.code==56){need(tag.offset<=movie.bytes.size()&&tag.size<=movie.bytes.size()-tag.offset,"ExportAssets bounds");Reader r{movie,tag.offset,tag.offset+tag.size};unsigned n=r.word();for(unsigned i=0;i<n;++i){uint16_t character=r.word();auto name=r.text();m.charge(name);m.exports.insert(name);m.symbols.emplace(name,character);}need(r.pos==r.end,"ExportAssets trailing bytes");}
        for(const auto& tag:movie.tags)if(tag.code==59){need(tag.offset<=movie.bytes.size()&&tag.size<=movie.bytes.size()-tag.offset&&tag.size>=2,"DoInitAction bounds");m.execute({tag.offset+2,tag.offset+tag.size},frame);++m.report.initBlocks;}
        if(m.scene){m.initializeClip(m.scene->root());m.applyInitialBindings();m.drainLoads();m.applyInitialBindings();need(m.pendingHostServices.empty()&&m.pendingClipReferences.empty(),"initial host binding target not found");}
        else for(const auto& tag:movie.tags){if(tag.depth)continue;if(tag.code==1)break;if(tag.code==12){need(tag.offset<=movie.bytes.size()&&tag.size<=movie.bytes.size()-tag.offset,"DoAction bounds");m.execute({tag.offset,tag.offset+tag.size},frame);++m.report.rootBlocks;}}
        m.report.complete=true;m.report.status=m.scene?"initializers, first-frame actions and clip load handlers completed":"root startup slice completed";
    }catch(const Halt& e){m.report.status=e.what();}
    m.report.objects=m.arena.size();m.report.registeredClasses.assign(m.classes.begin(),m.classes.end());output=m.report;return output.complete;
}
}
bool runStartup(const MovieFile& movie,StartupReport& output,StartupLimits limits){Machine m{movie,limits};return startMachine(m,output);}
struct MovieRuntime::Impl{
    MovieFile movie;Dictionary dictionary;MovieScene scene;std::unique_ptr<Machine> machine;bool attempted=false;
};
MovieRuntime::MovieRuntime()=default;MovieRuntime::~MovieRuntime()=default;
bool MovieRuntime::load(const MovieFile& movie,std::string& error,StartupLimits limits){
    auto next=std::make_unique<Impl>();next->movie=movie;if(!buildDictionary(next->movie,next->dictionary,error)||!next->scene.initialize(next->movie,next->dictionary,error,limits.objects))return false;
    next->machine=std::make_unique<Machine>(Machine{next->movie,limits});next->machine->scene=&next->scene;next->machine->dictionary=&next->dictionary;impl=std::move(next);return true;
}
bool MovieRuntime::start(StartupReport& report){if(!impl){report={};report.status="runtime not loaded";return false;}if(impl->attempted){report=impl->machine->report;report.complete=false;report.status="startup already attempted; reload before retry";return false;}impl->attempted=true;return startMachine(*impl->machine,report);}
MovieScene* MovieRuntime::scene(){return impl?&impl->scene:nullptr;}
std::map<size_t,TextField> MovieRuntime::textStyles()const{return impl?impl->machine->textFields:std::map<size_t,TextField>{};}
std::map<size_t,std::vector<TextRun>> MovieRuntime::textRuns()const{return impl?impl->machine->textRuns:std::map<size_t,std::vector<TextRun>>{};}
bool MovieRuntime::setFonts(const TextFonts& fonts,std::string& error){
    error.clear();if(!impl||impl->attempted){error="bind fonts after load and before startup";return false;}size_t bytes=0;std::map<uint16_t,FontData> copied;for(const auto& item:fonts){if(!item.second){error="null runtime font";return false;}for(const auto& glyph:item.second->glyphs){if(glyph.shape.size()>32000000-bytes){error="runtime font byte budget";return false;}bytes+=glyph.shape.size();}copied.emplace(item.first,*item.second);}impl->machine->fonts=std::move(copied);return true;
}
bool MovieRuntime::addPicture(const std::string& name,uint16_t character,const Shape& shape,std::string& error){
    error.clear();if(!impl||impl->attempted){error="add pictures after load and before startup";return false;}auto& pictures=impl->machine->pictures;auto& d=impl->dictionary;
    if(name.empty()||name.size()>4096||pictures.size()>=256||pictures.count(name)||!character||d.shapes.count(character)||d.sprites.count(character)||d.texts.count(character)||d.other.count(character)){error="invalid movie picture";return false;}
    d.shapes.emplace(character,shape);pictures.emplace(name,character);return true;
}
void MovieRuntime::setHost(MovieHost host){if(impl)impl->machine->host=std::move(host);}
bool MovieRuntime::setVariable(const std::string& path,const MovieValue& value,std::string& error){
    error.clear();if(!impl){error="runtime not loaded";return false;}auto& m=*impl->machine;try{if(!impl->attempted){m.charge(path);need(m.initialVariables.size()<m.limits.properties,"initial variable budget");m.initialVariables[path]=value;}else m.assignPath(path,m.importValue(value));return true;}catch(const Halt& halt){error=halt.what();return false;}
}
bool MovieRuntime::getNumber(const std::string& path,double& value,std::string& error){
    error.clear();if(!impl||!impl->attempted){error="runtime has not started";return false;}auto& m=*impl->machine;try{Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;const Value found=m.variable(frame,path);need(found.type==Value::Number&&std::isfinite(found.number),"not a number: "+path);value=found.number;return true;}catch(const Halt& halt){error=halt.what();return false;}
}
bool MovieRuntime::setArray(const std::string& path,const std::vector<MovieValue>& values,std::string& error){
    error.clear();if(!impl||!impl->attempted){error="runtime has not started";return false;}auto& m=*impl->machine;try{Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;Value target=m.variable(frame,path);need(target.type==Value::Object&&m.object(target).array,"host array path does not identify an array");need(values.size()<=m.limits.properties,"host array budget");m.set(target,"length",Value::num(0));for(size_t i=0;i<values.size();++i)m.set(target,std::to_string(i),m.importValue(values[i]));return true;}catch(const Halt& halt){error=halt.what();return false;}
}
bool MovieRuntime::bindHostServices(const std::string& receiverPath,const std::string& property,const std::map<std::string,std::string>& services,std::string& error){
    error.clear();if(!impl){error="runtime not loaded";return false;}auto& m=*impl->machine;try{need(!property.empty()&&!services.empty(),"empty host service binding");for(const auto& item:services)need(!item.first.empty()&&!item.second.empty(),"empty host service binding");if(!impl->attempted){need(m.pendingHostServices.size()<m.limits.properties,"pending host service budget");m.pendingHostServices.push_back({receiverPath,property,services});return true;}Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;Value receiver=m.variable(frame,receiverPath);need(receiver.type==Value::Object,"host service receiver is not an object");Value controller=Value::obj(m.create());for(const auto& item:services){Value method=m.native(Object::HostService);m.object(method).nativeName=item.second;m.set(controller,item.first,method);}m.set(receiver,property,controller);return true;}catch(const Halt& halt){error=halt.what();return false;}
}
bool MovieRuntime::attachClip(const std::string& parentPath,const std::string& linkage,const std::string& name,int depth,std::string& error){
    error.clear();if(!impl||!impl->attempted){error="runtime has not started";return false;}auto& m=*impl->machine;const bool nested=m.activeCalls||m.activeExecutions;try{if(!nested)m.beginSlice();Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;const Value parent=m.variable(frame,parentPath),method=m.get(parent,"attachMovie");need(m.callable(method),"not a clip: "+parentPath);const Value clip=m.call(method,parent,{Value::str(linkage),Value::str(name),Value::num(depth)});need(clip.type==Value::Object,"clip could not be attached: "+linkage);if(!nested)m.drainLoads();return true;}catch(const Halt& halt){error=halt.what();return false;}
}
bool MovieRuntime::bindClipReference(const std::string& receiverPath,const std::string& property,const std::string& clipPath,std::string& error){
    error.clear();if(!impl){error="runtime not loaded";return false;}auto& m=*impl->machine;try{need(!property.empty(),"empty clip reference property");if(!impl->attempted){need(m.pendingClipReferences.size()<m.limits.properties,"pending clip reference budget");m.pendingClipReferences.push_back({receiverPath,property,clipPath});return true;}Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;Value receiver=m.variable(frame,receiverPath),clip=m.variable(frame,clipPath);need(receiver.type==Value::Object&&clip.type==Value::Object&&m.object(clip).clip,"clip reference requires an existing display clip");m.set(receiver,property,clip);return true;}catch(const Halt& halt){error=halt.what();return false;}
}
bool MovieRuntime::invoke(const std::string& name,const std::vector<MovieValue>& args,MovieValue& result,StartupReport& report){
    if(!impl||!impl->attempted){report={};report.status="runtime has not started";return false;}auto& m=*impl->machine;bool nested=m.activeCalls||m.activeExecutions;try{if(!nested)m.beginSlice();auto found=m.callbacks.find(name);need(found!=m.callbacks.end(),"movie callback missing: "+name);auto callback=found->second;std::vector<Value> values;for(const auto& value:args)values.push_back(m.importValue(value));Value returned=m.call(callback.second,callback.first,values);if(!nested)m.drainLoads();result=m.exportValue(returned);m.report.objects=m.arena.size()-m.freeObjects.size();report=m.report;return true;}catch(const Halt& halt){m.report.complete=false;m.report.status=halt.what();report=m.report;return false;}
}
bool MovieRuntime::advance(double seconds,StartupReport& report){
    if(!impl||!impl->attempted||!impl->machine->report.complete){report={};report.status="runtime startup incomplete";return false;}auto& m=*impl->machine;try{m.beginSlice();m.advance(seconds);m.report.objects=m.arena.size()-m.freeObjects.size();report=m.report;return true;}catch(const Halt& halt){m.report.complete=false;m.report.status=halt.what();report=m.report;return false;}
}
bool MovieRuntime::input(const MovieInput& input,StartupReport& report){
    if(!impl||!impl->attempted||!impl->machine->report.complete){report={};report.status="runtime startup incomplete";return false;}auto& m=*impl->machine;try{m.beginSlice();m.input(input);m.report.objects=m.arena.size()-m.freeObjects.size();report=m.report;return true;}catch(const Halt& halt){m.report.complete=false;m.report.status=halt.what();report=m.report;return false;}
}
bool MovieRuntime::invokeMethod(const std::string& path,const std::vector<MovieValue>& args,MovieValue& result,StartupReport& report){
    if(!impl||!impl->attempted){report={};report.status="runtime has not started";return false;}auto& m=*impl->machine;bool nested=m.activeCalls||m.activeExecutions;try{if(!nested)m.beginSlice();size_t dot=path.find_last_of('.');need(dot!=std::string::npos,"method path requires receiver");Machine::Frame frame;frame.locals=m.root;frame.thisObject=m.root;Value receiver=m.variable(frame,path.substr(0,dot)),method=m.get(receiver,path.substr(dot+1));need(m.callable(method),"movie method missing: "+path);std::vector<Value> values;for(const auto& arg:args)values.push_back(m.importValue(arg));Value returned=m.call(method,receiver,values);if(!nested)m.drainLoads();result=m.exportValue(returned);report=m.report;return true;}catch(const Halt& halt){m.report.complete=false;m.report.status=halt.what();report=m.report;return false;}
}
bool MovieRuntime::streamEvent(const std::string& name,const std::vector<MovieValue>& args,StartupReport& report){
    if(!impl||!impl->attempted){report={};report.status="runtime has not started";return false;}auto& m=*impl->machine;const bool nested=m.activeCalls||m.activeExecutions;try{if(!nested)m.beginSlice();
        if(m.stream.type==Value::Object){const Value receiver=m.stream,method=m.get(receiver,name);if(m.callable(method)){std::vector<Value> values;for(const auto& arg:args)values.push_back(m.importValue(arg));m.call(method,receiver,values);if(!nested)m.drainLoads();}}
        report=m.report;return true;
    }catch(const Halt& halt){m.report.complete=false;m.report.status=halt.what();report=m.report;return false;}
}
bool MovieRuntime::snapshot(StaticFrame& output,std::string& error)const{
    if(!impl){error="runtime not loaded";return false;}return impl->scene.snapshot(impl->dictionary,output,error);
}
}

namespace icarus::movie {
bool MovieRuntime::setPointerRoot(size_t id,std::string& error){
    error.clear();if(!impl||!impl->machine->scene){error="pointer root requires a loaded scene";return false;}
    auto& m=*impl->machine;if(id&&(!m.scene->get(id)||!m.scene->get(id)->sprite)){error="invalid pointer root";return false;}
    m.pointerRoot=id;m.hoverClip=m.pressedClip=0;return true;
}
}
