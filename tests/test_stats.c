/* Unit test for the percentile definition shared with tools/check_results.py */
#include <math.h>
#include <stdio.h>
#include "../src/stats.h"

static int fails;
#define EXPECT(name, got, want) do { \
    if (fabs((got) - (want)) > 1e-9) { \
        printf("FAIL %s: got %.6f want %.6f\n", name, (double)(got), (double)(want)); fails++; } \
    else printf("ok   %s\n", name); } while (0)

int main(void)
{
    double v[10] = {9, 1, 8, 2, 7, 3, 6, 4, 5, 10};
    double big[1000];
    int i;
    for (i = 0; i < 1000; i++)
        big[i] = (double)(1000 - i);          /* 1..1000 reversed */
    EXPECT("p50 of 1..10", rg_percentile(v, 10, 50.0), 5.0);
    EXPECT("p90 of 1..10", rg_percentile(v, 10, 90.0), 9.0);
    EXPECT("p99 of 1..10", rg_percentile(v, 10, 99.0), 10.0);
    EXPECT("p0 clamps to min", rg_percentile(v, 10, 0.0), 1.0);
    EXPECT("max", rg_max(v, 10), 10.0);
    EXPECT("mean", rg_mean(v, 10), 5.5);
    EXPECT("p99 of 1..1000", rg_percentile(big, 1000, 99.0), 990.0);
    EXPECT("p99.9 of 1..1000", rg_percentile(big, 1000, 99.9), 999.0);
    EXPECT("single value", rg_percentile(v, 1, 99.9), 9.0);
    printf(fails ? "test_stats: %d failure(s)\n" : "test_stats: all passed\n", fails);
    return fails != 0;
}
