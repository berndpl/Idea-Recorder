// tests [part of a name]    PART=2/4 runs every fourth test from the second on, so that several copies share the work.
#include <cstdlib>
#include <cstring>
#include "tests/check.h"
int main(int argc, char** argv) {
  int bad = 0, ran = 0, part = 1, parts = 1, at = 0;
  if (const char* p = std::getenv("PART")) if (std::sscanf(p, "%d/%d", &part, &parts) != 2 || part < 1 || part > parts) return 2;
  for (auto& t : check::all()) {
    if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
    if (at++ % parts != part - 1) continue;
    const int before = check::failures();
    t.run(), ran++;
    if (check::failures() != before) bad++, std::printf("FAIL %s\n", t.name);
  }
  std::printf("%d tests, %d failed\n", ran, bad);
  return bad || !ran;
}
