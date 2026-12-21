// RtspCamConfig.exe: configuración de las cámaras virtuales RTSP.
// Uso por línea de comandos (lo usa el instalador):
//   RtspCamConfig.exe /register-all     vuelve a registrar todas las cámaras activadas
//   RtspCamConfig.exe /unregister-all   quita todas las cámaras de Windows
//   RtspCamConfig.exe /detect-gstreamer guarda la carpeta de GStreamer detectada
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mfapi.h>

#include "resource.h"
#include "PreviewWindow.h"
#include "Registration.h"
#include "UiText.h"
#include "DevSnapshot.h"

#include "../common/CameraSettings.h"
#include "../common/GstApi.h"
#include "../common/Log.h"
#include "../common/WinUtil.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "mfplat.lib")

using rvc::Utf8ToWide;
using rvc::WideToUtf8;
using ui::T;

namespace
{
    HINSTANCE g_instance;

    std::wstring GetText(HWND dlg, int id)
    {
        HWND ctl = GetDlgItem(dlg, id);
        int len = GetWindowTextLengthW(ctl);
        std::wstring s(len + 1, L'\0');
        GetWindowTextW(ctl, s.data(), len + 1);
        s.resize(len);
        return s;
    }

    std::string GetTextUtf8(HWND dlg, int id)
    {
        return WideToUtf8(GetText(dlg, id));
    }

    int GetInt(HWND dlg, int id, int def)
    {
        BOOL ok = FALSE;
        UINT v = GetDlgItemInt(dlg, id, &ok, FALSE);
        return ok ? (int)v : def;
    }

    void ComboAdd(HWND dlg, int id, const std::wstring& text)
    {
        SendDlgItemMessageW(dlg, id, CB_ADDSTRING, 0, (LPARAM)text.c_str());
    }

    int ComboSel(HWND dlg, int id)
    {
        return (int)SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    }

    // Lista de decodificadores: 0 Automático, 1 H.264, 2 H.265 (siempre por CPU).
    int DecoderToCombo(rvc::DecoderMode mode)
    {
        switch (mode)
        {
        case rvc::DecoderMode::H264Gpu:
        case rvc::DecoderMode::H264Cpu: return 1;
        case rvc::DecoderMode::H265Gpu:
        case rvc::DecoderMode::H265Cpu: return 2;
        default: return 0;
        }
    }

    rvc::DecoderMode ComboToDecoder(int index)
    {
        switch (index)
        {
        case 1: return rvc::DecoderMode::H264Cpu;
        case 2: return rvc::DecoderMode::H265Cpu;
        default: return rvc::DecoderMode::Auto;
        }
    }

    void ComboSetSel(HWND dlg, int id, int index)
    {
        SendDlgItemMessageW(dlg, id, CB_SETCURSEL, index, 0);
    }

    void ShowError(HWND owner, const std::wstring& text)
    {
        ui::Message(owner, text, MB_OK | MB_ICONERROR);
    }

    std::string CurrentGstBinDir()
    {
        std::string dir = rvc::LoadGStreamerBinDir();
        if (dir.empty())
            dir = rvc::FindGStreamerBinDir();
        return dir;
    }

    const int kFpsValues[] = { 10, 15, 20, 25, 30, 60 };

    // ---------------------------------------------------------------- diálogo de cámara

    struct CameraDialogData
    {
        rvc::CameraSettings settings;
        bool isNew = true;
    };

