// Prueba de integración del receptor contra un servidor RTSP real (se usa en Linux con el
// servidor de prueba tests/fake_camera.py). Uso:
//   receiver_test <puerto> <segundos> [clave] [decoder] [experto-pipeline]
#include "../common/RtspReceiver.h"
#include "../common/Log.h"

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv)
{
    rvc::SetLogToStderr(true);
    rvc::CameraSettings s;
    s.name = "prueba";
    s.host = "127.0.0.1";
    s.port = argc > 1 ? std::atoi(argv[1]) : 8554;
    int seconds = argc > 2 ? std::atoi(argv[2]) : 5;
    s.user = "admin";
    s.password = argc > 3 ? argv[3] : "Cl@ve#1";
    s.decoder = (rvc::DecoderMode)(argc > 4 ? std::atoi(argv[4]) : 0);
    if (argc > 5)
    {
        s.expertMode = true;
        s.expertPipeline = argv[5];
    }
    s.width = 640;
    s.height = 360;

    rvc::RtspReceiver r(s, "");
    r.Start();
    uint64_t seq = 0;
    int distinct = 0;
    bool sizeOk = true;
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end)
    {
        if (r.WaitForNewFrame(seq, std::chrono::milliseconds(200)))
        {
            r.ReadLatest(seq, [&](const uint8_t* data, size_t size) {
                if (size != 640 * 360 * 3 / 2) sizeOk = false;
                (void)data;
            });
            distinct++;
        }
    }
    std::string msg;
    auto state = r.GetState(&msg);
    r.Stop();
    std::printf("RESULTADO frames=%d recibidos=%llu estado=%d tam_ok=%d msg=%s\n", distinct,
                (unsigned long long)r.FramesReceived(), (int)state, sizeOk, msg.c_str());
    return 0;
}
