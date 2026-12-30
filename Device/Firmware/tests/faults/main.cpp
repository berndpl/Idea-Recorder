// Power cuts at EVERY sector write (rubric 7.1): build-host/faults --out faults.json [--only name] [--jobs n]
// Or a card to look at with tools/fatcheck.py, with six invented notes: build-host/faults --card card.img
// Everything is simulated. FatFs and the library have global state, so the work is shared between processes.
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "tests/support/cuts.h"

using namespace cardtest;

namespace {
std::string quoted(const std::string& s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += uint8_t(c) < 32 ? ' ' : c;
  }
  return out + "\"";
}
struct Counts { uint64_t v[17]; char examples[1500]; };
void send(int to, const Result& r) {
  Counts c{};
  uint64_t v[] = {r.writes, r.cuts, r.secondCuts, r.halfWritten, r.lostWrite, r.mostLost, r.mostRecovery, 1};
  std::memcpy(c.v, v, sizeof v);
  std::memcpy(c.v + 8, r.failures, sizeof r.failures);
  std::string all;
  for (const auto& e : r.examples) all += e + "\n";
  std::strncpy(c.examples, all.c_str(), sizeof c.examples - 1);
  if (write(to, &c, sizeof c) != long(sizeof c)) _exit(3);
}
}  // namespace

int main(int argc, char** argv) {
  const char *out = nullptr, *only = nullptr;
  uint32_t jobs = std::max(3u, std::thread::hardware_concurrency()) - 2;
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!std::strcmp(argv[i], "--out")) out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--only")) only = argv[i + 1];
    else if (!std::strcmp(argv[i], "--jobs")) jobs = uint32_t(std::max(1, std::atoi(argv[i + 1])));
    else if (!std::strcmp(argv[i], "--card")) return cardWithNotes(6, {.megabytes = 48, .sectorsPerCluster = 1}).save(argv[i + 1]) ? 0 : 3;
    else { std::fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }
  }
  std::string json = "{\n  \"simulated\": true,\n  \"rules\": \"docs/RUBRIC.md 7.1, I1 to I8; I0 is the run without a cut\",\n  \"scenarios\": [";
  uint64_t bad = 0, points = 0, count = 0;
  for (const Scenario& s : scenarios()) {
    if (only && s.name.find(only) == s.name.npos) continue;
    const auto began = std::chrono::steady_clock::now();
    std::vector<int> from;
    std::fflush(stdout);
    for (uint32_t j = 0; j < jobs; j++) {
      int pipes[2];
      if (pipe(pipes)) return 3;
      if (!fork()) {
        send(pipes[1], cutEverywhere(s, {.part = j, .parts = jobs}));
        _exit(0);
      }
      close(pipes[1]);
      from.push_back(pipes[0]);
    }
    Result r;
    r.name = s.name;
    uint32_t heard = 0;
    Counts c;
    for (int pipe : from) {
      size_t got = 0;
      for (long n; got < sizeof c && (n = read(pipe, reinterpret_cast<char*>(&c) + got, sizeof c - got)) > 0;) got += size_t(n);
      close(pipe);
      if (got < sizeof c) continue;
      heard++;
      r.writes = c.v[0], r.cuts += c.v[1], r.secondCuts += c.v[2], r.halfWritten += c.v[3], r.lostWrite += c.v[4];
      r.mostLost = std::max(r.mostLost, uint32_t(c.v[5])), r.mostRecovery = std::max(r.mostRecovery, uint32_t(c.v[6]));
      for (int i = 0; i < 9; i++) r.failures[i] += c.v[8 + i];
      for (char* e = std::strtok(c.examples, "\n"); e; e = std::strtok(nullptr, "\n")) if (r.examples.size() < 12) r.examples.push_back(e);
    }
    int status = 0;
    while (wait(&status) > 0) if (status) r.failures[0]++;
    if (heard != jobs) r.failures[0]++, r.examples.push_back("a process ended early");
    if (r.cuts != r.writes + 1) r.failures[0]++, r.examples.push_back("not every write was cut");
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    bad += r.failed(), points += r.cuts + r.secondCuts + r.halfWritten + r.lostWrite;
    std::printf("%-30s %5llu writes %5llu cuts %6llu second %5llu half %3llu lost: %llu failures, %.1f s\n", r.name.c_str(), (unsigned long long)r.writes,
                (unsigned long long)r.cuts, (unsigned long long)r.secondCuts, (unsigned long long)r.halfWritten, (unsigned long long)r.lostWrite, (unsigned long long)r.failed(), seconds);
    for (const auto& e : r.examples) std::printf("    %s\n", e.c_str());
    json += std::string(count++ ? "," : "") + "\n    {\"name\": " + quoted(r.name) + ", \"sector_writes\": " + std::to_string(r.writes) + ", \"cut_points\": " + std::to_string(r.cuts) +
            ", \"second_cuts_during_recovery\": " + std::to_string(r.secondCuts) + ", \"half_written_sector\": " + std::to_string(r.halfWritten) +
            ", \"lost_last_write_after_success\": " + std::to_string(r.lostWrite) + ", \"most_recovery_writes\": " + std::to_string(r.mostRecovery) +
            ", \"most_lost_clusters\": " + std::to_string(r.mostLost) + ", \"failures\": {";
    for (int i = 0; i < 9; i++) json += std::string(i ? ", " : "") + "\"I" + std::to_string(i) + "\": " + std::to_string(r.failures[i]);
    json += "}, \"examples\": [";
    for (size_t i = 0; i < r.examples.size(); i++) json += (i ? ", " : "") + quoted(r.examples[i]);
    json += "]}";
  }
  json += "\n  ],\n  \"states_checked\": " + std::to_string(points) + ",\n  \"failures\": " + std::to_string(bad) + "\n}\n";
  if (out) {
    FILE* f = std::fopen(out, "w");
    if (!f || std::fputs(json.c_str(), f) < 0 || std::fclose(f)) { std::fprintf(stderr, "cannot write %s\n", out); return 3; }
  }
  std::printf("simulated: %llu states, %llu failures\n", (unsigned long long)points, (unsigned long long)bad);
  return bad || !count;
}
