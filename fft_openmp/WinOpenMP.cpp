// Этот файл содержит минимальный Win32-интерфейс для:
// - загрузки PNG-файла;
// - выполнения прямого и обратного БПФ;
// - сравнения исходного и восстановленного изображения;
// - сохранения результата на диск;
// - вывода двух панелей с визуальной проверкой на экране.
//
// Смысл программы: пользователь открывает изображение, преобразует его в частотную область,
// затем делает обратное преобразование и сравнивает результат с исходным изображением.
// Алгоритм вычисления FFT реализован в fft.cpp, а это файл отвечает только за графический
// пользовательский интерфейс и взаимодействие с программой.

#include "framework.h"
#include "Resource.h"
#include "fft.h"
#include "image.h"

#include <commdlg.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>

#include "third_party/stb_image.h"
#include "third_party/stb_image_write.h"

namespace {

constexpr wchar_t kWindowClass[] = L"FFT_OPENMP_WINDOW";
constexpr int kInfoHeight = 72;

// Указатель на текущий экземпляр программы. Несколько функций Win32 работают через глобальный
// дескриптор экземпляра, поэтому его важно сохранять при старте приложения.
HINSTANCE g_instance = nullptr;

// Состояние приложения: исходное изображение, восстановленное изображение, спектр, размеры
// с padding, время выполнения и метрики качества.
struct AppState {
    Image original;
    Image restored;
    ComplexVec spectrum;
    int paddedWidth = 0;
    int paddedHeight = 0;
    bool hasForwardTransform = false;
    double forwardMs = 0.0;
    double inverseMs = 0.0;
    double mse = -1.0;
    double psnr = -1.0;
    int maxError = -1;
};

AppState g_app;

// Объявления функций окна и диалога "О программе".
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
INT_PTR CALLBACK AboutProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

// Создаёт массив spectrum из исходного изображения.
// В FFT обычно используется размер, кратный степени двойки: paddedW = nextPow2(originalW),
// paddedH = nextPow2(originalH). Это позволяет безопасно применить радикс-2 алгоритм.
void ResetSpectrum() {
    g_app.spectrum.clear();
    g_app.hasForwardTransform = false;
    if (g_app.original.pixels.empty()) {
        g_app.paddedWidth = g_app.paddedHeight = 0;
        return;
    }

    g_app.paddedWidth = nextPow2(g_app.original.W);
    g_app.paddedHeight = nextPow2(g_app.original.H);
    if (g_app.paddedWidth == 0 || g_app.paddedHeight == 0) return;

    g_app.spectrum.assign(
        static_cast<size_t>(g_app.paddedWidth) * g_app.paddedHeight,
        Complex(0.0, 0.0));

    // Копируем пиксели в верхний левый угол padded-вектора. Остальная часть заполняется нулями.
    for (int y = 0; y < g_app.original.H; ++y) {
        for (int x = 0; x < g_app.original.W; ++x) {
            const size_t src = static_cast<size_t>(y) * g_app.original.W + x;
            const size_t dst = static_cast<size_t>(y) * g_app.paddedWidth + x;
            g_app.spectrum[dst] = Complex(g_app.original.pixels[src] / 255.0, 0.0);
        }
    }
}

// Открывает диалог выбора PNG-файла, читает его и подготавливает image->spectrum.
void OpenImage(HWND hwnd) {
    OPENFILENAMEW dialog{};
    WCHAR path[MAX_PATH] = L"";
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd;
    dialog.lpstrFilter = L"PNG files\0*.png\0All files\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&dialog)) return;

    char utf8Path[MAX_PATH * 3]{};
    if (!WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8Path,
            static_cast<int>(sizeof(utf8Path)), nullptr, nullptr)) {
        MessageBoxW(hwnd, L"Не удалось преобразовать путь к файлу", L"Ошибка", MB_ICONERROR);
        return;
    }

    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load(utf8Path, &width, &height, &channels, 1);
    if (!pixels) {
        MessageBoxW(hwnd, L"Не удалось загрузить изображение", L"Ошибка", MB_ICONERROR);
        return;
    }

