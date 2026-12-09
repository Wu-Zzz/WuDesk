#include "lan_identity.h"
#include <cassert>
#include <iostream>
using namespace crossdesk::lan;
int main() {
    using K = InterfaceKind;
    const std::vector<Interface> all{
        {"169.254.83.107", 1, 16, K::Physical},
        {"172.19.224.1", 2, 20, K::Other},
        {"100.64.1.2", 3, 32, K::Tailscale},
        {"fe80::1%4", 4, 64, K::Physical},
        {"172.19.4.10", 5, 24, K::Physical},
        {"192.168.1.2", 6, 24, K::Physical}};
    auto visible = PickerInterfaces(all);
    assert(all.size() == 6 && visible.size() == 4);
    assert(visible[0].address == "172.19.4.10");
    assert(visible[1].address == "192.168.1.2");
    assert(visible[2].kind == K::Tailscale && visible[3].address == "172.19.224.1");
    assert(PickerInterfaces({all[0], all[3]}).empty());
    assert(PickerInterfaces({all[1]}).size() == 1);
    for (const auto& item : PickerInterfaces(LocalIpInterfaces()))
        std::cout << "Visible interface type " << static_cast<int>(item.kind) << std::endl;
}
