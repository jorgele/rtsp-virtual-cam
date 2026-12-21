#include "RtspReceiver.h"
#include "Lang.h"
#include "GstApi.h"
#include "Log.h"

#include <algorithm>
#include <cstring>

namespace rvc
{
    namespace
    {
        // Tiempo máximo para recibir el primer cuadro (conexión + negociación + primer keyframe).
        constexpr auto kFirstFrameTimeout = std::chrono::seconds(15);
        // Si deja de llegar video por este tiempo se reinicia la conexión.
        constexpr auto kStallTimeout = std::chrono::seconds(5);
        constexpr auto kMaxBackoff = std::chrono::seconds(5);
    }

    RtspReceiver::RtspReceiver(const CameraSettings& settings, const std::string& gstBinDir)
        : m_settings(settings), m_gstBinDir(gstBinDir)
    {
        m_front.resize(FrameSize());
        m_back.resize(FrameSize());
        m_processor = std::make_unique<ImageProcessor>(settings.width, settings.height);
        m_processor->SetAdjust(settings.image);
        m_adjust = settings.image;
    }

    bool RtspReceiver::GetSourceSize(int& width, int& height, double& pixelAspect) const
    {
        width = m_srcW;
        height = m_srcH;
        pixelAspect = (double)m_parN / m_parD;
        return width > 0 && height > 0;
    }

    void RtspReceiver::SetImageAdjust(const ImageAdjust& adjust)
    {
        std::lock_guard<std::mutex> lock(m_adjustLock);
        m_adjust = adjust;
        m_adjustChanged = true;
    }

    // Lee el cuadro NV12 (tamaño original) del sample y lo procesa al tamaño de salida en m_back.
    bool RtspReceiver::ProcessSample(const GstApi* gst, void* sample, bool& sizeWarned)
    {
        void* caps = gst->gst_sample_get_caps(sample);
        void* st = caps ? gst->gst_caps_get_structure(caps, 0) : nullptr;
        int w = 0, h = 0, parN = 1, parD = 1;
        if (!st || !gst->gst_structure_get_int(st, "width", &w) || !gst->gst_structure_get_int(st, "height", &h) ||
            w < 2 || h < 2)
        {
            if (!sizeWarned)
                Log("[%s] Cuadro sin tamaño en los caps", m_settings.name.c_str());
            sizeWarned = true;
            return false;
        }
        if (!gst->gst_structure_get_fraction(st, "pixel-aspect-ratio", &parN, &parD) || parN <= 0 || parD <= 0)
            parN = parD = 1;

        void* buffer = gst->gst_sample_get_buffer(sample);
        GstMapInfo_ map{};
        if (!buffer || !gst->gst_buffer_map(buffer, &map, GST_MAP_READ_))
            return false;

        // Disposición estándar de NV12 en GStreamer; si el cuadro trae GstVideoMeta, se usa esa.
        auto roundUp = [](size_t v, size_t a) { return (v + a - 1) / a * a; };
        size_t yStride = roundUp((size_t)w, 4), uvStride = yStride;
        size_t uvOffset = yStride * roundUp((size_t)h, 2);
        if (gst->gst_buffer_get_video_meta)
        {
            if (const GstVideoMeta_* meta = gst->gst_buffer_get_video_meta(buffer))
            {
                if (meta->n_planes >= 2 && meta->stride[0] > 0 && meta->stride[1] > 0)
                {
                    yStride = (size_t)meta->stride[0];
                    uvStride = (size_t)meta->stride[1];
                    uvOffset = meta->offset[1];
                }
            }
        }
        const size_t needed = uvOffset + uvStride * (size_t)((h + 1) / 2);
        bool ok = map.size >= needed && yStride >= (size_t)w && uvStride >= roundUp((size_t)w, 2);
        if (ok)
        {
            {
                std::lock_guard<std::mutex> lock(m_adjustLock);
                if (m_adjustChanged)
                {
                    m_processor->SetAdjust(m_adjust);
                    m_adjustChanged = false;
                }
            }
            m_parN = parN;
            m_parD = parD;
            m_srcW = w;
            m_srcH = h;
            Nv12View view;
            view.y = map.data;
            view.uv = map.data + uvOffset;
            view.yStride = (ptrdiff_t)yStride;
            view.uvStride = (ptrdiff_t)uvStride;
            view.width = w;
            view.height = h;
            view.parN = parN;
            view.parD = parD;
            auto t0 = Clock::now();
            m_processor->Process(view, m_back.data());
            m_processTime += Clock::now() - t0;
            if (++m_processCount == 300)
            {
                Log("[%s] Procesamiento de imagen: %.2f ms por cuadro (%dx%d -> %dx%d)", m_settings.name.c_str(),
                    std::chrono::duration<double, std::milli>(m_processTime).count() / m_processCount, w, h,
                    m_settings.width, m_settings.height);
            }
        }
        else if (!sizeWarned)
        {
            sizeWarned = true;
            Log("[%s] Cuadro de tamaño inesperado: %zu bytes para %dx%d (se esperaban %zu)", m_settings.name.c_str(),
                map.size, w, h, needed);
        }
        gst->gst_buffer_unmap(buffer, &map);
        return ok;
    }