    Image loaded;
    loaded.LoadFromGrayscale(pixels, width, height);
    stbi_image_free(pixels);
    if (loaded.pixels.empty()) {
        MessageBoxW(hwnd, L"Файл содержит изображение недопустимого размера", L"Ошибка", MB_ICONERROR);
        return;
    }

    g_app.original = std::move(loaded);
    g_app.restored = Image{};
    g_app.forwardMs = g_app.inverseMs = 0.0;
    g_app.mse = g_app.psnr = -1.0;
    g_app.maxError = -1;
    ResetSpectrum();
    InvalidateRect(hwnd, nullptr, TRUE);
}

// Выполняет прямое БПФ по текущему спектру.
void DoForward(HWND hwnd) {
    if (g_app.spectrum.empty()) {
        MessageBoxW(hwnd, L"Сначала откройте PNG", L"Информация", MB_ICONINFORMATION);
        return;
    }
    if (g_app.hasForwardTransform) {
        MessageBoxW(hwnd, L"БПФ уже выполнено. Используйте «Сброс» перед повторным запуском.",
            L"Информация", MB_ICONINFORMATION);
        return;
    }

    const auto start = std::chrono::steady_clock::now();
    fft2D(g_app.spectrum, g_app.paddedWidth, g_app.paddedHeight, false);
    g_app.forwardMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    g_app.hasForwardTransform = true;
    InvalidateRect(hwnd, nullptr, TRUE);
}

// Выполняет обратное БПФ и восстанавливает картинку в пространстве яркости.
// Для расчёта качества мы сравниваем восстановленный результат с исходным файлом в исходных границах.
void DoInverse(HWND hwnd) {
    if (!g_app.hasForwardTransform) {
        MessageBoxW(hwnd, L"Сначала выполните прямое БПФ", L"Информация", MB_ICONINFORMATION);
        return;
    }

    // Делаем копию, чтобы не потерять частотные данные в spectrum.
    ComplexVec result = g_app.spectrum;
    const auto start = std::chrono::steady_clock::now();
    fft2D(result, g_app.paddedWidth, g_app.paddedHeight, true);
    g_app.inverseMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();

    // В FFT в padded-матрице есть лишние нулевые строки/столбцы, поэтому в восстановленное
    // изображение мы записываем только исходные размеры W x H.
    g_app.restored.W = g_app.original.W;
    g_app.restored.H = g_app.original.H;
    g_app.restored.pixels.resize(static_cast<size_t>(g_app.restored.W) * g_app.restored.H);
    for (int y = 0; y < g_app.restored.H; ++y) {
        for (int x = 0; x < g_app.restored.W; ++x) {
            const size_t index = static_cast<size_t>(y) * g_app.paddedWidth + x;
            const double scaled = std::clamp(result[index].real() * 255.0, 0.0, 255.0);
            g_app.restored.pixels[static_cast<size_t>(y) * g_app.restored.W + x] =
                static_cast<uint8_t>(scaled + 0.5);
        }
    }

    // Вычисляем среднеквадратичную ошибку (MSE) и PSNR — метрики качества восстановления.
    double squaredError = 0.0;
    g_app.maxError = 0;
    const size_t count = g_app.original.pixels.size();
    for (size_t i = 0; i < count; ++i) {
        const int error = std::abs(static_cast<int>(g_app.original.pixels[i]) -
                                   static_cast<int>(g_app.restored.pixels[i]));
        squaredError += static_cast<double>(error) * error;
        g_app.maxError = std::max(g_app.maxError, error);
    }
    g_app.mse = count ? squaredError / static_cast<double>(count) : 0.0;
    g_app.psnr = g_app.mse == 0.0
        ? 1e30
        : 10.0 * std::log10((255.0 * 255.0) / g_app.mse);

    InvalidateRect(hwnd, nullptr, TRUE);
}

