#include "CameraSettings.h"
#include "Lang.h"

#include <cstdio>
#include <cctype>

namespace rvc
{
    const std::vector<BrandTemplate>& GetBrandTemplates()
    {
        static const std::vector<BrandTemplate> brands = {
            { "hikvision", "Hikvision / HiLook / Annke / HiWatch",
              "/Streaming/Channels/{channel}0{sub1}",
              "Channel 1 main = 101, channel 1 secondary = 102." },
            { "hikvision-legacy", "Hikvision (old firmware) / Ezviz",
              "/h264/ch{channel}/{quality}/av_stream",
              "Format used by old Hikvision devices and most Ezviz." },
            { "dahua", "Dahua / Amcrest / Imou / Lorex",
              "/cam/realmonitor?channel={channel}&subtype={sub}",
              "subtype=0 main, subtype=1 secondary." },
            { "reolink", "Reolink",
              "/h264Preview_{channel2}_{quality}",
              "On 4K/H.265 models you may need to change h264Preview to h265Preview (use the generic brand)." },
            { "uniview", "Uniview (UNV)",
              "/unicast/c{channel}/s{sub}/live",
              "s0 main, s1 secondary." },
            { "tplink", "TP-Link Tapo / VIGI",
              "/stream{sub1}",
              "Requires creating a 'camera account' in the Tapo app. The channel is ignored." },
            { "axis", "Axis",
              "/axis-media/media.amp?camera={channel}",
              "Quality is set on the camera (stream profiles)." },
            { "foscam", "Foscam",
              "/video{quality_foscam}",
              "videoMain / videoSub. Usual RTSP port: 88 or 554." },
            { "xmeye", "XMEye / Xiongmai / Chinese generic",
              "/user={user}&password={password}&channel={channel}&stream={sub}.sdp?real_stream",
              "These cameras carry the credentials inside the path." },
            { "generic", "Generic (manual path)",
              "",
              "Type the path. Placeholders: {channel} {channel2} {sub} {sub1} {quality} {user} {password}." },
        };
        return brands;
    }

    const BrandTemplate* FindBrand(const std::string& id)
    {
        for (const auto& b : GetBrandTemplates())
        {
            if (id == b.id)
                return &b;
        }
        return nullptr;
    }

    const std::vector<Resolution>& GetResolutions()
    {
        static const std::vector<Resolution> res = {
            { 640, 360, "640 x 360 (nHD)" },
            { 640, 480, "640 x 480 (VGA 4:3)" },
            { 960, 540, "960 x 540 (qHD)" },
            { 1280, 720, "1280 x 720 (HD)" },
            { 1920, 1080, "1920 x 1080 (Full HD)" },
            { 2560, 1440, "2560 x 1440 (QHD)" },
            { 3840, 2160, "3840 x 2160 (4K)" },
        };
        return res;
    }

