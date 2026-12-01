// A tiny test harness for the Qt-free tests (doctest isn't installed here):
//   TEST_CASE(name) { CHECK(cond); CHECK_EQ(a, b); REQUIRE(cond); }
// Each case runs on its own; a failed CHECK records and goes on, a failed REQUIRE ends the case.
// main(): run every case (or those named on the command line); exit status 1 on any failure.
#pragma once

#include <concepts>
#include <cstdio>
#include <exception>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace harness {

struct Case {
    const char *name;
    void (*fn)();
};

inline std::vector<Case> &registry()
{
    static std::vector<Case> cases;
    return cases;
}

struct Registrar {
    Registrar(const char *name, void (*fn)()) { registry().push_back({name, fn}); }
};

struct RequireFailed {};

inline int &failures()
{
    static int n = 0;
    return n;
}
inline int &checks()
{
    static int n = 0;
    return n;
}

template <typename T>
std::string show(const T &v)
{
    if constexpr (std::is_same_v<T, bool>)
        return v ? "true" : "false";
    else if constexpr (std::is_enum_v<T>)
        return std::to_string(static_cast<long long>(v));
    else if constexpr (std::is_convertible_v<const T &, std::string_view>) {
        std::string s(static_cast<std::string_view>(v));
        std::string out = "\"";
        for (unsigned char c : s) {
            if (c < 0x20 || c == 0x7f)
                out += std::format("\\x{:02x}", c);
            else
                out += char(c);
        }
        return out + "\"";
    } else if constexpr (std::formattable<T, char>)
        return std::format("{}", v);
    else
        return "<value>";
}

inline void fail(const char *file, int line, const std::string &what)
{
    ++failures();
    std::fprintf(stderr, "    FAIL %s:%d: %s\n", file, line, what.c_str());
}

} // namespace harness

#define HARNESS_CAT2(a, b) a##b
#define HARNESS_CAT(a, b) HARNESS_CAT2(a, b)

#define TEST_CASE(name)                                                                      \
    static void name();                                                                      \
    static const ::harness::Registrar HARNESS_CAT(harness_reg_, name)(#name, &name);         \
    static void name()

#define CHECK(cond)                                                                          \
    do {                                                                                     \
        ++::harness::checks();                                                               \
        if (!(cond))                                                                         \
            ::harness::fail(__FILE__, __LINE__, "CHECK(" #cond ")");                         \
    } while (0)

#define CHECK_MSG(cond, msg)                                                                 \
    do {                                                                                     \
        ++::harness::checks();                                                               \
        if (!(cond))                                                                         \
            ::harness::fail(__FILE__, __LINE__, std::string("CHECK(" #cond ") ") + (msg));   \
    } while (0)

#define CHECK_EQ(a, b)                                                                       \
    do {                                                                                     \
        ++::harness::checks();                                                               \
        const auto harness_a = (a); /* copies: (b) may be a ref into a temporary */          \
        const auto harness_b = (b);                                                          \
        if (!(harness_a == harness_b))                                                       \
            ::harness::fail(__FILE__, __LINE__,                                              \
                            std::string("CHECK_EQ(" #a ", " #b ")\n      got:      ")        \
                                + ::harness::show(harness_a) + "\n      expected: "          \
                                + ::harness::show(harness_b));                               \
    } while (0)

#define REQUIRE(cond)                                                                        \
    do {                                                                                     \
        ++::harness::checks();                                                               \
        if (!(cond)) {                                                                       \
            ::harness::fail(__FILE__, __LINE__, "REQUIRE(" #cond ")");                       \
            throw ::harness::RequireFailed{};                                                \
        }                                                                                    \
    } while (0)

#define HARNESS_MAIN()                                                                       \
    int main(int argc, char **argv)                                                          \
    {                                                                                        \
        int failedCases = 0, ran = 0;                                                        \
        for (const auto &c : ::harness::registry()) {                                        \
            if (argc > 1) {                                                                  \
                bool wanted = false;                                                         \
                for (int i = 1; i < argc; ++i)                                               \
                    wanted = wanted || std::string_view(argv[i]) == c.name;                  \
                if (!wanted)                                                                 \
                    continue;                                                                \
            }                                                                                \
            ++ran;                                                                           \
            const int before = ::harness::failures();                                        \
            try {                                                                            \
                c.fn();                                                                      \
            } catch (const ::harness::RequireFailed &) {                                     \
            } catch (const std::exception &e) {                                              \
                ::harness::fail(__FILE__, __LINE__, std::string("exception: ") + e.what());  \
            }                                                                                \
            const bool ok = ::harness::failures() == before;                                 \
            failedCases += ok ? 0 : 1;                                                       \
            std::printf("%s %s\n", ok ? "PASS" : "FAIL", c.name);                           \
        }                                                                                    \
        std::printf("Totals: %d passed, %d failed, %d checks\n", ran - failedCases, failedCases, \
                    ::harness::checks());                                                    \
        return failedCases ? 1 : 0;                                                          \
    }
