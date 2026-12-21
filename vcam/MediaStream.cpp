#include "pch.h"
#include "MediaStream.h"
#include "MediaSource.h"

#include "../common/Log.h"

using namespace std::chrono;
using Microsoft::WRL::Make;

namespace
{
    HRESULT CreateVideoType(const GUID& subtype, const rvc::CameraSettings& s, IMFMediaType** result)
    {
        ComPtr<IMFMediaType> type;
        RETURN_IF_FAILED(MFCreateMediaType(&type));
        RETURN_IF_FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
        RETURN_IF_FAILED(type->SetGUID(MF_MT_SUBTYPE, subtype));
        RETURN_IF_FAILED(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, s.width, s.height));
        RETURN_IF_FAILED(MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, s.fps, 1));
        RETURN_IF_FAILED(MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
        RETURN_IF_FAILED(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
        RETURN_IF_FAILED(type->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE));
        bool rgb = subtype == MFVideoFormat_RGB32;
        UINT32 stride = rgb ? s.width * 4 : s.width;
        RETURN_IF_FAILED(type->SetUINT32(MF_MT_DEFAULT_STRIDE, stride));
        UINT32 frameBytes = rgb ? s.width * s.height * 4 : s.width * s.height * 3 / 2;
        RETURN_IF_FAILED(type->SetUINT32(MF_MT_SAMPLE_SIZE, frameBytes));
        RETURN_IF_FAILED(type->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE));
        RETURN_IF_FAILED(type->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)std::min<UINT64>(0xFFFFFFFFull, (UINT64)frameBytes * 8 * s.fps)));
        *result = type.Detach();
        return S_OK;
    }

    HRESULT SetStreamAttributes(IMFAttributes* attrs, DWORD streamId)
    {
        RETURN_IF_FAILED(attrs->SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, PINNAME_VIDEO_CAPTURE));
        RETURN_IF_FAILED(attrs->SetUINT32(MF_DEVICESTREAM_STREAM_ID, streamId));
        RETURN_IF_FAILED(attrs->SetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, 1));
        RETURN_IF_FAILED(attrs->SetUINT32(MF_DEVICESTREAM_ATTRIBUTE_FRAMESOURCE_TYPES, MFFrameSourceTypes_Color));
        return S_OK;
    }
}

MediaStream::~MediaStream()
{
    Shutdown();
}

HRESULT MediaStream::RuntimeClassInitialize(MediaSource* source, DWORD streamId, const rvc::CameraSettings& settings, bool configured)
{
    m_source = source;
    m_settings = settings;
    m_configured = configured;

    RETURN_IF_FAILED(MFCreateAttributes(&m_attributes, 8));
    RETURN_IF_FAILED(SetStreamAttributes(m_attributes.Get(), streamId));
    RETURN_IF_FAILED(MFCreateEventQueue(&m_queue));

    // NV12 primero (lo prefieren casi todas las apps); RGB32 para las que no aceptan NV12.
    IMFMediaType* types[2] = {};
    RETURN_IF_FAILED(CreateVideoType(MFVideoFormat_NV12, settings, &types[0]));
    HRESULT hr = CreateVideoType(MFVideoFormat_RGB32, settings, &types[1]);
    if (SUCCEEDED(hr))
        hr = MFCreateStreamDescriptor(streamId, 2, types, &m_descriptor);
    if (SUCCEEDED(hr))
        hr = SetStreamAttributes(m_descriptor.Get(), streamId);

    ComPtr<IMFMediaTypeHandler> handler;
    if (SUCCEEDED(hr))
        hr = m_descriptor->GetMediaTypeHandler(&handler);
    if (SUCCEEDED(hr))
        hr = handler->SetCurrentMediaType(types[0]);

    for (auto t : types)
    {
        if (t)
            t->Release();
    }
    return hr;
}

// --- IMFMediaEventGenerator ---

STDMETHODIMP MediaStream::BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->BeginGetEvent(callback, state);
}

STDMETHODIMP MediaStream::EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->EndGetEvent(result, event);
}

