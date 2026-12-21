// Recibe el stream RTSP con GStreamer en un hilo propio, se reconecta solo
// y guarda siempre el último cuadro NV12 (sin cola: latencia mínima).
#pragma once

#include "CameraSettings.h"
#include "ImageProcessor.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rvc
{
    enum class ReceiverState
    {
        Stopped,
        Starting,    // cargando GStreamer / conectando
        Playing,     // recibiendo cuadros
        Error,       // falló; se reintenta solo
    };

    class RtspReceiver
    {
    public:
        using Clock = std::chrono::steady_clock;

        RtspReceiver(const CameraSettings& settings, const std::string& gstBinDir);
        ~RtspReceiver();
        RtspReceiver(const RtspReceiver&) = delete;
        RtspReceiver& operator=(const RtspReceiver&) = delete;

        void Start();
        void Stop();

        int Width() const { return m_settings.width; }
        int Height() const { return m_settings.height; }
        size_t FrameSize() const { return (size_t)m_settings.width * m_settings.height * 3 / 2; }

        // Llama a 'reader' con el último cuadro (NV12 contiguo: Y y luego UV, stride = ancho)
        // si su número de secuencia es mayor que 'lastSeq'. Devuelve true si había cuadro nuevo
        // y actualiza lastSeq. El puntero solo es válido durante la llamada.
        bool ReadLatest(uint64_t& lastSeq, const std::function<void(const uint8_t* data, size_t size)>& reader);

        // Espera hasta que haya un cuadro con secuencia > lastSeq, o hasta el timeout.
        bool WaitForNewFrame(uint64_t lastSeq, std::chrono::milliseconds timeout);

        // Antigüedad del último cuadro recibido (o un valor grande si nunca hubo uno).
        std::chrono::milliseconds LastFrameAge() const;

        // Cambia recorte, ojo de pez, color, etc. en vivo (se aplica desde el próximo cuadro).
        void SetImageAdjust(const ImageAdjust& adjust);

        // Tamaño de la imagen que manda la cámara (antes de procesarla). false si aún no llegó nada.
        bool GetSourceSize(int& width, int& height, double& pixelAspect) const;

        ReceiverState GetState(std::string* message = nullptr) const;
        uint64_t FramesReceived() const { return m_frames.load(); }

    private:
        void Run();
        bool RunPipelineOnce();
        void SetState(ReceiverState state, const std::string& message);
        bool SleepInterruptible(std::chrono::milliseconds duration);
        bool ProcessSample(const struct GstApi* gst, void* sample, bool& sizeWarned);

        CameraSettings m_settings;
        std::string m_gstBinDir;
        std::thread m_thread;
        std::atomic<bool> m_stop{ false };

        mutable std::mutex m_frameLock;
        std::condition_variable m_frameCv;
        std::vector<uint8_t> m_front;
        std::vector<uint8_t> m_back;
        uint64_t m_seq = 0;
        Clock::time_point m_lastFrameTime{};
        std::atomic<uint64_t> m_frames{ 0 };

        std::unique_ptr<ImageProcessor> m_processor;  // solo lo usa el hilo del receptor
        std::mutex m_adjustLock;
        ImageAdjust m_adjust;
        bool m_adjustChanged = false;
        std::atomic<int> m_srcW{ 0 }, m_srcH{ 0 }, m_parN{ 1 }, m_parD{ 1 };
        Clock::duration m_processTime{};
        int m_processCount = 0;

        mutable std::mutex m_stateLock;
        ReceiverState m_state = ReceiverState::Stopped;
        std::string m_stateMessage;

        std::mutex m_stopLock;
        std::condition_variable m_stopCv;
    };
}
