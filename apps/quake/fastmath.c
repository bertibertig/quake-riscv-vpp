/*
 * Hardware double-precision math for the Arch Linux RISC-V toolchain.
 *
 * Its RV32 newlib exists only as rv32imafc/ilp32f, i.e. libm is compiled without the D extension
 * and computes doubles in software (__adddf3, __muldf3, ...), although the core has a double FPU.
 * The M7 profile showed 6 % of the frame time in these routines: ceil()/floor() from the rasteriser
 * setup (R_EmitEdge, D_PolysetCalcGradients, CalcSurfaceExtents, FloorDivMod) and sin()/cos()
 * (AngleVectors, R_AliasSetUpTransform, ...), whose fdlibm kernels call __muldf3/__subdf3.
 *
 *  - floor/ceil/sqrt (+ float versions) replace the libm versions at link time (objects before
 *    libraries). They are exact for all inputs.
 *  - qg_sin/qg_cos: the fdlibm algorithms of newlib (argument reduction for |x| < 2^19*pi/2,
 *    same kernel polynomials), computed with the FPU. Every step is a correctly rounded IEEE
 *    operation in both versions, and FMA contraction is disabled, so the results are bit-identical
 *    to newlib (checked by apps/mathtest). Larger arguments go to libm's sin/cos.
 *    The engine is compiled with -Dsin=qg_sin -Dcos=qg_cos (Makefile, FASTMATH=1).
 * With the course toolchain (rv32imafdc/ilp32d newlib) all of this is equivalent to libm.
 *
 * Copyright (C) 2026 the project authors. GPL-2.0-or-later.
 * The sin/cos algorithm and constants follow fdlibm (Copyright (C) 1993 by Sun Microsystems, Inc.:
 * "Permission to use, copy, modify, and distribute this software is freely granted, provided that
 * this notice is preserved.").
 */
/* bit-exact results need separate multiply and add steps (no fused multiply-add) */
#pragma GCC optimize("fp-contract=off")

#include <math.h>
#include <stdint.h>

#if defined(__riscv_flen) && __riscv_flen >= 64

/* 2^52: from here on every double is an integer */
#define TWO52 4503599627370496.0

/* round to an integer with the given rounding mode; |x| < 2^52 */
static inline double round_mode_rdn(double x) {
	double r;
	if (__builtin_fabs(x) < 2147483647.0) { /* result fits into int32 (no saturation) */
		int32_t i;
		__asm__("fcvt.w.d %0, %1, rdn" : "=r"(i) : "f"(x));
		__asm__("fcvt.d.w %0, %1" : "=f"(r) : "r"(i));
	} else {
		/* 2^31 - 1 <= |x| < 2^52: adding and subtracting 2^52 rounds to an integer (in round-down mode) */
		double t = x < 0 ? -TWO52 : TWO52;
		__asm__("fadd.d %0, %1, %2, rdn" : "=f"(r) : "f"(x), "f"(t));
		__asm__("fsub.d %0, %1, %2, rdn" : "=f"(r) : "f"(r), "f"(t));
	}
	return r;
}

static inline double round_mode_rup(double x) {
	double r;
	if (__builtin_fabs(x) < 2147483647.0) { /* result fits into int32 (no saturation) */
		int32_t i;
		__asm__("fcvt.w.d %0, %1, rup" : "=r"(i) : "f"(x));
		__asm__("fcvt.d.w %0, %1" : "=f"(r) : "r"(i));
	} else {
		double t = x < 0 ? -TWO52 : TWO52;
		__asm__("fadd.d %0, %1, %2, rup" : "=f"(r) : "f"(x), "f"(t));
		__asm__("fsub.d %0, %1, %2, rup" : "=f"(r) : "f"(r), "f"(t));
	}
	return r;
}

double floor(double x) {
	if (!(__builtin_fabs(x) < TWO52) || x == 0.0) return x; /* integer, inf, NaN, +-0 */
	return __builtin_copysign(round_mode_rdn(x), x);         /* keeps the sign of -0.x -> -1, 0.x -> +0 */
}

double ceil(double x) {
	if (!(__builtin_fabs(x) < TWO52) || x == 0.0) return x;
	return __builtin_copysign(round_mode_rup(x), x); /* ceil(-0.5) = -0 */
}

double sqrt(double x) {
	double r;
	__asm__("fsqrt.d %0, %1" : "=f"(r) : "f"(x));
	return r;
}

/* ------------------------------------------------------------------ sin/cos (fdlibm) */

static inline int32_t hi_word(double x) {
	union {
		double d;
		uint64_t u;
	} v = {x};
	return (int32_t)(v.u >> 32);
}

static inline double with_low_word_zero(double x) {
	union {
		double d;
		uint64_t u;
	} v = {x};
	v.u &= 0xffffffff00000000ull;
	return v.d;
}

static const double S1 = -1.66666666666666324348e-01, S2 = 8.33333333332248946124e-03,
                    S3 = -1.98412698298579493134e-04, S4 = 2.75573137070700676789e-06,
                    S5 = -2.50507602534068634195e-08, S6 = 1.58969099521155010221e-10;

static double k_sin(double x, double y, int iy) {
	int32_t ix = hi_word(x) & 0x7fffffff;
	if (ix < 0x3e400000) { /* |x| < 2**-27 */
		if ((int)x == 0) return x;
	}
	double z = x * x;
	double v = z * x;
	double r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
	if (iy == 0) return x + v * (S1 + z * r);
	return x - ((z * (0.5 * y - v * r) - y) - v * S1);
}

