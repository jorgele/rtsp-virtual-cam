#include "pch.h"
#include "../common/Lang.h"
#include "FrameProvider.h"

#include "../common/ColorConvert.h"
#include "../common/Log.h"
#include "../common/WinUtil.h"

#include <algorithm>
#include <cstring>

#pragma comment(lib, "gdi32.lib")

namespace
{
    // Si el último cuadro en vivo tiene más de esto, se muestra la imagen de estado.
    constexpr auto kLiveTimeout = std::chrono::milliseconds(2500);
}

FrameProvider::FrameProvider(const rvc::CameraSettings& settings, bool configured)
    : m_settings(settings), m_configured(configured)
{
    size_t size = (size_t)settings.width * settings.height * 3 / 2;
    m_live.resize(size);
    m_placeholder.resize(size);
}

FrameProvider::~FrameProvider()
{
    Stop();
}

void FrameProvider::Start()
{
    if (m_receiver || !m_configured || !m_settings.enabled)
        return;
    m_receiver = std::make_unique<rvc::RtspReceiver>(m_settings, rvc::LoadGStreamerBinDir());
    m_receiver->Start();
}

void FrameProvider::Stop()
{
    if (m_receiver)
    {
        m_receiver->Stop();
        m_receiver.reset();
    }
}

bool FrameProvider::WaitForNewFrame(std::chrono::milliseconds timeout)
{
    if (!m_receiver)
    {
        Sleep((DWORD)timeout.count());
        return false;
    }
    return m_receiver->WaitForNewFrame(m_lastSeq, timeout);
}

bool FrameProvider::IsLive() const
{
    return m_receiver && m_receiver->FramesReceived() > 0 && m_receiver->LastFrameAge() < kLiveTimeout;
}

const std::vector<uint8_t>& FrameProvider::CurrentNv12(bool& live)
{
    live = false;
    if (m_receiver)
    {
        m_receiver->ReadLatest(m_lastSeq, [&](const uint8_t* data, size_t size) {
            std::memcpy(m_live.data(), data, std::min(size, m_live.size()));
        });
        if (IsLive())
        {
            live = true;
            return m_live;
        }
    }

    std::string status;
    if (!m_configured)
        status = rvc::Tr("Camera not configured. Open 'RTSP Virtual Cam - Settings'.");
    else if (!m_settings.enabled)
        status = rvc::Tr("Camera disabled in the settings.");
    else if (m_receiver)
    {
        auto state = m_receiver->GetState(&status);
        if (state == rvc::ReceiverState::Playing)
            status = rvc::Tr("No signal; reconnecting...");
        if (status.empty())
            status = rvc::Tr("Connecting...");
    }
    if (status != m_placeholderText || m_placeholderText.empty())
        RenderPlaceholder(status);
    return m_placeholder;
}

void FrameProvider::RenderPlaceholder(const std::string& status)
{
    m_placeholderText = status;
    const int w = m_settings.width, h = m_settings.height;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // de arriba hacia abajo
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp = dc ? CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!dc || !bmp || !bits)
    {
        // Sin GDI: gris liso
        std::memset(m_placeholder.data(), 40, (size_t)w * h);
        std::memset(m_placeholder.data() + (size_t)w * h, 128, (size_t)w * h / 2);
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
        return;
    }

    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    RECT all{ 0, 0, w, h };
    HBRUSH bg = CreateSolidBrush(RGB(28, 32, 38));
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    // franja de acento
    RECT band{ 0, 0, w, std::max(4, h / 90) };
    HBRUSH accent = CreateSolidBrush(RGB(0, 120, 215));
    FillRect(dc, &band, accent);
    DeleteObject(accent);

    SetBkMode(dc, TRANSPARENT);
    auto makeFont = [&](int px, int weight) {
        return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    };

    HFONT title = makeFont(std::max(14, h / 12), FW_SEMIBOLD);
    HFONT body = makeFont(std::max(10, h / 26), FW_NORMAL);
    HFONT footer = makeFont(std::max(9, h / 40), FW_NORMAL);

    std::wstring name = rvc::Utf8ToWide(m_settings.name);
    std::wstring text = rvc::Utf8ToWide(status);
    int margin = w / 12;

    HGDIOBJ oldFont = SelectObject(dc, title);
    SetTextColor(dc, RGB(240, 240, 240));
    RECT r1{ margin, h * 30 / 100, w - margin, h * 48 / 100 };
    DrawTextW(dc, name.c_str(), -1, &r1, DT_CENTER | DT_BOTTOM | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(dc, body);
    SetTextColor(dc, RGB(190, 196, 204));
    RECT r2{ margin, h * 53 / 100, w - margin, h * 80 / 100 };
    DrawTextW(dc, text.c_str(), -1, &r2, DT_CENTER | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | (rvc::IsRightToLeft() ? DT_RTLREADING : 0));

    SelectObject(dc, footer);
    SetTextColor(dc, RGB(110, 118, 128));
    RECT r3{ margin, h * 88 / 100, w - margin, h * 96 / 100 };
    DrawTextW(dc, L"RTSP Virtual Cam", -1, &r3, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);

    GdiFlush();
    uint8_t* y = m_placeholder.data();
    uint8_t* uv = y + (size_t)w * h;
    rvc::BgraToNv12(static_cast<uint8_t*>(bits), (ptrdiff_t)w * 4, w, h, y, w, uv, w);

    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    DeleteObject(title);
    DeleteObject(body);
    DeleteObject(footer);
    DeleteObject(bmp);
    DeleteDC(dc);
}

bool FrameProvider::WriteNv12(uint8_t* y, ptrdiff_t yStride, uint8_t* uv, ptrdiff_t uvStride)
{
    std::lock_guard<std::mutex> lock(m_lock);
    bool live = false;
    const auto& frame = CurrentNv12(live);
    const int w = m_settings.width, h = m_settings.height;
    for (int row = 0; row < h; row++)
        std::memcpy(y + row * yStride, frame.data() + (size_t)row * w, w);
    const uint8_t* srcUv = frame.data() + (size_t)w * h;
    for (int row = 0; row < h / 2; row++)
        std::memcpy(uv + row * uvStride, srcUv + (size_t)row * w, w);
    return live;
}

bool FrameProvider::WriteBgra(uint8_t* dst, ptrdiff_t stride)
{
    std::lock_guard<std::mutex> lock(m_lock);
    bool live = false;
    const auto& frame = CurrentNv12(live);
    rvc::Nv12ToBgra(frame.data(), m_settings.width, m_settings.height, dst, stride);
    return live;
}
