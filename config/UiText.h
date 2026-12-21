// Textos de la interfaz de la configuración: traducción, ventanas en el idioma de Windows y
// cuadros de mensaje (de derecha a izquierda en árabe).
#pragma once

#include "../common/Lang.h"

#include <windows.h>

#include <initializer_list>
#include <string>

namespace ui
{
    // Elige el idioma (el de Windows, o /lang=xx en la línea de comandos), lo guarda para la cámara
    // y, en árabe, espeja las ventanas.
    void InitLanguage(const std::wstring& cmdLine, bool save = true);

    std::wstring T(const char* english);
    std::wstring T(const char* english, std::initializer_list<std::string> args);

    // Traduce el título y los textos fijos de un diálogo (escritos en inglés en app.rc).
    void LocalizeDialog(HWND dlg);

    int Message(HWND owner, const std::wstring& text, UINT flags);

    // DialogBoxParam / CreateDialogParam que, en árabe, crean el diálogo espejado.
    INT_PTR ShowDialog(HINSTANCE instance, int id, HWND parent, DLGPROC proc, LPARAM param);
    HWND CreateDialogWindow(HINSTANCE instance, int id, HWND parent, DLGPROC proc, LPARAM param);
}
