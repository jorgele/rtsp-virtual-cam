#pragma once

class MediaSource;

// IMFActivate que el Frame Server crea a partir del CLSID registrado.
class Activator : public Microsoft::WRL::RuntimeClass<
                      Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                      Microsoft::WRL::ChainInterfaces<IMFActivate, IMFAttributes>>
{
public:
    HRESULT RuntimeClassInitialize(int slot);

    RVC_FORWARD_IMFATTRIBUTES(m_attributes)

    STDMETHODIMP ActivateObject(REFIID riid, void** object) override;
    STDMETHODIMP ShutdownObject() override;
    STDMETHODIMP DetachObject() override;

private:
    int m_slot = 0;
    std::mutex m_lock;
    ComPtr<IMFAttributes> m_attributes;
    ComPtr<IMFMediaSource> m_source;
};
