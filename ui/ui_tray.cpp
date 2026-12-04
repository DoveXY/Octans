#include "ui_tray.h"
#include "tray_device.h"
#include "ui_glyphs.h"
#include "ui_theme.h"
#include "ui_brand.h"
#include <stdio.h>

namespace octans_ui {

static constexpr UINT kSlotUidBase = 10;

/* Stable per-slot GUIDs so Windows 11 permanently remembers taskbar promotion once dragged out of '^' */
static GUID MakeSlotGuid(uint8_t slot_index) {
    GUID g = {
        0x7A4C9E10u,
        0x3B2Fu,
        0x4E81u,
        { 0x9Du, 0x20u, 0x4Fu, 0x61u, 0x8Cu, 0x10u, 0x01u, slot_index }
    };
    return g;
}

// Only fields that affect pixels belong here. Names and IDs affect the tooltip.
struct IconKey {
    int kind, pct, power, low, dark, px;
    bool operator==(const IconKey &b) const {
        return kind == b.kind && pct == b.pct && power == b.power &&
               low == b.low && dark == b.dark && px == b.px;
    }
};

struct SavedIcon {
    IconKey key = {};
    void *pixels = nullptr;
};

struct TraySlot {
    bool active = false;
    bool use_guid = false;
    UINT uid = 0;
    GUID guid = {};
    HICON hicon = nullptr;
    IconKey key = {};
    wchar_t last_tip[128] = {};
};

struct TrayContext {
    HWND host_hwnd = nullptr;
    TraySlot slot;
    // Cache only requested icons. Even at 64 px, 16 frames fit in 256 KiB.
    int saved_px = 0;
    SavedIcon saved[16] = {};
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    void *bits = nullptr;
    int surface_px = 0;
    size_t next = 0;
    ComPtr<ID2D1DCRenderTarget> target;
    ComPtr<ID2D1Factory> d2d_factory;
    ComPtr<ID2D1StrokeStyle> round_stroke;
};

static TrayContext g_tray;
static constexpr UINT_PTR kReleaseTimer = 0x4F54;

static void ClearSaved() {
    for (auto &entry : g_tray.saved) {
        if (entry.pixels) HeapFree(GetProcessHeap(), 0, entry.pixels);
        entry = {};
    }
    g_tray.next = 0;
    g_tray.saved_px = 0;
}

static SavedIcon *FindIcon(const IconKey &key) {
    for (auto &entry : g_tray.saved) {
        if (entry.pixels && entry.key == key) return &entry;
    }
    return nullptr;
}

static bool DetectTaskbarDarkMode() {
    DWORD value = 0;
    DWORD size = sizeof(value);
    LONG rc = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",
        RRF_RT_REG_DWORD,
        nullptr,
        &value,
        &size
    );
    if (rc == ERROR_SUCCESS) {
        return value == 0;
    }
    return DetectSystemDarkMode();
}

static UINT GetTaskbarDpi() {
    HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (taskbar) {
        return GetWindowDpiSafe(taskbar);
    }
    return GetWindowDpiSafe(g_tray.host_hwnd);
}

static int GetTrayIconPx(UINT dpi) {
    return GetSystemMetricsDpiSafe(SM_CXSMICON, dpi);
}

static bool EnsureTrayFactories() {
    if (!g_tray.d2d_factory) {
        D2D1_FACTORY_OPTIONS opts = {};
        if (FAILED(D2D1CreateFactory(
                D2D1_FACTORY_TYPE_SINGLE_THREADED,
                __uuidof(ID2D1Factory),
                &opts,
                g_tray.d2d_factory.PutVoid()))) {
            return false;
        }
    }
    if (!g_tray.round_stroke) {
        D2D1_STROKE_STYLE_PROPERTIES props = {};
        props.startCap = D2D1_CAP_STYLE_ROUND;
        props.endCap = D2D1_CAP_STYLE_ROUND;
        props.dashCap = D2D1_CAP_STYLE_ROUND;
        props.lineJoin = D2D1_LINE_JOIN_ROUND;
        props.miterLimit = 10.0f;
        props.dashStyle = D2D1_DASH_STYLE_SOLID;
        g_tray.d2d_factory->CreateStrokeStyle(props, nullptr, 0, g_tray.round_stroke.Put());
    }
    return true;
}

/* Convert Direct2D premultiplied BGRA pixels -> Win32 HICON straight (un-premultiplied) BGRA.
 * Prevents Explorer's Shell_NotifyIconW from turning semi-transparent light colors into dark grey! */
