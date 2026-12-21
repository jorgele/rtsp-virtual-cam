#include "Registration.h"
#include "UiText.h"

#include "../common/WinUtil.h"

#include <mfapi.h>
#include <mfidl.h>
#include <mfvirtualcamera.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace reg
{
    namespace
    {
        using PfnCreate = HRESULT(WINAPI*)(MFVirtualCameraType, MFVirtualCameraLifetime, MFVirtualCameraAccess,
                                           LPCWSTR, LPCWSTR, const GUID*, ULONG, IMFVirtualCamera**);

        PfnCreate GetCreate()
        {
            static PfnCreate fn = [] {
                HMODULE lib = LoadLibraryExW(L"mfsensorgroup.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                return lib ? reinterpret_cast<PfnCreate>(GetProcAddress(lib, "MFCreateVirtualCamera")) : nullptr;
            }();
            return fn;
        }

        std::wstring HrText(HRESULT hr)
        {
            wchar_t* msg = nullptr;
            FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                           nullptr, hr, 0, (LPWSTR)&msg, 0, nullptr);
            wchar_t code[16];
            swprintf_s(code, L"0x%08X", (unsigned)hr);
            std::wstring text = code;
            if (msg)
            {
                text += L" - ";
                text += msg;
                LocalFree(msg);
                while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r'))
                    text.pop_back();
            }
            if (hr == E_ACCESSDENIED)
                text += L"\n" + ui::T("Check that the installation folder is accessible to Windows services (do not use a folder inside your user profile).");
            return text;
        }

        HRESULT Create(int slot, const std::wstring& name, IMFVirtualCamera** camera)
        {
            PfnCreate create = GetCreate();
            if (!create)
                return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
            std::wstring clsid = rvc::GuidToString(rvc::kCameraClsids[slot]);
            return create(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_System,
                          MFVirtualCameraAccess_AllUsers, name.c_str(), clsid.c_str(), nullptr, 0, camera);
        }
    }

    bool IsSupported()
    {
        return GetCreate() != nullptr;
    }

    bool Register(int slot, const std::wstring& friendlyName, std::wstring& error)
    {
        if (!IsSupported())
        {
            error = ui::T("This version of Windows does not support Media Foundation virtual cameras. Windows 11 is required.");
            return false;
        }
        ComPtr<IMFVirtualCamera> camera;
        HRESULT hr = Create(slot, friendlyName, &camera);
        if (SUCCEEDED(hr))
            hr = camera->Start(nullptr);
        if (FAILED(hr))
        {
            error = ui::T("Could not register the camera: {0}", { rvc::WideToUtf8(HrText(hr)) });
            return false;
        }
        // No se llama a Shutdown: con duración "System" la cámara queda registrada al liberar el objeto.
        return true;
    }

    bool Unregister(int slot, const std::wstring& friendlyName, std::wstring& error)
    {
        if (!IsSupported())
            return true;
        ComPtr<IMFVirtualCamera> camera;
        HRESULT hr = Create(slot, friendlyName, &camera);
        if (SUCCEEDED(hr))
            hr = camera->Remove();
        if (FAILED(hr))
        {
            error = ui::T("Could not remove the camera: {0}", { rvc::WideToUtf8(HrText(hr)) });
            return false;
        }
        return true;
    }
}