    rvc::CameraSettings ReadCameraDialog(HWND dlg)
    {
        rvc::CameraSettings s;
        s.name = GetTextUtf8(dlg, IDC_NAME);
        s.enabled = IsDlgButtonChecked(dlg, IDC_ENABLED) == BST_CHECKED;
        s.expertMode = IsDlgButtonChecked(dlg, IDC_MODE_EXPERT) == BST_CHECKED;
        int brand = ComboSel(dlg, IDC_BRAND);
        const auto& brands = rvc::GetBrandTemplates();
        s.brand = brands[brand >= 0 ? brand : 0].id;
        s.host = GetTextUtf8(dlg, IDC_HOST);
        s.port = GetInt(dlg, IDC_PORT, 554);
        s.channel = GetInt(dlg, IDC_CHANNEL, 1);
        s.stream = ComboSel(dlg, IDC_QUALITY) == 1 ? 1 : 0;
        s.user = GetTextUtf8(dlg, IDC_USER);
        s.password = GetTextUtf8(dlg, IDC_PASSWORD);
        s.customPath = GetTextUtf8(dlg, IDC_PATH);
        s.useTcp = ComboSel(dlg, IDC_TRANSPORT) != 1;
        s.decoder = ComboToDecoder(ComboSel(dlg, IDC_DECODER));
        s.expertPipeline = GetTextUtf8(dlg, IDC_PIPELINE);
        // Los saltos de línea del cuadro multilínea se tratan como espacios
        for (auto& c : s.expertPipeline)
        {
            if (c == '\r' || c == '\n')
                c = ' ';
        }
        int res = ComboSel(dlg, IDC_RESOLUTION);
        const auto& resolutions = rvc::GetResolutions();
        if (res >= 0 && res < (int)resolutions.size())
        {
            s.width = resolutions[res].width;
            s.height = resolutions[res].height;
        }
        int fps = ComboSel(dlg, IDC_FPS);
        s.fps = kFpsValues[fps >= 0 ? fps : 4];
        s.latencyMs = GetInt(dlg, IDC_LATENCY, 0);
        // Los ajustes de imagen se editan en la ventana "Imagen" y se guardan en los datos del diálogo.
        if (auto* data = reinterpret_cast<CameraDialogData*>(GetWindowLongPtrW(dlg, DWLP_USER)))
            s.image = data->settings.image;
        return s;
    }

    // ---------------------------------------------------------------- ventana "Imagen"

    struct ImageDialogData
    {
        rvc::CameraSettings settings;  // para abrir la vista previa si no está abierta
        rvc::ImageAdjust adjust;
        rvc::ImageAdjust original;
        HWND dlg = nullptr;
    };

    struct SliderSpec
    {
        int id;
        int min;
        int max;
        int rvc::ImageAdjust::*field;
        const wchar_t* suffix;
    };

    const SliderSpec kSliders[] = {
        { IDC_FISHEYE, -100, 100, &rvc::ImageAdjust::fisheye, L"" },
        { IDC_ZOOM, 50, 300, &rvc::ImageAdjust::zoom, L" %" },
        { IDC_BRIGHT, -100, 100, &rvc::ImageAdjust::brightness, L"" },
        { IDC_CONTRAST, -100, 100, &rvc::ImageAdjust::contrast, L"" },
        { IDC_SATUR, -100, 100, &rvc::ImageAdjust::saturation, L"" },
    };
    const int kRotations[] = { 0, 90, 180, 270 };

    std::wstring Permille(int v)
    {
        wchar_t buf[32];
        swprintf_s(buf, L"%d%c%d %%", v / 10, (wchar_t)rvc::DecimalSeparator(), v % 10);
        return buf;
    }

    void ShowImageValues(HWND dlg, const rvc::ImageAdjust& a)
    {
        for (const auto& sp : kSliders)
        {
            std::wstring text = std::to_wstring(a.*sp.field) + sp.suffix;
            SetDlgItemTextW(dlg, sp.id + IDC_VALUE_OFFSET, text.c_str());
        }
        std::wstring crop = (a.cropLeft || a.cropRight || a.cropTop || a.cropBottom)
                                ? T("Left {0}   Right {1}   Top {2}   Bottom {3}",
                                    { WideToUtf8(Permille(a.cropLeft)), WideToUtf8(Permille(a.cropRight)),
                                      WideToUtf8(Permille(a.cropTop)), WideToUtf8(Permille(a.cropBottom)) })
                                : T("No crop");
        SetDlgItemTextW(dlg, IDC_CROP_INFO, crop.c_str());
    }

    void WriteImageControls(HWND dlg, const rvc::ImageAdjust& a)
    {
        for (const auto& sp : kSliders)
            SendDlgItemMessageW(dlg, sp.id, TBM_SETPOS, TRUE, a.*sp.field);
        int rot = 0;
        for (int i = 0; i < (int)std::size(kRotations); i++)
        {
            if (kRotations[i] == a.rotation)
                rot = i;
        }
        ComboSetSel(dlg, IDC_ROTATION, rot);
        CheckDlgButton(dlg, IDC_MIRROR, a.mirror ? BST_CHECKED : BST_UNCHECKED);
        ShowImageValues(dlg, a);
    }

