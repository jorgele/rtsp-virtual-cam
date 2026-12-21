#pragma once

#include "FrameProvider.h"

#include <condition_variable>
#include <deque>
#include <thread>

class MediaSource;

// Stream de video de la cámara virtual. Entrega cuadros a pedido (RequestSample)
// desde un hilo propio, apenas llega un cuadro nuevo del stream RTSP.
class MediaStream : public Microsoft::WRL::RuntimeClass<
                        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                        IMFAttributes,
                        Microsoft::WRL::ChainInterfaces<IMFMediaStream2, IMFMediaStream, IMFMediaEventGenerator>,
                        IKsControl>
{
public:
    MediaStream() = default;
    ~MediaStream();

    HRESULT RuntimeClassInitialize(MediaSource* source, DWORD streamId, const rvc::CameraSettings& settings, bool configured);

    // IMFAttributes
    RVC_FORWARD_IMFATTRIBUTES(m_attributes)

    // IMFMediaEventGenerator
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback* callback, IUnknown* state) override;
    STDMETHODIMP EndGetEvent(IMFAsyncResult* result, IMFMediaEvent** event) override;
    STDMETHODIMP GetEvent(DWORD flags, IMFMediaEvent** event) override;
    STDMETHODIMP QueueEvent(MediaEventType type, REFGUID extendedType, HRESULT status, const PROPVARIANT* value) override;

    // IMFMediaStream
    STDMETHODIMP GetMediaSource(IMFMediaSource** source) override;
    STDMETHODIMP GetStreamDescriptor(IMFStreamDescriptor** descriptor) override;
    STDMETHODIMP RequestSample(IUnknown* token) override;

    // IMFMediaStream2
    STDMETHODIMP SetStreamState(MF_STREAM_STATE state) override;
    STDMETHODIMP GetStreamState(MF_STREAM_STATE* state) override;

    // IKsControl
    STDMETHODIMP KsProperty(PKSPROPERTY property, ULONG propertyLength, LPVOID data, ULONG dataLength, ULONG* bytesReturned) override;
    STDMETHODIMP KsMethod(PKSMETHOD method, ULONG methodLength, LPVOID data, ULONG dataLength, ULONG* bytesReturned) override;
    STDMETHODIMP KsEvent(PKSEVENT event, ULONG eventLength, LPVOID data, ULONG dataLength, ULONG* bytesReturned) override;

    HRESULT Start(IMFMediaType* type);
    HRESULT Stop();
    void Shutdown();
    HRESULT SetAllocator(IUnknown* allocator);

private:
    void DeliveryThread();
    HRESULT DeliverSample(const ComPtr<IUnknown>& token);
    HRESULT FillSample(IMFSample* sample);

    ComPtr<IMFAttributes> m_attributes;
    ComPtr<IMFMediaEventQueue> m_queue;
    ComPtr<IMFStreamDescriptor> m_descriptor;
    ComPtr<IMFMediaSource> m_source; // se libera en Shutdown (rompe el ciclo de referencias)
    ComPtr<IMFVideoSampleAllocatorEx> m_allocator;
    ComPtr<IMFMediaType> m_currentType;
    GUID m_format = GUID_NULL;

    rvc::CameraSettings m_settings;
    bool m_configured = false;
    std::unique_ptr<FrameProvider> m_frames;

    std::mutex m_lock;
    std::condition_variable m_cv;
    MF_STREAM_STATE m_state = MF_STREAM_STATE_STOPPED;
    std::deque<ComPtr<IUnknown>> m_tokens;
    std::thread m_thread;
    bool m_threadStop = false;
    bool m_shutdown = false;
};
