#include "ui_internal.h"
#include "ui_theme.h"
#include "ui_tray.h"
#include "ui_panel.h"
#include "ui_menu.h"
#include "ui_rename_dlg.h"
#include "octans_version.h"
#include <stdio.h>
#include <stdlib.h>

namespace octans_ui {

static UiState g_state;
static UINT g_msg_taskbar_created = 0;
static constexpr UINT_PTR TIMER_SCAN_SETTLE      = 2;
static constexpr UINT_PTR TIMER_SCAN_DONE_FADE   = 3;
static constexpr UINT_PTR TIMER_STARTUP_TRIM     = 4;
static constexpr UINT_PTR TIMER_SCAN_WATCHDOG    = 7;
static octans_device_view_t g_deferred_devices[MAX_DEVICES] = {};
static size_t g_deferred_count = 0;
static bool g_has_deferred = false;

static void GetUiIniPath(wchar_t out_dir[MAX_PATH], wchar_t out_ini[MAX_PATH]) {
    wchar_t appdata[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (n > 0 && n < MAX_PATH - 32) {
        _snwprintf(out_dir, MAX_PATH - 1, L"%ls\\Octans", appdata);
        out_dir[MAX_PATH - 1] = L'\0';
        _snwprintf(out_ini, MAX_PATH - 1, L"%ls\\Octans\\config.ini", appdata);
        out_ini[MAX_PATH - 1] = L'\0';
    } else {
        out_dir[0] = L'\0';
        wcscpy(out_ini, L"octans.ini");
    }
}

static void LoadUiConfig() {
    wchar_t dir[MAX_PATH] = {};
    wchar_t ini[MAX_PATH] = {};
    GetUiIniPath(dir, ini);


    g_state.has_custom_panel_pos = (GetPrivateProfileIntW(L"UI", L"PanelPosCustom", 0, ini) != 0);
    wchar_t pos_w[32] = {};
    GetPrivateProfileStringW(L"UI", L"PanelPosX", L"0", pos_w, 32, ini);
    g_state.custom_panel_x = _wtoi(pos_w);
    GetPrivateProfileStringW(L"UI", L"PanelPosY", L"0", pos_w, 32, ini);
    g_state.custom_panel_y = _wtoi(pos_w);

    wchar_t hid_w[1024] = {};
    GetPrivateProfileStringW(L"UI", L"HiddenIds", L"", hid_w, 1024, ini);
    g_state.hidden_count = 0;
    for (size_t i = 0; i < MAX_DEVICES; ++i) g_state.hidden_ids[i][0] = '\0';

    if (hid_w[0] != L'\0') {
        char hid_u8[1024] = {};
        WideCharToMultiByte(CP_UTF8, 0, hid_w, -1, hid_u8, sizeof(hid_u8), nullptr, nullptr);
        const char *p = hid_u8;
        while (*p && g_state.hidden_count < MAX_DEVICES) {
            const char *comma = strchr(p, ',');
            size_t len = comma ? static_cast<size_t>(comma - p) : strlen(p);
            if (len > 0) {
                if (len >= sizeof(g_state.hidden_ids[0])) len = sizeof(g_state.hidden_ids[0]) - 1;
                memcpy(g_state.hidden_ids[g_state.hidden_count], p, len);
                g_state.hidden_ids[g_state.hidden_count][len] = '\0';
                g_state.hidden_count++;
            }
            if (!comma) break;
            p = comma + 1;
        }
    }

    g_state.kind_override_count = 0;
    for (size_t i = 0; i < MAX_DEVICES; ++i) {
        g_state.kind_overrides[i].id[0] = '\0';
        g_state.kind_overrides[i].kind = OCTANS_DEV_UNKNOWN;
    }
    wchar_t icon_sec[2048] = {};
    if (GetPrivateProfileSectionW(L"DeviceIcons", icon_sec, 2048, ini) > 0) {
        const wchar_t *p = icon_sec;
        while (*p != L'\0' && g_state.kind_override_count < MAX_DEVICES) {
            const wchar_t *eq = wcschr(p, L'=');
            if (eq && eq > p && eq[1] != L'\0') {
                int kv = _wtoi(eq + 1);
                if (kv >= static_cast<int>(OCTANS_DEV_MOUSE) && kv <= static_cast<int>(OCTANS_DEV_OTHER) &&
                    kv != OCTANS_DEV_STYLUS && kv != OCTANS_DEV_SPEAKER) {
                    wchar_t wid[64] = {};
                    size_t wlen = static_cast<size_t>(eq - p);
                    if (wlen >= 64) wlen = 63;
                    wmemcpy(wid, p, wlen);
                    wid[wlen] = L'\0';
                    char id_u8[64] = {};
                    WideCharToMultiByte(CP_UTF8, 0, wid, -1, id_u8, sizeof(id_u8), nullptr, nullptr);
                    if (id_u8[0]) {
                        strncpy(g_state.kind_overrides[g_state.kind_override_count].id, id_u8, 63);
                        g_state.kind_overrides[g_state.kind_override_count].id[63] = '\0';
                        g_state.kind_overrides[g_state.kind_override_count].kind = static_cast<octans_device_kind_t>(kv);
                        g_state.kind_override_count++;
                    }
                }
            }
            p += wcslen(p) + 1;
        }
    }

    g_state.alert_config_count = 0;
    for (size_t i = 0; i < MAX_DEVICES; ++i) {
        g_state.alert_configs[i].id[0] = '\0';
        g_state.alert_configs[i].enabled = 0;
        g_state.alert_configs[i].threshold = static_cast<uint8_t>(kDefaultLowBatteryAlertPct);
    }
    wchar_t alert_sec[2048] = {};
    if (GetPrivateProfileSectionW(L"DeviceAlerts", alert_sec, 2048, ini) > 0) {
        const wchar_t *p = alert_sec;
        while (*p != L'\0' && g_state.alert_config_count < MAX_DEVICES) {
            const wchar_t *eq = wcschr(p, L'=');
            if (eq && eq > p && eq[1] != L'\0') {
                int raw = _wtoi(eq + 1);
                bool en = (raw > 0);
                int thr = (raw == 0) ? kDefaultLowBatteryAlertPct : (raw < 0 ? -raw : raw);
                if (thr < kMinAlertPct) thr = kMinAlertPct;
                if (thr > kMaxAlertPct) thr = kMaxAlertPct;

                wchar_t wid[64] = {};
                size_t wlen = static_cast<size_t>(eq - p);
                if (wlen >= 64) wlen = 63;
                wmemcpy(wid, p, wlen);
                wid[wlen] = L'\0';
                char id_u8[64] = {};
                WideCharToMultiByte(CP_UTF8, 0, wid, -1, id_u8, sizeof(id_u8), nullptr, nullptr);
                if (id_u8[0]) {
                    auto &ac = g_state.alert_configs[g_state.alert_config_count++];
                    strncpy(ac.id, id_u8, 63);
                    ac.id[63] = '\0';
                    ac.enabled = en ? 1u : 0u;
                    ac.threshold = static_cast<uint8_t>(thr);
                }
            }
            p += wcslen(p) + 1;
        }
    }
}

static void SaveUiConfig() {
    if (g_state.demo_hooks.on_action != nullptr) return;

    wchar_t dir[MAX_PATH] = {};
    wchar_t ini[MAX_PATH] = {};
    GetUiIniPath(dir, ini);
    if (dir[0]) CreateDirectoryW(dir, nullptr);

    wchar_t buf[32] = {};

    WritePrivateProfileStringW(L"UI", L"PanelPosCustom", g_state.has_custom_panel_pos ? L"1" : L"0", ini);
    _snwprintf(buf, 31, L"%d", g_state.custom_panel_x);
    WritePrivateProfileStringW(L"UI", L"PanelPosX", buf, ini);
    _snwprintf(buf, 31, L"%d", g_state.custom_panel_y);
    WritePrivateProfileStringW(L"UI", L"PanelPosY", buf, ini);

    char hid_u8[1024] = {};
    size_t hpos = 0;
    for (size_t i = 0; i < g_state.hidden_count && i < MAX_DEVICES; ++i) {
        if (!g_state.hidden_ids[i][0]) continue;
        size_t len = strlen(g_state.hidden_ids[i]);
        if (hpos + len + 2 >= sizeof(hid_u8)) break;
        if (hpos > 0) hid_u8[hpos++] = ',';
        memcpy(hid_u8 + hpos, g_state.hidden_ids[i], len);
        hpos += len;
    }
    hid_u8[hpos] = '\0';

    wchar_t hid_w[1024] = {};
    if (hpos > 0) {
        MultiByteToWideChar(CP_UTF8, 0, hid_u8, -1, hid_w, 1024);
    }
    WritePrivateProfileStringW(L"UI", L"HiddenIds", hid_w, ini);
}

UiState &GetState() {
    return g_state;
}

bool IsDeviceHidden(const UiState &st, const char *device_id) {
    if (!device_id || !device_id[0]) return false;
    for (size_t i = 0; i < st.hidden_count && i < MAX_DEVICES; ++i) {
        if (strcmp(st.hidden_ids[i], device_id) == 0) {
            return true;
        }
    }
    return false;
}

bool HasDeviceKindOverride(const UiState &st, const char *device_id) {
    return GetDeviceKindOverride(st, device_id) != OCTANS_DEV_UNKNOWN;
}

octans_device_kind_t GetDeviceKindOverride(const UiState &st, const char *device_id) {
    if (!device_id || !device_id[0]) return OCTANS_DEV_UNKNOWN;
    for (size_t i = 0; i < st.kind_override_count && i < MAX_DEVICES; ++i) {
        if (strcmp(st.kind_overrides[i].id, device_id) == 0) {
            return st.kind_overrides[i].kind;
        }
    }
    return OCTANS_DEV_UNKNOWN;
}

bool IsDeviceAlertEnabled(const UiState &st, const char *device_id) {
    if (!device_id || !device_id[0]) return false;
    for (size_t i = 0; i < st.alert_config_count && i < MAX_DEVICES; ++i) {
        if (strcmp(st.alert_configs[i].id, device_id) == 0) {
            return st.alert_configs[i].enabled != 0;
        }
    }
    return false;
}

int GetDeviceAlertThreshold(const UiState &st, const char *device_id) {
    if (!device_id || !device_id[0]) return kDefaultLowBatteryAlertPct;
    for (size_t i = 0; i < st.alert_config_count && i < MAX_DEVICES; ++i) {
        if (strcmp(st.alert_configs[i].id, device_id) == 0) {
            int t = static_cast<int>(st.alert_configs[i].threshold);
            if (t < kMinAlertPct) t = kMinAlertPct;
            if (t > kMaxAlertPct) t = kMaxAlertPct;
            return t;
        }
    }
    return kDefaultLowBatteryAlertPct;
}

static UiState::DeviceAlertLatch *FindOrCreateAlertLatch(const char *device_id) {
    if (!device_id || !device_id[0]) return nullptr;
    for (size_t i = 0; i < g_state.alert_latch_count && i < MAX_DEVICES; ++i) {
        if (strcmp(g_state.alert_latches[i].id, device_id) == 0) {
            return &g_state.alert_latches[i];
        }
    }
    size_t slot = MAX_DEVICES;
    if (g_state.alert_latch_count < MAX_DEVICES) {
        slot = g_state.alert_latch_count++;
    } else {
        for (size_t i = 0; i < MAX_DEVICES; ++i) {
            if (!g_state.alert_latches[i].alerted) { slot = i; break; }
        }
        if (slot == MAX_DEVICES) slot = 0;
    }
    strncpy(g_state.alert_latches[slot].id, device_id, 63);
    g_state.alert_latches[slot].id[63] = '\0';
    g_state.alert_latches[slot].alerted = false;
    return &g_state.alert_latches[slot];
}

static void EvaluateLowBatteryAlerts() {
    size_t trig[MAX_DEVICES];
    size_t trig_n = 0;

    for (size_t i = 0; i < g_state.device_count && i < MAX_DEVICES; ++i) {
        const octans_device_view_t &d = g_state.devices[i];
        if (!d.id[0]) continue;
        auto *latch = FindOrCreateAlertLatch(d.id);
        if (!latch) continue;

        bool en = IsDeviceAlertEnabled(g_state, d.id);
        int thr = GetDeviceAlertThreshold(g_state, d.id);
        if (!en) {
            latch->alerted = false;
            continue;
        }

        int reset_pct = thr + kAlertHysteresisPct;
        if (reset_pct > 100) reset_pct = 100;

        if (d.power_state == OCTANS_PWR_CHARGING ||
            d.power_state == OCTANS_PWR_FULL ||
            (d.battery_percent >= reset_pct)) {
            latch->alerted = false;
            continue;
        }

        if (d.power_state == OCTANS_PWR_DISCHARGING &&
            d.battery_percent >= 0 &&
            d.battery_percent <= thr &&
            !latch->alerted) {
            latch->alerted = true;
            trig[trig_n++] = i;
        }
    }

    if (trig_n == 0) return;

    wchar_t body[256] = {};
    if (trig_n == 1) {
        const octans_device_view_t &d = g_state.devices[trig[0]];
        const wchar_t *nm = d.name[0] ? d.name : L"\u65e0\u7ebf\u5916\u8bbe";
        _snwprintf(body, 255, L"%ls \u7535\u91cf\u4ec5\u5269 %d%%\uff0c\u8bf7\u53ca\u65f6\u5145\u7535\u3002",
                   nm, static_cast<int>(d.battery_percent));
        body[255] = L'\0';
        TrayShowWarningBalloon(L"\u4f4e\u7535\u91cf\u8b66\u544a", body);
        return;
    }

    size_t pos = 0;
    size_t shown = 0;
    for (size_t k = 0; k < trig_n; ++k) {
        const octans_device_view_t &d = g_state.devices[trig[k]];
        const wchar_t *nm = d.name[0] ? d.name : L"\u5916\u8bbe";
        wchar_t item[96] = {};
        _snwprintf(item, 95, L"%ls%ls (%d%%)", (shown > 0 ? L"\u3001" : L""), nm, static_cast<int>(d.battery_percent));
        item[95] = L'\0';
        size_t ilen = wcslen(item);
        if (pos + ilen + 40 >= 255) break;
        wmemcpy(body + pos, item, ilen);
        pos += ilen;
        body[pos] = L'\0';
        shown++;
    }
    if (shown < trig_n) {
        _snwprintf(body + pos, 255 - pos, L" \u7b49 %u \u53f0\u8bbe\u5907\u7535\u91cf\u4e0d\u8db3\uff0c\u8bf7\u53ca\u65f6\u5145\u7535\u3002",
                   static_cast<unsigned>(trig_n));
    } else {
        _snwprintf(body + pos, 255 - pos, L" \u7535\u91cf\u4e0d\u8db3\uff0c\u8bf7\u53ca\u65f6\u5145\u7535\u3002");
    }
    body[255] = L'\0';
    TrayShowWarningBalloon(L"\u591a\u53f0\u5916\u8bbe\u7535\u91cf\u504f\u4f4e", body);
}

static void FilterAndStoreDevices(const octans_device_view_t *devices, size_t count) {
    if (count > MAX_DEVICES) count = MAX_DEVICES;
    size_t out_n = 0;
    if (devices) {
        for (size_t i = 0; i < count && out_n < MAX_DEVICES; ++i) {
            if (IsDeviceHidden(g_state, devices[i].id)) continue;
            g_state.raw_kinds[out_n] = devices[i].kind;
            g_state.devices[out_n] = devices[i];
            octans_device_kind_t ov = GetDeviceKindOverride(g_state, devices[i].id);
            if (ov != OCTANS_DEV_UNKNOWN) {
                g_state.devices[out_n].kind = ov;
            }
            out_n++;
        }
    }
    g_state.device_count = out_n;
}

static void CompleteScanTransition() {
    if (g_state.host_hwnd) {
        KillTimer(g_state.host_hwnd, TIMER_SCAN_SETTLE);
        KillTimer(g_state.host_hwnd, TIMER_SCAN_WATCHDOG);
    }
    g_state.is_scanning = false;
    g_state.initial_scan_done = true;

    if (PanelIsVisible() && g_state.demo_hooks.on_action == nullptr && g_state.host_hwnd) {
        g_state.scan_phase = SCAN_COMPLETE;
        g_state.scan_completed_ms = GetTickCount64();
        PanelOnScanStateChanged();
        SetTimer(g_state.host_hwnd, TIMER_SCAN_DONE_FADE, 1150, nullptr);
    } else {
        g_state.scan_phase = SCAN_IDLE;
        PanelOnScanStateChanged();
        if (g_state.host_hwnd) {
            SetTimer(g_state.host_hwnd, TIMER_STARTUP_TRIM, 1500u, nullptr);
        }
    }
}

static void CommitDeviceSnapshotNow(const octans_device_view_t *devices, size_t count) {
    bool was_scanning = (g_state.scan_phase == SCAN_ACTIVE || g_state.is_scanning);
    bool was_refreshing = g_state.refresh_pending;
    g_state.refresh_pending = false;

    FilterAndStoreDevices(devices, count);
    PanelOnDevicesChanged(g_state.devices, g_state.device_count);
    TraySyncAll(g_state.devices, g_state.device_count);
    if (g_state.active_menu_hwnd && IsWindow(g_state.active_menu_hwnd)) {
        InvalidateRect(g_state.active_menu_hwnd, nullptr, FALSE);
    }
    EvaluateLowBatteryAlerts();

    if (was_scanning) {
        CompleteScanTransition();
    } else if (was_refreshing) {
        PanelOnRefreshCompleted();
    }
}

static void ApplyDeviceSnapshotOnUiThread(const octans_device_view_t *devices, size_t count) {
    if (count > MAX_DEVICES) count = MAX_DEVICES;

    /* During active scan while panel is visible: immediately reflect discovered devices behind
     * the frosted scan veil so the user sees them appearing live, while keeping the scan overlay
     * active for at least 1150ms before smoothly playing the "扫描完成" confirmation bloom. */
    if (g_state.scan_phase == SCAN_ACTIVE && PanelIsVisible() && g_state.host_hwnd &&
        g_state.demo_hooks.on_action == nullptr) {
        FilterAndStoreDevices(devices, count);
        PanelOnDevicesChanged(g_state.devices, g_state.device_count);
        TraySyncAll(g_state.devices, g_state.device_count);

        uint64_t now = GetTickCount64();
        uint64_t elapsed = (now >= g_state.scan_started_ms) ? (now - g_state.scan_started_ms) : 1150ULL;
        if (elapsed < 1150ULL) {
            if (devices && count > 0) {
                memcpy(g_deferred_devices, devices, count * sizeof(octans_device_view_t));
            }
            g_deferred_count = count;
            g_has_deferred = true;
            SetTimer(g_state.host_hwnd, TIMER_SCAN_SETTLE, static_cast<UINT>(1150ULL - elapsed), nullptr);
            return;
        }
        EvaluateLowBatteryAlerts();
        CompleteScanTransition();
        return;
    }

    if (g_state.host_hwnd) {
        KillTimer(g_state.host_hwnd, TIMER_SCAN_SETTLE);
    }
    g_has_deferred = false;
    CommitDeviceSnapshotNow(devices, count);
}

void ActionTriggerRefresh() {
    g_state.refresh_pending = true;
    PanelOnRefreshStarted();
    if (g_state.ops.request_refresh) {
        g_state.ops.request_refresh(g_state.backend_ctx);
    }
}

void ActionTriggerFullScan() {
    /* Full scan clears hidden device exclusions so previously deleted devices can be rediscovered. */
    if (g_state.hidden_count > 0) {
        g_state.hidden_count = 0;
        for (size_t i = 0; i < MAX_DEVICES; ++i) g_state.hidden_ids[i][0] = '\0';
        SaveUiConfig();
    }
    if (g_state.host_hwnd) {
        KillTimer(g_state.host_hwnd, TIMER_SCAN_SETTLE);
        KillTimer(g_state.host_hwnd, TIMER_SCAN_DONE_FADE);
        SetTimer(g_state.host_hwnd, TIMER_SCAN_WATCHDOG, 15000u, nullptr);
    }
    g_has_deferred = false;
    g_state.is_scanning = true;
    g_state.scan_phase = SCAN_ACTIVE;
    g_state.scan_started_ms = GetTickCount64();
    g_state.refresh_pending = false;

    if (!PanelIsVisible() && g_state.host_hwnd) {
        PostMessageW(g_state.host_hwnd, WM_APP_SHOW_PANEL, static_cast<WPARAM>(-1), static_cast<LPARAM>(-1));
    }
    PanelOnScanStateChanged();
    if (g_state.ops.request_refresh) {
        g_state.ops.request_refresh(g_state.backend_ctx);
    }
}

void ActionRemoveDevice(const char *device_id) {
    if (!device_id || !device_id[0]) return;

    /* Record in hidden list so routine background polls do not resurrect it until full scan */
    if (!IsDeviceHidden(g_state, device_id) && g_state.hidden_count < MAX_DEVICES) {
        strncpy(g_state.hidden_ids[g_state.hidden_count], device_id, 63);
        g_state.hidden_ids[g_state.hidden_count][63] = '\0';
        g_state.hidden_count++;
    }

    /* Remove immediately from live devices list */
    for (size_t i = 0; i < g_state.device_count; ++i) {
        if (strcmp(g_state.devices[i].id, device_id) == 0) {
            for (size_t j = i; j + 1 < g_state.device_count; ++j) {
                g_state.devices[j] = g_state.devices[j + 1];
                g_state.raw_kinds[j] = g_state.raw_kinds[j + 1];
            }
            g_state.device_count--;
            break;
        }
    }

    SaveUiConfig();
    PanelOnDevicesChanged(g_state.devices, g_state.device_count);
    PanelRefreshCards();
    TraySyncAll(g_state.devices, g_state.device_count);
}

void ActionSetDeviceKind(const char *device_id, octans_device_kind_t kind) {
    if (!device_id || !device_id[0]) return;

    int found = -1;
    for (size_t i = 0; i < g_state.kind_override_count && i < MAX_DEVICES; ++i) {
        if (strcmp(g_state.kind_overrides[i].id, device_id) == 0) {
            found = static_cast<int>(i);
            break;
        }
    }

    if (kind == OCTANS_DEV_UNKNOWN) {
        if (found >= 0) {
            for (size_t j = static_cast<size_t>(found); j + 1 < g_state.kind_override_count; ++j) {
                g_state.kind_overrides[j] = g_state.kind_overrides[j + 1];
            }
            g_state.kind_override_count--;
            g_state.kind_overrides[g_state.kind_override_count].id[0] = '\0';
            g_state.kind_overrides[g_state.kind_override_count].kind = OCTANS_DEV_UNKNOWN;
        }
    } else {
        if (found >= 0) {
            g_state.kind_overrides[found].kind = kind;
        } else {
            size_t slot = (g_state.kind_override_count < MAX_DEVICES) ? g_state.kind_override_count++ : 0;
            strncpy(g_state.kind_overrides[slot].id, device_id, 63);
            g_state.kind_overrides[slot].id[63] = '\0';
            g_state.kind_overrides[slot].kind = kind;
        }
    }

    if (g_state.demo_hooks.on_action == nullptr) {
        wchar_t dir[MAX_PATH] = {};
        wchar_t ini[MAX_PATH] = {};
        GetUiIniPath(dir, ini);
        if (dir[0]) CreateDirectoryW(dir, nullptr);
        wchar_t wid[64] = {};
        MultiByteToWideChar(CP_UTF8, 0, device_id, -1, wid, 64);
        if (wid[0]) {
            if (kind == OCTANS_DEV_UNKNOWN) {
                WritePrivateProfileStringW(L"DeviceIcons", wid, nullptr, ini);
            } else {
                wchar_t vbuf[16] = {};
                _snwprintf(vbuf, 15, L"%d", static_cast<int>(kind));
                WritePrivateProfileStringW(L"DeviceIcons", wid, vbuf, ini);
            }
        }
    }

    for (size_t i = 0; i < g_state.device_count && i < MAX_DEVICES; ++i) {
        if (strcmp(g_state.devices[i].id, device_id) == 0) {
            g_state.devices[i].kind = (kind == OCTANS_DEV_UNKNOWN) ? g_state.raw_kinds[i] : kind;
            break;
        }
    }

    PanelOnDevicesChanged(g_state.devices, g_state.device_count);
    PanelRefreshCards();
    TraySyncAll(g_state.devices, g_state.device_count);
}

void ActionSetDeviceAlert(const char *device_id, bool enabled, int threshold) {
    if (!device_id || !device_id[0]) return;
    if (threshold < kMinAlertPct) threshold = kMinAlertPct;
    if (threshold > kMaxAlertPct) threshold = kMaxAlertPct;

    int found = -1;
    for (size_t i = 0; i < g_state.alert_config_count && i < MAX_DEVICES; ++i) {
        if (strcmp(g_state.alert_configs[i].id, device_id) == 0) {
            found = static_cast<int>(i);
            break;
        }
    }

    if (!enabled && threshold == kDefaultLowBatteryAlertPct) {
        if (found >= 0) {
            for (size_t j = static_cast<size_t>(found); j + 1 < g_state.alert_config_count; ++j) {
                g_state.alert_configs[j] = g_state.alert_configs[j + 1];
            }
            g_state.alert_config_count--;
            g_state.alert_configs[g_state.alert_config_count].id[0] = '\0';
        }
    } else {
        size_t slot = (found >= 0)
            ? static_cast<size_t>(found)
            : ((g_state.alert_config_count < MAX_DEVICES) ? g_state.alert_config_count++ : 0);
        strncpy(g_state.alert_configs[slot].id, device_id, 63);
        g_state.alert_configs[slot].id[63] = '\0';
        g_state.alert_configs[slot].enabled = enabled ? 1u : 0u;
        g_state.alert_configs[slot].threshold = static_cast<uint8_t>(threshold);
    }

    /* Reset latch when disabled so re-enabling behaves predictably */
    if (!enabled) {
        auto *latch = FindOrCreateAlertLatch(device_id);
        if (latch) latch->alerted = false;
    }

    if (g_state.demo_hooks.on_action == nullptr) {
        wchar_t dir[MAX_PATH] = {};
        wchar_t ini[MAX_PATH] = {};
        GetUiIniPath(dir, ini);
        if (dir[0]) CreateDirectoryW(dir, nullptr);
        wchar_t wid[64] = {};
        MultiByteToWideChar(CP_UTF8, 0, device_id, -1, wid, 64);
        if (wid[0]) {
            if (!enabled && threshold == kDefaultLowBatteryAlertPct) {
                WritePrivateProfileStringW(L"DeviceAlerts", wid, nullptr, ini);
            } else {
                wchar_t vbuf[16] = {};
                _snwprintf(vbuf, 15, L"%d", enabled ? threshold : -threshold);
                WritePrivateProfileStringW(L"DeviceAlerts", wid, vbuf, ini);
            }
        }
    }
}

void ActionRenameDeviceInline(int device_index, const wchar_t *raw_name) {
    if (device_index < 0 || static_cast<size_t>(device_index) >= g_state.device_count) return;
    const octans_device_view_t &dev = g_state.devices[device_index];

    char id_copy[64] = {};
    strncpy(id_copy, dev.id, sizeof(id_copy) - 1);

    wchar_t trimmed[64] = {};
    if (raw_name) {
        size_t s = 0;
        while (raw_name[s] == L' ' || raw_name[s] == L'\t' || raw_name[s] == L'\r' || raw_name[s] == L'\n') ++s;
        size_t e = wcslen(raw_name);
        while (e > s && (raw_name[e - 1] == L' ' || raw_name[e - 1] == L'\t' || raw_name[e - 1] == L'\r' || raw_name[e - 1] == L'\n')) --e;
        if (e > s) {
            size_t n = e - s;
            if (n > 63) n = 63;
            wmemcpy(trimmed, raw_name + s, n);
            trimmed[n] = L'\0';
        }
    }

    if (g_state.ops.set_device_alias) {
        g_state.ops.set_device_alias(g_state.backend_ctx, id_copy, trimmed);
    }
    if (trimmed[0] != L'\0') {
        for (size_t i = 0; i < g_state.device_count; ++i) {
            if (strcmp(g_state.devices[i].id, id_copy) == 0) {
                wcsncpy(g_state.devices[i].name, trimmed, 63);
                g_state.devices[i].name[63] = L'\0';
                break;
            }
        }
        PanelOnDevicesChanged(g_state.devices, g_state.device_count);
        PanelRefreshCards();
        TraySyncAll(g_state.devices, g_state.device_count);
    }
}

void ActionPromptRenameDevice(int device_index) {
    if (device_index < 0 || static_cast<size_t>(device_index) >= g_state.device_count) return;
    const octans_device_view_t &dev = g_state.devices[device_index];

    char id_copy[64] = {};
    strncpy(id_copy, dev.id, sizeof(id_copy) - 1);
    wchar_t cur_name[64] = {};
    wcsncpy(cur_name, dev.name, 63);

    wchar_t new_alias[64] = {};
    g_state.modal_open = true;
    bool ok = ShowRenameAliasDialog(PanelGetHwnd(), g_state.is_dark, cur_name, new_alias, 64);
    g_state.modal_open = false;

    if (ok) {
        /* Trim whitespace; empty input restores default device name (never blank). */
        size_t s = 0;
        while (new_alias[s] == L' ' || new_alias[s] == L'\t') ++s;
        size_t e = wcslen(new_alias);
        while (e > s && (new_alias[e - 1] == L' ' || new_alias[e - 1] == L'\t')) --e;
        wchar_t trimmed[64] = {};
        if (e > s) {
            size_t n = e - s;
            if (n > 63) n = 63;
            wmemcpy(trimmed, new_alias + s, n);
            trimmed[n] = L'\0';
        }
        if (g_state.ops.set_device_alias) {
            g_state.ops.set_device_alias(g_state.backend_ctx, id_copy, trimmed);
        }
        if (trimmed[0] != L'\0') {
            /* Reflect locally right away in case backend updates asynchronously */
            for (size_t i = 0; i < g_state.device_count; ++i) {
                if (strcmp(g_state.devices[i].id, id_copy) == 0) {
                    wcsncpy(g_state.devices[i].name, trimmed, 63);
                    g_state.devices[i].name[63] = L'\0';
                    break;
                }
            }
            PanelOnDevicesChanged(g_state.devices, g_state.device_count);
            PanelRefreshCards(); /* Synchronous immediate repaint */
            TraySyncAll(g_state.devices, g_state.device_count);
        } else if (g_state.ops.request_refresh) {
            g_state.ops.request_refresh(g_state.backend_ctx);
        }
    }
    if (PanelIsVisible()) {
        SetForegroundWindow(PanelGetHwnd());
    }
}

void ActionSavePanelPosition(int x, int y) {
    g_state.has_custom_panel_pos = true;
    g_state.custom_panel_x = x;
    g_state.custom_panel_y = y;
    SaveUiConfig();
}

void ActionToggleAutostart() {
    if (!g_state.ops.set_autostart) return;
    int cur = g_state.ops.get_autostart ? g_state.ops.get_autostart(g_state.backend_ctx) : 0;
    g_state.ops.set_autostart(g_state.backend_ctx, cur ? 0 : 1);
}

void ActionRunDemoAction(int action_id) {
    if (g_state.demo_hooks.on_action) {
        g_state.demo_hooks.on_action(action_id, g_state.demo_hooks.user_ctx);
    }
}

void ActionRequestQuit() {
    PanelHide();
    if (g_state.ops.request_quit) {
        g_state.ops.request_quit(g_state.backend_ctx);
    } else {
        PostQuitMessage(0);
    }
}

void ActionSetDemoHooks(const DemoMenuHooks *hooks) {
    if (hooks) {
        g_state.demo_hooks = *hooks;
        g_state.is_scanning = false;
        g_state.scan_phase = SCAN_IDLE;
        g_state.initial_scan_done = true;
        g_state.has_custom_panel_pos = false;
        g_state.hidden_count = 0;
        g_state.kind_override_count = 0;
        for (size_t i = 0; i < MAX_DEVICES; ++i) {
            g_state.hidden_ids[i][0] = '\0';
            g_state.kind_overrides[i].id[0] = '\0';
            g_state.kind_overrides[i].kind = OCTANS_DEV_UNKNOWN;
        }
        TraySyncAll(g_state.devices, g_state.device_count);
    } else {
        g_state.demo_hooks = {};
    }
}

void ActionShowContextMenu(int screen_x, int screen_y, int clicked_device_index, MenuMode mode) {
    g_state.modal_open = true;
    HWND owner = PanelIsVisible() ? PanelGetHwnd() : g_state.host_hwnd;
    ShowApplePopoverMenu(owner, screen_x, screen_y, clicked_device_index, mode);
    g_state.modal_open = false;
}

static void ResolveDefaultAnchor(int *ax, int *ay) {
    if (*ax >= 0 && *ay >= 0) return;
    POINT pt = TrayGetAnchorPoint();
    /* If icon is hidden in overflow, TrayGetAnchorPoint falls back to cursor; prefer taskbar tray corner on programmatic show. */
    HWND taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
    RECT tb_rc = {};
    if (taskbar && GetWindowRect(taskbar, &tb_rc)) {
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = MonitorFromWindow(taskbar, MONITOR_DEFAULTTOPRIMARY);
        GetMonitorInfoW(mon, &mi);
        bool on_taskbar = (pt.y >= tb_rc.top - 8 && pt.y <= tb_rc.bottom + 8 &&
                           pt.x >= tb_rc.left && pt.x <= tb_rc.right);
        if (!on_taskbar) {
            *ax = mi.rcWork.right - 140;
            *ay = (tb_rc.top < (mi.rcMonitor.top + mi.rcMonitor.bottom) / 2)
                ? mi.rcWork.top + 8
                : mi.rcWork.bottom - 4;
            return;
        }
    }
    *ax = pt.x;
    *ay = pt.y;
}

static void MaybeAutoRefreshEmptyPanelOnShow(bool was_visible) {
    if (!was_visible && PanelIsVisible() &&
        g_state.device_count == 0 &&
        g_state.scan_phase == SCAN_IDLE &&
        !g_state.refresh_pending &&
        g_state.demo_hooks.on_action == nullptr) {
        ActionTriggerRefresh();
    }
}

static LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_msg_taskbar_created != 0 && msg == g_msg_taskbar_created) {
        TrayHandleTaskbarCreated();
        return 0;
    }

