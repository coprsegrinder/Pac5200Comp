#pragma once
// A minimal test harness (user decision at Step 38: no third-party framework). Tests register themselves; main() runs
// them. Exit code: 0 all passed, 1 a check failed, 77 nothing could run (CTest SKIP_RETURN_CODE).
#include <cstdio>

namespace pmt {

struct Test {
    const char *name;
    void (*fn)();
    Test *next;
};

inline Test *&registry() {
    static Test *head = nullptr;
    return head;
}

inline int &failures() {
    static int n = 0;
    return n;
}

inline int &skips() {
    static int n = 0;
    return n;
}

struct Registrar {
    explicit Registrar(Test &t) {
        t.next = registry();
        registry() = &t;
    }
};

inline int run_all() {
    int count = 0;
    for (Test *t = registry(); t != nullptr; t = t->next) {
        const int before = failures();
        const int skipped_before = skips();
        t->fn();
        std::printf("%s %s\n", failures() != before ? "FAIL" : (skips() != skipped_before ? "skip" : "ok  "), t->name);
        ++count;
    }
    std::printf("%d test(s), %d failure(s), %d skipped\n", count, failures(), skips());
    if (failures() != 0) {
        return 1;
    }
    return skips() == count ? 77 : 0;
}

} // namespace pmt

#define PM_TEST(NAME)                                                                                                  \
    static void NAME();                                                                                                \
    static pmt::Test NAME##_entry = {#NAME, NAME, nullptr};                                                            \
    static pmt::Registrar NAME##_reg(NAME##_entry);                                                                    \
    static void NAME()

#define PM_CHECK(COND)                                                                                                 \
    do {                                                                                                               \
        if (!(COND)) {                                                                                                 \
            std::printf("  check failed: %s (%s:%d)\n", #COND, __FILE__, __LINE__);                                    \
            ++pmt::failures();                                                                                         \
        }                                                                                                              \
    } while (0)

#define PM_SKIP(WHY)                                                                                                   \
    do {                                                                                                               \
        std::printf("  skipped: %s\n", WHY);                                                                           \
        ++pmt::skips();                                                                                                \
        return;                                                                                                        \
    } while (0)
