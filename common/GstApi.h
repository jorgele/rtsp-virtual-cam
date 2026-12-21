// Carga dinámica de GStreamer (sin necesidad del SDK al compilar).
// GStreamer se instala aparte (runtime MSVC x86_64 oficial) y se carga en tiempo de ejecución,
// de modo que la cámara virtual funciona aunque GStreamer falte (muestra un aviso en la imagen).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace rvc
{
    typedef int gboolean;

    // Réplicas de estructuras públicas y estables de la ABI de GStreamer 1.x (64 bits).
    struct GError_
    {
        uint32_t domain;
        int32_t code;
        char* message;
    };

    struct GstMapInfo_
    {
        void* memory;
        int32_t flags;
        uint8_t* data;
        size_t size;
        size_t maxsize;
        void* user_data[4];
        void* reserved[4];
    };
    static_assert(sizeof(void*) == 8, "Solo se soporta 64 bits");
    static_assert(sizeof(GstMapInfo_) == 104, "GstMapInfo no coincide con la ABI de GStreamer");

    // GstVideoMeta (gst/video/gstvideometa.h): tamaños y strides reales de cada plano del cuadro.
    struct GstVideoMeta_
    {
        int32_t metaFlags;   // GstMeta.flags
        int32_t pad_;
        const void* info;    // GstMeta.info
        void* buffer;
        int32_t flags;
        int32_t format;
        uint32_t id;
        uint32_t width;
        uint32_t height;
        uint32_t n_planes;
        size_t offset[4];
        int32_t stride[4];
    };
    static_assert(offsetof(GstVideoMeta_, offset) == 48 && offsetof(GstVideoMeta_, stride) == 80,
                  "GstVideoMeta no coincide con la ABI de GStreamer");

    // GstMessage: el campo 'type' está después de GstMiniObject (64 bytes en 64 bits).
    constexpr size_t kGstMessageTypeOffset = 64;

    enum : int
    {
        GST_STATE_NULL_ = 1,
        GST_STATE_PLAYING_ = 4,
        GST_STATE_CHANGE_FAILURE_ = 0,
        GST_MESSAGE_EOS_ = 1 << 0,
        GST_MESSAGE_ERROR_ = 1 << 1,
        GST_MESSAGE_WARNING_ = 1 << 2,
        GST_MAP_READ_ = 1,
    };
    constexpr uint64_t GST_SECOND_ = 1000000000ull;
    constexpr uint64_t GST_MSECOND_ = 1000000ull;

    struct GstApi
    {
        gboolean (*gst_init_check)(int* argc, char*** argv, GError_** error);
        char* (*gst_version_string)();
        void* (*gst_parse_launch)(const char* description, GError_** error);
        void* (*gst_bin_get_by_name)(void* bin, const char* name);
        int (*gst_element_set_state)(void* element, int state);
        void* (*gst_element_get_bus)(void* element);
        void* (*gst_bus_timed_pop_filtered)(void* bus, uint64_t timeout, int types);
        void (*gst_message_parse_error)(void* message, GError_** error, char** debug);
        void (*gst_message_parse_warning)(void* message, GError_** error, char** debug);
        void (*gst_mini_object_unref)(void* object);
        void (*gst_object_unref)(void* object);
        void* (*gst_app_sink_try_pull_sample)(void* appsink, uint64_t timeout);
        void* (*gst_sample_get_buffer)(void* sample);
        void* (*gst_sample_get_caps)(void* sample);
        void* (*gst_caps_get_structure)(void* caps, unsigned index);
        gboolean (*gst_structure_get_int)(void* structure, const char* field, int* value);
        gboolean (*gst_structure_get_fraction)(void* structure, const char* field, int* num, int* den);
        // Opcional (biblioteca gstvideo): puede ser nullptr.
        GstVideoMeta_* (*gst_buffer_get_video_meta)(void* buffer);
        gboolean (*gst_buffer_map)(void* buffer, GstMapInfo_* info, int flags);
        void (*gst_buffer_unmap)(void* buffer, GstMapInfo_* info);
        void (*g_free)(void* mem);
        void (*g_error_free)(GError_* error);

        static int MessageType(void* message)
        {
            return *reinterpret_cast<int*>(reinterpret_cast<uint8_t*>(message) + kGstMessageTypeOffset);
        }
    };

    // Devuelve la API ya inicializada (gst_init) o nullptr con un mensaje de error.
    // binDir: carpeta "bin" del runtime de GStreamer. En Windows, si está vacía se busca
    // automáticamente (ver FindGStreamerBinDir). Thread-safe; se inicializa una sola vez por proceso.
    const GstApi* GetGstApi(const std::string& binDir, std::string& error);

    // Busca la carpeta bin del runtime de GStreamer (Windows: variables de entorno, registro,
    // rutas habituales). Devuelve cadena vacía si no se encuentra. En Linux devuelve "".
    std::string FindGStreamerBinDir();
}
