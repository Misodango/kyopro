// 出典 https://github.com/Misodango/kyopro/blob/main/ahc/tests/cpp/check.hpp
// テスト用の小さなヘッダオンリーのテストフレームワーク (C++20)。
//   TEST(name) { CHECK_EQ(1 + 1, 2); }
// 失敗しても続行する CHECK 系と、そのテストを打ち切る REQUIRE がある。
// 実行: ./test [部分文字列] (名前に含むテストだけ) / ./test --list
// AHC_CHECK_NO_MAIN を定義すると main を作らない。
#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ahc_check {

struct Test {
    const char* name;
    void (*fn)();
};
struct State {
    std::vector<Test> tests;
    int failures_in_test = 0;
    long long checks = 0;
};
inline State& state() {
    static State s;
    return s;
}
struct Registrar {
    Registrar(const char* name, void (*fn)()) { state().tests.push_back({name, fn}); }
};
struct RequireFailed {};

template <class T>
std::string show(const T& v) {
    if constexpr (requires(std::ostream& o, const T& x) { o << x; }) {
        std::ostringstream os;
        os.precision(17);
        os << v;
        return os.str();
    } else {
        return "<unprintable>";
    }
}

inline void fail(const char* file, int line, const std::string& what) {
    ++state().failures_in_test;
    std::cerr << file << ":" << line << ": " << what << std::endl;
}
inline void count() { ++state().checks; }

template <class A, class B, class Op>
bool cmp(const char* file, int line, const char* opname, const char* sa, const char* sb, const A& a,
         const B& b, Op op) {
    count();
    if (op(a, b)) return true;
    fail(file, line, std::string(opname) + "(" + sa + ", " + sb + ") failed: " + show(a) + " vs " + show(b));
    return false;
}

// 環境変数を一時的に変える。value == nullptr なら unset。破棄時に元へ戻す。
class ScopedEnv {
    std::string name_;
    std::optional<std::string> old_;

  public:
    ScopedEnv(const char* name, const char* value) : name_(name) {
        if (const char* o = std::getenv(name)) old_ = o;
        if (value) setenv(name, value, 1);
        else unsetenv(name);
    }
    ScopedEnv(const ScopedEnv&) = delete;
    ScopedEnv& operator=(const ScopedEnv&) = delete;
    ~ScopedEnv() {
        if (old_) setenv(name_.c_str(), old_->c_str(), 1);
        else unsetenv(name_.c_str());
    }
};

// 乱数 seed。環境変数 AHC_TEST_SEED で変えられる。
inline std::uint64_t test_seed() {
    if (const char* s = std::getenv("AHC_TEST_SEED")) return std::strtoull(s, nullptr, 10);
    return 12345;
}

inline int run_all(int argc, char** argv) {
    auto& st = state();
    std::string filter;
    if (argc >= 2) {
        if (std::strcmp(argv[1], "--list") == 0) {
            for (auto& t : st.tests) std::cout << t.name << "\n";
            return 0;
        }
        filter = argv[1];
    }
    int ran = 0, failed = 0;
    for (auto& t : st.tests) {
        if (!filter.empty() && std::string(t.name).find(filter) == std::string::npos) continue;
        ++ran;
        std::cout << "[ RUN  ] " << t.name << std::endl;
        st.failures_in_test = 0;
        auto t0 = std::chrono::steady_clock::now();
        try {
            t.fn();
        } catch (const RequireFailed&) {
        } catch (const std::exception& e) {
            fail(t.name, 0, std::string("uncaught exception: ") + e.what());
        } catch (...) {
            fail(t.name, 0, "uncaught non-std exception");
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (st.failures_in_test == 0) {
            std::cout << "[  OK  ] " << t.name << " (" << static_cast<long long>(ms) << " ms)" << std::endl;
        } else {
            ++failed;
            std::cout << "[ FAIL ] " << t.name << " (" << st.failures_in_test << " failures)" << std::endl;
        }
    }
    std::cout << ran << " tests, " << failed << " failed, " << st.checks << " checks" << std::endl;
    return failed == 0 ? 0 : 1;
}

}  // namespace ahc_check