// Сбрасывает изображение к исходному состоянию после загрузки.
void DoReset(HWND hwnd) {
    ResetSpectrum();
    g_app.restored = Image{};
    g_app.forwardMs = g_app.inverseMs = 0.0;
    g_app.mse = g_app.psnr = -1.0;
    g_app.maxError = -1;
    InvalidateRect(hwnd, nullptr, TRUE);
}

// Сохраняет восстановленную картинку в PNG.
void DoSave(HWND hwnd) {
    if (g_app.restored.pixels.empty()) {
        MessageBoxW(hwnd, L"Нет результата. Сначала выполните обратное БПФ.",
            L"Информация", MB_ICONINFORMATION);
        return;
    }

    OPENFILENAMEW dialog{};
    WCHAR path[MAX_PATH] = L"";
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd;
    dialog.lpstrFilter = L"PNG files\0*.png\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"png";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&dialog)) return;

    char utf8Path[MAX_PATH * 3]{};
    if (!WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8Path,
            static_cast<int>(sizeof(utf8Path)), nullptr, nullptr) ||
        !stbi_write_png(utf8Path, g_app.restored.W, g_app.restored.H, 1,
            g_app.restored.pixels.data(), g_app.restored.W)) {
        MessageBoxW(hwnd, L"Не удалось сохранить PNG", L"Ошибка", MB_ICONERROR);
    }
}

// Отрисовывает исходную и восстановленную панель, а также небольшую служебную строку снизу.
void DrawAll(HWND hwnd, HDC hdc) {
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = client.right;
    const int height = client.bottom;
    const int paneWidth = width / 2;
    const int imageHeight = std::max(0, height - kInfoHeight - 20);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(0, 0, 0));

    RECT leftTitle{ 0, 0, paneWidth, 20 };
    RECT rightTitle{ paneWidth, 0, width, 20 };
    DrawTextW(hdc, L"Исходное", -1, &leftTitle, DT_CENTER | DT_VCENTER);
    DrawTextW(hdc, L"Восстановленное", -1, &rightTitle, DT_CENTER | DT_VCENTER);

    if (!g_app.original.pixels.empty()) {
        DrawImageInRect(hdc, g_app.original, 0, 20, paneWidth, imageHeight);
    }
    if (!g_app.restored.pixels.empty()) {
        DrawImageInRect(hdc, g_app.restored, paneWidth, 20, paneWidth, imageHeight);
    }

    MoveToEx(hdc, paneWidth, 20, nullptr);
    LineTo(hdc, paneWidth, std::max(20, height - kInfoHeight));

    WCHAR text[512]{};
    swprintf_s(text,
        L"Размер: %dx%d (FFT: %dx%d) | Прямое: %.2f мс | Обратное: %.2f мс",
        g_app.original.W, g_app.original.H, g_app.paddedWidth, g_app.paddedHeight,
        g_app.forwardMs, g_app.inverseMs);
    RECT info{ 10, height - kInfoHeight + 4, width - 10, height - 46 };
    DrawTextW(hdc, text, -1, &info, DT_LEFT | DT_VCENTER);

    if (g_app.psnr >= 0.0) {
        swprintf_s(text, L"PSNR: %.2f дБ | MSE: %.4f | макс. ошибка: %d / 255",
            g_app.psnr, g_app.mse, g_app.maxError);
        info.top += 22;
        info.bottom += 22;
        DrawTextW(hdc, text, -1, &info, DT_LEFT | DT_VCENTER);

        SetTextColor(hdc, g_app.psnr > 40.0 ? RGB(0, 140, 0) : RGB(180, 0, 0));
        info.top += 22;
        info.bottom += 22;
        DrawTextW(hdc, g_app.psnr > 40.0
            ? L"✓ БПФ работает корректно (PSNR > 40 дБ)"
            : L"✗ Проверьте алгоритм (PSNR ≤ 40 дБ)", -1, &info, DT_LEFT | DT_VCENTER);
    }
}