    switch (msg) {
        case WM_TIMER:
            if (wp == TIMER_SCAN_SETTLE) {
                KillTimer(hwnd, TIMER_SCAN_SETTLE);
                if (g_has_deferred) {
                    g_has_deferred = false;
                    FilterAndStoreDevices(g_deferred_devices, g_deferred_count);
                    PanelOnDevicesChanged(g_state.devices, g_state.device_count);
                    TraySyncAll(g_state.devices, g_state.device_count);
                }
                CompleteScanTransition();
                return 0;
            }
            if (wp == TIMER_SCAN_DONE_FADE) {
                KillTimer(hwnd, TIMER_SCAN_DONE_FADE);
                if (g_state.scan_phase == SCAN_COMPLETE) {
                    g_state.scan_phase = SCAN_IDLE;
                    PanelOnScanStateChanged();
                }
                return 0;
            }
            if (wp == TIMER_SCAN_WATCHDOG) {
                KillTimer(hwnd, TIMER_SCAN_WATCHDOG);
                if (g_state.scan_phase == SCAN_ACTIVE || g_state.is_scanning) {
                    CompleteScanTransition();
                }
                return 0;
            }
            if (wp == TIMER_STARTUP_TRIM) {
                KillTimer(hwnd, TIMER_STARTUP_TRIM);
                if (!PanelIsVisible() && !g_state.modal_open) {
                    TrayReleaseRenderCache();
                    TrimIdleWorkingSet();
                }
                return 0;
            }
            break;

        case WM_APP_TRAY_CALLBACK: {
            UINT ev = LOWORD(lp);
            /* NOTIFYICON_VERSION_4 emits both WM_LBUTTONUP and NIN_SELECT on one click;
             * handle only the canonical v4 NIN_SELECT / NIN_KEYSELECT to avoid instant open+close. */
            if (ev == NIN_SELECT || ev == NIN_KEYSELECT) {
                uint64_t now = GetTickCount64();
                if (!PanelIsVisible() && (now - g_state.last_inactive_hide_ms) < 260ULL) {
                    return 0;
                }
                bool was_vis = PanelIsVisible();
                POINT anchor = TrayGetAnchorPoint();
                PanelShow(anchor.x, anchor.y, true);
                MaybeAutoRefreshEmptyPanelOnShow(was_vis);
                return 0;
            }
            if (ev == NIN_BALLOONUSERCLICK) {
                bool was_vis = PanelIsVisible();
                POINT anchor = TrayGetAnchorPoint();
                PanelShow(anchor.x, anchor.y, false);
                MaybeAutoRefreshEmptyPanelOnShow(was_vis);
                return 0;
            }
            if (ev == WM_CONTEXTMENU) {
                POINT cur = {};
                GetCursorPos(&cur);
                ActionShowContextMenu(cur.x, cur.y, -1, MENU_MODE_TRAY);
                return 0;
            }
            return 0;
        }

        case WM_APP_DEVICES_UPDATED: {
            octans_device_view_t local[MAX_DEVICES];
            size_t count = 0;
            bool has = false;
            AcquireSRWLockExclusive(&g_state.pending_lock);
            if (g_state.has_pending_devices) {
                count = g_state.pending_count;
                if (count > 0) {
                    memcpy(local, g_state.pending_devices, count * sizeof(octans_device_view_t));
                }
                g_state.has_pending_devices = false;
                has = true;
            }
            ReleaseSRWLockExclusive(&g_state.pending_lock);
            if (has) {
                ApplyDeviceSnapshotOnUiThread(local, count);
            }
            return 0;
        }

        case WM_APP_SHOW_PANEL: {
            bool was_vis = PanelIsVisible();
            int ax = static_cast<int>(static_cast<intptr_t>(wp));
            int ay = static_cast<int>(static_cast<intptr_t>(lp));
            ResolveDefaultAnchor(&ax, &ay);
            PanelShow(ax, ay, true);
            MaybeAutoRefreshEmptyPanelOnShow(was_vis);
            return 0;
        }

        case WM_APP_HIDE_PANEL:
            PanelHide();
            return 0;

        case WM_APP_THEME_CHANGED: {
            bool dark = (wp != 0);
            g_state.is_dark = dark;
            PanelOnThemeChanged(dark);
            TraySyncAll(g_state.devices, g_state.device_count);
            return 0;
        }

        case WM_SETTINGCHANGE: {
            if (lp && wcscmp(reinterpret_cast<const wchar_t *>(lp), L"ImmersiveColorSet") == 0) {
                bool dark = DetectSystemDarkMode();
                g_state.is_dark = dark;
                PanelOnThemeChanged(dark);
                TraySyncAll(g_state.devices, g_state.device_count);
            }
            return 0;
        }

        case WM_DPICHANGED:
            TraySyncAll(g_state.devices, g_state.device_count);
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

} /* namespace octans_ui */

/* ============================================================================
 * Public extern "C" ABI (include/octans_ui_api.h — OCTANS_UI_API_VERSION == 1)
 * ============================================================================ */

extern "C" int octans_ui_init(const octans_backend_ops_t *ops, void *backend_ctx) {
    using namespace octans_ui;
    UiState &st = GetState();
    if (st.initialized) return 0;

    EnablePerMonitorDpiV2();

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    st.com_initialized = SUCCEEDED(hr);

    st.ui_thread_id = GetCurrentThreadId();
    if (ops) {
        st.ops = *ops;
    } else {
        st.ops = {};
    }
    st.backend_ctx = backend_ctx;
    st.is_dark = DetectSystemDarkMode();
    st.has_custom_panel_pos = false;
    st.custom_panel_x = 0;
    st.custom_panel_y = 0;
    st.device_count = 0;
    st.modal_open = false;
    st.is_scanning = true;
    st.scan_phase = SCAN_ACTIVE;
    st.initial_scan_done = false;
    st.scan_started_ms = GetTickCount64();
    st.scan_completed_ms = 0;
    st.refresh_pending = false;
    st.hidden_count = 0;
    for (size_t i = 0; i < MAX_DEVICES; ++i) st.hidden_ids[i][0] = '\0';
    st.alert_latch_count = 0;
    st.last_inactive_hide_ms = 0;
    g_has_deferred = false;
    LoadUiConfig();

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    static const wchar_t *kHostClass = L"OctansUiHostWnd";
    HINSTANCE hinst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = hinst;
    wc.lpszClassName = kHostClass;
    RegisterClassExW(&wc);

    /* Top-level invisible host window (not HWND_MESSAGE) so it receives WM_SETTINGCHANGE & TaskbarCreated. */
    st.host_hwnd = CreateWindowExW(
        0,
        kHostClass,
        L"OctansHost",
        WS_OVERLAPPED,
        0, 0, 0, 0,
        nullptr,
        nullptr,
        hinst,
        nullptr
    );
    if (!st.host_hwnd) {
        if (st.com_initialized) {
            CoUninitialize();
            st.com_initialized = false;
        }
        return -1;
    }
    DisableWindowIme(st.host_hwnd);

    if (!PanelInit()) {
        DestroyWindow(st.host_hwnd);
        st.host_hwnd = nullptr;
        if (st.com_initialized) {
            CoUninitialize();
            st.com_initialized = false;
        }
        return -2;
    }

    TrayInit(st.host_hwnd);
    if (st.demo_hooks.on_action == nullptr) {
        SetTimer(st.host_hwnd, TIMER_SCAN_WATCHDOG, 15000u, nullptr);
    }
    st.initialized = true;
    return 0;
}

extern "C" void octans_ui_shutdown(void) {
    using namespace octans_ui;
    UiState &st = GetState();
    if (!st.initialized) return;
    st.initialized = false;

    TrayShutdown();
    PanelShutdown();

    if (st.host_hwnd) {
        DestroyWindow(st.host_hwnd);
        st.host_hwnd = nullptr;
    }
    if (st.com_initialized) {
        CoUninitialize();
        st.com_initialized = false;
    }
}

extern "C" void octans_ui_on_devices_changed(const octans_device_view_t *devices, size_t count) {
    using namespace octans_ui;
    UiState &st = GetState();
    if (!st.initialized) return;
    if (count > MAX_DEVICES) count = MAX_DEVICES;

    if (GetCurrentThreadId() == st.ui_thread_id) {
        ApplyDeviceSnapshotOnUiThread(devices, count);
    } else if (st.host_hwnd) {
        AcquireSRWLockExclusive(&st.pending_lock);
        if (devices && count > 0) {
            memcpy(st.pending_devices, devices, count * sizeof(octans_device_view_t));
        }
        st.pending_count = count;
        st.has_pending_devices = true;
        ReleaseSRWLockExclusive(&st.pending_lock);
        PostMessageW(st.host_hwnd, WM_APP_DEVICES_UPDATED, 0, 0);
    }
}

extern "C" void octans_ui_show_panel(int anchor_x, int anchor_y) {
    using namespace octans_ui;
    UiState &st = GetState();
    if (!st.initialized) return;

    if (GetCurrentThreadId() == st.ui_thread_id) {
        bool was_vis = PanelIsVisible();
        ResolveDefaultAnchor(&anchor_x, &anchor_y);
        PanelShow(anchor_x, anchor_y, true);
        MaybeAutoRefreshEmptyPanelOnShow(was_vis);
    } else if (st.host_hwnd) {
        PostMessageW(
            st.host_hwnd,
            WM_APP_SHOW_PANEL,
            static_cast<WPARAM>(static_cast<intptr_t>(anchor_x)),
            static_cast<LPARAM>(static_cast<intptr_t>(anchor_y))
        );
    }
}

extern "C" void octans_ui_hide_panel(void) {
    using namespace octans_ui;
    UiState &st = GetState();
    if (!st.initialized) return;

    if (GetCurrentThreadId() == st.ui_thread_id) {
        PanelHide();
    } else if (st.host_hwnd) {
        PostMessageW(st.host_hwnd, WM_APP_HIDE_PANEL, 0, 0);
    }
}

extern "C" void octans_ui_on_theme_changed(int is_dark_mode) {
    using namespace octans_ui;
    UiState &st = GetState();
    if (!st.initialized) return;

    if (GetCurrentThreadId() == st.ui_thread_id) {
        st.is_dark = (is_dark_mode != 0);
        PanelOnThemeChanged(st.is_dark);
        TraySyncAll(st.devices, st.device_count);
    } else if (st.host_hwnd) {
        PostMessageW(st.host_hwnd, WM_APP_THEME_CHANGED, is_dark_mode ? 1 : 0, 0);
    }
}
