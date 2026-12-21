// Conversiones de color en CPU (BT.601, rango limitado), suficientes para 1080p a 30 fps.
#pragma once

#include <cstddef>
#include <cstdint>

namespace rvc
{
    // NV12 contiguo (stride = width) -> BGRA (stride en bytes = dstStride).
    void Nv12ToBgra(const uint8_t* nv12, int width, int height, uint8_t* bgra, ptrdiff_t dstStride);

    // BGRA (stride srcStride) -> NV12 con strides arbitrarios para Y y UV.
    void BgraToNv12(const uint8_t* bgra, ptrdiff_t srcStride, int width, int height,
                    uint8_t* y, ptrdiff_t yStride, uint8_t* uv, ptrdiff_t uvStride);

    // Copia NV12 contiguo a un destino con stride (p. ej. un IMF2DBuffer).
    void CopyNv12(const uint8_t* src, int width, int height, uint8_t* dstY, ptrdiff_t dstStride, uint8_t* dstUv);
}
