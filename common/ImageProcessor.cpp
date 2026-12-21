#include "ImageProcessor.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace rvc
{
    namespace
    {
        constexpr uint8_t kBlackY = 16;
        constexpr uint8_t kBlackUv = 128;
        // Fuerza máxima del ojo de pez (modelo de división: r' = r / (1 + k r²)); k > 0 corrige,
        // k < 0 acentúa.
        constexpr double kMaxFisheye = 0.8;

        uint8_t Clamp8(double v, int lo, int hi)
        {
            int i = (int)std::lround(v);
            return (uint8_t)(i < lo ? lo : (i > hi ? hi : i));
        }

        // Reduce una imagen NV12 a la mitad promediando bloques de 2x2.
        Nv12View Halve(const Nv12View& in, std::vector<uint8_t>& buffer)
        {
            const int w = std::max(2, in.width / 2), h = std::max(2, in.height / 2);
            const int cw = (w + 1) / 2, ch = (h + 1) / 2;          // muestras de croma de la salida
            const int icw = (in.width + 1) / 2, ich = (in.height + 1) / 2;
            buffer.resize((size_t)w * h + (size_t)cw * 2 * ch);
            uint8_t* y = buffer.data();
            uint8_t* uv = y + (size_t)w * h;

            for (int r = 0; r < h; r++)
            {
                const uint8_t* a = in.y + std::min(2 * r, in.height - 1) * in.yStride;
                const uint8_t* b = in.y + std::min(2 * r + 1, in.height - 1) * in.yStride;
                for (int c = 0; c < w; c++)
                {
                    int x0 = std::min(2 * c, in.width - 1), x1 = std::min(2 * c + 1, in.width - 1);
                    y[(size_t)r * w + c] = (uint8_t)((a[x0] + a[x1] + b[x0] + b[x1] + 2) >> 2);
                }
            }
            for (int r = 0; r < ch; r++)
            {
                const uint8_t* a = in.uv + std::min(2 * r, ich - 1) * in.uvStride;
                const uint8_t* b = in.uv + std::min(2 * r + 1, ich - 1) * in.uvStride;
                for (int c = 0; c < cw; c++)
                {
                    int x0 = std::min(2 * c, icw - 1) * 2, x1 = std::min(2 * c + 1, icw - 1) * 2;
                    uint8_t* d = uv + ((size_t)r * cw + c) * 2;
                    d[0] = (uint8_t)((a[x0] + a[x1] + b[x0] + b[x1] + 2) >> 2);
                    d[1] = (uint8_t)((a[x0 + 1] + a[x1 + 1] + b[x0 + 1] + b[x1 + 1] + 2) >> 2);
                }
            }

            Nv12View out = in;
            out.y = y;
            out.uv = uv;
            out.yStride = w;
            out.uvStride = (ptrdiff_t)cw * 2;
            out.width = w;
            out.height = h;
            return out;
        }

        // Coordenada continua (centro de píxel en i + 0.5) -> píxel de arriba/izquierda y peso 0..256.
        void Axis(double pos, int size, int& index, uint16_t& weight)
        {
            double p = pos - 0.5;
            if (size < 2 || p <= 0)
            {
                index = 0;
                weight = 0;
                return;
            }
            if (p >= size - 1)
            {
                index = size - 2;
                weight = 256;
                return;
            }
            index = (int)p;
            weight = (uint16_t)std::lround((p - index) * 256.0);
        }
    }

    ImageProcessor::ImageProcessor(int outWidth, int outHeight)
        : m_outW(outWidth), m_outH(outHeight)
    {
        BuildColorTables();
    }

    void ImageProcessor::SetAdjust(const ImageAdjust& adjust)
    {
        ImageAdjust a = ClampAdjust(adjust);
        if (a == m_adjust)
            return;
        m_adjust = a;
        m_dirty = true;
        BuildColorTables();
    }

    void ImageProcessor::BuildColorTables()
    {
        const double contrast = 1.0 + m_adjust.contrast / 100.0;      // 0..2
        const double brightness = m_adjust.brightness * 1.1;           // hasta ±110 niveles
        const double saturation = 1.0 + m_adjust.saturation / 100.0;  // 0..2
        for (int i = 0; i < 256; i++)
        {
            // rango completo: sin ajustes la tabla es la identidad (la imagen pasa sin cambios)
            m_yLut[i] = Clamp8((i - 128) * contrast + 128 + brightness, 0, 255);
            m_uvLut[i] = Clamp8((i - 128) * saturation + 128, 0, 255);
        }
    }

    bool ImageProcessor::MapPoint(double outX, double outY, int srcW, int srcH, double par,
                                  double& srcX, double& srcY) const
    {
        const ImageAdjust& a = m_adjust;
        const double sw = srcW * par, sh = srcH;  // imagen original en píxeles cuadrados
        const bool swap = a.rotation == 90 || a.rotation == 270;
        const double oW = swap ? sh : sw, oH = swap ? sw : sh;  // ya girada (como la ve el usuario)

        // (u, v): punto de la imagen ya corregida, del mismo tamaño que la original girada.
        // El recorte es un rectángulo recto sobre esa imagen corregida; se ajusta a la salida sin
        // deformar y con el zoom.
        const double cx0 = oW * a.cropLeft / 1000.0, cx1 = oW * (1.0 - a.cropRight / 1000.0);
        const double cy0 = oH * a.cropTop / 1000.0, cy1 = oH * (1.0 - a.cropBottom / 1000.0);
        const double scale = std::min(m_outW / (cx1 - cx0), m_outH / (cy1 - cy0)) * a.zoom / 100.0;
        double u = (cx0 + cx1) / 2 + (outX - m_outW / 2.0) / scale;
        double v = (cy0 + cy1) / 2 + (outY - m_outH / 2.0) / scale;
        if (u < cx0 || u > cx1 || v < cy0 || v > cy1)
            return false;

        // Ojo de pez: con k > 0 cada punto se toma de un radio menor de la original (estira los
        // bordes y endereza la distorsión de barril); con k < 0, de un radio mayor (la acentúa).
        if (a.fisheye != 0)
        {
            const double k = kMaxFisheye * a.fisheye / 100.0;
            const double dx = u - oW / 2, dy = v - oH / 2;
            const double r2 = (dx * dx + dy * dy) / (0.25 * (oW * oW + oH * oH));
            const double den = 1.0 + k * r2;
            if (den < 0.05)
                return false;
            const double f = 1.0 / den;
            u = oW / 2 + dx * f;
            v = oH / 2 + dy * f;
        }
        // fuera de la imagen original (bordes al acentuar el ojo de pez o con zoom menor a 100 %)
        if (u < 0 || u > oW || v < 0 || v > oH)
            return false;

        if (a.mirror)
            u = oW - u;

        double x, y;
        switch (a.rotation)
        {
        case 90:  x = v;      y = sh - u; break;
        case 180: x = sw - u; y = sh - v; break;
        case 270: x = sw - v; y = u;      break;
        default:  x = u;      y = v;      break;
        }
        srcX = x / par;
        srcY = y;
        return true;
    }

    int ImageProcessor::ChooseLevel(int srcW, int srcH, double par) const
    {
        const ImageAdjust& a = m_adjust;
        const double sw = srcW * par, sh = srcH;
        const bool swap = a.rotation == 90 || a.rotation == 270;
        const double oW = swap ? sh : sw, oH = swap ? sw : sh;
        const double cw = oW * (1.0 - (a.cropLeft + a.cropRight) / 1000.0);
        const double ch = oH * (1.0 - (a.cropTop + a.cropBottom) / 1000.0);
        const double scale = std::min(m_outW / cw, m_outH / ch) * a.zoom / 100.0;
        const double ratio = 1.0 / scale;  // píxeles originales por píxel de salida
        if (ratio >= 4.0 && srcW >= 8 && srcH >= 8)
            return 2;
        if (ratio >= 2.0 && srcW >= 4 && srcH >= 4)
            return 1;
        return 0;
    }

    void ImageProcessor::Rebuild(const Nv12View& v, int level, ptrdiff_t yStride, ptrdiff_t uvStride)
    {
        const double par = (double)m_parN / m_parD;
        const double fx = (double)v.width / m_srcW, fy = (double)v.height / m_srcH;
        const int cw = (v.width + 1) / 2, ch = (v.height + 1) / 2;

        m_yMap.resize((size_t)m_outW * m_outH);
        for (int oy = 0; oy < m_outH; oy++)
        {
            for (int ox = 0; ox < m_outW; ox++)
            {
                Tap& t = m_yMap[(size_t)oy * m_outW + ox];
                double sx, sy;
                if (!MapPoint(ox + 0.5, oy + 0.5, m_srcW, m_srcH, par, sx, sy))
                {
                    t = { -1, 0, 0 };
                    continue;
                }
                int x0, y0;
                Axis(sx * fx, v.width, x0, t.fx);
                Axis(sy * fy, v.height, y0, t.fy);
                t.offset = (int32_t)(y0 * yStride + x0);
            }
        }

        const int ow2 = m_outW / 2, oh2 = m_outH / 2;
        m_uvMap.resize((size_t)ow2 * oh2);
        for (int oy = 0; oy < oh2; oy++)
        {
            for (int ox = 0; ox < ow2; ox++)
            {
                Tap& t = m_uvMap[(size_t)oy * ow2 + ox];
                double sx, sy;
                // la muestra de croma (ox, oy) está en el centro del bloque de 2x2 de luma
                if (!MapPoint(2.0 * ox + 1.0, 2.0 * oy + 1.0, m_srcW, m_srcH, par, sx, sy))
                {
                    t = { -1, 0, 0 };
                    continue;
                }
                int x0, y0;
                Axis(sx * fx / 2.0, cw, x0, t.fx);
                Axis(sy * fy / 2.0, ch, y0, t.fy);
                t.offset = (int32_t)(y0 * uvStride + x0 * 2);
            }
        }

        m_level = level;
        m_yStride = yStride;
        m_uvStride = uvStride;
        m_dirty = false;
    }

    void ImageProcessor::Process(const Nv12View& src, uint8_t* dst)
    {
        const int parN = src.parN > 0 ? src.parN : 1, parD = src.parD > 0 ? src.parD : 1;
        const int level = ChooseLevel(src.width, src.height, (double)parN / parD);

        Nv12View v = src;
        for (int l = 0; l < level; l++)
            v = Halve(v, m_half[l]);

        if (m_dirty || src.width != m_srcW || src.height != m_srcH || parN != m_parN || parD != m_parD ||
            level != m_level || v.yStride != m_yStride || v.uvStride != m_uvStride)
        {
            m_srcW = src.width;
            m_srcH = src.height;
            m_parN = parN;
            m_parD = parD;
            Rebuild(v, level, v.yStride, v.uvStride);
        }

        const ptrdiff_t ys = v.yStride, uvs = v.uvStride;
        uint8_t* outY = dst;
        const size_t ny = m_yMap.size();
        for (size_t i = 0; i < ny; i++)
        {
            const Tap t = m_yMap[i];
            if (t.offset < 0)
            {
                outY[i] = kBlackY;
                continue;
            }
            const uint8_t* p = v.y + t.offset;
            const int top = p[0] * (256 - t.fx) + p[1] * t.fx;
            const int bot = p[ys] * (256 - t.fx) + p[ys + 1] * t.fx;
            outY[i] = m_yLut[(top * (256 - t.fy) + bot * t.fy + 32768) >> 16];
        }

        uint8_t* outUv = dst + (size_t)m_outW * m_outH;
        const size_t nuv = m_uvMap.size();
        for (size_t i = 0; i < nuv; i++)
        {
            const Tap t = m_uvMap[i];
            uint8_t* d = outUv + i * 2;
            if (t.offset < 0)
            {
                d[0] = d[1] = kBlackUv;
                continue;
            }
            const uint8_t* p = v.uv + t.offset;
            for (int c = 0; c < 2; c++)
            {
                const int top = p[c] * (256 - t.fx) + p[c + 2] * t.fx;
                const int bot = p[uvs + c] * (256 - t.fx) + p[uvs + c + 2] * t.fx;
                d[c] = m_uvLut[(top * (256 - t.fy) + bot * t.fy + 32768) >> 16];
            }
        }
    }
}
