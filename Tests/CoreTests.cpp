#include <Atomic/Container/Str.h>
#include <Atomic/Container/Vector.h>
#include <Atomic/Core/Profiler.h>
#include <Atomic/Math/Vector3.h>
#include <cstdio>

int main()
{
    unsigned failures = 0;
    const auto check = [&failures](bool condition, const char* name) {
        if (!condition) {
            std::fprintf(stderr, "FAIL: %s\n", name);
            ++failures;
        }
    };
    using namespace Atomic;
    check(String("  atomic  ").Trimmed() == "atomic", "String::Trimmed");
    check(String("Atomic").ToUpper() == "ATOMIC", "String::ToUpper");
    check(String("a,b,c").Split(',').Size() == 3, "String::Split");
    check(String("old engine").Replaced("old", "fixed") == "fixed engine", "String::Replaced");
    Vector<int> values;
    for (int i = 0; i < 100; ++i)
        values.Push(i);
    Vector<int> copy(values);
    values.Clear();
    check(copy.Size() == 100 && copy[99] == 99 && values.Empty(), "Vector copy ownership");
    check((Vector3(1, 2, 3) + Vector3(3, 2, 1)) == Vector3(4, 4, 4), "Vector3 addition");
    check(Vector3(3, 0, 0).Normalized() == Vector3(1, 0, 0), "Vector3 normalization");
    check(PROFILER_COLOR_DEFAULT != 0, "Profiler header without profiling enabled");
    if (!failures)
        std::puts("All native core smoke checks passed.");
    return failures ? 1 : 0;
}
