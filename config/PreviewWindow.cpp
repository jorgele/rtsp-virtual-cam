#include "PreviewWindow.h"

#include "../common/ColorConvert.h"
#include "../common/RtspReceiver.h"
#include "../common/WinUtil.h"
#include "UiText.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

#pragma comment(lib, "msimg32.lib")

namespace preview
{
    namespace
    {
        constexpr UINT_PTR kTimerId = 1;
        const wchar_t* kClassName = L"RtspVirtualCamPreview";
        constexpr double kMinCrop = 0.05;  // tamaño mínimo del recuadro (fracción de la imagen)

        // Partes del recuadro que se arrastran
        enum Hit : int
        {
            HitNone = 0,
            HitLeft = 1,
            HitRight = 2,
            HitTop = 4,
            HitBottom = 8,
            HitMove = 16,
        };

        struct Box
        {
            double x0, y0, x1, y1;  // fracciones (0..1) de la imagen corregida completa
        };

        struct State
        {
            HWND hwnd = nullptr;
            rvc::CameraSettings settings;
            rvc::ImageAdjust adjust;
            std::unique_ptr<rvc::RtspReceiver> receiver;
            std::vector<uint8_t> bgra;
            uint64_t seq = 0;
            bool hasFrame = false;
            int framesInWindow = 0;
            double fps = 0;
            std::chrono::steady_clock::time_point fpsStart = std::chrono::steady_clock::now();

            bool cropEdit = false;
            bool keepAspect = true;
            CropCallback onCrop;
            int drag = HitNone;
            POINT dragStart{};
            Box dragBox{};
        };

        std::unique_ptr<State> g_state;

        // Lo que recibe el receptor: en edición de recorte, la imagen completa (sin recorte ni zoom).
        void ApplyToReceiver(State& s)
        {
            rvc::ImageAdjust a = s.adjust;
            if (s.cropEdit)
            {
                a.cropLeft = a.cropRight = a.cropTop = a.cropBottom = 0;
                a.zoom = 100;
            }
            s.receiver->SetImageAdjust(a);
        }

        Box CropBox(const rvc::ImageAdjust& a)
        {
            return { a.cropLeft / 1000.0, a.cropTop / 1000.0, 1.0 - a.cropRight / 1000.0, 1.0 - a.cropBottom / 1000.0 };
        }

        void SetCropBox(State& s, const Box& b)
        {
            s.adjust.cropLeft = (int)std::lround(b.x0 * 1000);
            s.adjust.cropTop = (int)std::lround(b.y0 * 1000);
            s.adjust.cropRight = (int)std::lround((1.0 - b.x1) * 1000);
            s.adjust.cropBottom = (int)std::lround((1.0 - b.y1) * 1000);
            s.adjust = rvc::ClampAdjust(s.adjust);
            if (s.onCrop)
                s.onCrop(s.adjust);
        }

        // Rectángulo (en la ventana) donde se dibuja el cuadro de salida.
        void OutputRect(const State& s, double& dx, double& dy, double& dw, double& dh)
        {
            RECT rc;
            GetClientRect(s.hwnd, &rc);
            double w = s.settings.width, h = s.settings.height;
            double scale = std::min(rc.right / w, rc.bottom / h);
            dw = std::floor(w * scale);
            dh = std::floor(h * scale);
            dx = std::floor((rc.right - dw) / 2);
            dy = std::floor((rc.bottom - dh) / 2);
        }

        // Tamaño de la imagen corregida completa (girada, en píxeles cuadrados).
        bool OrientedSize(const State& s, double& oW, double& oH)
        {
            int w, h;
            double par;
            if (!s.receiver->GetSourceSize(w, h, par))
                return false;
            bool swap = s.adjust.rotation == 90 || s.adjust.rotation == 270;
            oW = swap ? h : w * par;
            oH = swap ? w * par : h;
            return oW > 0 && oH > 0;
        }

        // Rectángulo (en la ventana) que ocupa la imagen completa en edición de recorte.
        bool FrameRect(const State& s, double& fx, double& fy, double& fw, double& fh)
        {
            double oW, oH;
            if (!OrientedSize(s, oW, oH))
                return false;
            double dx, dy, dw, dh;
            OutputRect(s, dx, dy, dw, dh);
            double W = s.settings.width, H = s.settings.height;
            double sc = std::min(W / oW, H / oH);
            double k = dw / W;  // de píxeles de salida a píxeles de la ventana
            fw = oW * sc * k;
            fh = oH * sc * k;
            fx = dx + (dw - fw) / 2;
            fy = dy + (dh - fh) / 2;
            return true;
        }

