#ifdef _WIN32
#include "WinUtil.h"
#include "Lang.h"

#include <dpapi.h>
#include <shlobj.h>

#include <cwchar>

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace rvc
{
    const GUID kCameraClsids[kMaxCameras] = {
        { 0xe1d8208f, 0x6618, 0x4753, { 0xac, 0x7d, 0xa8, 0xe5, 0x08, 0x1d, 0xae, 0x65 } }, // {E1D8208F-6618-4753-AC7D-A8E5081DAE65}
        { 0xd767801c, 0x81da, 0x4df3, { 0x81, 0xa4, 0xea, 0xbd, 0x21, 0x7b, 0x9f, 0xb7 } }, // {D767801C-81DA-4DF3-81A4-EABD217B9FB7}
        { 0x4ee68973, 0x497e, 0x4a0f, { 0xbc, 0x67, 0xfb, 0x56, 0x5d, 0xb3, 0x68, 0x66 } }, // {4EE68973-497E-4A0F-BC67-FB565DB36866}
        { 0xf5d536dd, 0x26ea, 0x488a, { 0xae, 0x8e, 0xf4, 0x22, 0xb3, 0xe1, 0xbb, 0xcc } }, // {F5D536DD-26EA-488A-AE8E-F422B3E1BBCC}
        { 0xe28e11a8, 0x6ebe, 0x42bd, { 0xbc, 0x2f, 0x42, 0x9d, 0x03, 0x69, 0x2d, 0x2d } }, // {E28E11A8-6EBE-42BD-BC2F-429D03692D2D}
        { 0x605db370, 0xb001, 0x4580, { 0xbc, 0x57, 0x89, 0xf7, 0x8f, 0xf3, 0x4b, 0x72 } }, // {605DB370-B001-4580-BC57-89F78FF34B72}
        { 0x4584c65c, 0x1b76, 0x4ece, { 0xa8, 0x26, 0x6d, 0xd2, 0x3d, 0xe7, 0x15, 0xe8 } }, // {4584C65C-1B76-4ECE-A826-6DD23DE715E8}
        { 0x25404e99, 0x052f, 0x4312, { 0x8e, 0x3f, 0x01, 0xf1, 0x36, 0xa4, 0x67, 0x14 } }, // {25404E99-052F-4312-8E3F-01F136A46714}
    };

    std::wstring Utf8ToWide(const std::string& s)
    {
        if (s.empty())
            return L"";
        int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        std::wstring out(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
        return out;
    }

    std::string WideToUtf8(const std::wstring& s)
    {
        if (s.empty())
            return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
        std::string out(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
        return out;
    }

    int SlotFromClsid(const GUID& clsid)
    {
        for (int i = 0; i < kMaxCameras; i++)
        {
            if (IsEqualGUID(clsid, kCameraClsids[i]))
                return i;
        }
        return -1;
    }

    std::wstring GuidToString(const GUID& guid)
    {
        wchar_t buf[64];
        StringFromGUID2(guid, buf, 64);
        return buf;
    }

    bool RegReadString(HKEY root, const wchar_t* path, const wchar_t* name, std::wstring& value)
    {
        DWORD size = 0;
        if (RegGetValueW(root, path, name, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, nullptr, &size) != ERROR_SUCCESS)
            return false;
        std::wstring buf(size / sizeof(wchar_t) + 1, L'\0');
        if (RegGetValueW(root, path, name, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf.data(), &size) != ERROR_SUCCESS)
            return false;
        buf.resize(wcslen(buf.c_str()));
        value = buf;
        return true;
    }

    namespace
    {
        std::wstring CameraKey(int slot)
        {
            return std::wstring(kConfigKey) + L"\\Cameras\\" + std::to_wstring(slot);
        }

        std::string ReadStr(HKEY key, const wchar_t* name, const std::string& def = "")
        {
            std::wstring v;
            DWORD size = 0;
            if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
                return def;
            v.resize(size / sizeof(wchar_t) + 1);
            if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, v.data(), &size) != ERROR_SUCCESS)
                return def;
            v.resize(wcslen(v.c_str()));
            return WideToUtf8(v);
        }

        int ReadInt(HKEY key, const wchar_t* name, int def)
        {
            DWORD value = 0, size = sizeof(value);
            if (RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
                return def;
            return (int)value;
        }

        bool WriteStr(HKEY key, const wchar_t* name, const std::string& value)
        {
            std::wstring w = Utf8ToWide(value);
            return RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(w.c_str()),
                                  (DWORD)((w.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        }

        bool WriteInt(HKEY key, const wchar_t* name, int value)
        {
            DWORD v = (DWORD)value;
            return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v)) == ERROR_SUCCESS;
        }

        std::vector<BYTE> Protect(const std::string& secret)
        {
            std::vector<BYTE> out;
            if (secret.empty())
                return out;
            DATA_BLOB in{ (DWORD)secret.size(), (BYTE*)secret.data() };
            DATA_BLOB enc{};
            if (CryptProtectData(&in, L"RtspVirtualCam", nullptr, nullptr, nullptr,
                                 CRYPTPROTECT_LOCAL_MACHINE | CRYPTPROTECT_UI_FORBIDDEN, &enc))
            {
                out.assign(enc.pbData, enc.pbData + enc.cbData);
                LocalFree(enc.pbData);
            }
            return out;
        }

        std::string Unprotect(const std::vector<BYTE>& data)
        {
            if (data.empty())
                return "";
            DATA_BLOB in{ (DWORD)data.size(), (BYTE*)data.data() };
            DATA_BLOB dec{};
            std::string out;
            if (CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dec))
            {
                out.assign(reinterpret_cast<char*>(dec.pbData), dec.cbData);
                SecureZeroMemory(dec.pbData, dec.cbData);
                LocalFree(dec.pbData);
            }
            return out;
        }

        // Clave de configuración legible por todos (Frame Server corre como LOCAL SERVICE);
        // por defecto HKLM\SOFTWARE ya da lectura a Usuarios y servicios.
        LSTATUS CreateKey(const std::wstring& path, HKEY* key)
        {
            return RegCreateKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, nullptr, 0,
                                   KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, key, nullptr);
        }
    }

    bool LoadCamera(int slot, CameraSettings& s)
    {
        HKEY key;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, CameraKey(slot).c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
            return false;

        CameraSettings d;
        s.name = ReadStr(key, L"Name", d.name);
        s.enabled = ReadInt(key, L"Enabled", 1) != 0;
        s.brand = ReadStr(key, L"Brand", d.brand);
        s.host = ReadStr(key, L"Host");
        s.port = ReadInt(key, L"Port", d.port);
        s.channel = ReadInt(key, L"Channel", d.channel);
        s.stream = ReadInt(key, L"Stream", d.stream);
        s.user = ReadStr(key, L"User");
        s.customPath = ReadStr(key, L"CustomPath");
        s.useTcp = ReadInt(key, L"UseTcp", 1) != 0;
        s.decoder = (DecoderMode)ReadInt(key, L"Decoder", 0);
        s.expertMode = ReadInt(key, L"ExpertMode", 0) != 0;
        s.expertPipeline = ReadStr(key, L"ExpertPipeline");
        s.latencyMs = ReadInt(key, L"LatencyMs", d.latencyMs);
        s.width = ReadInt(key, L"Width", d.width);
        s.height = ReadInt(key, L"Height", d.height);
        s.fps = ReadInt(key, L"Fps", d.fps);
        ImageAdjust& im = s.image;
        im.cropLeft = ReadInt(key, L"CropLeftPm", 0);
        im.cropRight = ReadInt(key, L"CropRightPm", 0);
        im.cropTop = ReadInt(key, L"CropTopPm", 0);
        im.cropBottom = ReadInt(key, L"CropBottomPm", 0);
        im.fisheye = ReadInt(key, L"Fisheye", 0);
        im.zoom = ReadInt(key, L"Zoom", 100);
        im.brightness = ReadInt(key, L"Brightness", 0);
        im.contrast = ReadInt(key, L"Contrast", 0);
        im.saturation = ReadInt(key, L"Saturation", 0);
        im.rotation = ReadInt(key, L"Rotation", 0);
        im.mirror = ReadInt(key, L"Mirror", 0) != 0;
        s.image = ClampAdjust(im);

        DWORD size = 0;
        s.password.clear();
        if (RegGetValueW(key, nullptr, L"Password", RRF_RT_REG_BINARY, nullptr, nullptr, &size) == ERROR_SUCCESS && size)
        {
            std::vector<BYTE> blob(size);
            if (RegGetValueW(key, nullptr, L"Password", RRF_RT_REG_BINARY, nullptr, blob.data(), &size) == ERROR_SUCCESS)
                s.password = Unprotect(blob);
        }
        RegCloseKey(key);
        return true;
    }

    bool SaveCamera(int slot, const CameraSettings& s, std::string& error)
    {
        HKEY key;
        LSTATUS st = CreateKey(CameraKey(slot), &key);
        if (st != ERROR_SUCCESS)
        {
            error = Tr("Could not write the settings (is it running as administrator?). Code {0}", { std::to_string(st) });
            return false;
        }
        bool ok = true;
        ok &= WriteStr(key, L"Name", s.name);
        ok &= WriteInt(key, L"Enabled", s.enabled ? 1 : 0);
        ok &= WriteStr(key, L"Brand", s.brand);
        ok &= WriteStr(key, L"Host", s.host);
        ok &= WriteInt(key, L"Port", s.port);
        ok &= WriteInt(key, L"Channel", s.channel);
        ok &= WriteInt(key, L"Stream", s.stream);
        ok &= WriteStr(key, L"User", s.user);
        ok &= WriteStr(key, L"CustomPath", s.customPath);
        ok &= WriteInt(key, L"UseTcp", s.useTcp ? 1 : 0);
        ok &= WriteInt(key, L"Decoder", (int)s.decoder);
        ok &= WriteInt(key, L"ExpertMode", s.expertMode ? 1 : 0);
        ok &= WriteStr(key, L"ExpertPipeline", s.expertPipeline);
        ok &= WriteInt(key, L"LatencyMs", s.latencyMs);
        ok &= WriteInt(key, L"Width", s.width);
        ok &= WriteInt(key, L"Height", s.height);
        ok &= WriteInt(key, L"Fps", s.fps);
        const ImageAdjust& im = s.image;
        ok &= WriteInt(key, L"CropLeftPm", im.cropLeft);
        ok &= WriteInt(key, L"CropRightPm", im.cropRight);
        ok &= WriteInt(key, L"CropTopPm", im.cropTop);
        ok &= WriteInt(key, L"CropBottomPm", im.cropBottom);
        ok &= WriteInt(key, L"Fisheye", im.fisheye);
        ok &= WriteInt(key, L"Zoom", im.zoom);
        ok &= WriteInt(key, L"Brightness", im.brightness);
        ok &= WriteInt(key, L"Contrast", im.contrast);
        ok &= WriteInt(key, L"Saturation", im.saturation);
        ok &= WriteInt(key, L"Rotation", im.rotation);
        ok &= WriteInt(key, L"Mirror", im.mirror ? 1 : 0);

        std::vector<BYTE> blob = Protect(s.password);
        if (!s.password.empty() && blob.empty())
        {
            ok = false;
        }
        else
        {
            ok &= RegSetValueExW(key, L"Password", 0, REG_BINARY, blob.empty() ? nullptr : blob.data(), (DWORD)blob.size()) == ERROR_SUCCESS;
        }
        RegCloseKey(key);
        if (!ok)
            error = Tr("Error saving some settings values.");
        return ok;
    }

    bool DeleteCamera(int slot)
    {
        std::wstring path = CameraKey(slot);
        return RegDeleteKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), KEY_WOW64_64KEY, 0) == ERROR_SUCCESS;
    }

    std::vector<int> ListCameraSlots()
    {
        std::vector<int> slots;
        for (int i = 0; i < kMaxCameras; i++)
        {
            HKEY key;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, CameraKey(i).c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &key) == ERROR_SUCCESS)
            {
                slots.push_back(i);
                RegCloseKey(key);
            }
        }
        return slots;
    }

    std::string LoadGStreamerBinDir()
    {
        std::wstring v;
        if (RegReadString(HKEY_LOCAL_MACHINE, kConfigKey, L"GStreamerBin", v))
            return WideToUtf8(v);
        return "";
    }

    namespace
    {
        Language FromLangId(LANGID id)
        {
            switch (PRIMARYLANGID(id))
            {
            case LANG_CHINESE: return Language::Chinese;
            case LANG_HINDI: return Language::Hindi;
            case LANG_SPANISH: return Language::Spanish;
            case LANG_FRENCH: return Language::French;
            case LANG_ARABIC: return Language::Arabic;
            case LANG_PORTUGUESE: return Language::Portuguese;
            case LANG_GERMAN: return Language::German;
            default: return Language::English;
            }
        }
    }

    Language UserWindowsLanguage()
    {
        return FromLangId(GetUserDefaultUILanguage());
    }

    bool SaveLanguage(Language language)
    {
        HKEY key;
        if (CreateKey(kConfigKey, &key) != ERROR_SUCCESS)
            return false;
        bool ok = WriteStr(key, L"Language", LanguageCode(language));
        RegCloseKey(key);
        return ok;
    }

    void ApplySavedLanguage()
    {
        std::wstring v;
        Language lang = Language::English;
        if (RegReadString(HKEY_LOCAL_MACHINE, kConfigKey, L"Language", v) && LanguageFromCode(WideToUtf8(v), lang))
            SetLanguage(lang);
        else
            SetLanguage(FromLangId(GetSystemDefaultUILanguage()));
    }

    bool SaveGStreamerBinDir(const std::string& dir)
    {
        HKEY key;
        if (CreateKey(kConfigKey, &key) != ERROR_SUCCESS)
            return false;
        bool ok = WriteStr(key, L"GStreamerBin", dir);
        RegCloseKey(key);
        return ok;
    }

    std::string GetLogDirectory()
    {
        PWSTR programData = nullptr;
        std::wstring dir;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &programData)))
        {
            dir = std::wstring(programData) + L"\\RtspVirtualCam";
            CoTaskMemFree(programData);
        }
        else
        {
            dir = L"C:\\ProgramData\\RtspVirtualCam";
        }
        CreateDirectoryW(dir.c_str(), nullptr);
        dir += L"\\logs";
        CreateDirectoryW(dir.c_str(), nullptr);
        return WideToUtf8(dir);
    }
}
#endif
