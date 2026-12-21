// Ventana de vista previa: muestra el stream tal como lo verá la cámara virtual.
#pragma once

#include "../common/CameraSettings.h"

#include <windows.h>

namespace preview
{
    // Abre (o reemplaza) la ventana de vista previa para esta configuración.
    void Show(HWND owner, const rvc::CameraSettings& settings, const std::string& gstBinDir);
    void Close();
}
