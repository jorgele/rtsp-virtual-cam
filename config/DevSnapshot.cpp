// Herramienta de desarrollo: RtspCamConfig.exe /lang=xx /dev-snapshot=<carpeta>
// Dibuja cada ventana (sin conectarse a nada) en <carpeta>\<idioma>-<ventana>.bmp y anota en
// <carpeta>\<idioma>-overflow.txt los textos que no entran en su control.
#include "DevSnapshot.h"

#include "UiText.h"
#include "resource.h"

#include "../common/WinUtil.h"

#include <commctrl.h>

#include <cstdio>
#include <string>

namespace dev
{
    namespace
    {
        INT_PTR CALLBACK PlainProc(HWND dlg, UINT msg, WPARAM, LPARAM)
        {
            if (msg == WM_INITDIALOG)
            {
                ui::LocalizeDialog(dlg);
                return TRUE;
            }
            return FALSE;
        }

        struct CheckContext
        {
            FILE* out;
            const char* dialog;
            int problems;
        };

        BOOL CALLBACK CheckChild(HWND child, LPARAM lp)
        {
            auto* ctx = reinterpret_cast<CheckContext*>(lp);
            wchar_t cls[32] = {};
            GetClassNameW(child, cls, 32);
            bool button = lstrcmpiW(cls, L"Button") == 0;
            if (!button && lstrcmpiW(cls, L"Static") != 0)
                return TRUE;
            int len = GetWindowTextLengthW(child);
            if (len <= 0)
                return TRUE;
            std::wstring text(len + 1, L'\0');
            GetWindowTextW(child, text.data(), len + 1);
            text.resize(len);

            RECT rc;
            GetClientRect(child, &rc);
            LONG style = GetWindowLongW(child, GWL_STYLE);
            int type = style & BS_TYPEMASK;
            int avail = rc.right;
            bool group = button && type == BS_GROUPBOX;
            if (button && (type == BS_AUTOCHECKBOX || type == BS_CHECKBOX || type == BS_AUTORADIOBUTTON || type == BS_RADIOBUTTON))
                avail -= MulDiv(18, GetDpiForWindow(child), 96);
            else if (button && !group)
                avail -= MulDiv(10, GetDpiForWindow(child), 96);
            else if (group)
                avail -= MulDiv(16, GetDpiForWindow(child), 96);

            HDC dc = GetDC(child);
            HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(child, WM_GETFONT, 0, 0));
            RECT need{ 0, 0, avail, 0 };
            bool multiline = !button && rc.bottom > MulDiv(20, GetDpiForWindow(child), 96);
            DrawTextW(dc, text.c_str(), -1, &need, DT_CALCRECT | DT_NOPREFIX | (multiline ? DT_WORDBREAK : DT_SINGLELINE));
            SelectObject(dc, old);
            ReleaseDC(child, dc);

            bool tooWide = need.right > avail;
            bool tooTall = multiline && need.bottom > rc.bottom;
            if (tooWide || tooTall)
            {
                ctx->problems++;
                std::fprintf(ctx->out, "%s: \"%s\" necesita %ldx%ld, hay %dx%ld\n", ctx->dialog, rvc::WideToUtf8(text).c_str(),
                             need.right, need.bottom, avail, rc.bottom);
            }
            return TRUE;
        }

        void SaveBitmap(HWND wnd, const std::wstring& path)
        {
            RECT rc;
            GetWindowRect(wnd, &rc);
            int w = rc.right - rc.left, h = rc.bottom - rc.top;
            HDC screen = GetDC(nullptr);
            HDC mem = CreateCompatibleDC(screen);
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            void* bits = nullptr;
            HBITMAP bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            HGDIOBJ old = SelectObject(mem, bmp);
            PrintWindow(wnd, mem, PW_RENDERFULLCONTENT);
            SelectObject(mem, old);

            BITMAPFILEHEADER fh{};
            fh.bfType = 0x4D42;
            fh.bfOffBits = sizeof(fh) + sizeof(BITMAPINFOHEADER);
            fh.bfSize = fh.bfOffBits + (DWORD)w * h * 4;
            if (FILE* f = _wfopen(path.c_str(), L"wb"))
            {
                std::fwrite(&fh, sizeof(fh), 1, f);
                std::fwrite(&bmi.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f);
                std::fwrite(bits, 1, (size_t)w * h * 4, f);
                std::fclose(f);
            }
            DeleteObject(bmp);
            DeleteDC(mem);
            ReleaseDC(nullptr, screen);
        }
    }

    int Snapshot(HINSTANCE instance, const std::wstring& dir)
    {
        const char* code = rvc::LanguageCode(rvc::GetLanguage());
        std::wstring prefix = dir + L"\\" + rvc::Utf8ToWide(code) + L"-";
        FILE* out = _wfopen((prefix + L"overflow.txt").c_str(), L"w");
        if (!out)
            return 2;
        struct { int id; const char* name; } dialogs[] = { { IDD_MAIN, "main" }, { IDD_CAMERA, "camera" }, { IDD_IMAGE, "image" } };
        int problems = 0;
        for (const auto& d : dialogs)
        {
            HWND dlg = ui::CreateDialogWindow(instance, d.id, nullptr, PlainProc, 0);
            if (!dlg)
                continue;
            SetWindowPos(dlg, nullptr, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            ShowWindow(dlg, SW_SHOWNOACTIVATE);
            UpdateWindow(dlg);
            CheckContext ctx{ out, d.name, 0 };
            EnumChildWindows(dlg, CheckChild, (LPARAM)&ctx);
            problems += ctx.problems;
            SaveBitmap(dlg, prefix + rvc::Utf8ToWide(d.name) + L".bmp");
            DestroyWindow(dlg);
        }
        std::fprintf(out, "problemas: %d\n", problems);
        std::fclose(out);
        return problems ? 1 : 0;
    }
}
