#include "stats.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

double rg_percentile(const double *v, size_t n, double p)
{
    double *c, r;
    size_t rank;
    if (n == 0)
        return 0.0;
    c = malloc(n * sizeof(*c));
    if (!c)
        return 0.0;
    memcpy(c, v, n * sizeof(*c));
    qsort(c, n, sizeof(*c), cmp_double);
    /* small epsilon so 99.9% of 1000 is rank 999, not 1000 (FP rounding) */
    rank = (size_t)ceil(p * (double)n / 100.0 - 1e-9);
    if (rank < 1)
        rank = 1;
    if (rank > n)
        rank = n;
    r = c[rank - 1];
    free(c);
    return r;
}

double rg_max(const double *v, size_t n)
{
    size_t i;
    double m = n ? v[0] : 0.0;
    for (i = 1; i < n; i++)
        if (v[i] > m)
            m = v[i];
    return m;
}

double rg_mean(const double *v, size_t n)
{
    size_t i;
    double s = 0.0;
    for (i = 0; i < n; i++)
        s += v[i];
    return n ? s / (double)n : 0.0;
}
