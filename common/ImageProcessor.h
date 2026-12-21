// Procesa cada cuadro NV12 de la cámara: recorte, corrección de ojo de pez, zoom, giro, espejo,
// escalado al tamaño de salida (manteniendo la relación de aspecto) y brillo/contraste/saturación.
//
// Todo el mapeo geométrico se resuelve con una tabla precalculada: para cada píxel de salida se
// guarda de qué punto de la imagen original sale. La tabla se rehace solo cuando cambian los
// ajustes o el tamaño de la imagen; cada cuadro cuesta una interpolación bilineal por píxel.
#pragma once

#include "CameraSettings.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rvc
{
    struct Nv12View
    {
        const uint8_t* y = nullptr;
        const uint8_t* uv = nullptr;
        ptrdiff_t yStride = 0;
        ptrdiff_t uvStride = 0;
        int width = 0;   // tamaño de la imagen (ancho y alto pares o no)
        int height = 0;
        int parN = 1;    // relación de aspecto del píxel (pixel-aspect-ratio)
        int parD = 1;
    };

    class ImageProcessor
    {
    public:
        // Tamaño de salida (ancho múltiplo de 2, alto par).
        ImageProcessor(int outWidth, int outHeight);

        void SetAdjust(const ImageAdjust& adjust);
        const ImageAdjust& Adjust() const { return m_adjust; }

        // Escribe el cuadro procesado en 'dst' (NV12 contiguo: Y de outWidth x outHeight y luego UV).
        void Process(const Nv12View& src, uint8_t* dst);

        // Punto de la imagen original (en píxeles, coordenadas de centro de píxel = x + 0.5) del que
        // sale el punto (x, y) de la salida. Devuelve false si cae fuera (se pinta negro).
        bool MapPoint(double outX, double outY, int srcW, int srcH, double par, double& srcX, double& srcY) const;

    private:
        struct Tap
        {
            int32_t offset;  // desplazamiento del píxel de arriba a la izquierda; -1 = negro
            uint16_t fx;     // peso horizontal (0..256)
            uint16_t fy;     // peso vertical (0..256)
        };

        void Rebuild(const Nv12View& src, int level, ptrdiff_t yStride, ptrdiff_t uvStride);
        int ChooseLevel(int srcW, int srcH, double par) const;
        void BuildColorTables();

        int m_outW, m_outH;
        ImageAdjust m_adjust;
        bool m_dirty = true;

        // clave de la tabla actual
        int m_srcW = 0, m_srcH = 0, m_parN = 0, m_parD = 0, m_level = -1;
        ptrdiff_t m_yStride = 0, m_uvStride = 0;

        std::vector<Tap> m_yMap;
        std::vector<Tap> m_uvMap;
        uint8_t m_yLut[256];
        uint8_t m_uvLut[256];

        // imagen reducida a la mitad (o a un cuarto) cuando la salida es mucho más chica que la
        // original: evita el "aliasing" del muestreo bilineal
        std::vector<uint8_t> m_half[2];
    };
}
