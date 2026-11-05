#ifndef RG_STATS_H
#define RG_STATS_H

#include <stddef.h>

/* Nearest-rank percentile (p in 0..100) of n values; sorts a copy.
 * tools/check_results.py uses the same definition. */
double rg_percentile(const double *v, size_t n, double p);
double rg_max(const double *v, size_t n);
double rg_mean(const double *v, size_t n);

#endif
