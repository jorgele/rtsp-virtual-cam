// Ventana de vista previa: muestra el stream tal como lo verá la cámara virtual.
// En modo "edición de recorte" muestra la imagen completa (ya corregida) con un recuadro cuyas
// esquinas, bordes o interior se arrastran con el mouse.
#pragma once

#include "../common/CameraSettings.h"

#include <windows.h>

#include <functional>

namespace preview
{
    // Abre (o reemplaza) la ventana de vista previa para esta configuración.
    void Show(HWND owner, const rvc::CameraSettings& settings, const std::string& gstBinDir);
    void Close();
    bool IsOpen();

    // Aplica en vivo los ajustes de imagen a la vista previa abierta.
    void SetImageAdjust(const rvc::ImageAdjust& adjust);

    // Activa o desactiva la edición del recorte con el mouse. 'keepAspect' mantiene la proporción
    // de la salida (sin bandas negras). 'onChange' recibe los ajustes cada vez que cambia el recorte.
    using CropCallback = std::function<void(const rvc::ImageAdjust&)>;
    void SetCropEditing(bool enabled, bool keepAspect, CropCallback onChange);
}
