#include "pch.h"
#include "Activator.h"
#include "MediaSource.h"
#include "MediaStream.h"  // ComPtr<MediaStream> en MediaSource necesita el tipo completo

#include "../common/WinUtil.h"

using Microsoft::WRL::MakeAndInitialize;

HRESULT Activator::RuntimeClassInitialize(int slot)
{
    m_slot = slot;
    RETURN_IF_FAILED(MFCreateAttributes(&m_attributes, 2));
    RETURN_IF_FAILED(m_attributes->SetUINT32(MF_VIRTUALCAMERA_PROVIDE_ASSOCIATED_CAMERA_SOURCES, 1));
    RETURN_IF_FAILED(m_attributes->SetGUID(MFT_TRANSFORM_CLSID_Attribute, rvc::kCameraClsids[slot]));
    return S_OK;
}

STDMETHODIMP Activator::ActivateObject(REFIID riid, void** object)
{
    if (!object)
        return E_POINTER;
    *object = nullptr;

    std::lock_guard<std::mutex> lock(m_lock);
    if (!m_source)
    {
        ComPtr<MediaSource> source;
        RETURN_IF_FAILED(MakeAndInitialize<MediaSource>(&source, m_slot, m_attributes.Get()));
        RETURN_IF_FAILED(source.As(&m_source));
    }
    return m_source->QueryInterface(riid, object);
}

STDMETHODIMP Activator::ShutdownObject()
{
    ComPtr<IMFMediaSource> source;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        source = std::move(m_source);
    }
    if (source)
        source->Shutdown();
    return S_OK;
}

STDMETHODIMP Activator::DetachObject()
{
    std::lock_guard<std::mutex> lock(m_lock);
    m_source.Reset();
    return S_OK;
}