    RtspReceiver::~RtspReceiver()
    {
        Stop();
    }

    void RtspReceiver::Start()
    {
        if (m_thread.joinable())
            return;
        m_stop = false;
        SetState(ReceiverState::Starting, Tr("Starting..."));
        m_thread = std::thread(&RtspReceiver::Run, this);
    }

    void RtspReceiver::Stop()
    {
        if (!m_thread.joinable())
            return;
        {
            std::lock_guard<std::mutex> lock(m_stopLock);
            m_stop = true;
        }
        m_stopCv.notify_all();
        m_frameCv.notify_all();
        m_thread.join();
        SetState(ReceiverState::Stopped, "");
    }

    bool RtspReceiver::ReadLatest(uint64_t& lastSeq, const std::function<void(const uint8_t*, size_t)>& reader)
    {
        std::lock_guard<std::mutex> lock(m_frameLock);
        if (m_seq == 0 || m_seq <= lastSeq)
            return false;
        reader(m_front.data(), m_front.size());
        lastSeq = m_seq;
        return true;
    }

    bool RtspReceiver::WaitForNewFrame(uint64_t lastSeq, std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(m_frameLock);
        return m_frameCv.wait_for(lock, timeout, [&] { return m_seq > lastSeq || m_stop.load(); }) && m_seq > lastSeq;
    }

