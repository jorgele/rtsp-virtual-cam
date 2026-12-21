// Utilidades Windows: conversiones UTF-8/UTF-16, registro, DPAPI, CLSIDs de las cámaras.
#pragma once
#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "Lang.h"

#include <string>
#include <vector>

#include "CameraSettings.h"

namespace rvc
{
    std::wstring Utf8ToWide(const std::string& s);
    std::string WideToUtf8(const std::wstring& s);

    bool RegReadString(HKEY root, const wchar_t* path, const wchar_t* name, std::wstring& value);

    // Raíz de configuración: HKLM\SOFTWARE\RtspVirtualCam (vista de 64 bits).
    constexpr const wchar_t* kConfigKey = L"SOFTWARE\\RtspVirtualCam";

    // Un CLSID fijo por "ranura" de cámara: así la DLL sabe qué configuración leer.
    extern const GUID kCameraClsids[kMaxCameras];
    int SlotFromClsid(const GUID& clsid); // -1 si no corresponde
    std::wstring GuidToString(const GUID& guid); // {XXXXXXXX-...}

    // Configuración persistente (HKLM). Las contraseñas se cifran con DPAPI a nivel de máquina
    // para que el servicio Frame Server (cuenta LOCAL SERVICE) pueda descifrarlas.
    bool LoadCamera(int slot, CameraSettings& settings);
    bool SaveCamera(int slot, const CameraSettings& settings, std::string& error);
    bool DeleteCamera(int slot);
    std::vector<int> ListCameraSlots();

    std::string LoadGStreamerBinDir();             // vacío = detección automática
    bool SaveGStreamerBinDir(const std::string& dir);

    // Idioma de la interfaz. La configuración usa el de Windows del usuario y lo guarda en HKLM
    // para que la cámara (dentro de un servicio de Windows) muestre sus mensajes en el mismo.
    Language UserWindowsLanguage();
    bool SaveLanguage(Language language);
    void ApplySavedLanguage();  // para la cámara: el guardado o, si no hay, el del sistema

    // Carpeta de logs: %ProgramData%\RtspVirtualCam\logs (la crea si falta).
    std::string GetLogDirectory();
}

#endif
