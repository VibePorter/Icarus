#include "Scene.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <stdexcept>
#include <utility>

namespace icarus::movie {
namespace {
struct Invalid:std::runtime_error{using std::runtime_error::runtime_error;};
void need(bool valid,const std::string& message){if(!valid)throw Invalid(message);}
Matrix compose(Matrix p,Matrix c){Matrix m{p.a*c.a+p.c*c.b,p.b*c.a+p.d*c.b,p.a*c.c+p.c*c.d,p.b*c.c+p.d*c.d,p.a*c.x+p.c*c.y+p.x,p.b*c.x+p.d*c.y+p.y};need(std::isfinite(m.a)&&std::isfinite(m.b)&&std::isfinite(m.c)&&std::isfinite(m.d)&&std::isfinite(m.x)&&std::isfinite(m.y),"scene transform overflow");return m;}
ColorTransform compose(ColorTransform p,ColorTransform c){ColorTransform out;for(unsigned i=0;i<4;++i){out.multiply[i]=p.multiply[i]*c.multiply[i];out.add[i]=p.multiply[i]*c.add[i]+p.add[i];}return out;}
}
const ClipNode* MovieScene::get(size_t id)const{auto found=id?nodes.find(id-1):nodes.end();return found==nodes.end()?nullptr:&found->second;}
size_t MovieScene::child(size_t parent,const std::string& name)const{
    const auto* node=get(parent);if(!node)return 0;for(auto item:node->children){const auto* n=get(item.second);if(n&&n->placement.name==name)return n->id;}return 0;
}
size_t MovieScene::find(const std::string& path,size_t start)const{
    if(path.empty())return get(start)?start:0;size_t current=start,pos=0;
    if(path[0]=='/'){current=root();pos=1;}
    while(pos<path.size()){size_t end=path.find_first_of("./",pos);if(end==std::string::npos)end=path.size();std::string part=path.substr(pos,end-pos);
        if(part=="_root")current=root();else if(part=="_parent"){auto* n=get(current);current=n?n->parent:0;}else if(!part.empty()&&part!="this")current=child(current,part);
        if(!current)return 0;pos=end+1;}return current;
}
bool MovieScene::initialize(const MovieFile& movie,const Dictionary& dictionary,std::string& error,size_t limit,const Timeline* start){
    const Timeline& first=start?*start:dictionary.root;
    error.clear();try{MovieScene next;next.maxNodes=limit;need(limit>0,"scene instance budget");ClipNode root;root.id=1;root.sprite=true;root.totalFrames=std::max(1u,unsigned(first.frames));next.nodes.emplace(0,root);
        std::set<uint16_t> active;std::function<void(size_t,const Timeline&,unsigned)> load=[&](size_t parent,const Timeline& timeline,unsigned depth){
            need(depth<=64,"scene nesting budget");std::map<uint16_t,Placement> placements;std::string reason;bool valid=firstTimelineFrame(movie,timeline,placements,reason);need(valid,reason);
            for(const auto& item:placements){need(next.nodes.size()<limit,"scene instance budget");ClipNode n;n.id=next.nextId++;n.parent=parent;n.placement=item.second;
                auto sprite=dictionary.sprites.find(n.placement.character);n.sprite=sprite!=dictionary.sprites.end();if(n.sprite)n.totalFrames=std::max(1u,unsigned(sprite->second.frames));
                auto text=dictionary.texts.find(n.placement.character);if(text!=dictionary.texts.end()){n.textField=true;n.text=text->second.initialText;}
                size_t bytes=n.text.size()+n.placement.name.size();need(bytes<=maxStringBytes-next.stringBytes,"scene string budget");next.stringBytes+=bytes;
                n.authored=n.placement;size_t id=n.id;next.nodes.emplace(id-1,std::move(n));next.nodes[parent-1].children[item.first]=id;
                if(sprite!=dictionary.sprites.end()){need(active.insert(sprite->first).second,"recursive scene sprite");load(id,sprite->second,depth+1);active.erase(sprite->first);}}
        };load(1,first,0);*this=std::move(next);return true;
    }catch(const Invalid& e){error=e.what();return false;}
}
bool MovieScene::setNumber(size_t id,const std::string& name,double value,std::string& error){
    error.clear();if(!get(id)){error="dead display instance";return false;}if(!std::isfinite(value)||std::abs(value)>1e12){error="nonfinite/over-budget display property";return false;}auto& p=nodes[id-1].placement;
    if(name=="_x")p.matrix.x=value*20;else if(name=="_y")p.matrix.y=value*20;else if(name=="_alpha")p.color.multiply[3]=value/100;else if(name=="_visible")p.visible=value!=0;else{error="unsupported display property: "+name;return false;}return true;
}
bool MovieScene::setMatrix(size_t id,const Matrix& matrix,std::string& error){
    error.clear();if(!get(id)){error="dead display instance";return false;}for(double value:{matrix.a,matrix.b,matrix.c,matrix.d,matrix.x,matrix.y})if(!std::isfinite(value)||std::abs(value)>1e12){error="nonfinite/over-budget display matrix";return false;}nodes[id-1].placement.matrix=matrix;return true;
}
bool MovieScene::setColor(size_t id,const ColorTransform& color,std::string& error){error.clear();if(!get(id)){error="dead display instance";return false;}for(unsigned i=0;i<4;++i)if(!std::isfinite(color.multiply[i])||!std::isfinite(color.add[i])||std::abs(color.multiply[i])>1e6||std::abs(color.add[i])>1e9){error="nonfinite/over-budget color transform";return false;}nodes[id-1].placement.color=color;return true;}
bool MovieScene::bounds(const Dictionary& dictionary,size_t id,std::array<double,4>& output,std::string& error,bool transform)const{
    error.clear();try{bool any=false;std::array<double,4> box{};std::function<void(size_t,Matrix,unsigned)> visit=[&](size_t current,Matrix matrix,unsigned depth){need(depth<=64,"bounds nesting budget");const auto* n=get(current);need(n,"dead bounds instance");if(current!=id||transform)matrix=compose(matrix,n->placement.matrix);
        if(n->sprite){for(auto item:n->children)visit(item.second,matrix,depth+1);return;}std::array<int32_t,4> local{};auto shape=dictionary.shapes.find(n->placement.character);auto text=dictionary.texts.find(n->placement.character);if(shape!=dictionary.shapes.end())local=shape->second.bounds;else if(text!=dictionary.texts.end())local=n->resized?n->box:text->second.bounds;else return;
        for(double x:{double(local[0]),double(local[1])})for(double y:{double(local[2]),double(local[3])}){double px=matrix.a*x+matrix.c*y+matrix.x,py=matrix.b*x+matrix.d*y+matrix.y;if(!any){box={px,px,py,py};any=true;}else{box[0]=std::min(box[0],px);box[1]=std::max(box[1],px);box[2]=std::min(box[2],py);box[3]=std::max(box[3],py);}}};visit(id,{},0);output=box;return true;
    }catch(const Invalid& invalid){error=invalid.what();return false;}
}
bool MovieScene::setName(size_t id,const std::string& name,std::string& error){error.clear();if(!get(id)||name.size()>65536||name.size()>maxStringBytes-stringBytes+get(id)->placement.name.size()){error="invalid/over-budget display name";return false;}stringBytes-=nodes[id-1].placement.name.size();nodes[id-1].placement.name=name;stringBytes+=name.size();return true;}
bool MovieScene::setText(size_t id,const std::string& value,std::string& error){error.clear();if(!get(id)||!get(id)->textField||value.size()>1000000||value.size()>maxStringBytes-stringBytes+get(id)->text.size()){error="invalid/over-budget display text";return false;}stringBytes-=nodes[id-1].text.size();nodes[id-1].text=value;stringBytes+=value.size();return true;}
bool MovieScene::setBox(size_t id,const std::array<int32_t,4>& box,std::string& error){error.clear();if(!get(id)||!get(id)->textField||box[0]>box[1]||box[2]>box[3]){error="invalid text field box";return false;}nodes[id-1].box=box;nodes[id-1].resized=true;return true;}
bool MovieScene::setPlaying(size_t id,bool play,std::string& error){error.clear();if(!get(id)||!get(id)->sprite){error="play/stop on non-clip";return false;}nodes[id-1].playing=play;return true;}
bool MovieScene::gotoFirst(size_t id,unsigned frame,bool play,std::string& error){error.clear();if(frame!=1){error="timeline advancement beyond first frame not implemented";return false;}return setPlaying(id,play,error);}
bool MovieScene::gotoFrame(const MovieFile& movie,const Dictionary& dictionary,size_t id,unsigned target,bool play,std::string& error){
    error.clear();auto* node=get(id);if(!node||!node->sprite){error="frame navigation on non-clip";return false;}
    const Timeline* timeline=&dictionary.root;if(id!=root()){auto found=dictionary.sprites.find(node->placement.character);if(found==dictionary.sprites.end()){if(target==1)return setPlaying(id,play,error);error="empty clip has one frame";return false;}timeline=&found->second;}
    auto known=frames.find({timeline,target});
    if(known==frames.end()){auto placements=std::make_shared<FramePlacements>();if(!timelineFrame(movie,*timeline,target,*placements,error))return false;if(frames.size()>=4096)frames.clear();known=frames.emplace(std::make_pair(timeline,target),std::move(placements)).first;}
    const auto kept=known->second;const auto& desired=*kept;
    // Parsing is complete before mutation. Keep live instance identity and
    // update only this timeline instead of copying every clip in the movie.
    MovieScene& next=*this;std::vector<size_t> removals;for(auto item:node->children)if(!get(item.second)->dynamic&&!desired.count(item.first))removals.push_back(item.second);
    for(size_t child:removals)if(!next.remove(child,error))return false;
    for(const auto& item:desired){const Placement& p=item.second;auto existing=next.nodes[id-1].children.find(item.first);size_t child=existing==next.nodes[id-1].children.end()?0:existing->second;
        if(child&&next.nodes[child-1].authored.sources[0]==p.sources[0]&&next.nodes[child-1].placement.character==p.character){auto& n=next.nodes[child-1];const auto& old=n.authored;
            if(old.sources[1]!=p.sources[1])n.placement.matrix=p.matrix;if(old.sources[2]!=p.sources[2])n.placement.color=p.color;if(old.sources[3]!=p.sources[3]&&!next.setName(child,p.name,error))return false;if(old.sources[4]!=p.sources[4])n.placement.ratio=p.ratio;if(old.sources[5]!=p.sources[5])n.placement.clipDepth=p.clipDepth;if(old.sources[6]!=p.sources[6]){n.placement.filters=p.filters;n.placement.blend=p.blend;}if(old.sources[7]!=p.sources[7])n.placement.visible=p.visible;n.authored=p;continue;}
        if(child&&!next.remove(child,error))return false;
        if(dictionary.sprites.count(p.character)){if(!next.attach(movie,dictionary,id,p.character,p.name,p.depth,child,error))return false;}
        else{if(next.nodes.size()>=maxNodes||next.nextId==SIZE_MAX){error="scene instance budget";return false;}ClipNode n;n.id=next.nextId++;n.parent=id;n.placement=p;n.authored=p;auto text=dictionary.texts.find(p.character);if(text!=dictionary.texts.end()){n.textField=true;n.text=text->second.initialText;}size_t bytes=n.text.size()+p.name.size();if(bytes>maxStringBytes-next.stringBytes){error="scene string budget";return false;}next.stringBytes+=bytes;child=n.id;next.nodes.emplace(child-1,std::move(n));next.nodes[id-1].children[p.depth]=child;}
        auto& n=next.nodes[child-1];n.dynamic=false;n.placement=p;n.authored=p;
    }
    next.nodes[id-1].currentFrame=target;next.nodes[id-1].playing=play;return true;
}
bool MovieScene::remove(size_t id,std::string& error){
    error.clear();if(!get(id)||id==root()){error="invalid clip removal";return false;}size_t parent=nodes[id-1].parent;nodes[parent-1].children.erase(nodes[id-1].placement.depth);
    std::vector<size_t> work{id};while(!work.empty()){size_t next=work.back();work.pop_back();for(auto item:nodes[next-1].children)work.push_back(item.second);stringBytes-=nodes[next-1].placement.name.size()+nodes[next-1].text.size();nodes.erase(next-1);}return true;
}
bool MovieScene::showShape(const Dictionary& dictionary,size_t id,uint16_t character,std::string& error){
    error.clear();if(!get(id)||!get(id)->sprite||!dictionary.shapes.count(character)){error="invalid picture target";return false;}
    std::vector<size_t> old;for(const auto& child:nodes[id-1].children)old.push_back(child.second);
    for(size_t child:old)if(!remove(child,error))return false;
    if(nodes.size()>=maxNodes||nextId==SIZE_MAX){error="scene instance budget";return false;}
    ClipNode n;n.id=nextId++;n.parent=id;n.dynamic=true;n.placement.character=character;const size_t child=n.id;nodes.emplace(child-1,std::move(n));nodes[id-1].children[0]=child;return true;
}
bool MovieScene::swapDepths(size_t id,uint32_t depth,std::string& error){
    error.clear();if(!get(id)||id==root()){error="invalid depth swap";return false;}
    auto& node=nodes[id-1];const uint32_t previous=node.placement.depth;node.dynamic=true;if(previous==depth)return true;
    auto& children=nodes[node.parent-1].children;auto other=children.find(depth);const size_t otherId=other==children.end()?0:other->second;
    children[depth]=id;node.placement.depth=depth;
    if(otherId){children[previous]=otherId;nodes[otherId-1].placement.depth=previous;nodes[otherId-1].dynamic=true;}else children.erase(previous);
    return true;
}
bool MovieScene::createEmpty(size_t parent,const std::string& name,uint32_t depth,size_t& output,std::string& error){
    error.clear();if(!get(parent)||!get(parent)->sprite||nodes.size()>=maxNodes||nextId==SIZE_MAX||name.size()>65536||name.size()>maxStringBytes-stringBytes){error="invalid/over-budget empty clip";return false;}
    auto old=nodes[parent-1].children.find(depth);if(old!=nodes[parent-1].children.end()){size_t previous=old->second;if(!remove(previous,error))return false;}
    ClipNode n;n.id=nextId++;n.parent=parent;n.dynamic=true;n.sprite=true;n.placement.depth=depth;n.placement.name=name;output=n.id;nodes.emplace(output-1,std::move(n));nodes[parent-1].children[depth]=output;stringBytes+=name.size();return true;
}
bool MovieScene::attach(const MovieFile& movie,const Dictionary& dictionary,size_t parent,uint16_t character,const std::string& name,uint32_t depth,size_t& output,std::string& error){
    error.clear();auto definition=dictionary.sprites.find(character);if(definition==dictionary.sprites.end()){error="attachMovie requires a sprite export";return false;}
    MovieScene subtree;if(!subtree.initialize(movie,dictionary,error,maxNodes,&definition->second))return false;
    if(subtree.nodes.size()>maxNodes-nodes.size()){error="attached scene instance budget";return false;}
    if(subtree.nodes.size()>SIZE_MAX-nextId){error="attached scene ID overflow";return false;}
    if(subtree.stringBytes>maxStringBytes-stringBytes||name.size()>maxStringBytes-stringBytes-subtree.stringBytes){error="attached scene string budget";return false;}
    size_t rootId;if(!createEmpty(parent,name,depth,rootId,error))return false;size_t offset=rootId-1;
    for(size_t i=0;i<subtree.nodes.size();++i){ClipNode n=subtree.nodes[i];n.id=offset+i+1;if(i==0){n.parent=parent;n.dynamic=true;n.placement.character=character;n.placement.name=name;n.placement.depth=depth;}else n.parent+=offset;
        for(auto& child:n.children)child.second+=offset;if(i==0)nodes[rootId-1]=std::move(n);else nodes.emplace(offset+i,std::move(n));}
    nextId=offset+subtree.nodes.size()+1;
    stringBytes+=subtree.stringBytes;output=rootId;return true;
}
bool MovieScene::snapshot(const Dictionary& dictionary,StaticFrame& output,std::string& error)const{
    error.clear();try{StaticFrame frame;std::function<void(size_t,Matrix,ColorTransform,unsigned)> walk=[&](size_t id,Matrix parent,ColorTransform color,unsigned depth){
        need(depth<=64,"scene snapshot nesting");const auto* node=get(id);need(node,"dead snapshot instance");if(!node->placement.visible)return;
        Matrix world=compose(parent,node->placement.matrix);ColorTransform tint=compose(color,node->placement.color);
        auto emit=[&](DrawCommand::Kind kind,const ClipNode& n,Matrix m,ColorTransform c){need(frame.commands.size()<100000,"scene draw budget");frame.commands.push_back({kind,n.placement,m,c,depth,n.id});};
        if(!node->sprite){emit(dictionary.shapes.count(node->placement.character)?DrawCommand::ShapeDraw:DrawCommand::Unsupported,*node,world,tint);
            const auto* clip=node->parent?get(node->parent):nullptr;
            if(clip&&dictionary.grids.count(clip->placement.character)){auto& command=frame.commands.back();const auto& own=clip->placement.matrix;command.grid=clip->placement.character;command.gridClip=parent;command.gridShape=node->placement.matrix;command.gridScale={std::hypot(own.a,own.b),std::hypot(own.c,own.d)};}
            return;}
        std::vector<size_t> masks;
        for(auto item:node->children){const auto* n=get(item.second);need(n,"dead child handle");while(!masks.empty()&&item.first>get(masks.back())->placement.clipDepth){emit(DrawCommand::EndMask,*get(masks.back()),world,tint);masks.pop_back();}
            if(!n->placement.visible)continue;
            if(n->placement.clipDepth){need(n->placement.clipDepth>item.first&&(masks.empty()||n->placement.clipDepth<=get(masks.back())->placement.clipDepth),"invalid/crossing mask range");emit(DrawCommand::BeginMask,*n,compose(world,n->placement.matrix),compose(tint,n->placement.color));}
            if(n->placement.filters)frame.diagnostics.push_back("filter rendering pending");if(n->placement.blend>1)frame.diagnostics.push_back("blend mode required: "+std::to_string(n->placement.blend));if(n->placement.eventScripts)frame.diagnostics.push_back("clip event dispatch pending");
            walk(n->id,world,tint,depth+1);
            if(n->placement.clipDepth){emit(DrawCommand::MaskContent,*n,world,tint);masks.push_back(n->id);}}
        while(!masks.empty()){emit(DrawCommand::EndMask,*get(masks.back()),world,tint);masks.pop_back();}
    };need(root()!=0,"uninitialized scene");walk(root(),{},{},0);output=std::move(frame);return true;}catch(const Invalid& e){error=e.what();return false;}
}
}
