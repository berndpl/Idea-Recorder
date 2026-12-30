// Long random input. Usage: fuzz [seconds, default 60] [seed]
#include <chrono>
#include <cstdio>

#include "tests/support/fuzz.h"

int main(int argc, char** argv) {
  const int seconds = argc > 1 ? std::atoi(argv[1]) : 60;
  const uint32_t seed = argc > 2 ? uint32_t(std::atoi(argv[2])) : std::random_device()();
  std::printf("seed %u\n", seed), std::fflush(stdout);
  support::Fuzz fuzz(seed);
  uint64_t rounds = 0;
  for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds); std::chrono::steady_clock::now() < end; rounds++)
    if (const char* wrong = fuzz.round()) return std::printf("round %llu: %s\n", (unsigned long long)rounds, wrong), 1;
  std::printf("%llu rounds, nothing found\n", (unsigned long long)rounds);
  return 0;
}
