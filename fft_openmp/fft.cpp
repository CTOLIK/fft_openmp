#define _USE_MATH_DEFINES
#include "fft.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <omp.h>

// Возвращает минимальную степень двойки, не меньшую n.
// Пример: nextPow2(5) == 8, nextPow2(8) == 8.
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
// Для размеров FFT это обязательное условие: алгоритм radix-2 работает только на длинах 2^k.
static bool isPowerOfTwo(size_t n) {
    return n != 0 && (n & (n - 1)) == 0;
}

// Перестановка БПФ в бит-обратном порядке.
// Классический итеративный FFT требует, чтобы входные отсчёты были расположены
// в порядке, где индексы записаны битами наоборот. Это даёт возможность далее
// объединять пары значений на каждом шаге и вычислять «бабочки» без рекурсии.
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

// Вычисляет одномерное БПФ для массива комплексных отсчётов.
// Алгоритм — итеративный radix-2, то есть он последовательно объединяет
// элементы в блоки длиной 2, 4, 8, ... до полной длины массива.
void fft1D(ComplexVec& data, bool inverse) {
    const size_t n = data.size();
    // FFT radix-2 работает только для массивов длиной 2^k.
    // Если размеры не подходят, мы просто ничего не делаем, чтобы не получить
    // неправильные результаты и не ломать остальную логику приложения.
    if (!isPowerOfTwo(n)) return;

    bitReverse(data);

    // Цикл по длине текущего блока.
    // На каждом шаге мы объединяем пары элементов с шагом len / 2 и вычисляем
    // новую совокупность (комбинирование «бабочка»).
    for (size_t length = 2; length <= n; length <<= 1) {
        // Угол поворота для комплексного множителя: для прямого БПФ — отрицательный,
        // для обратного — положительный. Это соответствует стандартной формуле DFT.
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

        // Защитная остановка: при выходе из цикла мы уже обработали все уровни.
        if (length == n) break;
    }

    // Нормализация обратного преобразования: после инверсии каждый выходной элемент
    // делится на N, что соответствует формуле обратного DFT.
    if (inverse) {
        for (Complex& value : data) value /= static_cast<double>(n);
    }
}

// Выполняет двумерное БПФ по изображению в виде массива комплексных чисел.
// Мы сначала преобразуем каждую строку, а затем каждый столбец. Это эквивалентно
// двумерному DFT, которое остаётся корректным для изображений, представленных в рядовом порядке.
void fft2D(ComplexVec& image, int width, int height, bool inverse) {
    if (width <= 0 || height <= 0 ||
        !isPowerOfTwo(static_cast<size_t>(width)) ||
        !isPowerOfTwo(static_cast<size_t>(height)) ||
        image.size() != static_cast<size_t>(width) * static_cast<size_t>(height)) {
        return;
    }

    // В OpenMP нет необходимости распараллеливать внутреннюю математику внутри fft1D,
    // потому что она сама по себе работает быстро и уже достаточно локальна. Нам достаточно
    // распараллелить независимые строки, что даёт заметный выигрыш на больших изображениях.
#pragma omp parallel for
    for (int y = 0; y < height; ++y) {
        ComplexVec row(static_cast<size_t>(width));
        const size_t offset = static_cast<size_t>(y) * width;
        for (int x = 0; x < width; ++x) row[x] = image[offset + x];
        fft1D(row, inverse);
        for (int x = 0; x < width; ++x) image[offset + x] = row[x];
    }

    // После преобразования строк нужно выполнить такую же операцию по столбцам.
    // Каждый столбец тоже независим от остальных, поэтому OpenMP легко распределяет их по потокам.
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
