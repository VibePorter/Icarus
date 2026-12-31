#include "game/ui/Movie/Startup.h"
#include "movie_actions.h"
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
using namespace icarus::movie;
static void check(bool valid,int line){if(!valid){std::cerr<<"startup check line "<<line<<'\n';std::exit(1);}}
#define CHECK(x) check(bool(x),__LINE__)
static MovieFile script(std::vector<uint8_t> bytes){MovieFile movie;movie.bytes=std::move(bytes);movie.tags.push_back({12,0,movie.bytes.size(),0});return movie;}
static Actions accessorFixture(){
    Actions code,getter,setter,empty;
    getter.variable("this");getter.member("base");getter.op(0x3e);code.function("read",{},getter);
    setter.variable("this");setter.str("base");setter.variable("value");setter.op(0x4f);setter.number(999);setter.op(0x3e);code.function("write",{"value"},setter);
    empty.op(0);code.function("Box",{},empty);code.variable("Box");code.member("prototype");code.store(1);return code;
}
static void accessorChecks(){
    StartupReport report;auto code=accessorFixture();
    code.add(1,"value","read","write");code.op(0x26); // installs on Box.prototype
    code.instance("Box",2);code.instance("Box",3);
    code.put(2,"value",7);code.put(3,"value",11);code.get(2,"value");code.op(0x26);code.get(3,"value");code.op(0x26);code.get(1,"base");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true","7","11","undefined"}));
    // Data properties can be replaced; null setters ignore writes, also inherited.
    code=accessorFixture();code.put(1,"value",88);code.add(1,"value","read","");code.op(0x26);code.instance("Box",2);code.put(2,"base",9);code.put(2,"value",42);code.get(2,"value");code.op(0x26);
    code.add(1,"value","read","write");code.op(0x17);code.put(2,"value",13);code.get(2,"value");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true","9","13"}));
    // Invalid descriptors leave existing accessors intact and return false.
    code=accessorFixture();code.add(1,"value","read","");code.op(0x17);
    for(unsigned invalid=0;invalid<6;++invalid){
        if(invalid==0)code.number(3);else if(invalid==1)code.undefined();else code.null();
        if(invalid==2)code.null();else if(invalid==3){code.number(0);code.str("Object");code.op(0x40);}else code.variable("read");
        if(invalid==4)code.str("");else if(invalid==5)code.number(123);else code.str("value");
        code.number(3);code.reg(1);code.str("addProperty");code.op(0x52);code.op(0x26);
    }
    code.instance("Box",2);code.put(2,"base",17);code.get(2,"value");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"false","false","false","false","false","false","17"}));
    // Unqualified GetVariable/SetVariable on root also dispatch accessors.
    code=accessorFixture();code.variable("_root");code.store(4);code.add(4,"value","read","write");code.op(0x17);code.str("value");code.number(23);code.op(0x1d);code.variable("value");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"23"}));
    // Reentrant getter replaces its own descriptor; the next read uses the new one.
    Actions getter;getter.variable("_root");getter.member("read");getter.variable("_root");getter.member("read");getter.str("value");getter.number(3);getter.variable("this");getter.str("addProperty");getter.op(0x52);getter.op(0x17);getter.number(31);getter.op(0x3e);
    code=accessorFixture();code.function("replace",{},getter);code.add(1,"value","replace","");code.op(0x17);code.instance("Box",2);code.put(2,"base",41);code.get(2,"value");code.op(0x26);code.get(2,"value");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"31","41"}));
    // Recursion through getters AND setters shares the ordinary call-depth limit.
    for(bool write:{false,true}){code=accessorFixture();Actions recurse;recurse.variable("this");recurse.str("value");if(write){recurse.variable("value");recurse.op(0x4f);recurse.op(0);}else{recurse.op(0x4e);recurse.op(0x3e);}
        code.function("recurse",write?std::initializer_list<std::string>{"value"}:std::initializer_list<std::string>{},recurse);code.add(1,"value",write?"read":"recurse",write?"recurse":"");code.op(0x17);code.instance("Box",2);if(write)code.put(2,"value",1);else code.get(2,"value");
        StartupLimits limits;limits.callDepth=8;CHECK(!runStartup(script(code.bytes),report,limits)&&report.status=="AVM1 call depth budget");}
    // Registration shares the property budget; replacing does not add a slot.
    code=accessorFixture();code.add(1,"value","read","");code.op(0x17);auto one=script(code.bytes);code.add(1,"value","read","");code.op(0x17);StartupReport before;
    StartupLimits limits;for(limits.properties=1;limits.properties<1024;++limits.properties)if(runStartup(one,before,limits))break;
    CHECK(limits.properties<1024&&runStartup(script(code.bytes),report,limits));code.add(1,"another","read","");code.op(0x17);
    CHECK(!runStartup(script(code.bytes),report,limits)&&report.status=="startup property budget");
    // Accessors on real clips can drive native scene state and retain it.
    Actions readX,writeX;readX.variable("this");readX.member("_x");readX.op(0x3e);writeX.variable("this");writeX.str("_x");writeX.variable("value");writeX.op(0x4f);writeX.op(0);
    code={};code.function("readX",{},readX);code.function("writeX",{"value"},writeX);code.variable("_root");code.store(1);code.add(1,"position","readX","writeX");code.op(0x17);code.put(1,"position",19);code.get(1,"position");code.op(0x26);
    MovieRuntime runtime;std::string error;CHECK(runtime.load(script(code.bytes),error)&&runtime.start(report)&&report.traces==std::vector<std::string>({"19"}));CHECK(runtime.scene()->get(1)->placement.matrix.x==380);
}
static void flagChecks(){
    StartupReport report;Actions code;std::vector<std::string> expected;
    // Test observable writes, enumeration and deletes for every low-bit change.
    for(unsigned initial=0;initial<8;++initial)for(unsigned set=0;set<8;++set)for(unsigned clear=0;clear<8;++clear){
        code.instance("Object",1);code.put(1,"value",11);code.flags(1,nullptr,initial);code.flags(1,"value",set,clear);
        bool hidden=(set&1)||((initial&1)&&!(clear&1));bool protectedDelete=(set&2)||((initial&2)&&!(clear&2));bool readOnly=(set&4)||((initial&4)&&!(clear&4));
        code.put(1,"value",22);code.get(1,"value");code.op(0x26);expected.push_back(readOnly?"11":"22");
        code.reg(1);code.op(0x55);if(!hidden){code.op(0x26);expected.push_back("value");}code.op(0x26);expected.push_back("null");
        code.reg(1);code.str("value");code.op(0x3a);code.op(0x26);expected.push_back(protectedDelete?"false":"true");
        code.get(1,"value");code.op(0x26);expected.push_back(protectedDelete?(readOnly?"11":"22"):"undefined");
    }
    CHECK(runStartup(script(code.bytes),report)&&report.traces==expected);
    // Comma lists select existing own names only; arrays work through InitArray.
    code={};code.instance("Object",1);for(auto name:{"a","b","c"})code.put(1,name,1);code.flags(1,"a,b,missing",4);
    for(auto name:{"a","b","c"}){code.put(1,name,2);code.get(1,name);code.op(0x26);}code.get(1,"missing");code.op(0x26);
    code.number(4);code.number(0);code.str("b");code.str("a");code.number(2);code.op(0x42);code.reg(1);code.number(4);code.str("ASSetPropFlags");code.op(0x3d);code.op(0x26); // clear ReadOnly via array; returns undefined
    code.put(1,"a",3);code.put(1,"b",4);code.get(1,"a");code.op(0x26);code.get(1,"b");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"1","1","2","undefined","undefined","3","4"}));
    // Constructor-built arrays are also accepted, and the optional clear is zero.
    code={};code.instance("Object",1);code.put(1,"x",1);code.str("x");code.number(1);code.str("Array");code.op(0x40);code.store(2);
    code.number(4);code.reg(2);code.reg(1);code.number(3);code.str("ASSetPropFlags");code.op(0x3d);code.op(0x17);code.flags(1,"x",0,0,true);code.put(1,"x",2);code.get(1,"x");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"1"}));
    // Hidden instance names shadow enumerable prototype names; no getter runs.
    code=accessorFixture();code.put(1,"duplicate",11);code.put(1,"inherited",22);code.instance("Box",2);code.put(2,"duplicate",33);code.flags(2,"duplicate",1);code.reg(2);code.op(0x55);code.op(0x26);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"inherited","null"}));
    // Updating a child selector does not mutate an inherited descriptor.
    code=accessorFixture();code.put(1,"x",1);code.instance("Box",2);code.flags(2,"x",4);code.put(1,"x",2);code.get(2,"x");code.op(0x26);code.flags(1,"x",4);code.put(2,"x",3);code.get(2,"x");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"2","2"}));
    // Accessor flags block setter/replacement/deletion until explicitly cleared.
    code=accessorFixture();code.add(1,"value","read","write");code.op(0x17);code.instance("Box",2);code.flags(1,"value",6);code.put(2,"value",9);code.get(2,"base");code.op(0x26);
    code.add(1,"value","read","");code.op(0x26);code.reg(1);code.str("value");code.op(0x3a);code.op(0x26);code.flags(1,"value",0,4);code.put(2,"value",12);code.get(2,"value");code.op(0x26);code.flags(1,"value",0,2);code.reg(1);code.str("value");code.op(0x3a);code.op(0x26);code.get(2,"value");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"undefined","false","false","12","true","undefined"}));
    // Delete2 and Enumerate operate on root variables as well as object operands.
    code={};code.variable("_root");code.store(1);code.put(1,"local",5);code.flags(1,"local",2);code.str("local");code.op(0x3b);code.op(0x26);code.flags(1,"local",0,2);code.str("local");code.op(0x3b);code.op(0x26);code.instance("Object",2);code.put(2,"item",1);code.variable("_root");code.str("list");code.reg(2);code.op(0x4f);code.str("list");code.op(0x46);code.op(0x26);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"false","true","item","null"}));
    // Unknown flag bits and unsupported selectors halt rather than being ignored.
    code={};code.instance("Object",1);code.put(1,"x",1);code.flags(1,"x",8);
    CHECK(!runStartup(script(code.bytes),report)&&report.status.find("unsupported ASSetPropFlags mask")!=std::string::npos);
    code={};code.number(0);code.number(0);code.number(3);code.number(0);code.str("Object");code.op(0x40);code.number(4);code.str("ASSetPropFlags");code.op(0x3d);
    CHECK(!runStartup(script(code.bytes),report)&&report.status.find("selector")!=std::string::npos);
    // Enumeration snapshots are limited by the VM operand stack budget.
    code={};code.instance("Object",1);for(unsigned i=0;i<20;++i)code.put(1,std::to_string(i),1);code.reg(1);code.op(0x55);StartupLimits limits;limits.stack=16;
    CHECK(!runStartup(script(code.bytes),report,limits)&&report.status=="AVM1 enumeration budget");
    code={};code.instance("Object",1);for(unsigned i=0;i<30;++i)code.put(1,std::to_string(i),1);for(unsigned i=0;i<30;++i)code.flags(1,nullptr,1);limits={};limits.instructions=500;
    CHECK(!runStartup(script(code.bytes),report,limits)&&report.status=="AVM1 property work budget");
}
static void equalityChecks(){
    StartupReport report;Actions code;
    using Emit=std::function<void(Actions&)>;
    std::vector<Emit> values={[](Actions& a){a.undefined();},[](Actions& a){a.null();},[](Actions& a){a.boolean(false);},[](Actions& a){a.boolean(true);},
        [](Actions& a){a.number(0);},[](Actions& a){a.number(1);},[](Actions& a){a.str("");},[](Actions& a){a.str("0");},[](Actions& a){a.str("1");},[](Actions& a){a.str("x");},[](Actions& a){a.real(std::numeric_limits<double>::quiet_NaN());}};
    const std::vector<std::string> rows={"TTFFFFFFFFF","TTFFFFFFFFF","FFTFTFTTFFF","FFFTFTFFTFF","FFTFTFTTFFF","FFFTFTFFTFF","FFTFTFTFFFF","FFTFTFFTFFF","FFFTFTFFTFF","FFFFFFFFFTF","FFFFFFFFFFF"};
    std::vector<std::string> expected;
    for(size_t i=0;i<values.size();++i)for(size_t j=0;j<values.size();++j){values[i](code);values[j](code);code.op(0x49);code.op(0x26);expected.push_back(rows[i][j]=='T'?"true":"false");
        values[i](code);values[j](code);code.op(0x66);code.op(0x26);expected.push_back(i==j&&i!=10?"true":"false");}
    CHECK(runStartup(script(code.bytes),report)&&report.traces==expected);
    // Both operand orders, decimal grammar, signed zero, overflow/underflow,
    // non-ASCII whitespace, hex, and rejection of C-only numeric spellings.
    struct NumericCase{const char* text;double value;bool equal;};
    const double inf=std::numeric_limits<double>::infinity();
    for(auto test:std::vector<NumericCase>{{"  \t\r\n",0,true},{" 1 \t",1,true},{"\xc2\xa0" "1" "\xe2\x80\xa8",1,true},{"0x10",16,true},{"0XfF",255,true},{"010",10,true},{"+0x10",16,false},{"-0x10",-16,false},{"0x",0,false},{".5",0.5,true},{"1.",1,true},{"+1.25e+2",125,true},{"-0",0,true},{"Infinity",inf,true},{"-Infinity",-inf,true},{"inf",inf,false},{"infinity",inf,false},{"1e9999",inf,true},{"-1e9999",-inf,true},{"1e-9999",0,true},{"-1e-9999",0,true},{"0e9999",0,true},{"0x1p0",1,false},{"1,5",1.5,false},{"1 2",12,false},{"1e",1,false},{".",0,false},{"NaN",0,false},{"12x",12,false}}){
        for(bool reverse:{false,true}){code={};if(reverse){code.real(test.value);code.str(test.text);}else{code.str(test.text);code.real(test.value);}code.op(0x49);code.op(0x26);CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({test.equal?"true":"false"}));}}
    code={};code.real(-0.0);code.number(0);code.op(0x66);code.op(0x26);code.real(inf);code.real(inf);code.op(0x49);code.op(0x26);code.real(inf);code.real(-inf);code.op(0x49);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true","true","false"}));
    // Object comparisons use identity and never call conversion hooks. Null
    // and undefined comparisons must also avoid hooks in both operand orders.
    code={};code.instance("Object",1);code.instance("Object",2);code.reg(1);code.reg(1);code.op(0x49);code.op(0x26);code.reg(1);code.reg(2);code.op(0x49);code.op(0x26);
    for(bool reverse:{false,true})for(bool null:{false,true}){if(!reverse)code.reg(1);if(null)code.null();else code.undefined();if(reverse)code.reg(1);code.op(0x49);code.op(0x26);}
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true","false","false","false","false","false"}));
    // Inherited valueOf receives the original instance and participates in
    // number, string and boolean comparisons; strict equality never invokes it.
    code=accessorFixture();Actions value;value.str("hook");value.op(0x26);value.variable("this");value.member("base");value.op(0x3e);code.function("convert",{},value);
    code.reg(1);code.str("valueOf");code.variable("convert");code.op(0x4f);code.instance("Box",2);code.put(2,"base",1);
    code.reg(2);code.str("1");code.op(0x49);code.op(0x26);code.boolean(true);code.reg(2);code.op(0x49);code.op(0x26);code.reg(2);code.number(1);code.op(0x66);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"hook","true","hook","true","false"}));
    code.reg(2);code.reg(2);code.op(0x49);code.op(0x26);code.reg(2);code.null();code.op(0x49);code.op(0x26);code.undefined();code.reg(2);code.op(0x49);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"hook","true","hook","true","false","true","false","false"}));
    // Every primitive return stops conversion, even if comparison is false;
    // no toString callback should run after valueOf returns such a value.
    for(unsigned type=0;type<3;++type){code=accessorFixture();Actions primitive,unexpected;if(type==0)primitive.null();else if(type==1)primitive.undefined();else primitive.boolean(true);primitive.op(0x3e);unexpected.str("unexpected");unexpected.op(0x26);unexpected.number(1);unexpected.op(0x3e);code.function("primitive",{},primitive);code.function("unexpected",{},unexpected);
        for(auto pair:{std::pair<const char*,const char*>{"valueOf","primitive"},{"toString","unexpected"}}){code.reg(1);code.str(pair.first);code.variable(pair.second);code.op(0x4f);}code.instance("Box",2);code.reg(2);code.number(1);code.op(0x49);code.op(0x26);
        CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({type==2?"true":"false"}));}
    // A hook returning an object falls through to a freshly resolved toString;
    // valueOf may install that method while executing. No stale descriptor.
    code=accessorFixture();Actions fallback,install;
    fallback.str("fallback");fallback.op(0x26);fallback.str("7");fallback.op(0x3e);code.function("fallback",{},fallback);
    install.variable("this");install.str("toString");install.variable("_root");install.member("fallback");install.op(0x4f);install.variable("this");install.op(0x3e);code.function("install",{},install);
    code.reg(1);code.str("valueOf");code.variable("install");code.op(0x4f);code.instance("Box",2);code.reg(2);code.number(7);code.op(0x49);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"fallback","true"}));
    // Accessor-returned hooks are invoked, while non-callables are skipped.
    code=accessorFixture();Actions method,getter;method.number(9);method.op(0x3e);getter.variable("_root");getter.member("method");getter.op(0x3e);code.function("method",{},method);code.function("getter",{},getter);code.add(1,"valueOf","getter","");code.op(0x17);code.instance("Box",2);code.number(9);code.reg(2);code.op(0x49);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true"}));
    code={};code.instance("Object",1);code.put(1,"valueOf",42);code.function("method",{},method);code.reg(1);code.str("toString");code.variable("method");code.op(0x4f);code.reg(1);code.number(9);code.op(0x49);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true"}));
    code={};code.instance("Object",1);code.reg(1);code.number(0);code.op(0x49);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"false"}));
    code=accessorFixture();Actions self;self.variable("this");self.op(0x3e);code.function("self",{},self);for(auto name:{"valueOf","toString"}){code.reg(1);code.str(name);code.variable("self");code.op(0x4f);}code.instance("Box",2);code.reg(2);code.number(1);code.op(0x49);
    CHECK(!runStartup(script(code.bytes),report)&&report.status.find("equality object-to-primitive")!=std::string::npos);
    // Recursive hooks use ordinary VM call/instruction limits.
    code=accessorFixture();Actions recursive;recursive.variable("this");recursive.number(1);recursive.op(0x49);recursive.op(0x3e);code.function("recursive",{},recursive);code.reg(1);code.str("valueOf");code.variable("recursive");code.op(0x4f);code.instance("Box",2);code.reg(2);code.number(1);code.op(0x49);StartupLimits limits;limits.callDepth=8;
    CHECK(!runStartup(script(code.bytes),report,limits)&&report.status=="AVM1 call depth budget");
    code=accessorFixture();Actions loop;loop.record(0x99,{0xfb,0xff});code.function("loop",{},loop);code.reg(1);code.str("valueOf");code.variable("loop");code.op(0x4f);code.instance("Box",2);code.reg(2);code.number(1);code.op(0x49);limits={};limits.instructions=100;
    CHECK(!runStartup(script(code.bytes),report,limits)&&report.status=="AVM1 instruction budget");
}
static void constructionChecks(){
    StartupReport report;Actions code,ctor;
    ctor.variable("this");ctor.str("value");ctor.variable("x");ctor.op(0x4f);ctor.number(99);ctor.op(0x3e);code.function("Ctor",{"x"},ctor);code.instance("Object",1);code.reg(1);code.str("factory");code.variable("Ctor");code.op(0x4f);
    code.number(17);code.number(1);code.reg(1);code.str("factory");code.op(0x53);code.member("value");code.op(0x26);
    code.number(23);code.number(1);code.variable("Ctor");code.str("");code.op(0x53);code.member("value");code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"17","23"}));
    // Three constructor levels exercise super ownership independently of a
    // subclass's __constructor__ reference to the same base function.
    Actions base,middle,derived;base.variable("this");base.str("value");base.number(31);base.op(0x4f);base.op(0);
    middle.number(0);middle.variable("super");middle.undefined();middle.op(0x52);middle.op(0x17);middle.op(0);derived=middle;
    code={};code.function("Base",{},base);code.function("Middle",{},middle);code.function("Derived",{},derived);code.variable("Middle");code.variable("Base");code.op(0x69);code.variable("Derived");code.variable("Middle");code.op(0x69);code.instance("Derived",1);code.get(1,"value");code.op(0x26);code.reg(1);code.variable("Base");code.op(0x54);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"31","true"}));
    // A closure retains and updates a parameter after its caller returns.
    Actions maker,increment;increment.str("x");increment.variable("x");increment.op(0x50);increment.op(0x1d);increment.variable("x");increment.op(0x3e);maker.function("",{},increment);maker.op(0x3e);
    code={};code.function("make",{"x"},maker);code.number(4);code.number(1);code.str("make");code.op(0x3d);code.store(1);for(unsigned i=0;i<2;++i){code.number(0);code.reg(1);code.op(0x3d);code.op(0x26);}
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"5","6"}));
    // Interface declarations participate in casts through a derived class.
    Actions empty;empty.op(0);code={};code.function("IEvent",{},empty);code.function("Base",{},empty);code.variable("IEvent");code.number(1);code.variable("Base");code.op(0x2c);code.instance("Base",1);code.reg(1);code.variable("IEvent");code.op(0x54);code.op(0x26);code.variable("IEvent");code.reg(1);code.op(0x2b);code.reg(1);code.op(0x66);code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"true","true"}));
}
static void eventChecks(){
    Actions code,event,key,read;event.variable("this");event.str("_x");event.variable("this");event.member("_x");event.op(0x50);event.op(0x4f);event.op(0);
    key.variable("this");key.str("_y");key.number(0);key.variable("Key");key.str("getCode");key.op(0x52);key.op(0x4f);key.op(0);
    read.variable("_root");read.member("alias");read.str("0");read.op(0x4e);read.op(0x3e);
    code.function("event",{},event);code.function("key",{},key);code.function("read",{},read);code.variable("_root");code.store(1);
    code.reg(1);code.str("onEnterFrame");code.variable("event");code.op(0x4f);code.reg(1);code.str("onKeyDown");code.variable("key");code.op(0x4f);code.reg(1);code.number(1);code.variable("Key");code.str("addListener");code.op(0x52);code.op(0x17);
    code.reg(1);code.str("values");code.number(0);code.op(0x42);code.op(0x4f);code.reg(1);code.str("alias");code.get(1,"values");code.op(0x4f);
    code.variable("read");code.reg(1);code.str("read");code.number(3);code.variable("flash.external.ExternalInterface");code.str("addCallback");code.op(0x52);code.op(0x17);
    MovieRuntime runtime;StartupReport report;std::string error;auto movie=script(code.bytes);movie.frameRate=30*256;StartupLimits limits;limits.objects=512;limits.properties=2048;limits.stringBytes=128000;
    CHECK(runtime.load(movie,error,limits)&&runtime.start(report));
    for(unsigned frame=0;frame<1000;++frame)CHECK(runtime.advance(1./30,report));CHECK(runtime.scene()->get(1)->placement.matrix.x==20000);
    MovieInput input;input.kind=MovieInput::KeyDown;input.code=42;CHECK(runtime.input(input,report)&&runtime.scene()->get(1)->placement.matrix.y==840);
    CHECK(runtime.setArray("_root.values",{MovieValue(std::string("kept reference")),MovieValue(2.)},error));MovieValue value;CHECK(runtime.invoke("read",{},value,report)&&value.type==MovieValue::String&&value.text=="kept reference");
    // A second host event runs with a fresh instruction slice and collection,
    // while the same closure/native clip and callback identities survive.
    CHECK(runtime.invokeMethod("_root.read",{},value,report)&&value.text=="kept reference");
    CHECK(!runtime.setArray("_root.missing",{},error));input.code=256;CHECK(!runtime.input(input,report)&&report.status=="key input range");
}
// for..in gives the newest property first, whatever the names are, and the
// newest clip gets onEnterFrame first. The missions list builds its rows on that.
static void orderChecks(){
    StartupReport report;Actions code;code.instance("Object",1);
    for(auto name:{"200","99","b","a"})code.put(1,name,1);
    code.put(1,"99",2); // a new value keeps the place
    code.reg(1);code.str("200");code.op(0x3a);code.op(0x17);code.put(1,"200",3); // deleted and added again
    code.reg(1);code.op(0x55);for(unsigned i=0;i<5;++i)code.op(0x26);
    CHECK(runStartup(script(code.bytes),report)&&report.traces==std::vector<std::string>({"200","a","b","99","null"}));
    Actions event;event.variable("this");event.member("_name");event.op(0x26);event.op(0);
    code={};code.function("event",{},event);code.variable("_root");code.store(1);
    int depth=3; // the depths go down, so depth order would be the opposite
    for(auto name:{"first","second","third"}){
        code.number(depth--);code.str(name);code.number(2);code.reg(1);code.str("createEmptyMovieClip");code.op(0x52);code.store(2);
        code.reg(2);code.str("onEnterFrame");code.variable("event");code.op(0x4f);
    }
    MovieRuntime runtime;std::string error;auto movie=script(code.bytes);movie.frameRate=30*256;
    CHECK(runtime.load(movie,error)&&runtime.start(report)&&runtime.advance(1./30,report));
    CHECK(report.traces.size()>=3&&std::vector<std::string>(report.traces.end()-3,report.traces.end())==std::vector<std::string>({"third","second","first"}));
}
// Going to a label the clip lacks leaves it alone and the script goes on.
static void labelChecks(){
    StartupReport report;Actions code;code.variable("_root");code.store(1);
    for(auto method:{"gotoAndStop","gotoAndPlay","gotoAndStop"}){code.str("nowhere");code.number(1);code.reg(1);code.str(method);code.op(0x52);code.op(0x17);}
    code.str("after");code.op(0x26);
    MovieRuntime runtime;std::string error;CHECK(runtime.load(script(code.bytes),error)&&runtime.start(report));
    CHECK(report.traces==std::vector<std::string>({"after"})&&report.missingLabels==std::vector<std::string>({"nowhere"})&&runtime.scene()->get(1)->currentFrame==1);
}
// Labels ignore case, but the exact one wins. A goto to nothing stays, and a clip is its path as text.
static void keypadChecks(){
    auto label=[](MovieFile& movie,const char* name){Tag tag{};tag.code=43;tag.offset=movie.bytes.size();movie.bytes.insert(movie.bytes.end(),name,name+std::strlen(name)+1);tag.size=movie.bytes.size()-tag.offset;movie.tags.push_back(tag);tag={};tag.code=1;tag.offset=movie.bytes.size();movie.tags.push_back(tag);};
    auto frameAfter=[&](const char* target,double number=0){
        Actions code;code.variable("_root");code.store(1);if(target)code.str(target);else if(number)code.real(number);else code.variable("nothing");
        code.number(1);code.reg(1);code.str("gotoAndStop");code.op(0x52);code.op(0x17);code.reg(1);code.op(0x26);code.op(0);
        auto movie=script(code.bytes);Tag show{};show.code=1;show.offset=movie.bytes.size();movie.tags.push_back(show);
        label(movie,"other");label(movie,"DENIED");label(movie,"Denied");movie.frameCount=4;movie.frameRate=30*256;
        MovieRuntime runtime;std::string error;StartupReport report;CHECK(runtime.load(movie,error)&&runtime.start(report));
        CHECK(!report.traces.empty()&&report.traces[0]=="_level0");CHECK(runtime.advance(1./30,report));
        return runtime.scene()->get(1)->currentFrame;
    };
    CHECK(frameAfter("denied")==3&&frameAfter("Denied")==4&&frameAfter("OTHER")==2);
    CHECK(frameAfter(nullptr,3.9)==3&&frameAfter(nullptr,.5)==frameAfter(nullptr)); // half a frame is none
}
int main(){
    keypadChecks();
    constructionChecks();
    labelChecks();
    orderChecks();
    eventChecks();
    equalityChecks();
    accessorChecks();
    flagChecks();
    StartupReport report;
    auto movie=script({0x96,10,0,7,2,0,0,0,7,3,0,0,0,0x47,0x26,0});
    CHECK(runStartup(movie,report)&&report.traces.size()==1&&report.traces[0]=="5");
    // Variables, named functions, return values and argument binding.
    movie=script({0x9b,8,0,'f',0,1,0,'x',0,8,0,0x96,3,0,0,'x',0,0x1c,0x3e,
                   0x96,13,0,7,9,0,0,0,7,1,0,0,0,0,'f',0,0x3d,0x26,0});
    CHECK(runStartup(movie,report)&&report.traces[0]=="9");
    // Branches are limited to instruction boundaries and instruction budgets.
    movie=script({0x99,2,0,0xfb,0xff});StartupLimits limits;limits.instructions=20;
    CHECK(!runStartup(movie,report,limits)&&report.status=="AVM1 instruction budget");
    movie=script({0x99,2,0,0xfd,0xff});CHECK(!runStartup(movie,report)&&report.status=="AVM1 branch into operand");
    movie=script({0x96,1,0,2,0x55,0x26,0});CHECK(runStartup(movie,report)&&report.traces==std::vector<std::string>{"null"});
    movie=script({0x96,1,0,3,0x55,0x26,0});CHECK(runStartup(movie,report)&&report.traces==std::vector<std::string>{"null"});
    movie=script({0x50,0});CHECK(!runStartup(movie,report)&&report.status=="AVM1 operand stack underflow");
    movie=script({0x17,0});CHECK(runStartup(movie,report)&&report.emptyDiscards==1);
    movie=script({0x96,2,0,8,0,0});CHECK(!runStartup(movie,report)&&report.status=="constant pool index");
    movie=script({0x96,5,0,0,'b','a','d',0});limits={};limits.stringBytes=1;CHECK(!runStartup(movie,report,limits));
    movie=script({0xff,0,0,0});CHECK(!runStartup(movie,report)&&report.opcode==0xff&&report.offset==0);
    movie=script({0x96,14,0,7,0,0,0,0,0,'M','i','s','s','i','n','g',0,0x3d,0});
    CHECK(runStartup(movie,report)&&report.missingCallables==std::vector<std::string>{"Missing"});
    // Functions capture the defining constant pool, not the caller's new pool.
    movie=script({0x88,6,0,1,0,'o','l','d',0,
      0x9b,6,0,'f',0,0,0,7,0,0x96,2,0,8,0,0x3e,0,
      0x88,6,0,1,0,'n','e','w',0,
      0x96,8,0,7,0,0,0,0,0,'f',0,0x3d,0x26,0});
    CHECK(runStartup(movie,report)&&report.traces[0]=="old");
    // Root code stops at ShowFrame; init code executes before root code.
    movie=script({0x96,3,0,0,'r',0,0x26,0});size_t offset=movie.bytes.size();
    movie.bytes.insert(movie.bytes.end(),{1,0,0x96,3,0,0,'i',0,0x26,0});movie.tags.push_back({59,offset,10,0});
    CHECK(runStartup(movie,report)&&report.initBlocks==1&&report.rootBlocks==1&&report.traces[0]=="i"&&report.traces[1]=="r");
    movie.tags[0].size=SIZE_MAX;CHECK(!runStartup(movie,report));
    uint32_t random=42;limits={};limits.instructions=100;limits.objects=256;limits.properties=1024;limits.stringBytes=16000;
    for(unsigned sample=0;sample<1000;++sample){std::vector<uint8_t> bytes(32);for(auto& byte:bytes){random=random*1664525u+1013904223u;byte=uint8_t(random>>24);}movie=script(std::move(bytes));runStartup(movie,report,limits);}
    std::cout<<"movie startup checks passed\n";
}
