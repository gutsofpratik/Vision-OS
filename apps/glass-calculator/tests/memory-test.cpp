// Backend batch904 memory harness: MS/M+/M- accepted any double,
// so storing an RPN Infinity (10 enter 400 ^, or a 309-digit entry)
// or adding 1e308 to a stored 1e308 silently turned memory into
// inf/NaN, persisted it in QSettings, showed "M —", and MR then
// inserted the unparseable "(Infinity)"/"(NaN)" -- every later M+
// stayed poisoned until MC. Non-finite inputs and non-finite
// results are now refused, keeping the previous memory.
#include "backend.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0;
static int total = 0;
static void check(const char* name, bool ok, double got) {
    ++total;
    std::printf("%s %s (memory=%g)\n", ok ? "PASS" : "FAIL", name, got);
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-calculator-memory-test");
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double max = std::numeric_limits<double>::max();
    CalcBackend c;
    c.memoryClear();

    // Ordinary memory arithmetic unchanged.
    c.memoryStore(5);
    check("store 5", c.memory() == 5 && c.hasMemory(), c.memory());
    c.memoryAdd(3);
    check("add 3", c.memory() == 8, c.memory());
    c.memorySubtract(2);
    check("subtract 2", c.memory() == 6, c.memory());

    // Non-finite inputs refused, previous memory kept, error set.
    c.memoryStore(inf);
    check("store inf refused", c.memory() == 6 && !c.error().isEmpty(),
          c.memory());
    c.memoryStore(nan);
    check("store NaN refused", c.memory() == 6, c.memory());
    c.memoryAdd(inf);
    check("add inf refused", c.memory() == 6, c.memory());
    c.memoryAdd(nan);
    check("add NaN refused", c.memory() == 6, c.memory());
    c.memorySubtract(-inf);
    check("subtract -inf refused", c.memory() == 6, c.memory());

    // Finite inputs whose result overflows are refused too.
    c.memoryStore(1e308);
    check("store 1e308", c.memory() == 1e308 && c.error().isEmpty(),
          c.memory());
    c.memoryAdd(1e308);
    check("add overflow refused", c.memory() == 1e308, c.memory());
    c.memorySubtract(-1e308);
    check("subtract overflow refused", c.memory() == 1e308, c.memory());
    c.memoryStore(-1e308);
    c.memorySubtract(1e308);
    check("negative overflow refused", c.memory() == -1e308, c.memory());

    // Extremes that stay finite still work.
    c.memoryStore(max);
    c.memoryAdd(0);
    check("DBL_MAX + 0", c.memory() == max, c.memory());
    c.memorySubtract(max);
    check("DBL_MAX - DBL_MAX", c.memory() == 0 && !c.hasMemory(),
          c.memory());

    // A refused op never reaches QSettings: reload sees the last
    // good value, not inf/NaN.
    c.memoryStore(42);
    c.memoryAdd(inf);
    {
        CalcBackend reloaded;
        check("persisted memory survives refused add",
              reloaded.memory() == 42, reloaded.memory());
    }
    c.memoryClear();
    check("clear", c.memory() == 0 && !c.hasMemory(), c.memory());

    std::printf(failures ? "%d FAIL of %d\n" : "ALL PASS %d/%d\n",
                failures ? failures : total, total);
    return failures ? 1 : 0;
}
