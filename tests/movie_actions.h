#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>
// Original AVM1 fixtures assembled here rather than extracted from a movie.
struct Actions {
    std::vector<uint8_t> bytes;
    static void word(std::vector<uint8_t>& out,size_t n){out.push_back(uint8_t(n));out.push_back(uint8_t(n>>8));}
    static void text(std::vector<uint8_t>& out,const std::string& value){out.insert(out.end(),value.begin(),value.end());out.push_back(0);}
    void op(uint8_t code){bytes.push_back(code);}
    void record(uint8_t code,const std::vector<uint8_t>& body){op(code);word(bytes,body.size());bytes.insert(bytes.end(),body.begin(),body.end());}
    void str(const std::string& value){std::vector<uint8_t> body{0};text(body,value);record(0x96,body);}
    void number(int32_t value){std::vector<uint8_t> body{7};for(unsigned i=0;i<4;++i)body.push_back(uint8_t(uint32_t(value)>>(i*8)));record(0x96,body);}
    void real(double value){uint64_t bits;std::memcpy(&bits,&value,8);std::vector<uint8_t> body{6};for(unsigned shift:{32u,0u})for(unsigned i=0;i<4;++i)body.push_back(uint8_t(bits>>(shift+i*8)));record(0x96,body);}
    void boolean(bool value){record(0x96,{5,uint8_t(value)});}
    void null(){record(0x96,{2});}void undefined(){record(0x96,{3});}
    void variable(const std::string& name){str(name);op(0x1c);}
    void reg(uint8_t index){record(0x96,{4,index});}
    void store(uint8_t index){record(0x87,{index});op(0x17);}
    void member(const std::string& name){str(name);op(0x4e);}
    void function(const std::string& name,std::initializer_list<std::string> params,const Actions& body){std::vector<uint8_t> header;text(header,name);word(header,params.size());for(const auto& param:params)text(header,param);word(header,body.bytes.size());record(0x9b,header);bytes.insert(bytes.end(),body.bytes.begin(),body.bytes.end());}
    void instance(const std::string& constructor,uint8_t index){number(0);str(constructor);op(0x40);store(index);}
    void get(uint8_t receiver,const std::string& name){reg(receiver);member(name);}
    void put(uint8_t receiver,const std::string& name,int32_t value){reg(receiver);str(name);number(value);op(0x4f);}
    void add(uint8_t receiver,const std::string& name,const std::string& getter,const std::string& setter){if(setter.empty())null();else variable(setter);variable(getter);str(name);number(3);reg(receiver);str("addProperty");op(0x52);}
    void flags(uint8_t receiver,const char* names,unsigned set,unsigned clear=0,bool omitClear=false){if(!omitClear)number(clear);number(set);if(names)str(names);else null();reg(receiver);number(omitClear?3:4);str("ASSetPropFlags");op(0x3d);op(0x17);}
};
