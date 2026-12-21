// Configuración de una cámara virtual. Código portable (sin dependencias de Windows)
// para poder probarlo en cualquier plataforma.
#pragma once

#include <string>
#include <vector>

namespace rvc
{
    // Cantidad máxima de cámaras virtuales. Cada una tiene su propio CLSID fijo.
    constexpr int kMaxCameras = 8;

    enum class DecoderMode
    {
        Auto = 0,      // decodebin: detecta H.264/H.265 (por CPU: el instalador no incluye plugins de GPU)
        H264Gpu = 1,   // obsoleto: configuraciones viejas; se trata como H264Cpu
        H265Gpu = 2,   // obsoleto: configuraciones viejas; se trata como H265Cpu
        H264Cpu = 3,   // rtph264depay ! h264parse ! avdec_h264
        H265Cpu = 4,   // rtph265depay ! h265parse ! avdec_h265
    };

    struct CameraSettings
    {
        // Identidad
        std::string name = "Camara IP";   // nombre que ve Windows (UTF-8)
        bool enabled = true;

        // Modo simple
        std::string brand = "hikvision";  // id de BrandTemplate
        std::string host;                 // IP o nombre
        int port = 554;
        int channel = 1;                  // canal (1..N)
        int stream = 0;                   // 0 = principal, 1 = secundario (substream)
        std::string user;
        std::string password;
        std::string customPath;           // ruta para la marca "generica"
        bool useTcp = true;               // TCP evita pérdida de paquetes; UDP puede bajar latencia
        DecoderMode decoder = DecoderMode::Auto;

        // Modo experto
        bool expertMode = false;
        std::string expertPipeline;       // pipeline GStreamer tal como en obs-gstreamer

        // Comunes
        int latencyMs = 0;                // buffer de jitter de rtspsrc
        int width = 1280;
        int height = 720;
        int fps = 30;
    };

    struct BrandTemplate
    {
        const char* id;
        const char* displayName;  // UTF-8
        const char* pathTemplate; // con marcadores, ver ExpandPlaceholders
        const char* notes;        // UTF-8
    };

    // Lista de marcas conocidas. La última es "generica" (ruta manual).
    const std::vector<BrandTemplate>& GetBrandTemplates();
    const BrandTemplate* FindBrand(const std::string& id);

    struct Resolution
    {
        int width;
        int height;
        const char* label;
    };
    const std::vector<Resolution>& GetResolutions();

    // Reemplaza marcadores en una plantilla de ruta:
    //   {canal}   -> 1, 2, ...          {canal2} -> 01, 02, ...
    //   {sub}     -> 0 principal / 1 secundario
    //   {sub1}    -> 1 principal / 2 secundario
    //   {calidad} -> main / sub
    //   {usuario} {clave} -> credenciales codificadas para URL
    std::string ExpandPlaceholders(const std::string& tmpl, const CameraSettings& s);

    // Codifica caracteres reservados para usar en una URL (RFC 3986).
    std::string UrlEncode(const std::string& value);

    // URL RTSP sin credenciales (las credenciales van en user-id/user-pw de rtspsrc).
    std::string BuildRtspUrl(const CameraSettings& s);

    // URL para mostrar al usuario: rtsp://usuario:****@ip:554/ruta
    std::string BuildDisplayUrl(const CameraSettings& s);

    // Pipeline completo que termina en el appsink interno (nombre kAppSinkName),
    // con salida NV12 de width x height.
    constexpr const char* kAppSinkName = "rtspvcam_sink";
    std::string BuildPipeline(const CameraSettings& s);

    // Escapa un valor para usarlo entre comillas en la sintaxis de gst-launch.
    std::string GstQuote(const std::string& value);

    // Valida la configuración; devuelve mensaje de error en español o cadena vacía.
    std::string Validate(const CameraSettings& s);
}
