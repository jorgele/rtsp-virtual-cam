#include "GstApi.h"
#include "Log.h"

#include <iterator>
#include <mutex>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "WinUtil.h"
#else
#include <dlfcn.h>
#endif

namespace rvc
{
    namespace
    {
#ifdef _WIN32
        using LibHandle = HMODULE;

        bool FileExists(const std::wstring& path)
        {
            DWORD attrs = GetFileAttributesW(path.c_str());
            return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
        }

        std::wstring Join(std::wstring dir, const wchar_t* name)
        {
            if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/')
                dir += L'\\';
            return dir + name;
        }

        LibHandle OpenLib(const std::string& binDir, const char* winName, const char*)
        {
            // LOAD_WITH_ALTERED_SEARCH_PATH: las dependencias se buscan primero en la carpeta de la DLL.
            std::wstring path = Join(Utf8ToWide(binDir), Utf8ToWide(winName).c_str());
            return LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        }

        void* Sym(LibHandle lib, const char* name)
        {
            return reinterpret_cast<void*>(GetProcAddress(lib, name));
        }

        std::string LastLoadError()
        {
            return "código " + std::to_string(GetLastError());
        }

        void PrepareEnvironment(const std::string& binDir)
        {
            std::wstring bin = Utf8ToWide(binDir);
            // Los plugins se cargan con LoadLibrary y necesitan encontrar sus dependencias en bin\.
            std::wstring path = bin;
            DWORD len = GetEnvironmentVariableW(L"PATH", nullptr, 0);
            if (len)
            {
                std::wstring old(len, L'\0');
                GetEnvironmentVariableW(L"PATH", old.data(), len);
                old.resize(wcslen(old.c_str()));
                if (old.find(bin) == std::wstring::npos)
                    path += L";" + old;
                else
                    path = old;
            }
            SetEnvironmentVariableW(L"PATH", path.c_str());

            // root = bin\..
            std::wstring root = bin;
            while (!root.empty() && (root.back() == L'\\' || root.back() == L'/'))
                root.pop_back();
            size_t pos = root.find_last_of(L"\\/");
            if (pos != std::wstring::npos)
                root = root.substr(0, pos);
            SetEnvironmentVariableW(L"GST_PLUGIN_SYSTEM_PATH_1_0", Join(root, L"lib\\gstreamer-1.0").c_str());
            // Escanear plugins dentro del proceso: evita lanzar gst-plugin-scanner.exe desde servicios del sistema.
            SetEnvironmentVariableW(L"GST_REGISTRY_FORK", L"no");
        }
#else
        using LibHandle = void*;

        LibHandle OpenLib(const std::string& binDir, const char*, const char* soName)
        {
            std::string path = binDir.empty() ? soName : binDir + "/" + soName;
            return dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL);
        }

        void* Sym(LibHandle lib, const char* name)
        {
            return dlsym(lib, name);
        }

        std::string LastLoadError()
        {
            const char* e = dlerror();
            return e ? e : "desconocido";
        }

        void PrepareEnvironment(const std::string&) {}
#endif

        std::once_flag g_once;
        GstApi g_api{};
        bool g_ok = false;
        std::string g_error;

        template <typename T>
        bool Bind(LibHandle lib, T& fn, const char* name, std::string& error)
        {
            fn = reinterpret_cast<T>(Sym(lib, name));
            if (!fn)
            {
                error = std::string("Falta la función ") + name + " en GStreamer (¿versión demasiado vieja?).";
                return false;
            }
            return true;
        }

