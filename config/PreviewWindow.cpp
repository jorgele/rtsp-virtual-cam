#include "PreviewWindow.h"

#include "../common/ColorConvert.h"
#include "../common/RtspReceiver.h"
#include "../common/WinUtil.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <vector>

namespace preview
{
    namespace
    {
        constexpr UINT_PTR kTimerId = 1;
        const wchar_t* kClassName = L"RtspVirtualCamPreview";

        struct State
        {
            HWND hwnd = nullptr;
            rvc::CameraSettings settings;
            std::unique_ptr<rvc::RtspReceiver> receiver;
            std::vector<uint8_t> bgra;
            uint64_t seq = 0;
            bool hasFrame = false;
            int framesInWindow = 0;
            double fps = 0;
            std::chrono::steady_clock::time_point fpsStart = std::chrono::steady_clock::now();
        };

        std::unique_ptr<State> g_state;

        void UpdateTitle(State& s)
        {
            std::string status;
            auto st = s.receiver->GetState(&status);
            wchar_t title[512];
            if (st == rvc::ReceiverState::Playing && s.receiver->LastFrameAge() < std::chrono::seconds(2))
                swprintf_s(title, L"Vista previa: %s  |  %.1f fps  |  %dx%d",
                           rvc::Utf8ToWide(s.settings.name).c_str(), s.fps, s.settings.width, s.settings.height);
            else
                swprintf_s(title, L"Vista previa: %s  |  %s",
                           rvc::Utf8ToWide(s.settings.name).c_str(), rvc::Utf8ToWide(status).c_str());
            SetWindowTextW(s.hwnd, title);
        }

        void Paint(State& s, HDC dc)
        {
            RECT rc;
            GetClientRect(s.hwnd, &rc);
            int cw = rc.right, ch = rc.bottom;
            if (!s.hasFrame)
            {
                FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
                std::string status;
                s.receiver->GetState(&status);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(220, 220, 220));
                std::wstring text = rvc::Utf8ToWide(status.empty() ? "Conectando..." : status);
                RECT tr{ 20, 20, cw - 20, ch - 20 };
                DrawTextW(dc, text.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX);
                return;
            }

            // Mantener la relación de aspecto
            int w = s.settings.width, h = s.settings.height;
            double scale = std::min((double)cw / w, (double)ch / h);
            int dw = (int)(w * scale), dh = (int)(h * scale);
            int dx = (cw - dw) / 2, dy = (ch - dh) / 2;

            HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
            RECT bars[4] = { { 0, 0, cw, dy }, { 0, dy + dh, cw, ch }, { 0, dy, dx, dy + dh }, { dx + dw, dy, cw, dy + dh } };
            for (auto& b : bars)
                FillRect(dc, &b, black);

            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, dx, dy, dw, dh, 0, 0, w, h, s.bgra.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
        }

        LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
        {
            State* s = g_state && g_state->hwnd == hwnd ? g_state.get() : nullptr;
            switch (msg)
            {
            case WM_TIMER:
                if (s && wp == kTimerId)
                {
                    bool fresh = s->receiver->ReadLatest(s->seq, [&](const uint8_t* data, size_t) {
                        rvc::Nv12ToBgra(data, s->settings.width, s->settings.height, s->bgra.data(), (ptrdiff_t)s->settings.width * 4);
                    });
                    if (fresh)
                    {
                        s->hasFrame = true;
                        s->framesInWindow++;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    auto now = std::chrono::steady_clock::now();
                    double secs = std::chrono::duration<double>(now - s->fpsStart).count();
                    if (secs >= 1.0)
                    {
                        s->fps = s->framesInWindow / secs;
                        s->framesInWindow = 0;
                        s->fpsStart = now;
                        if (s->receiver->LastFrameAge() > std::chrono::seconds(2))
                        {
                            s->hasFrame = false;
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                        UpdateTitle(*s);
                    }
                }
                return 0;
            case WM_PAINT:
            {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(hwnd, &ps);
                if (s)
                    Paint(*s, dc);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_SIZE:
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                KillTimer(hwnd, kTimerId);
                if (s)
                {
                    s->hwnd = nullptr;
                    // detener la conexión fuera del manejador de mensajes de la ventana
                    std::unique_ptr<State> dead = std::move(g_state);
                    dead->receiver->Stop();
                }
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }

        void EnsureClass()
        {
            static bool registered = false;
            if (registered)
                return;
            WNDCLASSEXW wc{ sizeof(wc) };
            wc.lpfnWndProc = WndProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
            wc.lpszClassName = kClassName;
            RegisterClassExW(&wc);
            registered = true;
        }
    }

    void Close()
    {
        if (g_state && g_state->hwnd)
            DestroyWindow(g_state->hwnd);
        g_state.reset();
    }

    bool IsOpen()
    {
        return g_state && g_state->hwnd;
    }

    void SetImageAdjust(const rvc::ImageAdjust& adjust)
    {
        if (g_state && g_state->receiver)
        {
            g_state->settings.image = adjust;
            g_state->receiver->SetImageAdjust(adjust);
        }
    }

    void Show(HWND owner, const rvc::CameraSettings& settings, const std::string& gstBinDir)
    {
        Close();
        EnsureClass();

        auto s = std::make_unique<State>();
        s->settings = settings;
        s->bgra.resize((size_t)settings.width * settings.height * 4);
        s->receiver = std::make_unique<rvc::RtspReceiver>(settings, gstBinDir);

        // tamaño inicial: 960 px de ancho manteniendo el aspecto
        UINT dpi = GetDpiForWindow(owner ? owner : GetDesktopWindow());
        int cw = MulDiv(960, dpi, 96);
        int ch = cw * settings.height / settings.width;
        RECT r{ 0, 0, cw, ch };
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);

        HWND hwnd = CreateWindowExW(0, kClassName, L"Vista previa", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                    r.right - r.left, r.bottom - r.top, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!hwnd)
            return;
        s->hwnd = hwnd;
        g_state = std::move(s);
        g_state->receiver->Start();
        UpdateTitle(*g_state);
        SetTimer(hwnd, kTimerId, 10, nullptr);
        ShowWindow(hwnd, SW_SHOW);
    }
}
