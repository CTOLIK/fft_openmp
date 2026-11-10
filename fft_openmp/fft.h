#pragma once

#include <complex>
#include <vector>

using Complex = std::complex<double>;
using ComplexVec = std::vector<Complex>;

// Возвращает ближайшую степень двойки, которая >= n.
// Для n <= 0 возвращаем 0, чтобы код в вызывающем месте мог проверить некорректный размер.
int nextPow2(int n);

// В-трансформация по формуле Cooley-Tukey для массива длиной 2^k.
// Параметр inverse задаёт обратное преобразование, которое дополнительно
// делит результат на длину массива (нормализация).
void fft1D(ComplexVec& data, bool inverse);

// Двумерное БПФ: сначала выполняется FFT для каждой строки, затем по каждому столбцу.
// Изображение хранится в рядовом порядке: индекс = y * width + x.
void fft2D(ComplexVec& image, int width, int height, bool inverse);