        // Relación alto/ancho (en fracciones) que da la proporción de la salida.
        bool AspectFactor(const State& s, double& k)
        {
            double oW, oH;
            if (!OrientedSize(s, oW, oH))
                return false;
            double A = (double)s.settings.width / s.settings.height;
            k = oW / (oH * A);  // alto = ancho * k
            return true;
        }

        bool Valid(const Box& b)
        {
            const double e = 1e-9;
            return b.x0 >= -e && b.y0 >= -e && b.x1 <= 1 + e && b.y1 <= 1 + e &&
                   b.x1 - b.x0 >= kMinCrop - e && b.y1 - b.y0 >= kMinCrop - e;
        }

        // Ajusta el recuadro a la proporción de la salida, achicándolo alrededor de su centro.
        void FitAspect(State& s)
        {
            double k;
            if (!AspectFactor(s, k))
                return;
            Box b = CropBox(s.adjust);
            double w = b.x1 - b.x0, h = b.y1 - b.y0;
            double cx = (b.x0 + b.x1) / 2, cy = (b.y0 + b.y1) / 2;
            if (h > w * k)
                h = w * k;
            else
                w = h / k;
            if (std::fabs((b.x1 - b.x0) - w) < 0.002 && std::fabs((b.y1 - b.y0) - h) < 0.002)
                return;
            SetCropBox(s, { cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2 });
        }

        int HitTest(const State& s, int mx, int my)
        {
            double fx, fy, fw, fh;
            if (!s.cropEdit || !FrameRect(s, fx, fy, fw, fh))
                return HitNone;
            Box b = CropBox(s.adjust);
            double l = fx + b.x0 * fw, r = fx + b.x1 * fw, t = fy + b.y0 * fh, bt = fy + b.y1 * fh;
            double tol = MulDiv(8, GetDpiForWindow(s.hwnd), 96);
            int hit = HitNone;
            bool inY = my >= t - tol && my <= bt + tol, inX = mx >= l - tol && mx <= r + tol;
            if (inY && std::fabs(mx - l) <= tol) hit |= HitLeft;
            else if (inY && std::fabs(mx - r) <= tol) hit |= HitRight;
            if (inX && std::fabs(my - t) <= tol) hit |= HitTop;
            else if (inX && std::fabs(my - bt) <= tol) hit |= HitBottom;
            if (hit == HitNone && mx > l && mx < r && my > t && my < bt)
                hit = HitMove;
            return hit;
        }

        void Drag(State& s, int mx, int my)
        {
            double fx, fy, fw, fh;
            if (!FrameRect(s, fx, fy, fw, fh))
                return;
            const Box a = s.dragBox;
            double ddx = (mx - s.dragStart.x) / fw, ddy = (my - s.dragStart.y) / fh;
            Box b = a;

            if (s.drag == HitMove)
            {
                double w = a.x1 - a.x0, h = a.y1 - a.y0;
                b.x0 = std::clamp(a.x0 + ddx, 0.0, 1.0 - w);
                b.y0 = std::clamp(a.y0 + ddy, 0.0, 1.0 - h);
                b.x1 = b.x0 + w;
                b.y1 = b.y0 + h;
                SetCropBox(s, b);
                return;
            }

            const bool L = s.drag & HitLeft, R = s.drag & HitRight, T = s.drag & HitTop, B = s.drag & HitBottom;
            if (L) b.x0 = std::clamp(a.x0 + ddx, 0.0, a.x1 - kMinCrop);
            if (R) b.x1 = std::clamp(a.x1 + ddx, a.x0 + kMinCrop, 1.0);
            if (T) b.y0 = std::clamp(a.y0 + ddy, 0.0, a.y1 - kMinCrop);
            if (B) b.y1 = std::clamp(a.y1 + ddy, a.y0 + kMinCrop, 1.0);

            double k;
            if (s.keepAspect && AspectFactor(s, k))
            {
                double w = b.x1 - b.x0, h = b.y1 - b.y0;
                double w0 = a.x1 - a.x0, h0 = a.y1 - a.y0;
                bool horiz = L || R, vert = T || B;
                if (horiz && vert)
                {
                    // esquina: manda el lado que más cambió; la esquina opuesta queda fija
                    if (std::fabs(w - w0) / w0 >= std::fabs(h - h0) / h0)
                        h = w * k;
                    else
                        w = h / k;
                    if (L) b.x0 = b.x1 - w; else b.x1 = b.x0 + w;
                    if (T) b.y0 = b.y1 - h; else b.y1 = b.y0 + h;
                }
                else if (horiz)
                {
                    h = w * k;  // borde izquierdo o derecho: el alto se ajusta centrado
                    double cy = (a.y0 + a.y1) / 2;
                    b.y0 = cy - h / 2;
                    b.y1 = cy + h / 2;
                }
                else
                {
                    w = h / k;  // borde de arriba o de abajo: el ancho se ajusta centrado
                    double cx = (a.x0 + a.x1) / 2;
                    b.x0 = cx - w / 2;
                    b.x1 = cx + w / 2;
                }
                if (!Valid(b))
                {
                    // se sale de la imagen: el mayor tamaño intermedio que entra
                    Box best = a;
                    for (int i = 1; i <= 40; i++)
                    {
                        double t = i / 40.0;
                        Box c{ a.x0 + t * (b.x0 - a.x0), a.y0 + t * (b.y0 - a.y0), a.x1 + t * (b.x1 - a.x1), a.y1 + t * (b.y1 - a.y1) };
                        if (Valid(c))
                            best = c;
                    }
                    b = best;
                }
            }
            SetCropBox(s, b);
        }

