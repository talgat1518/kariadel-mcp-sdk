#pragma once
#include <string>
#include <string_view>
#include <map>
#include <vector>
#include <variant>
#include <stdexcept>
#include <cstdint>

namespace kariadel {
struct Number { std::string lexeme; };
struct Json {
    using Object=std::map<std::string,Json>;
    using Array=std::vector<Json>;
    using Value=std::variant<std::nullptr_t,bool,Number,std::string,Array,Object>;
    Value v=nullptr;
    Json()=default;
    Json(std::nullptr_t):v(nullptr){}
    Json(bool x):v(x){}
    Json(int x):v(Number{std::to_string(x)}){}
    Json(Number x):v(std::move(x)){}
    Json(const char* x):v(std::string(x)){}
    Json(std::string x):v(std::move(x)){}
    Json(Array x):v(std::move(x)){}
    Json(Object x):v(std::move(x)){}
    bool object() const {return std::holds_alternative<Object>(v);}
    bool string() const {return std::holds_alternative<std::string>(v);}
    bool number() const {return std::holds_alternative<Number>(v);}
    const Object& as_object() const {return std::get<Object>(v);}
    Object& as_object() {return std::get<Object>(v);}
    const std::string& str() const {return std::get<std::string>(v);}
    const Json* find(std::string_view k) const {
        if(!object())return nullptr;
        auto i=as_object().find(std::string(k));return i==as_object().end()?nullptr:&i->second;
    }
    std::string text(std::string_view k) const {auto p=find(k);return p&&p->string()?p->str():std::string{};}
};
inline Json obj(std::initializer_list<Json::Object::value_type> x={}){return Json::Object(x);}
inline Json arr(std::initializer_list<Json> x={}){return Json::Array(x);}
Json parse(std::string_view input);
std::string dump(const Json& value);
bool valid_utf8(std::string_view input);
}
