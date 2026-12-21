#include "pch.h"
#include "MediaSource.h"
#include "MediaStream.h"

#include "../common/Log.h"
#include "../common/WinUtil.h"

using Microsoft::WRL::MakeAndInitialize;

MediaSource::~MediaSource()
{
    Shutdown();
}

HRESULT MediaSource::RuntimeClassInitialize(int slot, IMFAttributes* activatorAttributes)
{
    m_slot = slot;
    bool configured = rvc::LoadCamera(slot, m_settings);
    if (!configured)
        m_settings.name = "RTSP Virtual Cam " + std::to_string(slot + 1);
    if (rvc::Validate(m_settings).size() && configured)
    {
        // configuración dañada: usar valores seguros para el formato
        rvc::CameraSettings def;
        if (m_settings.width % 4 || m_settings.height % 2 || m_settings.width < 16 || m_settings.height < 16)
        {
            m_settings.width = def.width;
            m_settings.height = def.height;
        }
        if (m_settings.fps < 1 || m_settings.fps > 60)
            m_settings.fps = def.fps;
    }

    RETURN_IF_FAILED(MFCreateAttributes(&m_attributes, 4));
    if (activatorAttributes)
        RETURN_IF_FAILED(activatorAttributes->CopyAllItems(m_attributes.Get()));

    // Perfiles de sensor (requeridos por algunas apps que usan MediaCapture).
    ComPtr<IMFSensorProfileCollection> profiles;
    if (SUCCEEDED(MFCreateSensorProfileCollection(&profiles)))
    {
        ComPtr<IMFSensorProfile> profile;
        if (SUCCEEDED(MFCreateSensorProfile(KSCAMERAPROFILE_Legacy, 0, nullptr, &profile)) &&
            SUCCEEDED(profile->AddProfileFilter(kStreamId, L"((RES==;FRT<=60,1;SUT==))")))
        {
            profiles->AddProfile(profile.Get());
        }
        m_attributes->SetUnknown(MF_DEVICEMFT_SENSORPROFILE_COLLECTION, profiles.Get());
    }

    RETURN_IF_FAILED((MakeAndInitialize<MediaStream>(&m_stream, this, kStreamId, m_settings, configured)));

    ComPtr<IMFStreamDescriptor> sd;
    RETURN_IF_FAILED(m_stream->GetStreamDescriptor(&sd));
    IMFStreamDescriptor* sds[] = { sd.Get() };
    RETURN_IF_FAILED(MFCreatePresentationDescriptor(1, sds, &m_descriptor));
    RETURN_IF_FAILED(MFCreateEventQueue(&m_queue));
    return S_OK;
}

// --- IMFMediaEventGenerator ---

STDMETHODIMP MediaSource::BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->BeginGetEvent(callback, state);
}

STDMETHODIMP MediaSource::EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->EndGetEvent(result, event);
}

STDMETHODIMP MediaSource::GetEvent(DWORD flags, IMFMediaEvent** event)
{
    ComPtr<IMFMediaEventQueue> queue;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        queue = m_queue;
    }
    if (!queue)
        return MF_E_SHUTDOWN;
    return queue->GetEvent(flags, event);
}

STDMETHODIMP MediaSource::QueueEvent(MediaEventType type, REFGUID extendedType, HRESULT status, const PROPVARIANT* value)
{
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    return m_queue->QueueEventParamVar(type, extendedType, status, value);
}

// --- IMFMediaSource ---

STDMETHODIMP MediaSource::CreatePresentationDescriptor(IMFPresentationDescriptor** descriptor)
{
    if (!descriptor)
        return E_POINTER;
    *descriptor = nullptr;
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_descriptor)
        return MF_E_SHUTDOWN;
    return m_descriptor->Clone(descriptor);
}

STDMETHODIMP MediaSource::GetCharacteristics(DWORD* characteristics)
{
    if (!characteristics)
        return E_POINTER;
    *characteristics = MFMEDIASOURCE_IS_LIVE;
    return S_OK;
}

STDMETHODIMP MediaSource::Pause()
{
    return MF_E_INVALID_STATE_TRANSITION;
}

STDMETHODIMP MediaSource::Shutdown()
{
    ComPtr<MediaStream> stream;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (!m_queue)
            return MF_E_SHUTDOWN;
        m_queue->Shutdown();
        m_queue.Reset();
        m_descriptor.Reset();
        stream = std::move(m_stream);
    }
    // fuera del lock: detiene hilos y la conexión RTSP
    if (stream)
        stream->Shutdown();
    return S_OK;
}

