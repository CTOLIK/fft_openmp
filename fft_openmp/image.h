#pragma once

#include <cstdint>
#include <vector>
#include <windows.h>

// Представляет 8-битное grayscale-изображение.
// Под grayscale понимается изображение в оттенках серого, то есть на один пиксель
// приходится один байт — значение от 0 до 255.
struct Image {
    int W = 0;
    int H = 0;
    std::vector<uint8_t> pixels;

    // Загружает прямоугольный массив пикселей из исходного буфера.
    // Аргументы width и height — размеры изображения, а src — указатель на начало данных.
    void LoadFromGrayscale(const uint8_t* src, int width, int height);
};

// Рисует изображение, масштабируя его в прямоугольник с координатами (dstX, dstY, dstW, dstH).
// Используется в окне для показа исходного и восстановленного результата поблизости.
void DrawImageInRect(HDC hdc, const Image& image, int dstX, int dstY, int dstW, int dstH);
