// Pruebas del procesador de imagen: recorte, giro, espejo, ajuste a la salida, color, ojo de pez,
// reducción y relación de aspecto del píxel.
#include "../common/ImageProcessor.h"

#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <vector>

namespace
{
    int g_failures = 0;

    void Check(const char* name, bool ok)
    {
        std::printf("%s %s\n", ok ? "ok   " : "FALLA", name);
        if (!ok)
            g_failures++;
    }

    // Imagen NV12 con un valor distinto en cada píxel de luma y de croma.
    struct Image
    {
        int w, h, yStride, uvStride;
        std::vector<uint8_t> data;

        Image(int width, int height, int padding = 0)
            : w(width), h(height), yStride(width + padding), uvStride(width + padding)
        {
            data.assign((size_t)yStride * h + (size_t)uvStride * (h / 2), 0);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                    data[(size_t)y * yStride + x] = (uint8_t)((x * 3 + y * 7) & 0xFF);
            for (int y = 0; y < h / 2; y++)
                for (int x = 0; x < w / 2; x++)
                {
                    data[UvOffset() + (size_t)y * uvStride + x * 2] = (uint8_t)(40 + x * 2);
                    data[UvOffset() + (size_t)y * uvStride + x * 2 + 1] = (uint8_t)(60 + y * 3);
                }
        }
        size_t UvOffset() const { return (size_t)yStride * h; }
        uint8_t Y(int x, int y) const { return data[(size_t)y * yStride + x]; }
        uint8_t U(int x, int y) const { return data[UvOffset() + (size_t)y * uvStride + x * 2]; }
        uint8_t V(int x, int y) const { return data[UvOffset() + (size_t)y * uvStride + x * 2 + 1]; }

        rvc::Nv12View View(int parN = 1, int parD = 1) const
        {
            rvc::Nv12View v;
            v.y = data.data();
            v.uv = data.data() + UvOffset();
            v.yStride = yStride;
            v.uvStride = uvStride;
            v.width = w;
            v.height = h;
            v.parN = parN;
            v.parD = parD;
            return v;
        }
    };

    std::vector<uint8_t> Run(const Image& src, int ow, int oh, const rvc::ImageAdjust& a, int parN = 1, int parD = 1)
    {
        rvc::ImageProcessor p(ow, oh);
        p.SetAdjust(a);
        std::vector<uint8_t> out((size_t)ow * oh * 3 / 2);
        p.Process(src.View(parN, parD), out.data());
        return out;
    }

    // Compara la salida con una función (x, y) -> píxel de origen (luma) y (cx, cy) -> croma de origen.
    template <typename FY, typename FUV>
    bool Matches(const Image& src, const std::vector<uint8_t>& out, int ow, int oh, FY mapY, FUV mapUv)
    {
        for (int y = 0; y < oh; y++)
            for (int x = 0; x < ow; x++)
            {
                int sx, sy;
                mapY(x, y, sx, sy);
                if (out[(size_t)y * ow + x] != src.Y(sx, sy))
                {
                    std::printf("   luma (%d,%d): %d != %d\n", x, y, out[(size_t)y * ow + x], src.Y(sx, sy));
                    return false;
                }
            }
        const uint8_t* uv = out.data() + (size_t)ow * oh;
        for (int y = 0; y < oh / 2; y++)
            for (int x = 0; x < ow / 2; x++)
            {
                int sx, sy;
                mapUv(x, y, sx, sy);
                if (uv[((size_t)y * (ow / 2) + x) * 2] != src.U(sx, sy) || uv[((size_t)y * (ow / 2) + x) * 2 + 1] != src.V(sx, sy))
                {
                    std::printf("   croma (%d,%d)\n", x, y);
                    return false;
                }
            }
        return true;
    }
}

