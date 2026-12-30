// The saved Wi-Fi networks (REQ-SET-3 to 5). Kept as one value in the settings store: replacing that value
// is a single safe step, so a power cut leaves the old or the new set, and a removed password is gone with it.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace model {

constexpr size_t kMaxNetworks = 5;
struct SavedNetwork { std::string name, password; bool operator==(const SavedNetwork&) const = default; };
enum class NetworkCheck : uint8_t { Ok, Invalid, Full };

// Lengths are bytes, as on the air and in the app. Control characters are refused: a line feed separates
// name and password over Bluetooth, and a name is shown as one line.
bool validNetworkName(std::string_view name);
bool validNetworkPassword(std::string_view password);

class Networks {
 public:
  const std::vector<SavedNetwork>& all() const { return list_; }     // the one used last comes first
  const SavedNetwork* find(std::string_view name) const;
  NetworkCheck check(std::string_view name, std::string_view password) const;
  // The password to join with: an empty one means the saved one, if the network is known.
  std::string passwordFor(std::string_view name, std::string_view given) const;
  bool put(std::string_view name, std::string_view password, bool used);  // false: check() is not Ok
  void used(std::string_view name);
  bool remove(std::string_view name);

  std::string pack() const;
  static Networks unpack(std::string_view stored);                   // damaged: none

 private:
  std::vector<SavedNetwork> list_;
};

}  // namespace model