    std::string UrlEncode(const std::string& value)
    {
        static const char* hex = "0123456789ABCDEF";
        std::string out;
        out.reserve(value.size() * 3);
        for (unsigned char c : value)
        {
            if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            {
                out.push_back((char)c);
            }
            else
            {
                out.push_back('%');
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 0xF]);
            }
        }
        return out;
    }

    static void ReplaceAll(std::string& s, const std::string& from, const std::string& to)
    {
        if (from.empty())
            return;
        size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos)
        {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    }

    std::string ExpandPlaceholders(const std::string& tmpl, const CameraSettings& s)
    {
        std::string out = tmpl;
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%02d", s.channel);
        // nombres en inglés; los españoles de versiones anteriores siguen valiendo
        ReplaceAll(out, "{channel2}", buf);
        ReplaceAll(out, "{canal2}", buf);
        ReplaceAll(out, "{channel}", std::to_string(s.channel));
        ReplaceAll(out, "{canal}", std::to_string(s.channel));
        ReplaceAll(out, "{sub1}", std::to_string(s.stream == 0 ? 1 : 2));
        ReplaceAll(out, "{sub}", std::to_string(s.stream == 0 ? 0 : 1));
        ReplaceAll(out, "{quality_foscam}", s.stream == 0 ? "Main" : "Sub");
        ReplaceAll(out, "{calidad_foscam}", s.stream == 0 ? "Main" : "Sub");
        ReplaceAll(out, "{quality}", s.stream == 0 ? "main" : "sub");
        ReplaceAll(out, "{calidad}", s.stream == 0 ? "main" : "sub");
        ReplaceAll(out, "{user}", UrlEncode(s.user));
        ReplaceAll(out, "{usuario}", UrlEncode(s.user));
        ReplaceAll(out, "{password}", UrlEncode(s.password));
        ReplaceAll(out, "{clave}", UrlEncode(s.password));
        return out;
    }

    static std::string Trim(const std::string& s)
    {
        size_t b = 0, e = s.size();
        while (b < e && std::isspace((unsigned char)s[b])) b++;
        while (e > b && std::isspace((unsigned char)s[e - 1])) e--;
        return s.substr(b, e - b);
    }

    static std::string HostPart(const std::string& host)
    {
        std::string h = Trim(host);
        // quitar un "rtsp://" pegado por error
        if (h.rfind("rtsp://", 0) == 0)
            h = h.substr(7);
        while (!h.empty() && h.back() == '/')
            h.pop_back();
        // IPv6 sin corchetes
        if (h.find(':') != std::string::npos && h.front() != '[')
            h = "[" + h + "]";
        return h;
    }

    static std::string PathPart(const CameraSettings& s)
    {
        const BrandTemplate* brand = FindBrand(s.brand);
        std::string tmpl = (brand && brand->pathTemplate[0]) ? brand->pathTemplate : Trim(s.customPath);
        std::string path = ExpandPlaceholders(tmpl, s);
        if (!path.empty() && path.front() != '/')
            path = "/" + path;
        return path;
    }

    std::string BuildRtspUrl(const CameraSettings& s)
    {
        return "rtsp://" + HostPart(s.host) + ":" + std::to_string(s.port) + PathPart(s);
    }

    std::string BuildDisplayUrl(const CameraSettings& s)
    {
        std::string creds;
        if (!s.user.empty())
            creds = UrlEncode(s.user) + (s.password.empty() ? "" : ":****") + "@";
        std::string path = PathPart(s);
        if (!s.password.empty())
            ReplaceAll(path, UrlEncode(s.password), "****");
        return "rtsp://" + creds + HostPart(s.host) + ":" + std::to_string(s.port) + path;
    }

    std::string GstQuote(const std::string& value)
    {
        std::string out = "\"";
        for (char c : value)
        {
            if (c == '\\' || c == '"')
                out.push_back('\\');
            out.push_back(c);
        }
        out.push_back('"');
        return out;
    }

    static const char* DecoderChain(DecoderMode mode)
    {
        switch (mode)
        {
        // Los plugins de GPU no se incluyen (se cargaban dentro del servicio de cámaras de Windows
        // y algunos drivers lo cuelgan); los modos GPU de configuraciones viejas usan la CPU.
        case DecoderMode::H264Gpu:
        case DecoderMode::H264Cpu: return "rtph264depay ! h264parse ! avdec_h264";
        case DecoderMode::H265Gpu:
        case DecoderMode::H265Cpu: return "rtph265depay ! h265parse ! avdec_h265";
        case DecoderMode::Auto:
        default: return "decodebin";
        }
    }

    // Tramo final común: cola que descarta cuadros viejos (latencia mínima),
    // conversión a NV12 (tamaño original) y el appsink interno.
    static std::string Tail(bool named)
    {
        std::string t;
        t += "queue";
        if (named)
            t += " name=video";
        t += " max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream";
        t += " ! videoconvert ! video/x-raw,format=NV12";
        t += " ! appsink name=" + std::string(kAppSinkName) +
             " max-buffers=1 drop=true sync=false emit-signals=false";
        return t;
    }

    std::string BuildPipeline(const CameraSettings& s)
    {
        if (s.expertMode)
        {
            std::string user = Trim(s.expertPipeline);
            // Compatibilidad con obs-gstreamer: el pipeline termina en "video." y opcionalmente usa "audio."
            bool hasVideoRef = user.find("video.") != std::string::npos;
            bool hasAudioRef = user.find("audio.") != std::string::npos;
            std::string p;
            if (hasVideoRef)
            {
                p = user + " " + Tail(true);
            }
            else
            {
                while (!user.empty() && (user.back() == '!' || std::isspace((unsigned char)user.back())))
                    user.pop_back();
                p = user + " ! " + Tail(false);
            }
            if (hasAudioRef)
                p += " queue name=audio leaky=downstream ! fakesink sync=false async=false";
            return p;
        }

        std::string p = "rtspsrc location=" + GstQuote(BuildRtspUrl(s));
        if (!s.user.empty())
            p += " user-id=" + GstQuote(s.user);
        if (!s.password.empty())
            p += " user-pw=" + GstQuote(s.password);
        p += " latency=" + std::to_string(s.latencyMs < 0 ? 0 : s.latencyMs);
        p += s.useTcp ? " protocols=tcp" : " protocols=udp";
        p += " drop-on-latency=true do-retransmission=false";
        // Solo el video: si la cámara anuncia el audio primero, decodebin lo tomaría en su lugar.
        p += " ! application/x-rtp,media=video ! ";
        p += DecoderChain(s.decoder);
        p += " ! ";
        p += Tail(false);
        return p;
    }

    ImageAdjust ClampAdjust(const ImageAdjust& a)
    {
        auto clamp = [](int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); };
        ImageAdjust r = a;
        r.cropLeft = clamp(a.cropLeft, 0, 900);
        r.cropRight = clamp(a.cropRight, 0, 950 - r.cropLeft);
        r.cropTop = clamp(a.cropTop, 0, 900);
        r.cropBottom = clamp(a.cropBottom, 0, 950 - r.cropTop);
        r.fisheye = clamp(a.fisheye, -100, 100);
        r.zoom = clamp(a.zoom, 50, 300);
        r.brightness = clamp(a.brightness, -100, 100);
        r.contrast = clamp(a.contrast, -100, 100);
        r.saturation = clamp(a.saturation, -100, 100);
        r.rotation = (a.rotation == 90 || a.rotation == 180 || a.rotation == 270) ? a.rotation : 0;
        return r;
    }

    std::string Validate(const CameraSettings& s)
    {
        if (Trim(s.name).empty())
            return Tr("The camera name is missing.");
        if (s.width < 16 || s.height < 16 || s.width % 4 != 0 || s.height % 2 != 0)
            return Tr("The resolution width must be a multiple of 4 and the height must be even.");
        if (s.fps < 1 || s.fps > 60)
            return Tr("Frames per second must be between 1 and 60.");
        if (s.expertMode)
        {
            if (Trim(s.expertPipeline).empty())
                return Tr("The GStreamer pipeline is missing.");
            if (s.expertPipeline.find(kAppSinkName) != std::string::npos)
                return Tr("The pipeline must not include the internal appsink; end it with \"video.\".");
            return "";
        }
        if (Trim(s.host).empty())
            return Tr("The camera IP or host name is missing.");
        if (s.port < 1 || s.port > 65535)
            return Tr("Invalid port.");
        if (s.channel < 1 || s.channel > 256)
            return Tr("Invalid channel.");
        if (!FindBrand(s.brand))
            return Tr("Unknown brand.");
        if (s.brand == "generic" && Trim(s.customPath).empty())
            return Tr("For the generic brand you must enter the stream path.");
        return "";
    }
}