static void UnpremultiplyBgra(void *bits, int w, int h) {
    auto *px = static_cast<uint8_t *>(bits);
    size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    for (size_t i = 0; i < count; ++i) {
        uint8_t a = px[3];
        if (a > 0 && a < 255) {
            uint32_t b = (static_cast<uint32_t>(px[0]) * 255u + (a / 2u)) / a;
            uint32_t g = (static_cast<uint32_t>(px[1]) * 255u + (a / 2u)) / a;
            uint32_t r = (static_cast<uint32_t>(px[2]) * 255u + (a / 2u)) / a;
            px[0] = static_cast<uint8_t>(b > 255u ? 255u : b);
            px[1] = static_cast<uint8_t>(g > 255u ? 255u : g);
            px[2] = static_cast<uint8_t>(r > 255u ? 255u : r);
        }
        px += 4;
    }
}

static HBITMAP MakeBitmap(int icon_px, void **bits) {
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = icon_px;
    bmi.bmiHeader.biHeight = -icon_px; /* top-down DIB */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, bits, nullptr, 0);
}

static void ReleaseSurface() {
    g_tray.target.Reset();
    if (g_tray.previous) SelectObject(g_tray.dc, g_tray.previous);
    if (g_tray.dc) DeleteDC(g_tray.dc);
    if (g_tray.bitmap) DeleteObject(g_tray.bitmap);
    g_tray.dc = nullptr;
    g_tray.bitmap = nullptr;
    g_tray.previous = nullptr;
    g_tray.bits = nullptr;
    g_tray.surface_px = 0;
}

static bool EnsureSurface(int icon_px) {
    if (g_tray.surface_px == icon_px) return true;
    ReleaseSurface();
    if (!EnsureTrayFactories()) return false;
    g_tray.dc = CreateCompatibleDC(nullptr);
    g_tray.bitmap = MakeBitmap(icon_px, &g_tray.bits);
    if (g_tray.dc && g_tray.bitmap)
        g_tray.previous = SelectObject(g_tray.dc, g_tray.bitmap);
    if (!g_tray.previous) {
        ReleaseSurface();
        return false;
    }
    D2D1_RENDER_TARGET_PROPERTIES rt_props = {};
    rt_props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    rt_props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    rt_props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    rt_props.dpiX = 96.0f;
    rt_props.dpiY = 96.0f;
    rt_props.usage = D2D1_RENDER_TARGET_USAGE_NONE;
    rt_props.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;
    RECT rc = {0, 0, icon_px, icon_px};
    if (FAILED(g_tray.d2d_factory->CreateDCRenderTarget(&rt_props, g_tray.target.Put())) ||
        FAILED(g_tray.target->BindDC(g_tray.dc, &rc))) {
        ReleaseSurface();
        return false;
    }
    g_tray.surface_px = icon_px;
    return true;
}

