// Pruebas de la construcción de URL y pipelines (portables: corren en Linux y Windows).
#include "../common/CameraSettings.h"

#include <cstdio>
#include <string>

static int failures = 0;

static void Check(const std::string& name, const std::string& got, const std::string& expected)
{
    if (got != expected)
    {
        std::printf("FALLA %s\n  esperado: %s\n  obtenido: %s\n", name.c_str(), expected.c_str(), got.c_str());
        failures++;
    }
    else
    {
        std::printf("ok    %s\n", name.c_str());
    }
}

static void CheckTrue(const std::string& name, bool value)
{
    std::printf("%s %s\n", value ? "ok   " : "FALLA", name.c_str());
    if (!value)
        failures++;
}

int main()
{
    rvc::CameraSettings s;
    s.host = "192.168.1.64";
    s.user = "admin";
    s.password = "Cl@ve#1";

    s.brand = "hikvision";
    Check("hikvision main", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/Streaming/Channels/101");
    s.stream = 1;
    Check("hikvision sub", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/Streaming/Channels/102");
    s.channel = 12;
    Check("hikvision canal 12 sub", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/Streaming/Channels/1202");
    s.channel = 1;
    s.stream = 0;

    s.brand = "dahua";
    Check("dahua", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/cam/realmonitor?channel=1&subtype=0");

    s.brand = "reolink";
    s.stream = 1;
    Check("reolink sub", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/h264Preview_01_sub");
    s.stream = 0;

    s.brand = "uniview";
    Check("uniview", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/unicast/c1/s0/live");

    s.brand = "tplink";
    s.stream = 1;
    Check("tapo sub", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/stream2");
    s.stream = 0;

    s.brand = "foscam";
    s.port = 88;
    Check("foscam", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:88/videoMain");
    s.port = 554;

    s.brand = "xmeye";
    Check("xmeye credenciales codificadas", rvc::BuildRtspUrl(s),
          "rtsp://192.168.1.64:554/user=admin&password=Cl%40ve%231&channel=1&stream=0.sdp?real_stream");
    Check("xmeye url visible oculta la clave", rvc::BuildDisplayUrl(s),
          "rtsp://admin:****@192.168.1.64:554/user=admin&password=****&channel=1&stream=0.sdp?real_stream");

    s.brand = "generic";
    s.customPath = "live/ch{canal2}_{sub}";
    Check("generica", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/live/ch01_0");

    s.brand = "hikvision";
    s.host = " rtsp://192.168.1.64/ ";
    Check("limpia host", rvc::BuildRtspUrl(s), "rtsp://192.168.1.64:554/Streaming/Channels/101");
    s.host = "fe80::1";
    Check("ipv6", rvc::BuildRtspUrl(s), "rtsp://[fe80::1]:554/Streaming/Channels/101");
    s.host = "192.168.1.64";

    Check("url visible", rvc::BuildDisplayUrl(s), "rtsp://admin:****@192.168.1.64:554/Streaming/Channels/101");

    Check("comillas gst", rvc::GstQuote("a\"b\\c"), "\"a\\\"b\\\\c\"");

    std::string p = rvc::BuildPipeline(s);
    Check("pipeline simple", p,
          "rtspsrc location=\"rtsp://192.168.1.64:554/Streaming/Channels/101\" user-id=\"admin\" user-pw=\"Cl@ve#1\""
          " latency=0 protocols=tcp drop-on-latency=true do-retransmission=false ! application/x-rtp,media=video ! decodebin ! "
          "queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream ! videoconvert ! videoscale add-borders=true"
          " ! video/x-raw,format=NV12,width=1280,height=720,pixel-aspect-ratio=1/1"
          " ! appsink name=rtspvcam_sink max-buffers=1 drop=true sync=false emit-signals=false");

    rvc::CameraSettings e;
    e.expertMode = true;
    e.expertPipeline = "rtspsrc location=rtsp://x/y latency=0 ! rtph264depay ! h264parse ! d3d11h264dec ! video.";
    p = rvc::BuildPipeline(e);
    CheckTrue("experto estilo OBS usa queue name=video", p.find("! video. queue name=video ") != std::string::npos);
    CheckTrue("experto sin audio no agrega fakesink", p.find("fakesink") == std::string::npos);

    e.expertPipeline = "uridecodebin uri=rtsp://x/y name=d d. ! video. d. ! audio.";
    p = rvc::BuildPipeline(e);
    CheckTrue("experto con audio agrega fakesink", p.find("queue name=audio") != std::string::npos);

    e.expertPipeline = "videotestsrc ! ";
    p = rvc::BuildPipeline(e);
    CheckTrue("experto sin video. se encadena", p.rfind("videotestsrc ! queue max-size-buffers=1", 0) == 0);

    Check("valida ok", rvc::Validate(s), "");
    s.host = "";
    CheckTrue("valida host vacío", !rvc::Validate(s).empty());
    s.host = "1.2.3.4";
    s.width = 1366;
    CheckTrue("valida ancho no múltiplo de 4", !rvc::Validate(s).empty());

    std::printf(failures ? "\n%d FALLAS\n" : "\nTodo OK\n", failures);
    return failures ? 1 : 0;
}
