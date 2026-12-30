// What the independent code review found, each as the hands or the network cause it.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <thread>

#include "tests/check.h"
#include "tests/device/kit.h"

using kit::Kit;

namespace {
int dial(Kit& k) {
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(k.d.net_.localPort(80))), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a)) return ::close(fd), -1;
  return fd;
}
std::string post(Kit& k, const std::string& path, const char* method = "POST") {
  const int fd = dial(k);
  if (fd < 0) return "no connection";
  const std::string s = std::string(method) + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
  ::send(fd, s.data(), s.size(), 0);
  std::string out;
  for (int i = 0; i < 300; i++) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    k.d.run(5);
    pollfd p{fd, POLLIN, 0};
    if (::poll(&p, 1, 0) <= 0) continue;
    char b[2048];
    const auto n = ::recv(fd, b, sizeof b, 0);
    if (n <= 0) break;
    out.append(b, size_t(n));
  }
  ::close(fd);
  return out;
}
void ready(Kit& k) {
  k.network("Harbour", "password1"), k.key("sk-invented-key-1234");
  k.set([](model::Settings& s) { s.consent = model::Consent::Yes; });
  CHECK(k.on());
  k.d.run(6000);
}
void settings(Kit& k, int row) {                     // opens the row of the main list
  k.other(500), k.d.run(600);
  for (int i = 0; i < row; i++) k.other(), k.d.run(300);
  k.select();
}
}  // namespace

TEST(REQ_DEL_a_recording_made_during_delete_all_stays) {
  for (int count : {20, 120}) for (int gap : {100, 600}) {
    Kit k(count);
    CHECK(k.on());
    settings(k, 11), k.d.run(1000);
    k.other(), k.d.run(400), k.select();
    const int64_t asked = k.d.nowMs();
    k.d.run(gap), k.twice(true);
    CHECK(k.d.until([&] { return k.d.audio_.capturing(); }, 3000));
    CHECK(k.d.nowMs() - asked < gap + 1500);         // hundreds of notes do not hold it up
    k.d.run(2500), k.select(), k.d.run(20000);
    CHECK_EQ(k.value("notes"), 1);
  }
}

TEST(the_note_menu_has_no_manual_transcribe_or_empty_details_row) {
  for (const auto state : {model::TextState::Failed, model::TextState::NoSpeech}) {
    auto v = kit::notes(3);
    v[0].text = "", v[0].title = "", v[0].insights = false, v[0].state = state;
    Kit k(v);
    ready(k);
    k.other(), k.settle(), k.select(), k.settle();
    k.twice(false), k.d.run(400);                   // Go from Back to the last row, Delete.
    CHECK_EQ(k.value("focus"), 2);
    CHECK(post(k, "/api/openai-key/remove").starts_with("HTTP/1.1 200"));
    k.d.run(1000);
    CHECK_EQ(k.value("focus"), 2);
    k.select(), k.d.run(500);
    CHECK_EQ(k.value("notes"), 2);
  }
}

TEST(the_app_learns_what_formatting_cost) {
  auto notes = kit::notes(2);                        // newest first
  for (auto& n : notes) n.text = "An invented thought about the garden wall.", n.formatted = "# Garden wall";
  notes[0].formattedCost = 350'000;                  // the other one as from an older version: not known
  Kit k(notes);
  ready(k);
  CHECK(k.d.until([&] { return k.value("wifi") == 1 && k.d.net_.localPort(80); }, 60000, 500));
  const std::string list = post(k, "/api/notes?offset=0&limit=50", "GET");
  const size_t first = list.find("\"markdown\":{\"model\":\"gpt-6-luna\",\"estimatedCostUSD\":0.00035}");
  CHECK(first != std::string::npos);
  CHECK(list.find("\"markdown\":{\"model\":\"gpt-6-luna\"}") != std::string::npos);
  if (first == std::string::npos) std::printf("  %s\n", list.c_str());
}

TEST(REQ_LOC_5_a_lost_card_also_ends_connect_and_radio) {
  for (int row : {8, 3}) {
    Kit k(3);
    ready(k);
    settings(k, row), k.d.run(3000);
    k.d.card_.present = false, k.d.run(12000), k.d.card_.present = true, k.d.run(12000);
    CHECK_EQ(k.value("place"), 0);
    k.phoneSends('P', std::string(1, '\1')), k.d.run(500);
    CHECK_EQ(k.value("ble"), 0);                     // a stranger's phone cannot pair on Home
    CHECK(k.d.net_.localPort(80) != 0);              // sync is back
    const size_t heard = k.d.audio_.played.size();
    k.other(), k.d.run(1500);
    CHECK(k.d.audio_.played.size() > heard);         // so is the sound
  }
}

TEST(REQ_PWR_3_connections_without_a_request_do_not_keep_it_awake) {
  Kit k(3);
  ready(k);
  std::vector<int> open;
  const int64_t t = k.d.nowMs();
  while (!k.d.asleep() && k.d.nowMs() - t < 400 * 1000) {
    if (const int fd = dial(k); fd >= 0) open.push_back(fd);
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    k.d.run(5000);
  }
  CHECK(k.d.asleep() && !open.empty());
  for (int fd : open) ::close(fd);
}