static const void *RenderPixels(const octans_device_view_t *dev, const IconKey &key) {
    const int icon_px = key.px;
    const bool tb_dark = key.dark != 0;
    if (!EnsureSurface(icon_px)) return nullptr;
    auto &rt = g_tray.target;
    rt->BeginDraw();
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    /* Pure 100% transparent background — ZERO grey circle! */
    rt->Clear(MakeColor(0.0f, 0.0f, 0.0f, 0.0f));

    float sz = static_cast<float>(icon_px);
    float cx = sz * 0.5f;
    float cy = sz * 0.5f;

    if (dev) {
        float pct = dev->battery_percent / 100.0f;
        LiquidGradientColors lc = GetDeviceLiquidColors(*dev, GetThemePalette(tb_dark));
        D2D1_COLOR_F trk_col  = tb_dark
            ? MakeColor(1.0f, 1.0f, 1.0f, 0.28f)
            : MakeColor(0.08f, 0.12f, 0.18f, 0.24f);
        D2D1_COLOR_F det_col  = tb_dark
            ? HexColor(0x18181A, 0.96f)
            : HexColor(0xFFFFFF, 0.96f);

        float sil_sz = sz;
        FitTraySilhouette(g_tray.d2d_factory.Get(), dev->kind, cx, cy, sil_sz);
        DrawLiquidSilhouetteGlyph(
            g_tray.d2d_factory.Get(),
            rt.Get(),
            g_tray.round_stroke.Get(),
            dev->kind,
            cx, cy,
            sil_sz,
            pct,
            lc.top, lc.mid, lc.bot, lc.wave_back,
            trk_col,
            det_col,
            -1.0f,
            1.0f
        );

        if (dev->power_state == OCTANS_PWR_CHARGING) {
            float br = sz * 0.20f;
            float bx = sz * 0.96f - br;
            float by = sz * 0.96f - br;
            ComPtr<ID2D1SolidColorBrush> bg_b, bolt_b;
            rt->CreateSolidColorBrush(
                tb_dark ? HexColor(0x18181A, 0.98f) : HexColor(0xFFFFFF, 0.98f),
                bg_b.Put()
            );
            rt->CreateSolidColorBrush(lc.mid, bolt_b.Put());
            if (bg_b) rt->FillEllipse(MakeEllipse(bx, by, br, br), bg_b.Get());
            if (bolt_b) DrawLightningBolt(g_tray.d2d_factory.Get(), rt.Get(), bolt_b.Get(), bx, by, br * 0.88f);
        }
    } else {
        float logo_r = sz * 0.45f;
        DrawOctansLogo(
            g_tray.d2d_factory.Get(),
            rt.Get(),
            cx, cy,
            logo_r,
            tb_dark,
            true,
            1.0f,
            1.0f
        );
    }

    if (FAILED(rt->EndDraw())) {
        ReleaseSurface();
        return nullptr;
    }
    GdiFlush();
    UnpremultiplyBgra(g_tray.bits, icon_px, icon_px);
    const size_t bytes = static_cast<size_t>(icon_px) * icon_px * 4;
    if (g_tray.saved_px != icon_px) {
        ClearSaved();
        g_tray.saved_px = icon_px;
    }
    auto &entry = g_tray.saved[g_tray.next];
    if (!entry.pixels) {
        void *pixels = HeapAlloc(GetProcessHeap(), 0, bytes);
        if (!pixels) return g_tray.bits;
        entry.pixels = pixels;
    }
    memcpy(entry.pixels, g_tray.bits, bytes);
    entry.key = key;
    g_tray.next = (g_tray.next + 1) % ARRAYSIZE(g_tray.saved);
    return entry.pixels;
}

static HICON IconFromPixels(const void *pixels, int icon_px) {
    if (!pixels) return nullptr;
    void *bits = nullptr;
    HBITMAP color_bmp = MakeBitmap(icon_px, &bits);
    if (!color_bmp) return nullptr;
    memcpy(bits, pixels, static_cast<size_t>(icon_px) * icon_px * 4);
    HBITMAP mask_bmp = CreateBitmap(icon_px, icon_px, 1, 1, nullptr);
    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmMask = mask_bmp;
    ii.hbmColor = color_bmp;
    HICON icon = CreateIconIndirect(&ii);

    if (mask_bmp) DeleteObject(mask_bmp);
    DeleteObject(color_bmp);
    return icon;
}

static void FormatSingleDeviceLine(const octans_device_view_t &d, wchar_t *line, size_t cap, bool prefix_newline) {
    const wchar_t *nl = prefix_newline ? L"\n" : L"";
    const wchar_t *nm = d.name[0] ? d.name : L"Device";
    const wchar_t *est = d.is_estimated ? L"~" : L"";
    if (d.power_state == OCTANS_PWR_OFFLINE) {
        _snwprintf(line, cap - 1, L"%ls%ls: \u79bb\u7ebf", nl, nm);
    } else if (d.power_state == OCTANS_PWR_SLEEPING) {
        if (d.battery_percent >= 0) {
            _snwprintf(line, cap - 1, L"%ls%ls: %ls%d%% (\u4f11\u7720)", nl, nm, est, static_cast<int>(d.battery_percent));
        } else {
            _snwprintf(line, cap - 1, L"%ls%ls: \u4f11\u7720", nl, nm);
        }
    } else if (d.power_state == OCTANS_PWR_CHARGING && d.battery_percent >= 0) {
        _snwprintf(line, cap - 1, L"%ls%ls: %ls%d%% (\u5145\u7535\u4e2d)", nl, nm, est, static_cast<int>(d.battery_percent));
    } else if (d.battery_percent >= 0) {
        _snwprintf(line, cap - 1, L"%ls%ls: %ls%d%%", nl, nm, est, static_cast<int>(d.battery_percent));
    } else {
        _snwprintf(line, cap - 1, L"%ls%ls: --", nl, nm);
    }
    line[cap - 1] = L'\0';
}

static void RemoveTraySlot(TraySlot &slot) {
    if (slot.active && g_tray.host_hwnd) {
        NOTIFYICONDATAW nid = {};
        nid.cbSize = sizeof(nid);
        nid.hWnd = g_tray.host_hwnd;
        nid.uID = slot.uid;
        if (slot.use_guid) {
            nid.uFlags = NIF_GUID;
            nid.guidItem = slot.guid;
        }
        Shell_NotifyIconW(NIM_DELETE, &nid);
    }
    if (slot.hicon) {
        DestroyIcon(slot.hicon);
        slot.hicon = nullptr;
    }
    slot.active = false;
    slot.use_guid = false;
    slot.key = {};
    slot.last_tip[0] = L'\0';
}

