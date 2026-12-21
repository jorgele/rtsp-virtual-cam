#include "ColorConvert.h"

#include <cstring>

namespace rvc
{
    static inline uint8_t Clamp(int v)
    {
        return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }

    void Nv12ToBgra(const uint8_t* nv12, int width, int height, uint8_t* bgra, ptrdiff_t dstStride)
    {
        const uint8_t* yPlane = nv12;
        const uint8_t* uvPlane = nv12 + (size_t)width * height;
        for (int row = 0; row < height; row++)
        {
            const uint8_t* yRow = yPlane + (size_t)row * width;
            const uint8_t* uvRow = uvPlane + (size_t)(row / 2) * width;
            uint8_t* out = bgra + row * dstStride;
            for (int col = 0; col < width; col++)
            {
                int c = yRow[col] - 16;
                int d = uvRow[col & ~1] - 128;
                int e = uvRow[(col & ~1) + 1] - 128;
                int c298 = 298 * c + 128;
                out[0] = Clamp((c298 + 516 * d) >> 8);           // B
                out[1] = Clamp((c298 - 100 * d - 208 * e) >> 8); // G
                out[2] = Clamp((c298 + 409 * e) >> 8);           // R
                out[3] = 255;
                out += 4;
            }
        }
    }

    void BgraToNv12(const uint8_t* bgra, ptrdiff_t srcStride, int width, int height,
                    uint8_t* y, ptrdiff_t yStride, uint8_t* uv, ptrdiff_t uvStride)
    {
        for (int row = 0; row < height; row++)
        {
            const uint8_t* in = bgra + row * srcStride;
            uint8_t* yRow = y + row * yStride;
            for (int col = 0; col < width; col++)
            {
                int b = in[0], g = in[1], r = in[2];
                yRow[col] = (uint8_t)(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
                in += 4;
            }
        }
        for (int row = 0; row < height / 2; row++)
        {
            const uint8_t* in0 = bgra + (2 * row) * srcStride;
            const uint8_t* in1 = in0 + srcStride;
            uint8_t* uvRow = uv + row * uvStride;
            for (int col = 0; col < width / 2; col++)
            {
                int b = (in0[0] + in0[4] + in1[0] + in1[4]) / 4;
                int g = (in0[1] + in0[5] + in1[1] + in1[5]) / 4;
                int r = (in0[2] + in0[6] + in1[2] + in1[6]) / 4;
                uvRow[2 * col] = Clamp(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
                uvRow[2 * col + 1] = Clamp(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
                in0 += 8;
                in1 += 8;
            }
        }
    }

    void CopyNv12(const uint8_t* src, int width, int height, uint8_t* dstY, ptrdiff_t dstStride, uint8_t* dstUv)
    {
        for (int row = 0; row < height; row++)
            std::memcpy(dstY + row * dstStride, src + (size_t)row * width, width);
        const uint8_t* srcUv = src + (size_t)width * height;
        for (int row = 0; row < height / 2; row++)
            std::memcpy(dstUv + row * dstStride, srcUv + (size_t)row * width, width);
    }
}