static const double C1 = 4.16666666666666019037e-02, C2 = -1.38888888888741095749e-03,
                    C3 = 2.48015872894767294178e-05, C4 = -2.75573143513906633035e-07,
                    C5 = 2.08757232129817482790e-09, C6 = -1.13596475577881948265e-11;

static double k_cos(double x, double y) {
	int32_t ix = hi_word(x) & 0x7fffffff;
	if (ix < 0x3e400000) { /* |x| < 2**-27 */
		if ((int)x == 0) return 1.0;
	}
	double z = x * x;
	double r = z * (C1 + z * (C2 + z * (C3 + z * (C4 + z * (C5 + z * C6)))));
	if (ix < 0x3FD33333) /* |x| < 0.3 */
		return 1.0 - (0.5 * z - (z * r - x * y));
	double qx;
	if (ix > 0x3fe90000) { /* |x| > 0.78125 */
		qx = 0.28125;
	} else {
		union {
			double d;
			uint64_t u;
		} q = {.u = (uint64_t)(uint32_t)(ix - 0x00200000) << 32}; /* x/4 */
		qx = q.d;
	}
	double hz = 0.5 * z - qx;
	double a = 1.0 - qx;
	return a - (hz - (z * r - x * y));
}

static const double invpio2 = 6.36619772367581382433e-01, pio2_1 = 1.57079632673412561417e+00,
                    pio2_1t = 6.07710050650619224932e-11, pio2_2 = 6.07710050630396597660e-11,
                    pio2_2t = 2.02226624879595063154e-21, pio2_3 = 2.02226624871116645580e-21,
                    pio2_3t = 8.47842766036889956997e-32;

/* argument reduction x = n*pi/2 + (y0 + y1) for pi/4 < |x| <= 2^19*pi/2 (fdlibm __ieee754_rem_pio2) */
static int rem_pio2(double x, double *y) {
	int32_t hx = hi_word(x);
	int32_t ix = hx & 0x7fffffff;
	if (ix < 0x4002d97c) { /* |x| < 3pi/4, special case with n = +-1 */
		if (hx > 0) {
			double z = x - pio2_1;
			if (ix != 0x3ff921fb) { /* 33+53 bit pi is good enough */
				y[0] = z - pio2_1t;
				y[1] = (z - y[0]) - pio2_1t;
			} else { /* near pi/2, use 33+33+53 bit pi */
				z -= pio2_2;
				y[0] = z - pio2_2t;
				y[1] = (z - y[0]) - pio2_2t;
			}
			return 1;
		}
		double z = x + pio2_1;
		if (ix != 0x3ff921fb) {
			y[0] = z + pio2_1t;
			y[1] = (z - y[0]) + pio2_1t;
		} else {
			z += pio2_2;
			y[0] = z + pio2_2t;
			y[1] = (z - y[0]) + pio2_2t;
		}
		return -1;
	}
	/* medium size */
	double t = __builtin_fabs(x);
	int32_t n = (int32_t)(t * invpio2 + 0.5);
	double fn = (double)n;
	double r = t - fn * pio2_1;
	double w = fn * pio2_1t; /* 1st round, good to 85 bit */
	int32_t j = ix >> 20;
	y[0] = r - w;
	int32_t i = j - ((hi_word(y[0]) >> 20) & 0x7ff);
	if (i > 16) { /* 2nd iteration needed, good to 118 bit */
		t = r;
		w = fn * pio2_2;
		r = t - w;
		w = fn * pio2_2t - ((t - r) - w);
		y[0] = r - w;
		i = j - ((hi_word(y[0]) >> 20) & 0x7ff);
		if (i > 49) { /* 3rd iteration, 151 bits */
			t = r;
			w = fn * pio2_3;
			r = t - w;
			w = fn * pio2_3t - ((t - r) - w);
			y[0] = r - w;
		}
	}
	y[1] = (r - y[0]) - w;
	if (hx < 0) {
		y[0] = -y[0];
		y[1] = -y[1];
		return -n;
	}
	return n;
}

double qg_sin(double x) {
	int32_t ix = hi_word(x) & 0x7fffffff;
	if (ix <= 0x3fe921fb) return k_sin(x, 0.0, 0); /* |x| ~< pi/4 */
	if (ix > 0x413921fb) return sin(x);             /* large, inf, NaN: libm (Payne-Hanek) */
	double y[2];
	int n = rem_pio2(x, y);
	switch (n & 3) {
		case 0: return k_sin(y[0], y[1], 1);
		case 1: return k_cos(y[0], y[1]);
		case 2: return -k_sin(y[0], y[1], 1);
		default: return -k_cos(y[0], y[1]);
	}
}

double qg_cos(double x) {
	int32_t ix = hi_word(x) & 0x7fffffff;
	if (ix <= 0x3fe921fb) return k_cos(x, 0.0);
	if (ix > 0x413921fb) return cos(x);
	double y[2];
	int n = rem_pio2(x, y);
	switch (n & 3) {
		case 0: return k_cos(y[0], y[1]);
		case 1: return -k_sin(y[0], y[1], 1);
		case 2: return -k_cos(y[0], y[1]);
		default: return k_sin(y[0], y[1], 1);
	}
}

float floorf(float x) { return (float)floor(x); }
float ceilf(float x) { return (float)ceil(x); }
float sqrtf(float x) {
	float r;
	__asm__("fsqrt.s %0, %1" : "=f"(r) : "f"(x));
	return r;
}

#endif