STDMETHODIMP MediaStream::GetEvent(DWORD flags, IMFMediaEvent** event)
{
    // GetEvent puede bloquear: no se toma el lock mientras espera.
    ComPtr<IMFMediaEventQueue> queue;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        queue = m_queue;
    }
    if (!queue)
        return MF_E_SHUTDOWN;
    return queue->GetEvent(flags, event);
}

STDMETHODIMP MediaStream::QueueEvent(MediaEventType type, REFGUID extendedType, HRESULT status, const PROPVARIANT* value)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->QueueEventParamVar(type, extendedType, status, value);
}

// --- IMFMediaStream ---

STDMETHODIMP MediaStream::GetMediaSource(IMFMediaSource** source)
{
    if (!source)
        return E_POINTER;
    *source = nullptr;
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_source)
        return MF_E_SHUTDOWN;
    return m_source.CopyTo(source);
}

STDMETHODIMP MediaStream::GetStreamDescriptor(IMFStreamDescriptor** descriptor)
{
    if (!descriptor)
        return E_POINTER;
    *descriptor = nullptr;
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_descriptor)
        return MF_E_SHUTDOWN;
    return m_descriptor.CopyTo(descriptor);
}

STDMETHODIMP MediaStream::RequestSample(IUnknown* token)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (m_shutdown || !m_queue)
        return MF_E_SHUTDOWN;
    if (m_state == MF_STREAM_STATE_STOPPED)
        return MF_E_MEDIA_SOURCE_WRONGSTATE;
    m_tokens.emplace_back(token);
    m_cv.notify_all();
    return S_OK;
}

// --- IMFMediaStream2 ---

STDMETHODIMP MediaStream::SetStreamState(MF_STREAM_STATE value)
{
    MF_STREAM_STATE current;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        current = m_state;
    }
    if (value == current)
        return S_OK;

    switch (value)
    {
    case MF_STREAM_STATE_PAUSED:
        if (current != MF_STREAM_STATE_RUNNING)
            return MF_E_INVALID_STATE_TRANSITION;
        {
            std::lock_guard<std::mutex> lock(m_lock);
            m_state = MF_STREAM_STATE_PAUSED;
        }
        return S_OK;

    case MF_STREAM_STATE_RUNNING:
        if (current == MF_STREAM_STATE_PAUSED)
        {
            std::lock_guard<std::mutex> lock(m_lock);
            m_state = MF_STREAM_STATE_RUNNING;
            m_cv.notify_all();
            return S_OK;
        }
        return Start(nullptr);

    case MF_STREAM_STATE_STOPPED:
        return Stop();

    default:
        return MF_E_INVALID_STATE_TRANSITION;
    }
}

STDMETHODIMP MediaStream::GetStreamState(MF_STREAM_STATE* value)
{
    if (!value)
        return E_POINTER;
    std::lock_guard<std::mutex> lock(m_lock);
    *value = m_state;
    return S_OK;
}

// --- IKsControl: no se exponen propiedades de cámara ---