    std::chrono::milliseconds RtspReceiver::LastFrameAge() const
    {
        std::lock_guard<std::mutex> lock(m_frameLock);
        if (m_seq == 0)
            return std::chrono::hours(24);
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - m_lastFrameTime);
    }

    ReceiverState RtspReceiver::GetState(std::string* message) const
    {
        std::lock_guard<std::mutex> lock(m_stateLock);
        if (message)
            *message = m_stateMessage;
        return m_state;
    }

    void RtspReceiver::SetState(ReceiverState state, const std::string& message)
    {
        std::lock_guard<std::mutex> lock(m_stateLock);
        if (state != m_state || message != m_stateMessage)
        {
            m_state = state;
            m_stateMessage = message;
            if (!message.empty())
                Log("[%s] %s", m_settings.name.c_str(), message.c_str());
        }
    }

    bool RtspReceiver::SleepInterruptible(std::chrono::milliseconds duration)
    {
        std::unique_lock<std::mutex> lock(m_stopLock);
        return !m_stopCv.wait_for(lock, duration, [&] { return m_stop.load(); });
    }

    void RtspReceiver::Run()
    {
        auto backoff = std::chrono::milliseconds(1000);
        while (!m_stop)
        {
            bool hadFrames = RunPipelineOnce();
            if (m_stop)
                break;
            if (hadFrames)
                backoff = std::chrono::milliseconds(1000);
            Log("[%s] Reintentando en %d ms", m_settings.name.c_str(), (int)backoff.count());
            if (!SleepInterruptible(backoff))
                break;
            backoff = std::min<std::chrono::milliseconds>(backoff * 2, kMaxBackoff);
        }
    }

    // Ejecuta el pipeline hasta que falle, se corte o se pida detener.
    // Devuelve true si llegó a recibir al menos un cuadro.
    bool RtspReceiver::RunPipelineOnce()
    {
        std::string error;
        const GstApi* gst = GetGstApi(m_gstBinDir, error);
        if (!gst)
        {
            SetState(ReceiverState::Error, error);
            return false;
        }

        std::string where = m_settings.expertMode ? std::string(Tr("Expert pipeline")) : BuildDisplayUrl(m_settings);
        SetState(ReceiverState::Starting, Tr("Connecting to {0}", { where }));

        GError_* err = nullptr;
        std::string description = BuildPipeline(m_settings);
        void* pipeline = gst->gst_parse_launch(description.c_str(), &err);
        if (err)
        {
            // gst_parse_launch puede devolver un pipeline parcial además del error
            std::string msg = Tr("Invalid pipeline: {0}", { err->message ? err->message : "?" });
            gst->g_error_free(err);
            if (pipeline)
                gst->gst_object_unref(pipeline);
            SetState(ReceiverState::Error, msg);
            return false;
        }
        if (!pipeline)
        {
            SetState(ReceiverState::Error, Tr("Could not create the pipeline."));
            return false;
        }

        void* sink = gst->gst_bin_get_by_name(pipeline, kAppSinkName);
        void* bus = gst->gst_element_get_bus(pipeline);
        if (!sink || !bus)
        {
            if (sink) gst->gst_object_unref(sink);
            if (bus) gst->gst_object_unref(bus);
            gst->gst_object_unref(pipeline);
            SetState(ReceiverState::Error, Tr("The pipeline has no video output (appsink)."));
            return false;
        }

        bool hadFrames = false;
        if (gst->gst_element_set_state(pipeline, GST_STATE_PLAYING_) == GST_STATE_CHANGE_FAILURE_)
        {
            // el detalle llega por el bus
            SetState(ReceiverState::Error, Tr("Could not start the pipeline."));
        }

        auto started = Clock::now();
        auto lastFrame = Clock::now();
        bool sizeWarned = false;

        while (!m_stop)
        {
            void* sample = gst->gst_app_sink_try_pull_sample(sink, 100 * GST_MSECOND_);
            if (sample)
            {
                if (ProcessSample(gst, sample, sizeWarned))
                {
                    {
                        std::lock_guard<std::mutex> lock(m_frameLock);
                        std::swap(m_front, m_back);
                        m_seq++;
                        m_lastFrameTime = Clock::now();
                    }
                    m_frameCv.notify_all();
                    m_frames++;
                    lastFrame = Clock::now();
                    if (!hadFrames)
                    {
                        hadFrames = true;
                        SetState(ReceiverState::Playing, Tr("Receiving video from {0}", { where }));
                    }
                }
                gst->gst_mini_object_unref(sample);
            }

            // Errores o fin de stream
            void* msg = gst->gst_bus_timed_pop_filtered(bus, 0, GST_MESSAGE_ERROR_ | GST_MESSAGE_EOS_ | GST_MESSAGE_WARNING_);
            if (msg)
            {
                int type = GstApi::MessageType(msg);
                GError_* gerr = nullptr;
                char* debug = nullptr;
                if (type == GST_MESSAGE_WARNING_)
                {
                    gst->gst_message_parse_warning(msg, &gerr, &debug);
                    Log("[%s] Aviso GStreamer: %s", m_settings.name.c_str(), gerr && gerr->message ? gerr->message : "?");
                    if (gerr) gst->g_error_free(gerr);
                    if (debug) gst->g_free(debug);
                    gst->gst_mini_object_unref(msg);
                    continue;
                }

                std::string text;
                if (type == GST_MESSAGE_ERROR_)
                {
                    gst->gst_message_parse_error(msg, &gerr, &debug);
                    text = Tr("Error: {0}", { gerr && gerr->message ? gerr->message : Tr("unknown") });
                    if (debug)
                        Log("[%s] Detalle: %s", m_settings.name.c_str(), debug);
                    if (gerr) gst->g_error_free(gerr);
                    if (debug) gst->g_free(debug);
                }
                else
                {
                    text = Tr("The camera closed the stream.");
                }
                gst->gst_mini_object_unref(msg);
                SetState(ReceiverState::Error, text);
                break;
            }

            auto now = Clock::now();
            if (!hadFrames && now - started > kFirstFrameTimeout)
            {
                SetState(ReceiverState::Error, Tr("No video after 15 s (check IP, path, user and password)."));
                break;
            }
            if (hadFrames && now - lastFrame > kStallTimeout)
            {
                SetState(ReceiverState::Error, Tr("The video was cut off; reconnecting."));
                break;
            }
        }

        gst->gst_element_set_state(pipeline, GST_STATE_NULL_);
        gst->gst_object_unref(bus);
        gst->gst_object_unref(sink);
        gst->gst_object_unref(pipeline);
        return hadFrames;
    }
}