    // Lee los controles; el recorte no tiene controles propios (se edita en la vista previa).
    rvc::ImageAdjust ReadImageControls(HWND dlg, const rvc::ImageAdjust& current)
    {
        rvc::ImageAdjust a = current;
        for (const auto& sp : kSliders)
            a.*sp.field = (int)SendDlgItemMessageW(dlg, sp.id, TBM_GETPOS, 0, 0);
        int rot = ComboSel(dlg, IDC_ROTATION);
        a.rotation = kRotations[rot >= 0 && rot < (int)std::size(kRotations) ? rot : 0];
        a.mirror = IsDlgButtonChecked(dlg, IDC_MIRROR) == BST_CHECKED;
        return rvc::ClampAdjust(a);
    }

    ImageDialogData* ImageData(HWND dlg)
    {
        return reinterpret_cast<ImageDialogData*>(GetWindowLongPtrW(dlg, DWLP_USER));
    }

    // Activa la edición del recorte en la vista previa según las casillas.
    void UpdateCropEditing(HWND dlg)
    {
        ImageDialogData* data = ImageData(dlg);
        bool show = IsDlgButtonChecked(dlg, IDC_CROP_SHOW) == BST_CHECKED;
        bool aspect = IsDlgButtonChecked(dlg, IDC_CROP_ASPECT) == BST_CHECKED;
        EnableWindow(GetDlgItem(dlg, IDC_CROP_ASPECT), show);
        preview::SetCropEditing(show, aspect, [data](const rvc::ImageAdjust& a) {
            // la vista previa cambió el recorte arrastrando el recuadro
            data->adjust.cropLeft = a.cropLeft;
            data->adjust.cropRight = a.cropRight;
            data->adjust.cropTop = a.cropTop;
            data->adjust.cropBottom = a.cropBottom;
            ShowImageValues(data->dlg, data->adjust);
        });
    }

    void ApplyImageControls(HWND dlg)
    {
        ImageDialogData* data = ImageData(dlg);
        if (!data)
            return;
        data->adjust = ReadImageControls(dlg, data->adjust);
        ShowImageValues(dlg, data->adjust);
        preview::SetImageAdjust(data->adjust);
    }

