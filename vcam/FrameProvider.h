// Fuente de cuadros para la cámara virtual: video RTSP en vivo o, si no hay señal,
// una imagen con el estado ("Conectando...", errores, etc.).
#pragma once

#include "../common/CameraSettings.h"
#include "../common/RtspReceiver.h"

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class FrameProvider
{
public:
    explicit FrameProvider(const rvc::CameraSettings& settings, bool configured);
    ~FrameProvider();

    void Start();
    void Stop();

    // Espera hasta que haya un cuadro nuevo del stream o venza el timeout.
    bool WaitForNewFrame(std::chrono::milliseconds timeout);

    // true si el video en vivo está llegando (si no, se entrega la imagen de estado).
    bool IsLive() const;

    // Escribe el cuadro actual en NV12 (planos con stride). Devuelve true si es un cuadro en vivo.
    bool WriteNv12(uint8_t* y, ptrdiff_t yStride, uint8_t* uv, ptrdiff_t uvStride);

    // Escribe el cuadro actual en BGRA (RGB32 de Media Foundation).
    bool WriteBgra(uint8_t* dst, ptrdiff_t stride);

private:
    const std::vector<uint8_t>& CurrentNv12(bool& live);
    void RenderPlaceholder(const std::string& status);

    rvc::CameraSettings m_settings;
    bool m_configured;
    std::unique_ptr<rvc::RtspReceiver> m_receiver;
    uint64_t m_lastSeq = 0;

    std::mutex m_lock;
    std::vector<uint8_t> m_live;        // copia del último cuadro en vivo
    std::vector<uint8_t> m_placeholder; // NV12 de la imagen de estado
    std::string m_placeholderText;
};
