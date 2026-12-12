#include "kariadel/schema.hpp"
#include <algorithm>
#include <charconv>
#include <set>
namespace kariadel {
namespace {
size_t limit(const Json& j){
    if(!j.number())throw std::invalid_argument("schema bound must be a nonnegative integer");
    auto s=std::get<Number>(j.v).lexeme;size_t n=0;auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||n>1048576)throw std::invalid_argument("schema bound invalid");
    return n;
}
bool array(const Json& j){return std::holds_alternative<Json::Array>(j.v);}
bool boolean(const Json& j){return std::holds_alternative<bool>(j.v);}
bool null(const Json& j){return std::holds_alternative<std::nullptr_t>(j.v);}
void check(const Json& s,unsigned depth){
    if(depth>16||!s.object())throw std::invalid_argument("invalid schema");
    auto type=s.text("type");
    if(type!="object"&&type!="array"&&type!="string"&&type!="boolean"&&type!="null"&&type!="number")throw std::invalid_argument("unsupported schema type");
    for(const auto& [k,v]:s.as_object()){
        if(k=="type")continue;
        if(k=="description"||k=="title"){if(!v.string())throw std::invalid_argument("invalid annotation");continue;}
        if(k=="properties"&&type=="object"){
            if(!v.object())throw std::invalid_argument("invalid properties");
            for(const auto& [name,sub]:v.as_object()){if(name.empty())throw std::invalid_argument("empty property");check(sub,depth+1);}
        }else if(k=="required"&&type=="object"){
            if(!array(v))throw std::invalid_argument("invalid required");
            std::set<std::string> keys;
            auto props=s.find("properties");
            for(const auto& x:std::get<Json::Array>(v.v))if(!x.string()||!keys.insert(x.str()).second||!props||!props->find(x.str()))throw std::invalid_argument("required must name declared property");
        }else if(k=="additionalProperties"&&type=="object"){
            if(!boolean(v))throw std::invalid_argument("only boolean additionalProperties is supported");
        }else if(k=="items"&&type=="array")check(v,depth+1);
        else if((k=="maxItems"||k=="minItems")&&type=="array")limit(v);
        else if((k=="maxLength"||k=="minLength")&&type=="string")limit(v);
        else throw std::invalid_argument("unsupported schema keyword: "+k);
    }
    auto lo=s.find(type=="array"?"minItems":"minLength");auto hi=s.find(type=="array"?"maxItems":"maxLength");
    if(lo&&hi&&limit(*lo)>limit(*hi))throw std::invalid_argument("inconsistent limits");
}
bool within(const Json& s,size_t n,const char* lo,const char* hi){auto a=s.find(lo),b=s.find(hi);return (!a||n>=limit(*a))&&(!b||n<=limit(*b));}
bool match(const Json& s,const Json& v){
    auto type=s.text("type");
    if(type=="object"){
        if(!v.object())return false;
        if(auto req=s.find("required"))for(const auto& x:std::get<Json::Array>(req->v))if(!v.find(x.str()))return false;
        auto props=s.find("properties"),extra=s.find("additionalProperties");
        for(const auto& [k,x]:v.as_object()){
            auto sub=props?props->find(k):nullptr;
            if(sub){if(!match(*sub,x))return false;}
            else if(extra&&!std::get<bool>(extra->v))return false;
        }
        return true;
    }
    if(type=="array"){
        if(!array(v))return false;
        const auto& values=std::get<Json::Array>(v.v);
        if(!within(s,values.size(),"minItems","maxItems"))return false;
        if(auto sub=s.find("items"))for(const auto& x:values)if(!match(*sub,x))return false;
        return true;
    }
    if(type=="string"){
        if(!v.string()||!valid_utf8(v.str()))return false;
        size_t n=0;for(unsigned char c:v.str())if((c&192)!=128)++n;
        return within(s,n,"minLength","maxLength");
    }
    if(type=="number")return v.number();
    if(type=="boolean")return boolean(v);
    return type=="null"&&null(v);
}
}
void check_input_schema(const Json& s){check(s,0);if(s.text("type")!="object")throw std::invalid_argument("tool root schema must be object");}
bool matches_input_schema(const Json& s,const Json& v){
    try{check_input_schema(s);return match(s,v);}
    catch(const std::invalid_argument&){return false;}
}
}