// Добавляет пункт обычного меню. Используется для аккуратного создания меню приложения.
void AppendMenuItem(HMENU menu, UINT id, const wchar_t* text) {
    AppendMenuW(menu, MF_STRING, id, text);
}

// Создаёт главное окно с меню и запускает его демонстрацию.
BOOL CreateMainWindow(HINSTANCE instance, int showCommand) {
    HWND hwnd = CreateWindowW(kWindowClass, L"БПФ изображения — OpenMP",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, 0, 1000, 700,
        nullptr, nullptr, instance, nullptr);
    if (!hwnd) return FALSE;

    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU process = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    if (!bar || !file || !process || !help) return FALSE;

    AppendMenuItem(file, IDM_OPEN, L"&Открыть PNG...\tCtrl+O");
    AppendMenuItem(file, IDM_SAVE, L"&Сохранить результат...\tCtrl+S");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuItem(file, IDM_EXIT, L"Выход");
    AppendMenuItem(process, IDM_FFT_FWD, L"&Прямое БПФ\tF5");
    AppendMenuItem(process, IDM_FFT_INV, L"&Обратное БПФ\tF7");
    AppendMenuItem(process, IDM_RESET, L"&Сброс");
    AppendMenuItem(help, IDM_ABOUT, L"&О программе");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"&Файл");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(process), L"&Обработка");
    AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"&Справка");
    SetMenu(hwnd, bar);

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);
    return TRUE;
}

// Регистрирует класс главного окна. Класс задаёт обработчик сообщений и визуальные параметры окна.
ATOM RegisterMainWindow(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIcon(instance, MAKEINTRESOURCE(IDI_WINOPENMP));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kWindowClass;
    wc.hIconSm = LoadIcon(instance, MAKEINTRESOURCE(IDI_SMALL));
    return RegisterClassExW(&wc);
}

// Основной обработчик сообщений окна. Здесь обрабатываются события кнопок, клавиш, перерисовки и закрытия.
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_OPEN: OpenImage(hwnd); return 0;
        case IDM_SAVE: DoSave(hwnd); return 0;
        case IDM_FFT_FWD: DoForward(hwnd); return 0;
        case IDM_FFT_INV: DoInverse(hwnd); return 0;
        case IDM_RESET: DoReset(hwnd); return 0;
        case IDM_ABOUT:
            DialogBoxW(g_instance, MAKEINTRESOURCE(IDD_ABOUTBOX), hwnd, AboutProc);
            return 0;
        case IDM_EXIT: DestroyWindow(hwnd); return 0;
        default: break;
        }
        break;
    case WM_KEYDOWN:
        if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
            if (wParam == 'O') OpenImage(hwnd);
            else if (wParam == 'S') DoSave(hwnd);
        } else if (wParam == VK_F5) {
            DoForward(hwnd);
        } else if (wParam == VK_F7) {
            DoInverse(hwnd);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        DrawAll(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

// Обработчик диалога "О программе".
INT_PTR CALLBACK AboutProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    UNREFERENCED_PARAMETER(lParam);
    if (message == WM_INITDIALOG) return TRUE;
    if (message == WM_COMMAND && (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)) {
        EndDialog(hwnd, LOWORD(wParam));
        return TRUE;
    }
    return FALSE;
}

} // namespace

// Точка входа Win32-приложения.
int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR commandLine, int showCommand) {
    UNREFERENCED_PARAMETER(previous);
    UNREFERENCED_PARAMETER(commandLine);

    g_instance = instance;
    if (!RegisterMainWindow(instance) || !CreateMainWindow(instance, showCommand)) {
        MessageBoxW(nullptr, L"Не удалось создать главное окно", L"Ошибка", MB_ICONERROR);
        return 1;
    }

    MSG message{};
    int result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return result == -1 ? 1 : static_cast<int>(message.wParam);
}
