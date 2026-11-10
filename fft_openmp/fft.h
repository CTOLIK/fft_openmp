#pragma once
#include <complex>
#include <vector>

using Complex = std::complex<double>;
using ComplexVec = std::vector<Complex>;

int  nextPow2(int n);
void fft1D(ComplexVec& a, bool invert);
void fft2D(ComplexVec& img, int W, int H, bool invert);