        void UpdateTitle(State& s)
        {
            std::string status;
            auto st = s.receiver->GetState(&status);
            std::wstring title = ui::T("Preview: {0}", { s.settings.name });
            if (st == rvc::ReceiverState::Playing && s.receiver->LastFrameAge() < std::chrono::seconds(2))
            {
                wchar_t info[64];
                swprintf_s(info, L"  |  %.1f fps  |  %dx%d", s.fps, s.settings.width, s.settings.height);
                title += info;
                if (s.cropEdit)
                    title += L"  |  " + ui::T("Drag the corners or edges of the box");
            }
            else
                title += L"  |  " + rvc::Utf8ToWide(status);
            SetWindowTextW(s.hwnd, title.c_str());
        }

        void Shade(HDC dc, double x0, double y0, double x1, double y1)
        {
            int l = (int)std::lround(x0), t = (int)std::lround(y0), r = (int)std::lround(x1), b = (int)std::lround(y1);
            if (r <= l || b <= t)
                return;
            static HDC srcDc = nullptr;
            static HBITMAP srcBmp = nullptr;
            if (!srcDc)
            {
                srcDc = CreateCompatibleDC(nullptr);
                BITMAPINFO bmi{};
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = 1;
                bmi.bmiHeader.biHeight = 1;
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                void* bits = nullptr;
                srcBmp = CreateDIBSection(srcDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
                if (bits)
                    *static_cast<uint32_t*>(bits) = 0;
                SelectObject(srcDc, srcBmp);
            }
            BLENDFUNCTION bf{ AC_SRC_OVER, 0, 150, 0 };
            AlphaBlend(dc, l, t, r - l, b - t, srcDc, 0, 0, 1, 1, bf);
        }

        void PaintCropOverlay(State& s, HDC dc)
        {
            double fx, fy, fw, fh;
            if (!FrameRect(s, fx, fy, fw, fh))
                return;
            Box b = CropBox(s.adjust);
            double l = fx + b.x0 * fw, r = fx + b.x1 * fw, t = fy + b.y0 * fh, bt = fy + b.y1 * fh;

            // oscurecer lo que queda afuera
            Shade(dc, fx, fy, fx + fw, t);
            Shade(dc, fx, bt, fx + fw, fy + fh);
            Shade(dc, fx, t, l, bt);
            Shade(dc, r, t, fx + fw, bt);

            int px = std::max(1, MulDiv(2, GetDpiForWindow(s.hwnd), 96));
            HPEN pen = CreatePen(PS_SOLID, px, RGB(255, 210, 0));
            HGDIOBJ oldPen = SelectObject(dc, pen);
            HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, (int)std::lround(l), (int)std::lround(t), (int)std::lround(r) + 1, (int)std::lround(bt) + 1);

            // tiradores en las esquinas y en el medio de cada borde
            int hs = MulDiv(5, GetDpiForWindow(s.hwnd), 96);
            SelectObject(dc, GetStockObject(WHITE_BRUSH));
            double xs[3] = { l, (l + r) / 2, r }, ys[3] = { t, (t + bt) / 2, bt };
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                {
                    if (i == 1 && j == 1)
                        continue;
                    int cx = (int)std::lround(xs[i]), cy = (int)std::lround(ys[j]);
                    Rectangle(dc, cx - hs, cy - hs, cx + hs + 1, cy + hs + 1);
                }
            SelectObject(dc, oldBrush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }

        void Paint(State& s, HDC dc)
        {
            RECT rc;
            GetClientRect(s.hwnd, &rc);
            FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
            if (!s.hasFrame)
            {
                std::string status;
                s.receiver->GetState(&status);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(220, 220, 220));
                std::wstring text = rvc::Utf8ToWide(status.empty() ? rvc::Tr("Connecting...") : status);
                RECT tr{ 20, 20, rc.right - 20, rc.bottom - 20 };
                DrawTextW(dc, text.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX);
                return;
            }

            double dx, dy, dw, dh;
            OutputRect(s, dx, dy, dw, dh);
            int w = s.settings.width, h = s.settings.height;
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, (int)dx, (int)dy, (int)dw, (int)dh, 0, 0, w, h, s.bgra.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);

