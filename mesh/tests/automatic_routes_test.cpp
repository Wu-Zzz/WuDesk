#include "lan_routes.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
using namespace crossdesk;
using namespace crossdesk::routes;

int main() {
  const std::string local = "192.168.10.40:52888", tail = "100.64.0.2:52999";
  const std::string id = "123456789", key(64,'a'), other(64,'f');
  const Profile p{local,tail,id};
  const Pins pins{{local,key},{tail,key}};
  auto book = Edit("",tail,{"192.168.10.40",tail,id},false);
  for (const auto& entry : {local,tail,id}) {
    auto match = Find(book,entry,{});
    assert(match.local == local && match.tail == tail && match.id == id);
  }
  assert(LinkedIds(book) == std::vector<std::string>{id});
  assert(Edit(book,local,{},true) == "[]");
  assert(!Find("",local,{}).multiple());
  assert(Find("",local,pins).tail == tail);
  assert(Find("",tail,pins).local == local);
  assert(Find("",tail,{{local,other},{tail,key}}).local.empty());
  assert(Find("",tail,{{local,key},{tail,key},{"10.0.0.2:52888",key}}).local.empty());
  for (auto bad : {Profile{"","100.128.0.1",id},Profile{local,tail,"bad"},
                   Profile{"8.8.8.8",tail,id},Profile{"",tail,""},
                   Profile{"","100.64.0.3",id}}) {
    try { Edit(book,"",bad,false); assert(false); } catch (const std::exception&) {}
  }
  const std::vector<lan::Interface> home{{"192.168.10.3",1,24,lan::InterfaceKind::Physical}};
  assert(OnLink(local,home));
  assert(!OnLink("192.168.11.40",home));
  assert(!OnLink("192.168.10.3",home));
  assert(!OnLink(local,{{"192.168.10.1",1,0}}));
  assert(!OnLink(local,{{"192.168.10.1",1,24,lan::InterfaceKind::Tailscale}}));
  auto choose = [&](bool same, bool allowed, bool prefer, std::vector<int> samples) {
    size_t next = 0;
    auto probe = [&](const std::string& address,const std::string& expected,int limit) {
      assert(expected == key);
      assert((same && next == 0) ? address == local : address == tail);
      int ms = samples.at(next++);
      assert(limit <= 2600);
      return ms < 0 ? Choice{} : Choice{address,ms,key};
    };
    auto choice = Plan(p,pins,allowed,prefer,same ? home : std::vector<lan::Interface>{},probe);
    assert(next == samples.size());
    return choice;
  };
  assert(choose(true,true,true,{4}).target == local);
  assert(choose(true,true,true,{-1,32}).target == tail);
  assert(choose(false,true,true,{408,15}).milliseconds == 15);
  assert(choose(false,true,true,{199}).target == tail);
  auto slow = choose(false,true,true,{200,201});
  assert(slow.target == tail && slow.alternate_id == id);
  auto direct = slow;
  direct.ConfirmRelay(false);
  assert(direct.target == tail && direct.pin == key);
  slow.ConfirmRelay(true);
  assert(slow.target == id && slow.pin.empty());
  assert(choose(false,true,true,{-1,-1}).target == id);
  assert(choose(false,false,false,{390,438}).target == tail);
  assert(choose(false,true,false,{380,-1}).target == tail);
  assert(choose(false,false,false,{-1,-1}).target.empty());
  std::cout << "Route bindings, subnet checks, pins, retries and fallback passed\n";
}
