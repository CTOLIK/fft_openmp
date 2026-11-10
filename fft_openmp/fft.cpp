#define _USE_MATH_DEFINES
#include "fft.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <omp.h>

// Возвращает минимальную степень двойки, не меньшую n.
int nextPow2(int n) {
    if (n <= 0) return 0;

    int power = 1;
    while (power < n) {
        // Защитный контроль, чтобы не произошло переполнение int на экстремальных размерах.
        if (power > (INT_MAX / 2)) return 0;
        power <<= 1;
    }
    return power;
}

// Проверяет, что число является степенью двойки.
static bool isPowerOfTwo(size_t n) {
    return n != 0 && (n & (n - 1)) == 0;
}

// Перестановка БПФ в бит-обратном порядке для итеративного алгоритма Cooley-Tukey.
static void bitReverse(ComplexVec& data) {
    const size_t n = data.size();
    size_t j = 0;

    for (size_t i = 1; i < n; ++i) {
        size_t bit = n >> 1;
        while ((j & bit) != 0) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }
}

// Одномерное radix-2 FFT. Обратное преобразование нормализуется делением на N.
void fft1D(ComplexVec& data, bool inverse) {
    const size_t n = data.size();
    if (!isPowerOfTwo(n)) return;

    bitReverse(data);

    for (size_t length = 2; length <= n; length <<= 1) {
        const double angle = (inverse ? 2.0 : -2.0) * M_PI / static_cast<double>(length);
        const Complex step(std::cos(angle), std::sin(angle));

        for (size_t start = 0; start < n; start += length) {
            Complex factor(1.0, 0.0);
            for (size_t k = 0; k < length / 2; ++k) {
                const Complex even = data[start + k];
                const Complex odd = data[start + k + length / 2] * factor;
                data[start + k] = even + odd;
                data[start + k + length / 2] = even - odd;
                factor *= step;
            }
        }

        // Предотвращаем переполнение при увеличении length после последней итерации.
        if (length == n) break;
    }

    if (inverse) {
        for (Complex& value : data) value /= static_cast<double>(n);
    }
}

// Двумерное FFT: независимые строки и столбцы распределяются по потокам OpenMP.
void fft2D(ComplexVec& image, int width, int height, bool inverse) {
    if (width <= 0 || height <= 0 ||
        !isPowerOfTwo(static_cast<size_t>(width)) ||
        !isPowerOfTwo(static_cast<size_t>(height)) ||
        image.size() != static_cast<size_t>(width) * static_cast<size_t>(height)) {
        return;
    }

    // Все строки независимы, поэтому их можно обрабатывать параллельно.
#pragma omp parallel for
    for (int y = 0; y < height; ++y) {
        ComplexVec row(static_cast<size_t>(width));
        const size_t offset = static_cast<size_t>(y) * width;
        for (int x = 0; x < width; ++x) row[x] = image[offset + x];
        fft1D(row, inverse);
        for (int x = 0; x < width; ++x) image[offset + x] = row[x];
    }

    // После строк преобразуем столбцы; столбцы также независимы друг от друга.
#pragma omp parallel for
    for (int x = 0; x < width; ++x) {
        ComplexVec column(static_cast<size_t>(height));
        for (int y = 0; y < height; ++y) {
            column[y] = image[static_cast<size_t>(y) * width + x];
        }
        fft1D(column, inverse);
        for (int y = 0; y < height; ++y) {
            image[static_cast<size_t>(y) * width + x] = column[y];
        }
    }
}
