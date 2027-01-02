//  The Launcher's memory maximum (src/apps/launcher/MemoryUnits.H): the
//  field is whole GB and the request goes out as GB x 1000 MB, so the top of
//  the field must never exceed the queue's MB limit. A node reporting
//  191600 MB (sinfo RealMemory) allows 191 GB, not 192 (--mem=192000M is
//  refused). Run via tests/machregister/run_tests.py.
#include <cstdio>
#include "../../src/apps/launcher/MemoryUnits.H"

static int failures = 0;

static void check(unsigned int limitMB, unsigned int expectGB)
{
    unsigned int got = MemoryUnits::maxGB(limitMB);
    unsigned int asked = MemoryUnits::gbToMB(got);
    printf("maxGB(%u) = %u (asks %u MB)\n", limitMB, got, asked);
    if (got != expectGB || asked > limitMB)
    {
        printf("FAIL  maxGB(%u) expected %u, got %u\n", limitMB, expectGB, got);
        failures++;
    }
}

int main()
{
    check(191600, 191);
    check(8000, 8);
    check(7999, 7);
    check(1500, 1);
    check(999, 0);

    if (failures == 0)
        printf("PASS  the Launcher's memory maximum stays within the queue\n");
    else
        printf("FAIL  %d memory maximum(s) above the queue limit\n", failures);
    return (failures == 0) ? 0 : 1;
}
