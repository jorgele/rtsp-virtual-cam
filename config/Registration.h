// Alta y baja de cámaras virtuales en Windows 11 (MFCreateVirtualCamera).
#pragma once

#include <string>

namespace reg
{
    // true si el sistema ofrece MFCreateVirtualCamera (Windows 11 o posterior).
    bool IsSupported();

    // Registra la cámara de la ranura 'slot' con el nombre dado, para todos los usuarios
    // y de forma persistente (sobrevive reinicios; no hace falta dejar esta app abierta).
    bool Register(int slot, const std::wstring& friendlyName, std::wstring& error);

    // Quita la cámara de Windows.
    bool Unregister(int slot, const std::wstring& friendlyName, std::wstring& error);
}
