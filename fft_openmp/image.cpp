#include "image.h"

#include <cstddef>

// Загружает исходное изображение в структуру Image.
// Важный момент: данные могут быть представлены как 8-битный массив без альфа-канала,
// поэтому нам достаточно сохранить их как один байт на пиксель и не размножать лишнюю информацию.
void Image::LoadFromGrayscale(const uint8_t* src, int width, int height) {
    if (!src || width <= 0 || height <= 0) {
        W = H = 0;
        pixels.clear();
        return;
    }

    W = width;
    H = height;
    pixels.assign(src, src + static_cast<size_t>(width) * height);
}

// Нарисовать изображение в области окна.
// Этот метод не использует GDI+ и работает через StretchDIBits, что делает код более
// быстрым и предсказуемым. Для каждого пикселя создаётся RGB-представление с одинаковыми
// каналами R, G, B, так как изображение серое.
void DrawImageInRect(HDC hdc, const Image& image, int dstX, int dstY, int dstW, int dstH) {
    if (!hdc || image.pixels.empty() || image.W <= 0 || image.H <= 0 || dstW <= 0 || dstH <= 0) return;

    // Для 24-битного DIB каждый пиксель занимает 3 байта, и каждая строка должна быть
    // выровнена по 4 байта. Это важно: без выравнивания изображение рисуется неверно.
    const size_t stride = (static_cast<size_t>(image.W) * 3 + 3) & ~size_t(3);
    std::vector<uint8_t> rgb(stride * static_cast<size_t>(image.H), 0);
    for (int y = 0; y < image.H; ++y) {
        for (int x = 0; x < image.W; ++x) {
            const uint8_t gray = image.pixels[static_cast<size_t>(y) * image.W + x];
            const size_t pixel = static_cast<size_t>(y) * stride + static_cast<size_t>(x) * 3;
            rgb[pixel + 0] = gray;
            rgb[pixel + 1] = gray;
            rgb[pixel + 2] = gray;
        }
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = image.W;
    info.bmiHeader.biHeight = -image.H; // Отрицательная высота означает top-down порядок строк.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    info.bmiHeader.biCompression = BI_RGB;

    SetStretchBltMode(hdc, HALFTONE);
    StretchDIBits(
        hdc, dstX, dstY, dstW, dstH,
        0, 0, image.W, image.H,
        rgb.data(), &info, DIB_RGB_COLORS, SRCCOPY
    );
}