        void LoadOnce(const std::string& requestedBinDir)
        {
            std::string binDir = requestedBinDir;
#ifdef _WIN32
            if (binDir.empty())
                binDir = FindGStreamerBinDir();
            if (binDir.empty())
            {
                g_error = "No se encontró GStreamer. Vuelva a ejecutar el instalador de RTSP Virtual Cam.";
                return;
            }
#endif
            PrepareEnvironment(binDir);

            LibHandle glib = OpenLib(binDir, "glib-2.0-0.dll", "libglib-2.0.so.0");
            LibHandle gst = OpenLib(binDir, "gstreamer-1.0-0.dll", "libgstreamer-1.0.so.0");
            LibHandle app = OpenLib(binDir, "gstapp-1.0-0.dll", "libgstapp-1.0.so.0");
            if (!glib || !gst || !app)
            {
                g_error = "No se pudo cargar GStreamer desde '" + binDir + "' (" + LastLoadError() + ").";
                return;
            }

            std::string& e = g_error;
            GstApi& a = g_api;
            bool ok =
                Bind(gst, a.gst_init_check, "gst_init_check", e) &&
                Bind(gst, a.gst_version_string, "gst_version_string", e) &&
                Bind(gst, a.gst_parse_launch, "gst_parse_launch", e) &&
                Bind(gst, a.gst_bin_get_by_name, "gst_bin_get_by_name", e) &&
                Bind(gst, a.gst_element_set_state, "gst_element_set_state", e) &&
                Bind(gst, a.gst_element_get_bus, "gst_element_get_bus", e) &&
                Bind(gst, a.gst_bus_timed_pop_filtered, "gst_bus_timed_pop_filtered", e) &&
                Bind(gst, a.gst_message_parse_error, "gst_message_parse_error", e) &&
                Bind(gst, a.gst_message_parse_warning, "gst_message_parse_warning", e) &&
                Bind(gst, a.gst_mini_object_unref, "gst_mini_object_unref", e) &&
                Bind(gst, a.gst_object_unref, "gst_object_unref", e) &&
                Bind(gst, a.gst_sample_get_buffer, "gst_sample_get_buffer", e) &&
                Bind(gst, a.gst_sample_get_caps, "gst_sample_get_caps", e) &&
                Bind(gst, a.gst_caps_get_structure, "gst_caps_get_structure", e) &&
                Bind(gst, a.gst_structure_get_int, "gst_structure_get_int", e) &&
                Bind(gst, a.gst_structure_get_fraction, "gst_structure_get_fraction", e) &&
                Bind(gst, a.gst_buffer_map, "gst_buffer_map", e) &&
                Bind(gst, a.gst_buffer_unmap, "gst_buffer_unmap", e) &&
                Bind(app, a.gst_app_sink_try_pull_sample, "gst_app_sink_try_pull_sample", e) &&
                Bind(glib, a.g_free, "g_free", e) &&
                Bind(glib, a.g_error_free, "g_error_free", e);
            if (!ok)
                return;

            // Opcional: strides reales del cuadro (si falta, se usa la disposición estándar de NV12).
            if (LibHandle video = OpenLib(binDir, "gstvideo-1.0-0.dll", "libgstvideo-1.0.so.0"))
                a.gst_buffer_get_video_meta = reinterpret_cast<GstVideoMeta_* (*)(void*)>(Sym(video, "gst_buffer_get_video_meta"));

            GError_* err = nullptr;
            if (!a.gst_init_check(nullptr, nullptr, &err))
            {
                g_error = std::string("gst_init falló: ") + (err && err->message ? err->message : "?");
                if (err)
                    a.g_error_free(err);
                return;
            }

            char* version = a.gst_version_string();
            Log("GStreamer cargado: %s (bin: %s)", version ? version : "?", binDir.c_str());
            if (version)
                a.g_free(version);
            g_ok = true;
        }
    }

    const GstApi* GetGstApi(const std::string& binDir, std::string& error)
    {
        std::call_once(g_once, LoadOnce, binDir);
        if (!g_ok)
        {
            error = g_error;
            return nullptr;
        }
        return &g_api;
    }

#ifdef _WIN32
    std::string FindGStreamerBinDir()
    {
        std::vector<std::wstring> roots;

        // 1) Runtime incluido por el instalador: <carpeta de este módulo>\gstreamer
        //    (vale tanto para RtspCamConfig.exe como para RtspVCam.dll dentro del servicio).
        HMODULE self = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&FindGStreamerBinDir), &self))
        {
            wchar_t modPath[MAX_PATH * 2];
            DWORD n = GetModuleFileNameW(self, modPath, (DWORD)std::size(modPath));
            if (n && n < std::size(modPath))
            {
                std::wstring dir(modPath, n);
                size_t pos = dir.find_last_of(L"\\/");
                if (pos != std::wstring::npos)
                    roots.push_back(Join(dir.substr(0, pos), L"gstreamer"));
            }
        }

        // 2) Instalaciones de GStreamer en el sistema
        const wchar_t* envNames[] = {
            L"GSTREAMER_1_0_ROOT_MSVC_X86_64",
            L"GSTREAMER_1_0_ROOT_X86_64",
        };
        for (auto name : envNames)
        {
            wchar_t buf[MAX_PATH * 2];
            DWORD n = GetEnvironmentVariableW(name, buf, (DWORD)std::size(buf));
            if (n && n < std::size(buf))
                roots.push_back(buf);
        }

        // El instalador oficial deja HKLM\SOFTWARE\GStreamer1.0\x86_64\InstallDir
        std::wstring installDir;
        if (RegReadString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GStreamer1.0\\x86_64", L"InstallDir", installDir))
        {
            roots.push_back(installDir);
            roots.push_back(Join(installDir, L"1.0\\msvc_x86_64"));
        }

        wchar_t pf[MAX_PATH];
        if (GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH))
            roots.push_back(Join(pf, L"gstreamer\\1.0\\msvc_x86_64"));
        roots.push_back(L"C:\\gstreamer\\1.0\\msvc_x86_64");
        roots.push_back(L"C:\\gstreamer");  // instalación "solo para mí" con /DIR=C:\gstreamer
        roots.push_back(L"C:\\Program Files\\gstreamer\\1.0\\msvc_x86_64");

        for (const auto& root : roots)
        {
            std::wstring bin = Join(root, L"bin");
            if (FileExists(Join(bin, L"gstreamer-1.0-0.dll")))
                return WideToUtf8(bin);
            if (FileExists(Join(root, L"gstreamer-1.0-0.dll")))
                return WideToUtf8(root);
        }
        return "";
    }
#else
    std::string FindGStreamerBinDir()
    {
        return "";
    }
#endif
}
