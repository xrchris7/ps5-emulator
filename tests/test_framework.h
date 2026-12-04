// Copyright (c) 2026 ps5-emulator contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minimal zero-dependency test harness.
//
//   TEST(Suite, Name) { ... }        — registers a test case
//   CHECK_EQ(a, b) / CHECK_TRUE(x)   — record a failure, keep going
//   REQUIRE_EQ(a, b) / REQUIRE_TRUE(x) — abort the current case on failure
//
// Exit code is non-zero when anything failed, so ctest/CI can gate on it.
#pragma once

#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace tf {

struct TestCase {
    std::string suite;
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase> &registry() {
    static std::vector<TestCase> r;
    return r;
}

inline int &failure_count() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char *suite, const char *name, std::function<void()> fn) {
        registry().push_back({suite, name, std::move(fn)});
    }
};

// Thrown by REQUIRE_* to abort the current case.
struct RequireFailure : std::exception {
    const char *what() const noexcept override { return "REQUIRE failed"; }
};

template <typename A, typename B>
void check_eq(const A &a, const B &b, const char *a_text, const char *b_text, const char *file,
              int line) {
    if (!(a == b)) {
        ++failure_count();
        std::cerr << file << ":" << line << ": CHECK_EQ failed: " << a_text << " == " << b_text
                  << " (" << a << " vs " << b << ")\n";
    }
}

inline void check_true(bool value, const char *text, const char *file, int line) {
    if (!value) {
        ++failure_count();
        std::cerr << file << ":" << line << ": CHECK failed: " << text << "\n";
    }
}

inline int run_all() {
    int failed_cases = 0;
    for (const auto &test : registry()) {
        std::cout << "[ RUN ] " << test.suite << "." << test.name << "\n";
        const int before = failure_count();
        try {
            test.fn();
        } catch (const RequireFailure &) {
            std::cerr << "        (case aborted by REQUIRE)\n";
        } catch (const std::exception &e) {
            std::cerr << "        unexpected exception: " << e.what() << "\n";
        }
        const bool ok = failure_count() == before;
        if (!ok) {
            ++failed_cases;
        }
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << test.suite << "." << test.name << "\n";
    }
    std::cout << "\n"
              << (registry().size() - static_cast<size_t>(failed_cases)) << "/" << registry().size()
              << " test cases passed, " << failure_count() << " failed check(s)\n";
    return failed_cases == 0 ? 0 : 1;
}

} // namespace tf

#define TF_CONCAT_IMPL(a, b) a##b
#define TF_CONCAT(a, b) TF_CONCAT_IMPL(a, b)

#define TEST(suite, name)                                                                          \
    static void TF_CONCAT(suite##_##name, _body)();                                                \
    static ::tf::Registrar TF_CONCAT(tf_reg_##suite##_##name,                                      \
                                     _reg)(#suite, #name, TF_CONCAT(suite##_##name, _body));       \
    static void TF_CONCAT(suite##_##name, _body)()

#define CHECK_EQ(a, b) ::tf::check_eq((a), (b), #a, #b, __FILE__, __LINE__)
#define CHECK_TRUE(x) ::tf::check_true(static_cast<bool>(x), #x, __FILE__, __LINE__)
#define CHECK_FALSE(x) ::tf::check_true(!static_cast<bool>(x), "!(" #x ")", __FILE__, __LINE__)

#define REQUIRE_EQ(a, b)                                                                           \
    do {                                                                                           \
        if (!((a) == (b))) {                                                                       \
            ++::tf::failure_count(); /* aborted cases must still count as failures */              \
            std::cerr << __FILE__ << ":" << __LINE__ << ": REQUIRE_EQ failed: " #a " == " #b " ("  \
                      << (a) << " vs " << (b) << ")\n";                                            \
            throw ::tf::RequireFailure{};                                                          \
        }                                                                                          \
    } while (false)

#define REQUIRE_TRUE(x)                                                                            \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++::tf::failure_count(); /* aborted cases must still count as failures */              \
            std::cerr << __FILE__ << ":" << __LINE__ << ": REQUIRE failed: " #x "\n";              \
            throw ::tf::RequireFailure{};                                                          \
        }                                                                                          \
    } while (false)
