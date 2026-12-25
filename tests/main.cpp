#include "test.h"
#include <chrono>
#include <cstring>
std::vector<TestCase>& tests() { static std::vector<TestCase> v; return v; }
int g_fails = 0;
int main(int argc, char** argv) { // an argument runs only tests whose name contains it
  int ran = 0, bad = 0;
  for (auto& t : tests()) {
    if (argc > 1 && t.name.find(argv[1]) == std::string::npos) continue;
    int before = g_fails; auto a = std::chrono::steady_clock::now(); t.fn(); ++ran;
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
    bad += g_fails != before; printf("%s %s (%.0f ms)\n", g_fails == before ? "ok  " : "FAIL", t.name.c_str(), ms); fflush(stdout);
  }
  printf("%d run, %d failed\n", ran, bad); return bad || !ran;
}