static void CALLBACK ReleaseAfterBurst(HWND hwnd, UINT, UINT_PTR id, DWORD) {
    KillTimer(hwnd, id);
    if (hwnd == g_tray.host_hwnd) TrayReleaseRenderCache();
}

static void UpsertTraySlot(
    const octans_device_view_t *dev,
    const wchar_t *tooltip,
    int icon_px,
    bool tb_dark
) {
    if (!g_tray.host_hwnd) return;
    TraySlot &slot = g_tray.slot;
    UINT uid = kSlotUidBase;
    GUID guid = MakeSlotGuid(0);

    if (icon_px < 16) icon_px = 16;
    if (icon_px > 64) icon_px = 64;
    const IconKey key = {
        dev ? static_cast<int>(dev->kind) : -1, dev ? dev->battery_percent : -1,
        dev ? static_cast<int>(dev->power_state) : -1, dev ? dev->is_low_battery : -1,
        tb_dark, icon_px
    };
    bool icon_dirty = !slot.active || !slot.hicon || !(slot.key == key);
    bool tip_dirty  = (!slot.active || wcscmp(slot.last_tip, tooltip) != 0);

    if (!icon_dirty && !tip_dirty) {
        return;
    }

    HICON new_icon = nullptr;
    if (icon_dirty && (!slot.hicon || !(slot.key == key))) {
        if (auto *hit = FindIcon(key)) {
            new_icon = IconFromPixels(hit->pixels, key.px);
        } else {
            new_icon = IconFromPixels(RenderPixels(dev, key), key.px);
            // A single timer is reset during a burst. Unchanged polls never wake it.
            if (!SetTimer(g_tray.host_hwnd, kReleaseTimer, 2000, ReleaseAfterBurst)) {
                TrayReleaseRenderCache();
            }
        }
    }

    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_tray.host_hwnd;
    nid.uID = uid;
    nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    if (icon_dirty || !slot.active) {
        nid.uFlags |= NIF_ICON;
        nid.hIcon = new_icon ? new_icon : (slot.hicon ? slot.hicon : LoadIconW(nullptr, IDI_APPLICATION));
    }
    wcsncpy(nid.szTip, tooltip ? tooltip : L"Octans", 127);
    nid.szTip[127] = L'\0';

    if (!slot.active) {
        nid.uFlags |= NIF_MESSAGE | NIF_GUID;
        nid.uCallbackMessage = WM_APP_TRAY_CALLBACK;
        nid.guidItem = guid;
        BOOL ok = Shell_NotifyIconW(NIM_ADD, &nid);
        bool used_guid = true;
        if (!ok) {
            /* Fallback without NIF_GUID if GUID was previously bound to another exe path */
            nid.uFlags &= ~static_cast<UINT>(NIF_GUID);
            ok = Shell_NotifyIconW(NIM_ADD, &nid);
            used_guid = false;
        }
        if (ok) {
            NOTIFYICONDATAW vn = {};
            vn.cbSize = sizeof(vn);
            vn.hWnd = g_tray.host_hwnd;
            vn.uID = uid;
            vn.uVersion = NOTIFYICON_VERSION_4;
            if (used_guid) {
                vn.uFlags = NIF_GUID;
                vn.guidItem = guid;
            }
            Shell_NotifyIconW(NIM_SETVERSION, &vn);
            slot.active = true;
            slot.use_guid = used_guid;
            slot.uid = uid;
            slot.guid = guid;
        }
    } else {
        if (slot.use_guid) {
            nid.uFlags |= NIF_GUID;
            nid.guidItem = slot.guid;
        }
        if (!Shell_NotifyIconW(NIM_MODIFY, &nid)) {
            if (new_icon) DestroyIcon(new_icon);
            return;
        }
    }

    if (new_icon) {
        if (slot.hicon) DestroyIcon(slot.hicon);
        slot.hicon = new_icon;
        slot.key = key;
    }
    wcsncpy(slot.last_tip, nid.szTip, 127);
    slot.last_tip[127] = L'\0';
}

bool TrayInit(HWND host_hwnd) {
    g_tray.host_hwnd = host_hwnd;
    g_tray.slot = {};

    UINT dpi = GetTaskbarDpi();
    int icon_px = GetTrayIconPx(dpi);
    bool tb_dark = DetectTaskbarDarkMode();
    /* Initialize Slot 0 immediately so our primary taskbar slot stays stable from launch! */
    UpsertTraySlot(nullptr, L"Octans", icon_px, tb_dark);
    return g_tray.slot.active;
}

