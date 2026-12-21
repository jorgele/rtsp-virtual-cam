#include "UiText.h"

#include "../common/WinUtil.h"

#include <vector>

namespace ui
{
    void InitLanguage(const std::wstring& cmdLine, bool save)
    {
        rvc::Language lang = rvc::UserWindowsLanguage();
        size_t pos = cmdLine.find(L"/lang=");
        if (pos != std::wstring::npos)
        {
            rvc::Language forced;
            if (rvc::LanguageFromCode(rvc::WideToUtf8(cmdLine.substr(pos + 6, 2)), forced))
                lang = forced;
        }
        rvc::SetLanguage(lang);
        if (save)
            rvc::SaveLanguage(lang);
        if (rvc::IsRightToLeft())
            SetProcessDefaultLayout(LAYOUT_RTL);
    }

    std::wstring T(const char* english)
    {
        return rvc::Utf8ToWide(rvc::Tr(english));
    }

    std::wstring T(const char* english, std::initializer_list<std::string> args)
    {
        return rvc::Utf8ToWide(rvc::Tr(english, args));
    }

    namespace
    {
        void Translate(HWND wnd)
        {
            int len = GetWindowTextLengthW(wnd);
            if (len <= 0)
                return;
            std::wstring text(len + 1, L'\0');
            GetWindowTextW(wnd, text.data(), len + 1);
            text.resize(len);
            std::string english = rvc::WideToUtf8(text);
            const char* translated = rvc::Tr(english.c_str());
            if (english != translated)
                SetWindowTextW(wnd, rvc::Utf8ToWide(translated).c_str());
        }

        BOOL CALLBACK TranslateChild(HWND child, LPARAM)
        {
            wchar_t cls[32] = {};
            GetClassNameW(child, cls, 32);
            // solo textos fijos: botones, casillas, grupos y etiquetas (no los cuadros de edición)
            if (lstrcmpiW(cls, L"Button") == 0 || lstrcmpiW(cls, L"Static") == 0)
            {
                Translate(child);
                // en árabe, orden de lectura de derecha a izquierda (puntuación en su lugar)
                if (rvc::IsRightToLeft())
                    SetWindowLongW(child, GWL_EXSTYLE, GetWindowLongW(child, GWL_EXSTYLE) | WS_EX_RTLREADING);
            }
            return TRUE;
        }

        // Copia de la plantilla del diálogo con WS_EX_LAYOUTRTL si el idioma es de derecha a izquierda.
        std::vector<BYTE> Template(HINSTANCE instance, int id)
        {
            HRSRC res = FindResourceW(instance, MAKEINTRESOURCEW(id), (LPCWSTR)RT_DIALOG);
            if (!res)
                return {};
            HGLOBAL mem = LoadResource(instance, res);
            const BYTE* data = static_cast<const BYTE*>(LockResource(mem));
            std::vector<BYTE> copy(data, data + SizeofResource(instance, res));
            // DLGTEMPLATEEX: dlgVer (2), signature (2), helpID (4), exStyle (4), ...
            if (copy.size() > 12 && *reinterpret_cast<WORD*>(&copy[2]) == 0xFFFF && rvc::IsRightToLeft())
                *reinterpret_cast<DWORD*>(&copy[8]) |= WS_EX_LAYOUTRTL;
            return copy;
        }
    }

    void LocalizeDialog(HWND dlg)
    {
        Translate(dlg);
        EnumChildWindows(dlg, TranslateChild, 0);
    }

    INT_PTR ShowDialog(HINSTANCE instance, int id, HWND parent, DLGPROC proc, LPARAM param)
    {
        auto t = Template(instance, id);
        if (t.empty())
            return -1;
        return DialogBoxIndirectParamW(instance, reinterpret_cast<LPCDLGTEMPLATEW>(t.data()), parent, proc, param);
    }

    HWND CreateDialogWindow(HINSTANCE instance, int id, HWND parent, DLGPROC proc, LPARAM param)
    {
        auto t = Template(instance, id);
        if (t.empty())
            return nullptr;
        return CreateDialogIndirectParamW(instance, reinterpret_cast<LPCDLGTEMPLATEW>(t.data()), parent, proc, param);
    }

    int Message(HWND owner, const std::wstring& text, UINT flags)
    {
        if (rvc::IsRightToLeft())
            flags |= MB_RTLREADING | MB_RIGHT;
        return MessageBoxW(owner, text.c_str(), L"RTSP Virtual Cam", flags);
    }
}
