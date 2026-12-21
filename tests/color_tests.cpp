// Prueba de ida y vuelta BGRA -> NV12 -> BGRA.
#include "../common/ColorConvert.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

int main()
{
    const int w = 64, h = 32;
    std::vector<uint8_t> bgra(w * h * 4), back(w * h * 4), nv12(w * h * 3 / 2);
    // bloques de color uniformes de 2x2 (el submuestreo de croma no pierde información)
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            uint8_t* p = &bgra[(y * w + x) * 4];
            int bx = x / 2, by = y / 2;
            p[0] = (uint8_t)(bx * 8);
            p[1] = (uint8_t)(by * 16);
            p[2] = (uint8_t)(255 - bx * 8);
            p[3] = 255;
        }
    rvc::BgraToNv12(bgra.data(), w * 4, w, h, nv12.data(), w, nv12.data() + w * h, w);
    rvc::Nv12ToBgra(nv12.data(), w, h, back.data(), w * 4);
    int maxErr = 0;
    for (size_t i = 0; i < bgra.size(); i++)
    {
        int e = std::abs((int)bgra[i] - (int)back[i]);
        if (e > maxErr) maxErr = e;
    }
    std::printf("error máximo ida y vuelta: %d\n", maxErr);
    // gris medio -> Y=126 aprox, U=V=128
    std::vector<uint8_t> gray(4 * 2 * 4, 128), g12(4 * 2 * 3 / 2);
    rvc::BgraToNv12(gray.data(), 16, 4, 2, g12.data(), 4, g12.data() + 8, 4);
    std::printf("gris: Y=%d U=%d V=%d\n", g12[0], g12[8], g12[9]);
    bool ok = maxErr <= 4 && g12[8] == 128 && g12[9] == 128;
    std::printf(ok ? "Todo OK\n" : "FALLA\n");
    return ok ? 0 : 1;
}
