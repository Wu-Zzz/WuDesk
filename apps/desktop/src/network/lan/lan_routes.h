#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>
#include "lan_identity.h"

namespace crossdesk::routes {
using Pins = std::map<std::string, std::string>;
struct Profile {
  std::string local, tail, id;
  bool contains(const std::string& target) const {
    return !target.empty() && (target == local || target == tail || target == id);
  }
  bool multiple() const { return !tail.empty() && (!local.empty() || !id.empty()); }
};
struct Choice {
  std::string target;
  int milliseconds = -1;
  std::string pin;
  std::string alternate_id;
  void ConfirmRelay(bool relay) {
    if (relay && !alternate_id.empty()) {
      target = alternate_id;
      milliseconds = -1;
      pin.clear();
    }
    alternate_id.clear();
  }
};
enum class Kind { Other, Local, Tail };
Kind Classify(const std::string& endpoint);
std::string Canonical(const std::string& input);
std::vector<std::string> LinkedIds(const std::string& book);
Profile Find(const std::string& book, const std::string& target, const Pins& pins);
std::string Edit(const std::string& book, const std::string& original,
                 Profile profile, bool remove);
bool OnLink(const std::string& endpoint, const std::vector<lan::Interface>& interfaces);
using ProbeFn = std::function<Choice(const std::string&, const std::string&, int)>;
Choice Plan(const Profile& profile, const Pins& pins, bool allow_id,
            bool prefer_id_if_slow, const std::vector<lan::Interface>& interfaces,
            const ProbeFn& probe);
// Run only on a worker. No stored password, login or remote control request is sent.
Choice Select(const Profile& profile, const Pins& pins, bool allow_id,
              bool prefer_id_if_slow);
}  // namespace crossdesk::routes
