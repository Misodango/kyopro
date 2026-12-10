// check.hpp 自身のテスト。
#include "check.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>

struct NoPrint {
    int v;
    bool operator==(const NoPrint& o) const { return v == o.v; }
};

TEST(compare_ints) {
    CHECK(1 + 1 == 2);
    CHECK_EQ(1 + 1, 2);
    CHECK_NE(1, 2);
    CHECK_LT(1, 2);
    CHECK_LE(2, 2);
    CHECK_GT(3, 2);
    CHECK_GE(2, 2);
    CHECK_MSG(true, "never shown " << 1);
}

TEST(compare_strings_and_unprintable) {
    CHECK_EQ(std::string("abc"), std::string("abc"));
    CHECK_NE(std::string("abc"), "abd");
    CHECK_EQ(NoPrint{3}, NoPrint{3});
    CHECK_EQ(ahc_check::show(NoPrint{1}), "<unprintable>");
    CHECK_EQ(ahc_check::show(42), "42");
}

TEST(near_and_doubles) {
    CHECK_NEAR(0.1 + 0.2, 0.3, 1e-12);
    CHECK_NEAR(1, 1.0005, 1e-3);
    CHECK_EQ(0.5, 0.5);
}

TEST(throws) {
    CHECK_THROWS(throw std::runtime_error("x"), std::runtime_error);
    CHECK_THROWS(std::string().at(1), std::out_of_range);
    CHECK_NOTHROW(std::string("a").at(0));
}

TEST(scoped_env) {
    setenv("AHC_FW_TEST_VAR", "outer", 1);
    {
        ScopedEnv e("AHC_FW_TEST_VAR", "inner");
        CHECK_EQ(std::string(std::getenv("AHC_FW_TEST_VAR")), "inner");
        {
            ScopedEnv u("AHC_FW_TEST_VAR", nullptr);
            CHECK(std::getenv("AHC_FW_TEST_VAR") == nullptr);
        }
        CHECK_EQ(std::string(std::getenv("AHC_FW_TEST_VAR")), "inner");
    }
    CHECK_EQ(std::string(std::getenv("AHC_FW_TEST_VAR")), "outer");
    {
        ScopedEnv e("AHC_FW_TEST_UNSET", "v");
        CHECK(std::getenv("AHC_FW_TEST_UNSET") != nullptr);
    }
    CHECK(std::getenv("AHC_FW_TEST_UNSET") == nullptr);
    unsetenv("AHC_FW_TEST_VAR");
}

TEST(seed_default) {
    ScopedEnv e("AHC_TEST_SEED", nullptr);
    CHECK_EQ(test_seed(), 12345u);
    ScopedEnv f("AHC_TEST_SEED", "7");
    CHECK_EQ(test_seed(), 7u);
}

TEST(require_stops_test) {
    int reached = 0;
    auto body = [&] {
        REQUIRE(true);
        reached = 1;
    };
    body();
    CHECK_EQ(reached, 1);
}