STDMETHODIMP MediaSource::Start(IMFPresentationDescriptor* descriptor, const GUID* timeFormat, const PROPVARIANT* startPosition)
{
    if (!descriptor || !startPosition)
        return E_POINTER;
    if (timeFormat && *timeFormat != GUID_NULL)
        return MF_E_UNSUPPORTED_TIME_FORMAT;

    ComPtr<MediaStream> stream;
    ComPtr<IMFMediaType> type;
    bool select = false;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (!m_queue || !m_descriptor || !m_stream)
            return MF_E_SHUTDOWN;

        DWORD count = 0;
        RETURN_IF_FAILED(descriptor->GetStreamDescriptorCount(&count));
        if (count != 1)
            return E_INVALIDARG;

        BOOL selected = FALSE;
        ComPtr<IMFStreamDescriptor> sd;
        RETURN_IF_FAILED(descriptor->GetStreamDescriptorByIndex(0, &selected, &sd));
        DWORD id = 0;
        RETURN_IF_FAILED(sd->GetStreamIdentifier(&id));
        if (id != kStreamId)
            return E_INVALIDARG;

        select = selected != FALSE;
        if (select)
        {
            RETURN_IF_FAILED(m_descriptor->SelectStream(0));
            ComPtr<IMFMediaTypeHandler> handler;
            RETURN_IF_FAILED(sd->GetMediaTypeHandler(&handler));
            RETURN_IF_FAILED(handler->GetCurrentMediaType(&type));

            // MENewStream si el stream no estaba corriendo, MEUpdatedStream si ya lo estaba.
            MF_STREAM_STATE state = MF_STREAM_STATE_STOPPED;
            m_stream->GetStreamState(&state);
            ComPtr<IUnknown> unk;
            m_stream.As(&unk);
            RETURN_IF_FAILED(m_queue->QueueEventParamUnk(state == MF_STREAM_STATE_STOPPED ? MENewStream : MEUpdatedStream,
                                                         GUID_NULL, S_OK, unk.Get()));
        }
        else
        {
            m_descriptor->DeselectStream(0);
        }
        stream = m_stream;
    }

    if (select)
        RETURN_IF_FAILED(stream->Start(type.Get()));
    else
        stream->Stop();

    PROPVARIANT time;
    InitPropVariantFromInt64(MFGetSystemTime(), &time);
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    HRESULT hr = m_queue->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, &time);
    PropVariantClear(&time);
    return hr;
}

STDMETHODIMP MediaSource::Stop()
{
    ComPtr<MediaStream> stream;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (!m_queue || !m_descriptor)
            return MF_E_SHUTDOWN;
        m_descriptor->DeselectStream(0);
        stream = m_stream;
    }
    if (stream)
        stream->Stop();

    PROPVARIANT time;
    InitPropVariantFromInt64(MFGetSystemTime(), &time);
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_queue)
        return MF_E_SHUTDOWN;
    HRESULT hr = m_queue->QueueEventParamVar(MESourceStopped, GUID_NULL, S_OK, &time);
    PropVariantClear(&time);
    return hr;
}

// --- IMFMediaSourceEx ---

STDMETHODIMP MediaSource::GetSourceAttributes(IMFAttributes** attributes)
{
    if (!attributes)
        return E_POINTER;
    return QueryInterface(IID_PPV_ARGS(attributes));
}

STDMETHODIMP MediaSource::GetStreamAttributes(DWORD streamId, IMFAttributes** attributes)
{
    if (!attributes)
        return E_POINTER;
    *attributes = nullptr;
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_stream)
        return MF_E_SHUTDOWN;
    if (streamId != kStreamId)
        return E_INVALIDARG;
    return m_stream->QueryInterface(IID_PPV_ARGS(attributes));
}

STDMETHODIMP MediaSource::SetD3DManager(IUnknown*)
{
    // Los cuadros se generan en CPU (memoria del sistema); no se usa Direct3D.
    return S_OK;
}

// --- IMFGetService ---

STDMETHODIMP MediaSource::GetService(REFGUID, REFIID, LPVOID* object)
{
    if (object)
        *object = nullptr;
    return MF_E_UNSUPPORTED_SERVICE;
}

// --- IMFSampleAllocatorControl ---

STDMETHODIMP MediaSource::SetDefaultAllocator(DWORD outputStreamId, IUnknown* allocator)
{
    if (!allocator)
        return E_POINTER;
    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_stream)
        return MF_E_SHUTDOWN;
    if (outputStreamId != kStreamId)
        return E_INVALIDARG;
    return m_stream->SetAllocator(allocator);
}

STDMETHODIMP MediaSource::GetAllocatorUsage(DWORD outputStreamId, DWORD* inputStreamId, MFSampleAllocatorUsage* usage)
{
    if (!inputStreamId || !usage)
        return E_POINTER;
    if (outputStreamId != kStreamId)
        return E_INVALIDARG;
    *inputStreamId = outputStreamId;
    *usage = MFSampleAllocatorUsage_UsesProvidedAllocator;
    return S_OK;
}

// --- IKsControl ---

STDMETHODIMP MediaSource::KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG* bytesReturned)
{
    if (bytesReturned)
        *bytesReturned = 0;
    return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

STDMETHODIMP MediaSource::KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG* bytesReturned)
{
    if (bytesReturned)
        *bytesReturned = 0;
    return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}

STDMETHODIMP MediaSource::KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG* bytesReturned)
{
    if (bytesReturned)
        *bytesReturned = 0;
    return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND);
}
