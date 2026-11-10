#define _USE_MATH_DEFINES
#include "fft.h"
#include <cmath>
#include <omp.h>

int nextPow2(int n) { int p = 1; while (p < n) p <<= 1; return p; }

static void bitReverse(ComplexVec& a) {
    int n = (int)a.size(), j = 0;
    for (int i = 1; i < n; ++i) {
        int bit = n >> 1;
        while (j & bit) { j ^= bit; bit >>= 1; }
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
}

void fft1D(ComplexVec& a, bool invert) {
    int n = (int)a.size();
    bitReverse(a);
    for (int len = 2; len <= n; len <<= 1) {
        double ang = 2.0 * M_PI / len * (invert ? +1.0 : -1.0);
        Complex wlen(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            Complex w(1.0, 0.0);
            for (int k = 0; k < len / 2; ++k) {
                Complex u = a[i + k];
                Complex v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
    if (invert) for (auto& x : a) x /= n;
}

void fft2D(ComplexVec& img, int W, int H, bool invert) {
#pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        ComplexVec row(W);
        for (int x = 0; x < W; ++x) row[x] = img[(size_t)y * W + x];
        fft1D(row, invert);
        for (int x = 0; x < W; ++x) img[(size_t)y * W + x] = row[x];
    }
#pragma omp parallel for
    for (int x = 0; x < W; ++x) {
        ComplexVec col(H);
        for (int y = 0; y < H; ++y) col[y] = img[(size_t)y * W + x];
        fft1D(col, invert);
        for (int y = 0; y < H; ++y) img[(size_t)y * W + x] = col[y];
    }
}