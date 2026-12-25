#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
struct TestCase { std::string name; std::function<void()> fn; };
std::vector<TestCase>& tests();
extern int g_fails;
struct AddTest { AddTest(const char* n, std::function<void()> f) { tests().push_back({n, std::move(f)}); } };
#define TCAT2(a, b) a##b
#define TCAT(a, b) TCAT2(a, b)
#define TEST(name) static void TCAT(tf_, __LINE__)(); static AddTest TCAT(ta_, __LINE__)(name, TCAT(tf_, __LINE__)); static void TCAT(tf_, __LINE__)()
#define CHECK(x) do { if (!(x)) { ++g_fails; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
#define CHECK_NEAR(a, b, tol) do { double A_ = (a), B_ = (b); if (!(std::fabs(A_ - B_) <= (tol))) { ++g_fails; printf("  FAIL %s:%d  %s = %.12g, wanted %.12g\n", __FILE__, __LINE__, #a, A_, B_); } } while (0)
