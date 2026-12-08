#include "lan_identity.h"
#include <iostream>
#include <cassert>
#include <fstream>
using namespace crossdesk::lan;
int main(int argc,char**argv){
 assert(argc==2);
 auto ip=std::string("100.64.1.2");
 auto a=ParseEndpoint(ip);
 assert(a==ParseEndpoint(ip+":52888") && a.second==52888);
 assert(ParseEndpoint(ip+":52889").second==52889);
 assert(ParseEndpoint("test.example.com").second==52888);
 assert(ParseEndpoint("[fd7a:115c:a1e0::1234]").second==52888);
 std::cout<<"implicit and explicit 52888, custom port, domain and IPv6 passed"<<std::endl;
 std::filesystem::path dir(argv[1]);
 assert(!std::filesystem::exists(dir));
 Identity initial(dir);initial.Load();assert(initial.PortFor(kAllInterfaces)==52888);
 auto path=dir/"identity.json";
 auto data=nlohmann::json::parse(std::ifstream(path));
 for(auto v:{52889u,52990u}){
  data["settings"]={{"version",2},{"ports",{{"::",v}}}};
  std::ofstream(path)<<data.dump();
  Identity updated(dir);updated.Load();assert(updated.PortFor(kAllInterfaces)==(v==52889u?52888u:v));
  updated.SaveSettings(kAllInterfaces,52889);
  Identity reloaded(dir);reloaded.Load();assert(reloaded.PortFor(kAllInterfaces)==52889);
 }
 std::cout<<"listener migration and explicit settings passed"<<std::endl;
}
