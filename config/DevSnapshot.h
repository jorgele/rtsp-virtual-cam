#pragma once

#include <windows.h>

#include <string>

namespace dev
{
    // Herramienta de desarrollo para revisar las traducciones (ver DevSnapshot.cpp).
    int Snapshot(HINSTANCE instance, const std::wstring& dir);
}