int main()
{
    const Image img(64, 36);
    const rvc::ImageAdjust neutral;

    {
        auto out = Run(img, 64, 36, neutral);
        Check("sin ajustes y mismo tamaño: copia exacta", Matches(img, out, 64, 36,
            [](int x, int y, int& sx, int& sy) { sx = x; sy = y; },
            [](int x, int y, int& sx, int& sy) { sx = x; sy = y; }));
    }
    {
        const Image padded(64, 36, 12);
        auto out = Run(padded, 64, 36, neutral);
        Check("origen con stride mayor al ancho", Matches(padded, out, 64, 36,
            [](int x, int y, int& sx, int& sy) { sx = x; sy = y; },
            [](int x, int y, int& sx, int& sy) { sx = x; sy = y; }));
    }
    {
        rvc::ImageAdjust a;
        a.cropLeft = 250;
        a.cropRight = 250;
        auto out = Run(img, 32, 36, a);
        Check("recorte de 25 % a cada lado", Matches(img, out, 32, 36,
            [](int x, int y, int& sx, int& sy) { sx = x + 16; sy = y; },
            [](int x, int y, int& sx, int& sy) { sx = x + 8; sy = y; }));
    }
    {
        rvc::ImageAdjust a;
        a.rotation = 180;
        auto out = Run(img, 64, 36, a);
        Check("giro de 180°", Matches(img, out, 64, 36,
            [](int x, int y, int& sx, int& sy) { sx = 63 - x; sy = 35 - y; },
            [](int x, int y, int& sx, int& sy) { sx = 31 - x; sy = 17 - y; }));
    }
    {
        rvc::ImageAdjust a;
        a.mirror = true;
        auto out = Run(img, 64, 36, a);
        Check("espejo", Matches(img, out, 64, 36,
            [](int x, int y, int& sx, int& sy) { sx = 63 - x; sy = y; },
            [](int x, int y, int& sx, int& sy) { sx = 31 - x; sy = y; }));
    }
    {
        const Image sq(32, 32);
        rvc::ImageAdjust a;
        a.rotation = 90;
        auto out = Run(sq, 32, 32, a);
        Check("giro de 90° a la derecha", Matches(sq, out, 32, 32,
            [](int x, int y, int& sx, int& sy) { sx = y; sy = 31 - x; },
            [](int x, int y, int& sx, int& sy) { sx = y; sy = 15 - x; }));
    }
    {
        // 16:9 en una salida cuadrada: bandas negras arriba y abajo, nada deformado
        auto out = Run(img, 36, 36, neutral);
        bool bands = out[0] == 16 && out[(size_t)35 * 36] == 16 && out[(size_t)18 * 36 + 18] != 16;
        Check("ajuste a la salida con bandas negras", bands);
    }
    {
        rvc::ImageAdjust a;
        a.brightness = 100;
        a.saturation = -100;
        auto out = Run(img, 64, 36, a);
        bool ok = out[0] == 110 && out[(size_t)64 * 36] == 128 && out[(size_t)64 * 36 + 1] == 128;
        Check("brillo y saturación", ok);
    }
    {
        // degradé horizontal: con ojo de pez, el borde izquierdo toma un punto más cercano al centro
        Image grad(64, 36);
        for (int y = 0; y < 36; y++)
            for (int x = 0; x < 64; x++)
                grad.data[(size_t)y * 64 + x] = (uint8_t)(x * 4);
        rvc::ImageAdjust a;
        a.fisheye = 100;
        auto out = Run(grad, 64, 36, a);
        bool ok = out[(size_t)18 * 64] > grad.Y(0, 18) + 20 && out[(size_t)18 * 64 + 63] < grad.Y(63, 18) - 20;
        Check("ojo de pez estira los bordes", ok);
    }
    {
        // ojo de pez acentuado (negativo): el centro no cambia y las esquinas quedan negras
        Image grad(64, 36);
        rvc::ImageAdjust a;
        a.fisheye = -100;
        auto out = Run(grad, 64, 36, a);
        auto plain = Run(grad, 64, 36, neutral);
        bool ok = out[0] == 16 && out[(size_t)18 * 64 + 32] == plain[(size_t)18 * 64 + 32];
        Check("ojo de pez acentuado", ok);
    }
    {
        // el recorte es recto sobre la imagen corregida: con corrección y recorte no hay bordes negros
        rvc::ImageAdjust a;
        a.fisheye = 100;
        a.cropLeft = a.cropRight = 100;
        a.cropTop = a.cropBottom = 100;
        Image flat(64, 36);
        std::fill(flat.data.begin(), flat.data.begin() + 64 * 36, (uint8_t)100);
        auto out = Run(flat, 64, 36, a);
        bool ok = true;
        for (int x = 0; x < 64; x++)
            ok = ok && out[x] != 16 && out[(size_t)35 * 64 + x] != 16;
        for (int y = 0; y < 36; y++)
            ok = ok && out[(size_t)y * 64] != 16 && out[(size_t)y * 64 + 63] != 16;
        Check("recorte recto después de corregir el ojo de pez", ok);
    }
    {
        // reducción grande (usa la imagen reducida a la mitad): una imagen lisa queda lisa
        Image flat(256, 144);
        std::fill(flat.data.begin(), flat.data.begin() + 256 * 144, (uint8_t)90);
        std::fill(flat.data.begin() + 256 * 144, flat.data.end(), (uint8_t)128);
        auto out = Run(flat, 64, 36, neutral);
        bool ok = true;
        for (size_t i = 0; i < (size_t)64 * 36; i++)
            ok = ok && out[i] == 90;
        Check("reducción de 4 veces", ok);
    }
    {
        // píxeles el doble de anchos (pixel-aspect-ratio 2/1): 32x36 se ve como 64x36, sin bandas
        const Image half(32, 36);
        auto out = Run(half, 64, 36, neutral, 2, 1);
        Check("relación de aspecto del píxel", out[0] != 16 && out[(size_t)35 * 64 + 63] != 16);
    }
    {
        rvc::ImageAdjust bad;
        bad.cropLeft = 990;
        bad.zoom = 1000;
        bad.rotation = 45;
        bad.brightness = -500;
        auto c = rvc::ClampAdjust(bad);
        Check("valores fuera de rango", c.cropLeft == 900 && c.zoom == 300 && c.rotation == 0 && c.brightness == -100);
    }

    std::printf(g_failures ? "FALLAS: %d\n" : "Todo OK\n", g_failures);
    return g_failures ? 1 : 0;
}
