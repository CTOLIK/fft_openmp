#include "image.h"
#include <windows.h>
#include <algorithm>

void Image::LoadFromGrayscale(const uint8_t* src, int w, int h) {
    W = w; H = h;
    pixels.assign(src, src + (size_t)w * h);
}

// Стритч-отрисовка через StretchDIBits (быстро и без GDI+)
void DrawImageInRect(HDC hdc, const Image& img, int dstX, int dstY, int dstW, int dstH) {
    if (img.pixels.empty()) return;

    // RGB-версия (серое → RGB)
    std::vector<uint8_t> rgb((size_t)img.W * img.H * 3);
    for (size_t i = 0; i < (size_t)img.W * img.H; ++i) {
        uint8_t v = img.pixels[i];
        rgb[i * 3 + 0] = v; rgb[i * 3 + 1] = v; rgb[i * 3 + 2] = v;
    }

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = img.W;
    bi.bmiHeader.biHeight = -img.H;      // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;

    SetStretchBltMode(hdc, HALFTONE);
    StretchDIBits(hdc, dstX, dstY, dstW, dstH,
        0, 0, img.W, img.H,
        rgb.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
}