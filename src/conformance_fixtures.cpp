#include "kariadel/demo.hpp"
namespace kariadel {
namespace {
Json image(){return obj({{"type","image"},{"mimeType","image/png"},{"data","iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC"}});}
Json audio(){return obj({{"type","audio"},{"mimeType","audio/wav"},{"data","UklGRsQAAABXQVZFZm10IBAAAAABAAEAQB8AAIA+AAACABAAZGF0YaAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"}});}
Json text(std::string s){return obj({{"type","text"},{"text",std::move(s)}});}
Json embedded(std::string uri){return obj({{"type","resource"},{"resource",obj({{"uri",std::move(uri)},{"mimeType","text/plain"},{"text","Static test content"}})}});}
Json prompt(Json content){return obj({{"messages",arr({obj({{"role","user"},{"content",std::move(content)}})})}});}
}
void add_conformance_fixtures(Server& server){
    auto schema=obj({{"type","object"},{"additionalProperties",false}});
    server.add_tool("test_simple_text","Static text fixture",schema,[](const Json&){return text_result("Static text test");});
    server.add_tool("test_error_handling","Intentional error fixture",schema,[](const Json&)->Json{throw std::runtime_error("fixture error");});
    server.add_tool("test_image_content","Generated pixel",schema,[](const Json&){return obj({{"content",arr({image()})}});});
    server.add_tool("test_audio_content","Generated silence",schema,[](const Json&){return obj({{"content",arr({audio()})}});});
    server.add_tool("test_embedded_resource","Static resource fixture",schema,[](const Json&){return obj({{"content",arr({embedded("test://embedded-resource")})}});});
    server.add_tool("test_multiple_content_types","Static mixed fixture",schema,[](const Json&){return obj({{"content",arr({text("Mixed"),image(),embedded("test://mixed-content-resource")})}});});
    server.add_resource("test://static-text","Text","Static text fixture","Static test content");
    const unsigned char pixel[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,2,0,0,0,144,119,83,222,0,0,0,12,73,68,65,84,120,156,99,248,207,192,0,0,3,1,1,0,201,254,146,239,0,0,0,0,73,69,78,68,174,66,96,130};
    server.add_binary_resource("test://static-binary","Pixel","Generated image",std::string(reinterpret_cast<const char*>(pixel),sizeof(pixel)),"image/png");
    server.add_prompt("test_simple_prompt","Static prompt",arr(),[](const Json&){return prompt(text("Static prompt"));});
    server.add_prompt("test_prompt_with_arguments","Argument fixture",arr({obj({{"name","arg1"},{"required",true}}),obj({{"name","arg2"},{"required",true}})}),[](const Json& args){return prompt(text(args.text("arg1")+" "+args.text("arg2")));});
    server.add_prompt("test_prompt_with_embedded_resource","Static embedded content",arr({obj({{"name","resourceUri"},{"required",true}})}),[](const Json& args){return prompt(embedded(args.text("resourceUri")));});
    server.add_prompt("test_prompt_with_image","Generated pixel prompt",arr(),[](const Json&){return prompt(image());});
}
}
