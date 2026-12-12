#include "kariadel/json.hpp"
#include <utility>
namespace kariadel {
bool valid_utf8(std::string_view s){
    for(size_t i=0;i<s.size();){
        unsigned c=static_cast<unsigned char>(s[i++]);
        if(c<128)continue;
        unsigned n=0,cp=0,min=0;
        if(c>=0xc2&&c<=0xdf){n=1;cp=c&31;min=128;}
        else if(c>=0xe0&&c<=0xef){n=2;cp=c&15;min=2048;}
        else if(c>=0xf0&&c<=0xf4){n=3;cp=c&7;min=65536;}
        else return false;
        if(i+n>s.size())return false;
        for(unsigned j=0;j<n;++j){unsigned b=static_cast<unsigned char>(s[i++]);if((b&192)!=128)return false;cp=(cp<<6)|(b&63);}
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
    }
    return true;
}
namespace {
void utf8(std::string& out,unsigned c){
    if(c<128)out+=char(c);
    else if(c<2048){out+=char(0xc0|(c>>6));out+=char(0x80|(c&63));}
    else if(c<65536){out+=char(0xe0|(c>>12));out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}
    else {out+=char(0xf0|(c>>18));out+=char(0x80|((c>>12)&63));out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}
}
class Parser {
    std::string_view s;size_t p=0,nodes=0;
    [[noreturn]] void bad(){throw std::runtime_error("invalid JSON");}
    void ws(){while(p<s.size()&&(s[p]==' '||s[p]=='\t'||s[p]=='\r'||s[p]=='\n'))++p;}
    bool eat(char c){if(p<s.size()&&s[p]==c){++p;return true;}return false;}
    bool digit(){return p<s.size()&&s[p]>='0'&&s[p]<='9';}
    unsigned hex(){unsigned x=0;for(int i=0;i<4;++i){if(p>=s.size())bad();char c=s[p++];unsigned h;if(c>='0'&&c<='9')h=c-'0';else if(c>='a'&&c<='f')h=c-'a'+10;else if(c>='A'&&c<='F')h=c-'A'+10;else bad();x=x*16+h;}return x;}
    std::string str(){
        if(!eat('"'))bad();
        std::string o;
        while(p<s.size()){
            unsigned char c=s[p++];
            if(c=='"')return o;
            if(c<32)bad();
            if(c!='\\'){o+=char(c);continue;}
            if(p==s.size())bad();
            switch(s[p++]){
            case '"':o+='"';break;case '\\':o+='\\';break;case '/':o+='/';break;
            case 'b':o+='\b';break;case 'f':o+='\f';break;case 'n':o+='\n';break;case 'r':o+='\r';break;case 't':o+='\t';break;
            case 'u':{unsigned c1=hex();if(c1>=0xd800&&c1<=0xdbff){if(!eat('\\')||!eat('u'))bad();unsigned c2=hex();if(c2<0xdc00||c2>0xdfff)bad();c1=0x10000+((c1-0xd800)<<10)+(c2-0xdc00);}else if(c1>=0xdc00&&c1<=0xdfff)bad();utf8(o,c1);break;}
            default:bad();
            }
        }bad();
    }
    Json num(){size_t start=p;eat('-');if(!eat('0')){if(!digit())bad();while(digit())++p;}if(eat('.')){if(!digit())bad();while(digit())++p;}if(eat('e')||eat('E')){if(!eat('+'))eat('-');if(!digit())bad();while(digit())++p;}return Number{std::string(s.substr(start,p-start))};}
    Json value(unsigned depth){
        if(depth>64||++nodes>100000)bad();
        ws();if(p==s.size())bad();
        if(s[p]=='"')return str();
        if(eat('{')){Json::Object o;ws();if(eat('}'))return o;do{ws();auto k=str();ws();if(!eat(':'))bad();auto v=value(depth+1);if(!o.emplace(std::move(k),std::move(v)).second)bad();ws();}while(eat(','));if(!eat('}'))bad();return o;}
        if(eat('[')){Json::Array a;ws();if(eat(']'))return a;do{a.push_back(value(depth+1));ws();}while(eat(','));if(!eat(']'))bad();return a;}
        if(s.substr(p,4)=="null"){p+=4;return nullptr;}
        if(s.substr(p,4)=="true"){p+=4;return true;}
        if(s.substr(p,5)=="false"){p+=5;return false;}
        if(s[p]=='-'||digit())return num();
        bad();
    }
public:
    explicit Parser(std::string_view input):s(input){}
    Json run(){if(s.size()>1024*1024||!valid_utf8(s))bad();auto v=value(0);ws();if(p!=s.size())bad();return v;}
};
constexpr size_t max_output=1024*1024;
void room(const std::string& out,size_t extra){
    if(out.size()>max_output||extra>max_output-out.size())throw std::runtime_error("JSON output limit");
}
void quote(std::string& out,std::string_view s){
    room(out,s.size());room(out,2);
    if(!valid_utf8(s))throw std::runtime_error("invalid UTF-8 output");
    const char* h="0123456789abcdef";out+='"';
    for(unsigned char c:s){room(out,c<32?6:(c==34||c==92?2:1));if(c=='"'||c=='\\'){out+='\\';out+=char(c);}else if(c<32){out+="\\u00";out+=h[c>>4];out+=h[c&15];}else out+=char(c);}
    room(out,1);out+='"';
}
void emit(std::string& out,const Json& j,unsigned depth,size_t& nodes){
    if(depth>64||++nodes>100000||out.size()>max_output)throw std::runtime_error("JSON output limit");
    if(std::holds_alternative<std::nullptr_t>(j.v)){room(out,4);out+="null";}
    else if(auto p=std::get_if<bool>(&j.v)){room(out,*p?4:5);out+=*p?"true":"false";}
    else if(auto p=std::get_if<Number>(&j.v)){auto checked=Parser(p->lexeme).run();if(!checked.number())throw std::runtime_error("invalid number");room(out,p->lexeme.size());out+=p->lexeme;}
    else if(auto p=std::get_if<std::string>(&j.v))quote(out,*p);
    else if(auto p=std::get_if<Json::Array>(&j.v)){out+='[';bool first=true;for(const auto& x:*p){if(!first)out+=',';first=false;emit(out,x,depth+1,nodes);}out+=']';}
    else {out+='{';bool first=true;for(const auto& [k,v]:j.as_object()){if(!first)out+=',';first=false;quote(out,k);out+=':';emit(out,v,depth+1,nodes);}out+='}';}
}
}
Json parse(std::string_view s){return Parser(s).run();}
std::string dump(const Json& j){std::string out;size_t nodes=0;emit(out,j,0,nodes);if(out.size()>max_output)throw std::runtime_error("JSON output limit");return out;}
}