void TrayShutdown() {
    TrayReleaseRenderCache();
    RemoveTraySlot(g_tray.slot);
    ClearSaved();
    g_tray.host_hwnd = nullptr;
}

void TraySyncAll(
    const octans_device_view_t *devices,
    size_t count
) {
    if (!g_tray.host_hwnd) return;
    if (count > MAX_DEVICES) count = MAX_DEVICES;

    UINT dpi = GetTaskbarDpi();
    int icon_px = GetTrayIconPx(dpi);
    bool tb_dark = DetectTaskbarDarkMode();

    const size_t best = lowest_battery_index(devices, count);
    wchar_t tip[128] = {};
    if (count > 0) {
        size_t pos = 0;
        size_t shown = 0;
        for (size_t i = 0; i < count; ++i) {
            wchar_t line[96] = {};
            // Show the icon's device first, even when the tooltip must be truncated.
            size_t index = i;
            if (best < count) {
                if (i == 0) index = best;
                else if (i <= best) index = i - 1;
            }
            FormatSingleDeviceLine(devices[index], line, 96, shown > 0);
            size_t llen = wcslen(line);
            size_t reserve = (i + 1 < count) ? 16u : 0u;
            if (pos + llen + reserve >= 127u) {
                if (shown == 0) {
                    size_t take = (127u > pos + reserve) ? (127u - pos - reserve) : 0u;
                    if (take > llen) take = llen;
                    if (take > 0) {
                        wmemcpy(tip + pos, line, take);
                        pos += take;
                        tip[pos] = L'\0';
                        shown++;
                    }
                }
                break;
            }
            wmemcpy(tip + pos, line, llen);
            pos += llen;
            tip[pos] = L'\0';
            shown++;
        }
        if (shown < count && pos + 10u < 127u) {
            _snwprintf(tip + pos, 127u - pos, L"\n...\u7b49 %u \u53f0", static_cast<unsigned>(count));
            tip[127] = L'\0';
        }
    } else {
        wcsncpy(tip, L"Octans \u00b7 \u672a\u68c0\u6d4b\u5230\u65e0\u7ebf\u5916\u8bbe", 127);
        tip[127] = L'\0';
    }
    UpsertTraySlot(best < count ? &devices[best] : nullptr, tip, icon_px, tb_dark);
}

void TrayHandleTaskbarCreated() {
    g_tray.slot.active = false;
    UiState &st = GetState();
    TraySyncAll(st.devices, st.device_count);
}

POINT TrayGetAnchorPoint() {
    if (g_tray.slot.active && g_tray.host_hwnd) {
        const TraySlot &slot = g_tray.slot;
        NOTIFYICONIDENTIFIER nii = {};
        nii.cbSize = sizeof(nii);
        nii.hWnd = g_tray.host_hwnd;
        if (slot.use_guid) {
            nii.guidItem = slot.guid;
        } else {
            nii.uID = slot.uid;
        }
        RECT rc = {};
        if (SUCCEEDED(Shell_NotifyIconGetRect(&nii, &rc))) {
            POINT pt = { (rc.left + rc.right) / 2, rc.top };
            return pt;
        }
    }
    POINT cur = {};
    GetCursorPos(&cur);
    return cur;
}

void TrayReleaseRenderCache() {
    if (g_tray.host_hwnd) KillTimer(g_tray.host_hwnd, kReleaseTimer);

    ReleaseSurface();
    g_tray.round_stroke.Reset();
    g_tray.d2d_factory.Reset();
}

void TrayShowWarningBalloon(const wchar_t *title, const wchar_t *body) {
    if (!g_tray.host_hwnd || !title || !body || !body[0]) return;

    if (!g_tray.slot.active) return;
    const TraySlot &slot = g_tray.slot;
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_tray.host_hwnd;
    nid.uID = slot.uid;
    nid.uFlags = NIF_INFO;
    if (slot.use_guid) {
        nid.uFlags |= NIF_GUID;
        nid.guidItem = slot.guid;
    }
    nid.dwInfoFlags = NIIF_WARNING | NIIF_RESPECT_QUIET_TIME;
    wcsncpy(nid.szInfoTitle, title, 63);
    nid.szInfoTitle[63] = L'\0';
    wcsncpy(nid.szInfo, body, 255);
    nid.szInfo[255] = L'\0';
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

} /* namespace octans_ui */
