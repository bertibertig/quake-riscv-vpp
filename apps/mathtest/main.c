/*
 * Bit-exact comparison of apps/quake/fastmath.c (compiled with fm_ prefixes) against newlib's libm.
 * Runs bare-metal on the VP: make run-mathtest. Prints "mathtest: PASS" or the first mismatches.
 *
 * Copyright (C) 2026 the project authors. GPL-2.0-or-later.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp.h"

double fm_floor(double), fm_ceil(double), fm_sqrt(double);
float fm_floorf(float), fm_ceilf(float), fm_sqrtf(float);
double qg_sin(double), qg_cos(double);

static uint64_t bits(double d) {
	uint64_t u;
	memcpy(&u, &d, 8);
	return u;
}

static int errors;

static void check(const char *name, double x, double got, double want) {
	/* NaN results only need to be NaN */
	if (bits(got) == bits(want) || (isnan(got) && isnan(want))) return;
	if (errors++ < 20) printf("MISMATCH %s(%.17g): got %.17g want %.17g\n", name, x, got, want);
}

static uint64_t rng = 0x9e3779b97f4a7c15ull;
static uint64_t next(void) {
	rng ^= rng << 13;
	rng ^= rng >> 7;
	rng ^= rng << 17;
	return rng;
}

static void test(double x) {
	check("floor", x, fm_floor(x), floor(x));
	check("ceil", x, fm_ceil(x), ceil(x));
	if (x >= 0 || isnan(x)) check("sqrt", x, fm_sqrt(x), sqrt(x));
	check("sin", x, qg_sin(x), sin(x));
	check("cos", x, qg_cos(x), cos(x));
	float f = (float)x;
	check("floorf", f, fm_floorf(f), floorf(f));
	check("ceilf", f, fm_ceilf(f), ceilf(f));
	if (f >= 0) check("sqrtf", f, fm_sqrtf(f), sqrtf(f));
}

int main(void) {
	uart_init();
	static const double special[] = {0.0, -0.0, 0.5, -0.5, 1.0, -1.0, 1.5, -1.5, 2.5, -2.5, 0.49999999999999994,
	                                 -0.49999999999999994, 2147483647.5, -2147483648.5, 2147483648.0, -2147483649.0,
	                                 4503599627370495.5, -4503599627370495.5, 4503599627370496.0, 9007199254740993.0,
	                                 1e300, -1e300, 1e-310, -1e-310, INFINITY, -INFINITY, NAN, 1.5707963267948966,
	                                 -1.5707963267948966, 3.141592653589793, 2.356194490192345, 0.7853981633974483,
	                                 1e-9, 0.3, 0.299999, 0.78125, 0.78126, 823549.6, 843314.85, 843314.86, 1e7};
	int n = 0;
	for (unsigned i = 0; i < sizeof(special) / sizeof(special[0]); i++, n++) test(special[i]);
	for (int i = 0; i < 20000; i++, n += 5) {
		/* random bit patterns, values around integers, and the typical rasteriser range */
		uint64_t r = next();
		double d;
		memcpy(&d, &r, 8);
		test(d);
		int32_t k = (int32_t)next();
		test((double)k + (double)(next() % 1000) / 1000.0 - 0.5);
		test(((double)(int32_t)next()) / 65536.0);
		/* angles as Quake uses them: degrees * pi/180, also around multiples of pi/2 */
		double deg = (double)((int32_t)next() % 720000) / 1000.0;
		test(deg * (M_PI * 2 / 360));
		int k2 = (int)(next() % 2000) - 1000;
		test(k2 * 1.5707963267948966 + ((double)((int32_t)next() % 1000)) * 1e-12);
	}
	printf("mathtest: %d values, %d mismatches: %s\n", n, errors, errors ? "FAIL" : "PASS");
	return errors != 0;
}