            if (s.cropEdit)
                PaintCropOverlay(s, dc);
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
                {
                    // doble búfer: sin parpadeo al dibujar el recuadro encima de la imagen
                    RECT rc;
                    GetClientRect(hwnd, &rc);
                    HDC mem = CreateCompatibleDC(dc);
                    HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1L, rc.right), std::max(1L, rc.bottom));
                    HGDIOBJ old = SelectObject(mem, bmp);
                    Paint(*s, mem);
                    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                    SelectObject(mem, old);
                    DeleteObject(bmp);
                    DeleteDC(mem);
                }
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_SETCURSOR:
                if (s && s->cropEdit && LOWORD(lp) == HTCLIENT)
                {
                    POINT p;
                    GetCursorPos(&p);
                    ScreenToClient(hwnd, &p);
                    int hit = s->drag != HitNone ? s->drag : HitTest(*s, p.x, p.y);
                    LPCWSTR cursor = IDC_ARROW;
                    if (hit == HitMove) cursor = IDC_SIZEALL;
                    else if (hit == (HitLeft | HitTop) || hit == (HitRight | HitBottom)) cursor = IDC_SIZENWSE;
                    else if (hit == (HitRight | HitTop) || hit == (HitLeft | HitBottom)) cursor = IDC_SIZENESW;
                    else if (hit == HitLeft || hit == HitRight) cursor = IDC_SIZEWE;
                    else if (hit == HitTop || hit == HitBottom) cursor = IDC_SIZENS;
                    SetCursor(LoadCursor(nullptr, cursor));
                    return TRUE;
                }
                break;
            case WM_LBUTTONDOWN:
                if (s && s->cropEdit)
                {
                    int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
                    int hit = HitTest(*s, x, y);
                    if (hit != HitNone)
                    {
                        if (s->keepAspect && hit != HitMove)
                            FitAspect(*s);
                        s->drag = hit;
                        s->dragStart = { x, y };
                        s->dragBox = CropBox(s->adjust);
                        SetCapture(hwnd);
                    }
                }
                return 0;
            case WM_MOUSEMOVE:
                if (s && s->drag != HitNone)
                {
                    Drag(*s, (short)LOWORD(lp), (short)HIWORD(lp));
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            case WM_LBUTTONUP:
            case WM_CAPTURECHANGED:
                if (s && s->drag != HitNone)
                {
                    s->drag = HitNone;
                    if (msg == WM_LBUTTONUP)
                        ReleaseCapture();
                }
                return 0;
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
        if (!g_state || !g_state->receiver)
            return;
        g_state->adjust = rvc::ClampAdjust(adjust);
        g_state->settings.image = g_state->adjust;
        ApplyToReceiver(*g_state);
        if (g_state->hwnd)
            InvalidateRect(g_state->hwnd, nullptr, FALSE);
    }

    void SetCropEditing(bool enabled, bool keepAspect, CropCallback onChange)
    {
        if (!g_state || !g_state->receiver)
            return;
        State& s = *g_state;
        s.cropEdit = enabled;
        s.keepAspect = keepAspect;
        s.onCrop = std::move(onChange);
        s.drag = HitNone;
        if (enabled && keepAspect)
            FitAspect(s);
        ApplyToReceiver(s);
        if (s.hwnd)
        {
            UpdateTitle(s);
            InvalidateRect(s.hwnd, nullptr, FALSE);
        }
    }

    void Show(HWND owner, const rvc::CameraSettings& settings, const std::string& gstBinDir)
    {
        Close();
        EnsureClass();

        auto s = std::make_unique<State>();
        s->settings = settings;
        s->adjust = rvc::ClampAdjust(settings.image);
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
        // En árabe las ventanas se espejan; la imagen de la cámara no.
        SetWindowLongW(hwnd, GWL_EXSTYLE, GetWindowLongW(hwnd, GWL_EXSTYLE) & ~WS_EX_LAYOUTRTL);
        s->hwnd = hwnd;
        g_state = std::move(s);
        g_state->receiver->Start();
        UpdateTitle(*g_state);
        SetTimer(hwnd, kTimerId, 10, nullptr);
        ShowWindow(hwnd, SW_SHOW);
    }
}