STDMETHODIMP MediaStream::KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG* bytesReturned)
{
    if (bytesReturned)
        *bytesReturned = 0;
    return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

STDMETHODIMP MediaStream::KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG* bytesReturned)
{
    if (bytesReturned)
        *bytesReturned = 0;
    return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

STDMETHODIMP MediaStream::KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG* bytesReturned)
{
    if (bytesReturned)
        *bytesReturned = 0;
    return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

// --- Control ---

HRESULT MediaStream::SetAllocator(IUnknown* allocator)
{
    if (!allocator)
        return E_POINTER;
    std::lock_guard<std::mutex> lock(m_lock);
    m_allocator.Reset();
    return allocator->QueryInterface(IID_PPV_ARGS(&m_allocator));
}

HRESULT MediaStream::Start(IMFMediaType* type)
{
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (m_shutdown || !m_queue)
            return MF_E_SHUTDOWN;

        if (type)
        {
            m_currentType = type;
        }
        else if (!m_currentType)
        {
            ComPtr<IMFMediaTypeHandler> handler;
            RETURN_IF_FAILED(m_descriptor->GetMediaTypeHandler(&handler));
            RETURN_IF_FAILED(handler->GetCurrentMediaType(&m_currentType));
        }
        RETURN_IF_FAILED(m_currentType->GetGUID(MF_MT_SUBTYPE, &m_format));

        if (m_allocator)
        {
            m_allocator->UninitializeSampleAllocator();
            RETURN_IF_FAILED(m_allocator->InitializeSampleAllocator(10, m_currentType.Get()));
        }
    }

    if (!m_frames)
        m_frames = std::make_unique<FrameProvider>(m_settings, m_configured);
    m_frames->Start();

    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (!m_thread.joinable())
        {
            m_threadStop = false;
            m_thread = std::thread(&MediaStream::DeliveryThread, this);
        }
        m_state = MF_STREAM_STATE_RUNNING;
        RETURN_IF_FAILED(m_queue->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, nullptr));
    }
    rvc::Log("[%s] Stream iniciado (%s %dx%d@%d)", m_settings.name.c_str(),
             m_format == MFVideoFormat_NV12 ? "NV12" : "RGB32", m_settings.width, m_settings.height, m_settings.fps);
    return S_OK;
}

HRESULT MediaStream::Stop()
{
    {
        std::lock_guard<std::mutex> lock(m_lock);
        m_threadStop = true;
        m_cv.notify_all();
    }
    if (m_thread.joinable())
        m_thread.join();
    if (m_frames)
        m_frames->Stop();

    std::lock_guard<std::mutex> lock(m_lock);
    m_tokens.clear();
    if (m_allocator)
        m_allocator->UninitializeSampleAllocator();
    bool wasRunning = m_state != MF_STREAM_STATE_STOPPED;
    m_state = MF_STREAM_STATE_STOPPED;
    if (m_queue && wasRunning)
        m_queue->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, nullptr);
    rvc::Log("[%s] Stream detenido", m_settings.name.c_str());
    return S_OK;
}

void MediaStream::Shutdown()
{
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (m_shutdown)
            return;
        m_threadStop = true;
        m_cv.notify_all();
    }
    if (m_thread.joinable())
        m_thread.join();
    m_frames.reset();

    std::lock_guard<std::mutex> lock(m_lock);
    m_shutdown = true;
    m_tokens.clear();
    if (m_queue)
    {
        m_queue->Shutdown();
        m_queue.Reset();
    }
    if (m_allocator)
    {
        m_allocator->UninitializeSampleAllocator();
        m_allocator.Reset();
    }
    m_descriptor.Reset();
    m_source.Reset();
    m_state = MF_STREAM_STATE_STOPPED;
}

// --- Entrega de cuadros ---

void MediaStream::DeliveryThread()
{
    const auto frameInterval = microseconds(1000000 / std::max(1, m_settings.fps));
    // Cada cuánto se reenvía un cuadro si no llega uno nuevo (las apps esperan flujo continuo).
    const auto liveRepeat = milliseconds(100);
    const auto placeholderRepeat = milliseconds(200);
    auto lastDelivery = steady_clock::now() - seconds(1);

    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    for (;;)
    {
        {
            std::unique_lock<std::mutex> lock(m_lock);
            m_cv.wait(lock, [&] { return m_threadStop || (!m_tokens.empty() && m_state == MF_STREAM_STATE_RUNNING); });
            if (m_threadStop)
                break;
        }

        auto since = steady_clock::now() - lastDelivery;
        auto maxGap = m_frames->IsLive() ? liveRepeat : placeholderRepeat;
        if (since < maxGap)
        {
            bool fresh = m_frames->WaitForNewFrame(duration_cast<milliseconds>(maxGap - since));
            if (fresh)
            {
                // No superar los fps declarados (si la cámara manda más, se descartan cuadros intermedios).
                auto elapsed = steady_clock::now() - lastDelivery;
                auto minGap = frameInterval * 3 / 4;
                if (elapsed < minGap)
                    std::this_thread::sleep_for(minGap - elapsed);
            }
        }

        ComPtr<IUnknown> token;
        {
            std::lock_guard<std::mutex> lock(m_lock);
            if (m_threadStop)
                break;
            if (m_tokens.empty() || m_state != MF_STREAM_STATE_RUNNING)
                continue;
            token = m_tokens.front();
        }

        HRESULT hr = DeliverSample(token);
        if (hr == MF_E_SAMPLEALLOCATOR_EMPTY)
        {
            // todas las muestras están en uso: reintentar en breve con el mismo token
            std::this_thread::sleep_for(milliseconds(5));
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(m_lock);
            if (!m_tokens.empty())
                m_tokens.pop_front();
        }
        if (FAILED(hr))
            rvc::Log("[%s] Error entregando cuadro: 0x%08X", m_settings.name.c_str(), (unsigned)hr);
        lastDelivery = steady_clock::now();
    }

    if (SUCCEEDED(hrCom))
        CoUninitialize();
}

