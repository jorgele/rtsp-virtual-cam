// Punto de entrada de RtspVCam.dll: servidor COM in-process con un CLSID por cámara.
#include "pch.h"
#include "Activator.h"

#include "../common/Log.h"
#include "../common/WinUtil.h"

#include <olectl.h>


using Microsoft::WRL::ComPtr;
using Microsoft::WRL::MakeAndInitialize;

HMODULE g_module = nullptr;
static std::atomic<long> g_objects{ 0 };
static std::once_flag g_logOnce;

static void InitLog()
{
    std::call_once(g_logOnce, [] {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring name = exe;
        size_t pos = name.find_last_of(L"\\/");
        if (pos != std::wstring::npos)
            name = name.substr(pos + 1);
        // Un archivo por proceso anfitrión (svchost = Frame Server, etc.)
        rvc::SetLogFile(rvc::GetLogDirectory() + "\\vcam-" + rvc::WideToUtf8(name) + ".log");
        rvc::Log("RtspVCam.dll cargada en %s", rvc::WideToUtf8(exe).c_str());
        rvc::ApplySavedLanguage();  // idioma de los mensajes que se dibujan en la imagen
    });
}

class ClassFactory : public Microsoft::WRL::RuntimeClass<
                         Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IClassFactory>
{
public:
    explicit ClassFactory(int slot) : m_slot(slot) {}

    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** object) override
    {
        if (!object)
            return E_POINTER;
        *object = nullptr;
        if (outer)
            return CLASS_E_NOAGGREGATION;
        InitLog();
        ComPtr<Activator> activator;
        RETURN_IF_FAILED(MakeAndInitialize<Activator>(&activator, m_slot));
        return activator->QueryInterface(riid, object);
    }

    STDMETHODIMP LockServer(BOOL lock) override
    {
        if (lock)
            g_objects++;
        else
            g_objects--;
        return S_OK;
    }

private:
    int m_slot;
};

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow()
{
    // GStreamer no se puede descargar de forma segura una vez inicializado; además
    // el Frame Server mantiene la DLL cargada mientras haya cámaras en uso.
    return S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, LPVOID* object)
{
    if (!object)
        return E_POINTER;
    *object = nullptr;
    int slot = rvc::SlotFromClsid(clsid);
    if (slot < 0)
        return CLASS_E_CLASSNOTAVAILABLE;
    auto factory = Microsoft::WRL::Make<ClassFactory>(slot);
    if (!factory)
        return E_OUTOFMEMORY;
    return factory->QueryInterface(riid, object);
}

// regsvr32 RtspVCam.dll: registra los 8 CLSIDs en HKLM (obligatorio para el Frame Server).
STDAPI DllRegisterServer()
{
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    for (int i = 0; i < rvc::kMaxCameras; i++)
    {
        std::wstring keyPath = L"SOFTWARE\\Classes\\CLSID\\" + rvc::GuidToString(rvc::kCameraClsids[i]);
        HKEY key;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, nullptr, 0, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key, nullptr) != ERROR_SUCCESS)
            return SELFREG_E_CLASS;
        std::wstring desc = L"RTSP Virtual Cam " + std::to_wstring(i + 1);
        RegSetValueExW(key, nullptr, 0, REG_SZ, (const BYTE*)desc.c_str(), (DWORD)((desc.size() + 1) * sizeof(wchar_t)));
        HKEY inproc;
        LSTATUS st = RegCreateKeyExW(key, L"InprocServer32", 0, nullptr, 0, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &inproc, nullptr);
        RegCloseKey(key);
        if (st != ERROR_SUCCESS)
            return SELFREG_E_CLASS;
        const wchar_t* model = L"Both";
        RegSetValueExW(inproc, nullptr, 0, REG_SZ, (const BYTE*)path, (DWORD)((wcslen(path) + 1) * sizeof(wchar_t)));
        RegSetValueExW(inproc, L"ThreadingModel", 0, REG_SZ, (const BYTE*)model, (DWORD)((wcslen(model) + 1) * sizeof(wchar_t)));
        RegCloseKey(inproc);
    }
    return S_OK;
}

STDAPI DllUnregisterServer()
{
    for (int i = 0; i < rvc::kMaxCameras; i++)
    {
        std::wstring keyPath = L"SOFTWARE\\Classes\\CLSID\\" + rvc::GuidToString(rvc::kCameraClsids[i]);
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, keyPath.c_str());
    }
    return S_OK;
}