    INT_PTR CALLBACK ImageDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_INITDIALOG:
        {
            auto* data = reinterpret_cast<ImageDialogData*>(lp);
            data->dlg = dlg;
            SetWindowLongPtrW(dlg, DWLP_USER, (LONG_PTR)data);
            for (const auto& sp : kSliders)
            {
                SendDlgItemMessageW(dlg, sp.id, TBM_SETRANGEMIN, FALSE, sp.min);
                SendDlgItemMessageW(dlg, sp.id, TBM_SETRANGEMAX, FALSE, sp.max);
                SendDlgItemMessageW(dlg, sp.id, TBM_SETPAGESIZE, 0, (sp.max - sp.min) / 20);
            }
            ui::LocalizeDialog(dlg);
            ComboAdd(dlg, IDC_ROTATION, T("None"));
            ComboAdd(dlg, IDC_ROTATION, T("90° clockwise"));
            ComboAdd(dlg, IDC_ROTATION, L"180°");
            ComboAdd(dlg, IDC_ROTATION, T("90° counterclockwise"));
            CheckDlgButton(dlg, IDC_CROP_SHOW, BST_CHECKED);
            CheckDlgButton(dlg, IDC_CROP_ASPECT, BST_CHECKED);
            WriteImageControls(dlg, data->adjust);

            // La vista previa muestra los cambios en vivo.
            if (!preview::IsOpen())
                preview::Show(GetParent(dlg), data->settings, CurrentGstBinDir());
            preview::SetImageAdjust(data->adjust);
            UpdateCropEditing(dlg);
            SetForegroundWindow(dlg);
            return TRUE;
        }
        case WM_HSCROLL:
            ApplyImageControls(dlg);
            return TRUE;
        case WM_COMMAND:
        {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            ImageDialogData* data = ImageData(dlg);
            if ((id == IDC_ROTATION && code == CBN_SELCHANGE) || id == IDC_MIRROR)
            {
                ApplyImageControls(dlg);
                return TRUE;
            }
            if (id == IDC_CROP_SHOW || id == IDC_CROP_ASPECT)
            {
                UpdateCropEditing(dlg);
                return TRUE;
            }
            if (id == IDC_CROP_RESET)
            {
                data->adjust.cropLeft = data->adjust.cropRight = data->adjust.cropTop = data->adjust.cropBottom = 0;
                ShowImageValues(dlg, data->adjust);
                preview::SetImageAdjust(data->adjust);
                return TRUE;
            }
            if (id == IDC_IMG_RESET)
            {
                data->adjust = rvc::ImageAdjust{};
                WriteImageControls(dlg, data->adjust);
                preview::SetImageAdjust(data->adjust);
                return TRUE;
            }
            if (id == IDOK || id == IDCANCEL)
            {
                if (id == IDOK)
                    data->adjust = ReadImageControls(dlg, data->adjust);
                // la vista previa vuelve a mostrar el resultado final
                preview::SetCropEditing(false, false, nullptr);
                preview::SetImageAdjust(id == IDOK ? data->adjust : data->original);
                EndDialog(dlg, id);
                return TRUE;
            }
            break;
        }
        }
        return FALSE;
    }

    void UpdateCameraDialog(HWND dlg)
    {
        bool expert = IsDlgButtonChecked(dlg, IDC_MODE_EXPERT) == BST_CHECKED;
        int simpleIds[] = { IDC_BRAND, IDC_HOST, IDC_PORT, IDC_CHANNEL, IDC_QUALITY, IDC_USER, IDC_PASSWORD,
                            IDC_SHOW_PASSWORD, IDC_PATH, IDC_TRANSPORT, IDC_DECODER };
        for (int id : simpleIds)
            EnableWindow(GetDlgItem(dlg, id), !expert);
        EnableWindow(GetDlgItem(dlg, IDC_PIPELINE), expert);

        rvc::CameraSettings s = ReadCameraDialog(dlg);
        const rvc::BrandTemplate* brand = rvc::FindBrand(s.brand);
        bool generic = s.brand == "generic";
        EnableWindow(GetDlgItem(dlg, IDC_PATH), !expert && generic);
        SetDlgItemTextW(dlg, IDC_BRAND_NOTE, brand ? T(brand->notes).c_str() : L"");

        std::wstring url = expert ? T("Expert mode: the pipeline is used as is, plus the output to the virtual camera.")
                                  : L"URL: " + Utf8ToWide(rvc::BuildDisplayUrl(s));
        SetDlgItemTextW(dlg, IDC_URL_PREVIEW, url.c_str());
    }

    INT_PTR CALLBACK CameraDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_INITDIALOG:
        {
            auto* data = reinterpret_cast<CameraDialogData*>(lp);
            SetWindowLongPtrW(dlg, DWLP_USER, (LONG_PTR)data);
            const rvc::CameraSettings& s = data->settings;
            ui::LocalizeDialog(dlg);
            SetWindowTextW(dlg, data->isNew ? T("New camera").c_str() : T("Edit camera").c_str());

            const auto& brands = rvc::GetBrandTemplates();
            int brandIndex = 0;
            for (size_t i = 0; i < brands.size(); i++)
            {
                ComboAdd(dlg, IDC_BRAND, T(brands[i].displayName));
                if (s.brand == brands[i].id)
                    brandIndex = (int)i;
            }
            ComboSetSel(dlg, IDC_BRAND, brandIndex);
            ComboAdd(dlg, IDC_QUALITY, T("Main (best quality)"));
            ComboAdd(dlg, IDC_QUALITY, T("Secondary (substream, lower load)"));
            ComboSetSel(dlg, IDC_QUALITY, s.stream);
            ComboAdd(dlg, IDC_TRANSPORT, L"TCP");
            ComboAdd(dlg, IDC_TRANSPORT, L"UDP");
            ComboSetSel(dlg, IDC_TRANSPORT, s.useTcp ? 0 : 1);
            ComboAdd(dlg, IDC_DECODER, T("Automatic"));
            ComboAdd(dlg, IDC_DECODER, L"H.264");
            ComboAdd(dlg, IDC_DECODER, L"H.265");
            ComboSetSel(dlg, IDC_DECODER, DecoderToCombo(s.decoder));

            const auto& resolutions = rvc::GetResolutions();
            int resIndex = 3;
            for (size_t i = 0; i < resolutions.size(); i++)
            {
                ComboAdd(dlg, IDC_RESOLUTION, Utf8ToWide(resolutions[i].label));
                if (resolutions[i].width == s.width && resolutions[i].height == s.height)
                    resIndex = (int)i;
            }
            ComboSetSel(dlg, IDC_RESOLUTION, resIndex);
            int fpsIndex = 4;
            for (int i = 0; i < (int)std::size(kFpsValues); i++)
            {
                ComboAdd(dlg, IDC_FPS, std::to_wstring(kFpsValues[i]));
                if (kFpsValues[i] == s.fps)
                    fpsIndex = i;
            }
            ComboSetSel(dlg, IDC_FPS, fpsIndex);

            SetDlgItemTextW(dlg, IDC_NAME, Utf8ToWide(s.name).c_str());
            CheckDlgButton(dlg, IDC_ENABLED, s.enabled ? BST_CHECKED : BST_UNCHECKED);
            CheckRadioButton(dlg, IDC_MODE_SIMPLE, IDC_MODE_EXPERT, s.expertMode ? IDC_MODE_EXPERT : IDC_MODE_SIMPLE);
            SetDlgItemTextW(dlg, IDC_HOST, Utf8ToWide(s.host).c_str());
            SetDlgItemInt(dlg, IDC_PORT, s.port, FALSE);
            SetDlgItemInt(dlg, IDC_CHANNEL, s.channel, FALSE);
            SetDlgItemTextW(dlg, IDC_USER, Utf8ToWide(s.user).c_str());
            SetDlgItemTextW(dlg, IDC_PASSWORD, Utf8ToWide(s.password).c_str());
            SetDlgItemTextW(dlg, IDC_PATH, Utf8ToWide(s.customPath).c_str());
            SetDlgItemTextW(dlg, IDC_PIPELINE, Utf8ToWide(s.expertPipeline).c_str());
            SetDlgItemInt(dlg, IDC_LATENCY, s.latencyMs, FALSE);
            SendDlgItemMessageW(dlg, IDC_HOST, EM_SETCUEBANNER, TRUE, (LPARAM)L"192.168.1.64");
            SendDlgItemMessageW(dlg, IDC_PATH, EM_SETCUEBANNER, TRUE, (LPARAM)L"/live/ch{channel}_{sub}");
            UpdateCameraDialog(dlg);
            return TRUE;
        }

        case WM_COMMAND:
        {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == IDC_SHOW_PASSWORD)
            {
                bool show = IsDlgButtonChecked(dlg, IDC_SHOW_PASSWORD) == BST_CHECKED;
                SendDlgItemMessageW(dlg, IDC_PASSWORD, EM_SETPASSWORDCHAR, show ? 0 : 0x25CF, 0);
                InvalidateRect(GetDlgItem(dlg, IDC_PASSWORD), nullptr, TRUE);
                return TRUE;
            }
            if (code == EN_CHANGE || code == CBN_SELCHANGE || id == IDC_MODE_SIMPLE || id == IDC_MODE_EXPERT)
            {
                UpdateCameraDialog(dlg);
                return TRUE;
            }
            if (id == IDC_TEST)
            {
                rvc::CameraSettings s = ReadCameraDialog(dlg);
                std::string err = rvc::Validate(s);
                if (!err.empty())
                {
                    ShowError(dlg, Utf8ToWide(err));
                    return TRUE;
                }
                preview::Show(dlg, s, CurrentGstBinDir());
                return TRUE;
            }
            if (id == IDC_IMAGE)
            {
                rvc::CameraSettings s = ReadCameraDialog(dlg);
                std::string err = rvc::Validate(s);
                if (!err.empty())
                {
                    ShowError(dlg, Utf8ToWide(err));
                    return TRUE;
                }
                ImageDialogData img;
                img.settings = s;
                img.adjust = s.image;
                img.original = s.image;
                if (ui::ShowDialog(g_instance, IDD_IMAGE, dlg, ImageDialogProc, (LPARAM)&img) == IDOK)
                {
                    auto* data = reinterpret_cast<CameraDialogData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                    data->settings.image = img.adjust;
                }
                return TRUE;
            }
            if (id == IDOK)
            {
                rvc::CameraSettings s = ReadCameraDialog(dlg);
                std::string err = rvc::Validate(s);
                if (!err.empty())
                {
                    ShowError(dlg, Utf8ToWide(err));
                    return TRUE;
                }
                auto* data = reinterpret_cast<CameraDialogData*>(GetWindowLongPtrW(dlg, DWLP_USER));
                data->settings = s;
                preview::Close();
                EndDialog(dlg, IDOK);
                return TRUE;
            }
            if (id == IDCANCEL)
            {
                preview::Close();
                EndDialog(dlg, IDCANCEL);
                return TRUE;
            }
            break;
        }
        }
        return FALSE;
    }

    // ---------------------------------------------------------------- ventana principal

    std::vector<int> g_rows; // ranura de cada fila

    void RefreshList(HWND dlg)
    {
        HWND list = GetDlgItem(dlg, IDC_LIST);
        ListView_DeleteAllItems(list);
        g_rows = rvc::ListCameraSlots();
        int row = 0;
        for (int slot : g_rows)
        {
            rvc::CameraSettings s;
            rvc::LoadCamera(slot, s);
            std::wstring name = Utf8ToWide(s.name);
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = row;
            item.pszText = name.data();
            ListView_InsertItem(list, &item);
            std::wstring origin = s.expertMode ? T("Expert pipeline") : Utf8ToWide(rvc::BuildDisplayUrl(s));
            ListView_SetItemText(list, row, 1, origin.data());
            std::wstring res = std::to_wstring(s.width) + L"x" + std::to_wstring(s.height) + L" @ " + std::to_wstring(s.fps);
            ListView_SetItemText(list, row, 2, res.data());
            std::wstring state = s.enabled ? T("Enabled") : T("Disabled");
            ListView_SetItemText(list, row, 3, state.data());
            row++;
        }
        bool any = !g_rows.empty();
        EnableWindow(GetDlgItem(dlg, IDC_ADD), (int)g_rows.size() < rvc::kMaxCameras);
        EnableWindow(GetDlgItem(dlg, IDC_REREGISTER), any);
        if (any)
            ListView_SetItemState(list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }

    int SelectedSlot(HWND dlg)
    {
        int row = ListView_GetNextItem(GetDlgItem(dlg, IDC_LIST), -1, LVNI_SELECTED);
        if (row < 0 || row >= (int)g_rows.size())
            return -1;
        return g_rows[row];
    }

    void RefreshGstStatus(HWND dlg)
    {
        std::string saved = rvc::LoadGStreamerBinDir();
        // Si la carpeta guardada ya no existe (p. ej. se desinstaló otro GStreamer), volver a detectar.
        if (!saved.empty() && GetFileAttributesW((Utf8ToWide(saved) + L"\\gstreamer-1.0-0.dll").c_str()) == INVALID_FILE_ATTRIBUTES)
            saved.clear();
        std::string found = saved.empty() ? rvc::FindGStreamerBinDir() : saved;
        if (saved.empty() && !found.empty())
            rvc::SaveGStreamerBinDir(found); // así el servicio de cámaras lo encuentra sin depender de PATH
        std::wstring text = found.empty()
                                ? T("GStreamer not found. Run the RTSP Virtual Cam installer again.")
                                : T("Using: {0}", { found });
        SetDlgItemTextW(dlg, IDC_GST_STATUS, text.c_str());
    }

    bool SaveAndRegister(HWND owner, int slot, const rvc::CameraSettings& s, const rvc::CameraSettings* previous)
    {
        std::string err;
        if (!rvc::SaveCamera(slot, s, err))
        {
            ShowError(owner, Utf8ToWide(err));
            return false;
        }
        std::wstring werr;
        // Quitar el registro anterior (el nombre visible puede haber cambiado).
        if (previous)
            reg::Unregister(slot, Utf8ToWide(previous->name), werr);
        if (s.enabled)
        {
            if (!reg::Register(slot, Utf8ToWide(s.name), werr))
            {
                ShowError(owner, werr);
                return false;
            }
        }
        return true;
    }

    int FreeSlot()
    {
        auto used = rvc::ListCameraSlots();
        for (int i = 0; i < rvc::kMaxCameras; i++)
        {
            if (std::find(used.begin(), used.end(), i) == used.end())
                return i;
        }
        return -1;
    }

    void OnAdd(HWND dlg)
    {
        int slot = FreeSlot();
        if (slot < 0)
        {
            ShowError(dlg, T("The maximum number of cameras has been reached."));
            return;
        }
        CameraDialogData data;
        data.isNew = true;
        data.settings.name = rvc::Tr("IP camera {0}", { std::to_string(slot + 1) });
        if (ui::ShowDialog(g_instance, IDD_CAMERA, dlg, CameraDialogProc, (LPARAM)&data) == IDOK)
        {
            SaveAndRegister(dlg, slot, data.settings, nullptr);
            RefreshList(dlg);
        }
    }

    void OnEdit(HWND dlg)
    {
        int slot = SelectedSlot(dlg);
        if (slot < 0)
            return;
        CameraDialogData data;
        data.isNew = false;
        rvc::LoadCamera(slot, data.settings);
        rvc::CameraSettings previous = data.settings;
        if (ui::ShowDialog(g_instance, IDD_CAMERA, dlg, CameraDialogProc, (LPARAM)&data) == IDOK)
        {
            if (SaveAndRegister(dlg, slot, data.settings, &previous))
            {
                ui::Message(dlg, T("Changes saved. If an app was using this camera, close it and open it again to apply the changes."),
                            MB_OK | MB_ICONINFORMATION);
            }
            RefreshList(dlg);
        }
    }

    void OnDelete(HWND dlg)
    {
        int slot = SelectedSlot(dlg);
        if (slot < 0)
            return;
        rvc::CameraSettings s;
        rvc::LoadCamera(slot, s);
        if (ui::Message(dlg, T("Delete the camera \"{0}\"?", { s.name }), MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        std::wstring err;
        reg::Unregister(slot, Utf8ToWide(s.name), err);
        rvc::DeleteCamera(slot);
        RefreshList(dlg);
    }

    int RegisterAll(HWND owner)
    {
        int failures = 0;
        for (int slot : rvc::ListCameraSlots())
        {
            rvc::CameraSettings s;
            rvc::LoadCamera(slot, s);
            std::wstring err;
            reg::Unregister(slot, Utf8ToWide(s.name), err);
            if (s.enabled && !reg::Register(slot, Utf8ToWide(s.name), err))
            {
                failures++;
                rvc::Log("Registro falló para %s: %s", s.name.c_str(), WideToUtf8(err).c_str());
                if (owner)
                    ShowError(owner, err);
            }
        }
        return failures;
    }

    int UnregisterAll()
    {
        int failures = 0;
        for (int slot : rvc::ListCameraSlots())
        {
            rvc::CameraSettings s;
            rvc::LoadCamera(slot, s);
            std::wstring err;
            if (!reg::Unregister(slot, Utf8ToWide(s.name), err))
                failures++;
        }
        return failures;
    }

    void OnBrowseGst(HWND dlg)
    {
        BROWSEINFOW bi{};
        bi.hwndOwner = dlg;
        std::wstring title = T("Select the GStreamer \"bin\" folder (it contains gstreamer-1.0-0.dll)");
        bi.lpszTitle = title.c_str();
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
        if (!pidl)
            return;
        wchar_t path[MAX_PATH];
        if (SHGetPathFromIDListW(pidl, path))
        {
            std::wstring dll = std::wstring(path) + L"\\gstreamer-1.0-0.dll";
            if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES)
                ShowError(dlg, T("That folder does not contain gstreamer-1.0-0.dll."));
            else
            {
                rvc::SaveGStreamerBinDir(WideToUtf8(path));
                ui::Message(dlg, T("Folder saved. Close and reopen this window, and the apps that use the cameras, to apply the change."),
                            MB_OK | MB_ICONINFORMATION);
            }
        }
        CoTaskMemFree(pidl);
        RefreshGstStatus(dlg);
    }

    INT_PTR CALLBACK MainDialogProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
        case WM_INITDIALOG:
        {
            ui::LocalizeDialog(dlg);
            HWND list = GetDlgItem(dlg, IDC_LIST);
            ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
            RECT rc;
            GetClientRect(list, &rc);
            int w = rc.right;
            struct { std::wstring title; int width; } cols[] = {
                { T("Name"), w * 22 / 100 }, { T("Source"), w * 48 / 100 }, { T("Output"), w * 17 / 100 }, { T("Status"), w * 13 / 100 - 4 },
            };
            for (int i = 0; i < 4; i++)
            {
                LVCOLUMNW c{};
                c.mask = LVCF_TEXT | LVCF_WIDTH;
                c.pszText = cols[i].title.data();
                c.cx = cols[i].width;
                ListView_InsertColumn(list, i, &c);
            }
            RefreshList(dlg);
            RefreshGstStatus(dlg);
            if (!reg::IsSupported())
                ShowError(dlg, T("This version of Windows does not support Media Foundation virtual cameras. Windows 11 is required."));
            return TRUE;
        }
        case WM_NOTIFY:
        {
            auto* hdr = reinterpret_cast<NMHDR*>(lp);
            if (hdr->idFrom == IDC_LIST && hdr->code == NM_DBLCLK)
            {
                OnEdit(dlg);
                return TRUE;
            }
            break;
        }
        case WM_COMMAND:
            switch (LOWORD(wp))
            {
            case IDC_ADD: OnAdd(dlg); return TRUE;
            case IDC_EDIT: OnEdit(dlg); return TRUE;
            case IDC_DELETE: OnDelete(dlg); return TRUE;
            case IDC_PREVIEW:
            {
                int slot = SelectedSlot(dlg);
                if (slot >= 0)
                {
                    rvc::CameraSettings s;
                    rvc::LoadCamera(slot, s);
                    preview::Show(dlg, s, CurrentGstBinDir());
                }
                return TRUE;
            }
            case IDC_REREGISTER:
                if (RegisterAll(dlg) == 0)
                    ui::Message(dlg, T("Cameras registered again."), MB_OK | MB_ICONINFORMATION);
                return TRUE;
            case IDC_GST_BROWSE: OnBrowseGst(dlg); return TRUE;
            case IDC_OPEN_LOGS:
                ShellExecuteW(dlg, L"open", Utf8ToWide(rvc::GetLogDirectory()).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                return TRUE;
            case IDCANCEL:
                preview::Close();
                EndDialog(dlg, 0);
                return TRUE;
            }
            break;
        }
        return FALSE;
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR cmdLine, int)
{
    g_instance = instance;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);
    rvc::SetLogFile(rvc::GetLogDirectory() + "\\config.log");

    std::wstring cmd = cmdLine ? cmdLine : L"";
    size_t snap = cmd.find(L"/dev-snapshot=");
    ui::InitLanguage(cmd, snap == std::wstring::npos);
    int exitCode = 0;
    if (snap != std::wstring::npos)
    {
        INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
        InitCommonControlsEx(&icc);
        std::wstring dir = cmd.substr(snap + 14);
        dir = dir.substr(0, dir.find(L' '));
        exitCode = dev::Snapshot(instance, dir);
    }
    else if (cmd.find(L"/unregister-all") != std::wstring::npos)
    {
        exitCode = UnregisterAll();
    }
    else if (cmd.find(L"/register-all") != std::wstring::npos)
    {
        if (rvc::LoadGStreamerBinDir().empty())
        {
            std::string found = rvc::FindGStreamerBinDir();
            if (!found.empty())
                rvc::SaveGStreamerBinDir(found);
        }
        exitCode = RegisterAll(nullptr);
    }
    else if (cmd.find(L"/detect-gstreamer") != std::wstring::npos)
    {
        std::string found = rvc::FindGStreamerBinDir();
        if (!found.empty())
            rvc::SaveGStreamerBinDir(found);
        exitCode = found.empty() ? 1 : 0;
    }
    else
    {
        INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES };
        InitCommonControlsEx(&icc);
        ui::ShowDialog(instance, IDD_MAIN, nullptr, MainDialogProc, 0);
    }

    MFShutdown();
    CoUninitialize();
    return exitCode;
}