HRESULT MediaStream::DeliverSample(const ComPtr<IUnknown>& token)
{
    ComPtr<IMFSample> sample;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (!m_queue)
            return MF_E_SHUTDOWN;
        if (m_allocator)
        {
            HRESULT hr = m_allocator->AllocateSample(&sample);
            if (FAILED(hr))
                return hr;
        }
    }

    if (!sample)
    {
        // Sin asignador del Frame Server: muestra en memoria del sistema.
        ComPtr<IMFMediaBuffer> buffer;
        RETURN_IF_FAILED(MFCreateSample(&sample));
        RETURN_IF_FAILED(MFCreate2DMediaBuffer(m_settings.width, m_settings.height, m_format.Data1, FALSE, &buffer));
        RETURN_IF_FAILED(sample->AddBuffer(buffer.Get()));
    }

    RETURN_IF_FAILED(FillSample(sample.Get()));
    RETURN_IF_FAILED(sample->SetSampleTime(MFGetSystemTime()));
    RETURN_IF_FAILED(sample->SetSampleDuration(10000000LL / std::max(1, m_settings.fps)));
    if (token)
        RETURN_IF_FAILED(sample->SetUnknown(MFSampleExtension_Token, token.Get()));

    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, sample.Get());
}

HRESULT MediaStream::FillSample(IMFSample* sample)
{
    ComPtr<IMFMediaBuffer> buffer;
    RETURN_IF_FAILED(sample->GetBufferByIndex(0, &buffer));
    const bool rgb = m_format == MFVideoFormat_RGB32;
    const int w = m_settings.width, h = m_settings.height;

    ComPtr<IMF2DBuffer2> buffer2d;
    if (SUCCEEDED(buffer.As(&buffer2d)))
    {
        BYTE* scan0 = nullptr;
        BYTE* start = nullptr;
        LONG pitch = 0;
        DWORD length = 0;
        RETURN_IF_FAILED(buffer2d->Lock2DSize(MF2DBuffer_LockFlags_Write, &scan0, &pitch, &start, &length));
        if (rgb)
            m_frames->WriteBgra(scan0, pitch);
        else
            m_frames->WriteNv12(scan0, pitch, scan0 + (ptrdiff_t)pitch * h, pitch);
        buffer2d->Unlock2D();
        return S_OK;
    }

    BYTE* data = nullptr;
    DWORD maxLength = 0;
    RETURN_IF_FAILED(buffer->Lock(&data, &maxLength, nullptr));
    DWORD needed = rgb ? w * h * 4 : w * h * 3 / 2;
    HRESULT hr = S_OK;
    if (maxLength < needed)
    {
        hr = E_UNEXPECTED;
    }
    else
    {
        if (rgb)
            m_frames->WriteBgra(data, (ptrdiff_t)w * 4);
        else
            m_frames->WriteNv12(data, w, data + (size_t)w * h, w);
        buffer->SetCurrentLength(needed);
    }
    buffer->Unlock();
    return hr;
}
