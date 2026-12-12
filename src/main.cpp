#include "kariadel/demo.hpp"
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace kariadel;
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--version"){std::cout<<"KariAdel Native MCP 0.5.0-alpha\n";return 0;}
    if(argc!=1){std::cerr<<"Usage: kariadel-mcp [--version]\n";return 2;}
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    auto server=demo_server();
    // Limit memory even when the peer never sends a newline.
    std::string line;line.reserve(4096);bool overflow=false;
    auto flush=[&]{if(overflow){std::cerr<<"Input frame exceeds 1 MiB\n";auto r=server.dispatch("{");if(r)std::cout<<*r<<'\n'<<std::flush;}
        else if(!line.empty()){auto r=server.dispatch(line);if(r)std::cout<<*r<<'\n'<<std::flush;}
        line.clear();overflow=false;};
    for(char c;std::cin.get(c);){if(c=='\n')flush();else if(!overflow){if(line.size()==1024*1024){overflow=true;line.clear();}else line+=c;}}
    if(overflow||!line.empty())flush();
    return 0;
}