#define AHC_CHECK_CAT2(a, b) a##b
#define AHC_CHECK_CAT(a, b) AHC_CHECK_CAT2(a, b)
#define TEST(name)                                                                              \
    static void AHC_CHECK_CAT(ahc_test_, name)();                                               \
    static ::ahc_check::Registrar AHC_CHECK_CAT(ahc_reg_, name)(#name, &AHC_CHECK_CAT(ahc_test_, name)); \
    static void AHC_CHECK_CAT(ahc_test_, name)()

#define CHECK(cond)                                                                             \
    do {                                                                                        \
        ::ahc_check::count();                                                                   \
        if (!(cond)) ::ahc_check::fail(__FILE__, __LINE__, "CHECK(" #cond ") failed");          \
    } while (0)
#define CHECK_MSG(cond, msg)                                                                    \
    do {                                                                                        \
        ::ahc_check::count();                                                                   \
        if (!(cond)) {                                                                          \
            std::ostringstream ahc_os_;                                                         \
            ahc_os_ << msg;                                                                     \
            ::ahc_check::fail(__FILE__, __LINE__, "CHECK(" #cond ") failed: " + ahc_os_.str()); \
        }                                                                                       \
    } while (0)
#define REQUIRE(cond)                                                                           \
    do {                                                                                        \
        ::ahc_check::count();                                                                   \
        if (!(cond)) {                                                                          \
            ::ahc_check::fail(__FILE__, __LINE__, "REQUIRE(" #cond ") failed");                 \
            throw ::ahc_check::RequireFailed{};                                                 \
        }                                                                                       \
    } while (0)
#define AHC_CHECK_CMP(NAME, OP, a, b)                                                           \
    ::ahc_check::cmp(__FILE__, __LINE__, NAME, #a, #b, (a), (b),                                \
                     [](const auto& x_, const auto& y_) { return x_ OP y_; })
#define CHECK_EQ(a, b) AHC_CHECK_CMP("CHECK_EQ", ==, a, b)
#define CHECK_NE(a, b) AHC_CHECK_CMP("CHECK_NE", !=, a, b)
#define CHECK_LT(a, b) AHC_CHECK_CMP("CHECK_LT", <, a, b)
#define CHECK_LE(a, b) AHC_CHECK_CMP("CHECK_LE", <=, a, b)
#define CHECK_GT(a, b) AHC_CHECK_CMP("CHECK_GT", >, a, b)
#define CHECK_GE(a, b) AHC_CHECK_CMP("CHECK_GE", >=, a, b)
#define CHECK_NEAR(a, b, eps)                                                                   \
    do {                                                                                        \
        ::ahc_check::count();                                                                   \
        const auto ahc_a_ = (a);                                                                \
        const auto ahc_b_ = (b);                                                                \
        if (!(std::fabs(static_cast<double>(ahc_a_) - static_cast<double>(ahc_b_)) <= (eps)))   \
            ::ahc_check::fail(__FILE__, __LINE__,                                               \
                              "CHECK_NEAR(" #a ", " #b ", " #eps ") failed: " +                 \
                                  ::ahc_check::show(ahc_a_) + " vs " + ::ahc_check::show(ahc_b_)); \
    } while (0)
#define CHECK_THROWS(expr, ExType)                                                              \
    do {                                                                                        \
        ::ahc_check::count();                                                                   \
        bool ahc_ok_ = false;                                                                   \
        try {                                                                                   \
            (void)(expr);                                                                       \
        } catch (const ExType&) {                                                               \
            ahc_ok_ = true;                                                                     \
        } catch (...) {                                                                         \
        }                                                                                       \
        if (!ahc_ok_) ::ahc_check::fail(__FILE__, __LINE__, "CHECK_THROWS(" #expr ", " #ExType ") failed"); \
    } while (0)
#define CHECK_NOTHROW(expr)                                                                     \
    do {                                                                                        \
        ::ahc_check::count();                                                                   \
        try {                                                                                   \
            (void)(expr);                                                                       \
        } catch (const std::exception& ahc_e_) {                                                \
            ::ahc_check::fail(__FILE__, __LINE__,                                               \
                              std::string("CHECK_NOTHROW(" #expr ") threw: ") + ahc_e_.what()); \
        } catch (...) {                                                                         \
            ::ahc_check::fail(__FILE__, __LINE__, "CHECK_NOTHROW(" #expr ") threw");            \
        }                                                                                       \
    } while (0)

using ahc_check::ScopedEnv;
using ahc_check::test_seed;

#ifndef AHC_CHECK_NO_MAIN
int main(int argc, char** argv) { return ahc_check::run_all(argc, argv); }
#endif
