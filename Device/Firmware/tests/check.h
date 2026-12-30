// A test is a function that registers itself. No outside test library, so a clean clone needs nothing.
#pragma once
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace check {
struct Test { const char* name; void (*run)(); };
inline std::vector<Test>& all() { static std::vector<Test> v; return v; }
inline int& failures() { static int n = 0; return n; }
struct Register { Register(const char* n, void (*f)()) { all().push_back({n, f}); } };
template <class T> std::string show(const T& v) {
  if constexpr (std::is_enum_v<T>) return std::to_string(int(v));
  else if constexpr (std::is_arithmetic_v<T>) return std::to_string(v);
  else return "\"" + std::string(v) + "\"";
}
}  // namespace check

#define TEST(name) static void name(); static check::Register reg_##name(#name, name); static void name()
#define CHECK(c) do { if (!(c)) { check::failures()++; std::printf("  %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { auto va = (a); decltype(va) vb = (b); if (!(va == vb)) { check::failures()++; \
  std::printf("  %s:%d: %s is %s, expected %s\n", __FILE__, __LINE__, #a, check::show(va).c_str(), check::show(vb).c_str()); } } while (0)
