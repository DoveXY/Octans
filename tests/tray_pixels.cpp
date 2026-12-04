// From the project root with MinGW (create build/ first):
// g++ -std=c++17 -DUNICODE -D_UNICODE -DNOMINMAX -Iinclude -Iui tests/tray_pixels.cpp ui/ui_brand.cpp ui/ui_glyphs.cpp ui/ui_theme.cpp -ld2d1 -ldwrite -ldwmapi -lshell32 -luser32 -lgdi32 -lole32 -ladvapi32 -lwinmm -luuid -o build/tray_pixels.exe
// Run build/tray_pixels.exe. An optional output path receives all BGRA frames in order.
// Define TRAY_BASELINE when comparing against the pre-cache implementation.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <windows.h>
#include <shellapi.h>
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>

// Exercise the real tray selection, rendering and cache without touching Explorer.
static unsigned adds, changes;
static BOOL WINAPI capture(DWORD op, PNOTIFYICONDATAW n) {
    if (op == NIM_ADD) ++adds;
    if (op == NIM_MODIFY) ++changes;
    if (n->uFlags & NIF_ICON) assert(n->hIcon);
    return TRUE;
}
#define Shell_NotifyIconW capture
#include "ui_tray.cpp"
#undef Shell_NotifyIconW
using namespace octans_ui;

namespace octans_ui {
UiState &GetState() {
    static UiState state;
    return state;
}
}

static FILE *output;
static unsigned images;
static void save(int size) {
    ICONINFO info = {};
    assert(GetIconInfo(g_tray.slot.hicon, &info));
    unsigned char data[64*64*4] = {};
    const int bytes = size*size*4;
    assert(GetBitmapBits(info.hbmColor, sizeof(data), data) == bytes);
    bool visible = false;
    for (int i=3; i<bytes; i+=4) visible |= data[i]!=0;
    assert(visible);
    if (output) assert(fwrite(data, 1, bytes, output) == static_cast<size_t>(bytes));
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    ++images;
}
#ifndef TRAY_BASELINE
static void check_sparse_and_dpi() {
    octans_device_view_t d = {};
    d.kind = OCTANS_DEV_MOUSE;
    d.power_state = OCTANS_PWR_DISCHARGING;
    ClearSaved();
    unsigned requested = 0;
    for (int pct : {100, 70, 50, 20, 10}) {
        d.battery_percent = pct;
        d.is_low_battery = pct <= 10;
        UpsertTraySlot(&d, L"coarse", 16, false);
        assert(g_tray.target && g_tray.slot.key.pct == pct);
        TrayReleaseRenderCache();
        unsigned cached = 0;
        for (const auto &entry : g_tray.saved) if (entry.pixels) ++cached;
        ++requested;
        assert(cached == requested);
    }
    // Only previously displayed levels can be reused without a renderer.
    for (int pct : {50, 10}) {
        d.battery_percent = pct;
        d.is_low_battery = pct <= 10;
        UpsertTraySlot(&d, L"repeat", 16, false);
        assert(!g_tray.target && g_tray.slot.key.pct == pct);
    }
    // A changed warning flag at the same level needs a different icon.
    d.is_low_battery = 0;
    UpsertTraySlot(&d, L"override", 16, false);
    assert(g_tray.target && !g_tray.slot.key.low);
    d.battery_percent = 87;
    UpsertTraySlot(&d, L"scaled", 64, false);
    TrayReleaseRenderCache();
    size_t bytes = 0;
    for (const auto &entry : g_tray.saved) {
        if (!entry.pixels) continue;
        assert(entry.key.px == 64);
        bytes += 4 * entry.key.px * entry.key.px;
    }
    assert(bytes && bytes <= 256 * 1024);
}

static void check_idle_release() {
    octans_device_view_t d = {};
    d.kind = OCTANS_DEV_HEADSET;
    d.power_state = OCTANS_PWR_CHARGING;
    d.battery_percent = 51;
    UpsertTraySlot(&d, L"51%", 20, false);
    assert(g_tray.target && g_tray.dc);
    const auto end = GetTickCount64() + 4000;
    while (g_tray.target && GetTickCount64() < end) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        Sleep(10);
    }
    assert(!g_tray.target && !g_tray.d2d_factory && !g_tray.dc && !g_tray.bitmap);
    assert(g_tray.slot.key.pct == 51 && !wcscmp(g_tray.slot.last_tip, L"51%"));
    IconKey unseen = g_tray.slot.key;
    unseen.pct = 52;
    assert(!FindIcon(unseen));
    d.battery_percent = 52;
    UpsertTraySlot(&d, L"52%", 20, false);
    assert(g_tray.slot.key.pct == 52 && g_tray.target);
    TrayReleaseRenderCache();
    // A changed theme must never reuse stale pixels.
    UpsertTraySlot(&d, L"52%", 20, true);
    assert(g_tray.target && g_tray.slot.key.dark);
    // Check that Explorer restart re-adds the active device.
    GetState().device_count = 1;
    GetState().devices[0] = d;
    const unsigned previous = adds;
    TrayHandleTaskbarCreated();
    assert(adds == previous + 1 && g_tray.slot.key.pct == 52);
}
#endif

int main(int argc, char **argv) {
    assert(argc<=2);
    if (argc==2) { output=fopen(argv[1],"wb"); assert(output); }
    CoInitialize(nullptr);
    HWND host=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    assert(host);
    DWORD initial=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    g_tray.host_hwnd=host;
    octans_device_view_t d[2]={};
    wcscpy(d[0].name,L"Mouse"); d[0].kind=OCTANS_DEV_MOUSE; d[0].battery_percent=65;
    wcscpy(d[1].name,L"Keyboard"); d[1].kind=OCTANS_DEV_KEYBOARD; d[1].battery_percent=20;
    TraySyncAll(d,2); assert(!wcsncmp(g_tray.slot.last_tip,L"Keyboard: 20%",13));
    d[0].battery_percent=5; TraySyncAll(d,2); assert(!wcsncmp(g_tray.slot.last_tip,L"Mouse: 5%",9));
    d[0].power_state=OCTANS_PWR_OFFLINE; TraySyncAll(d,2);
    assert(!wcsncmp(g_tray.slot.last_tip,L"Keyboard: 20%",13));
    TraySyncAll(d,2); assert(adds==1 && changes==2);
    const int sizes[]={16,20,24,28,32,40,48,64};
    const int levels[]={0,1,10,11,35,40,41,75,99,100};
    for (int size:sizes) for (int dark=0;dark<2;++dark) {
        UpsertTraySlot(nullptr,L"logo",size,dark);save(size);
        for (int k=0;k<=8;++k) for (int power=0;power<=4;++power) {
            auto &v=d[0];v.kind=static_cast<octans_device_kind_t>(k);
            v.power_state=static_cast<octans_power_state_t>(power);
            for (int pct:levels) {
                v.battery_percent=pct;v.is_low_battery=pct<=10;
                UpsertTraySlot(&v,L"test",size,dark);save(size);
            }
        }
    }
    // Cross both palette boundaries and force idle release between groups of readings.
    for(int dir:{1,-1}) for(int i=0;i<=100;i++){
        auto &v=d[0];v.kind=OCTANS_DEV_MOUSE;
        v.power_state=dir==1?OCTANS_PWR_CHARGING:OCTANS_PWR_DISCHARGING;
        v.battery_percent=dir==1?i:100-i;v.is_low_battery=v.battery_percent<=10;
        UpsertTraySlot(&v,L"test",16,true);save(16);
        if(i%9==0)TrayReleaseRenderCache();
    }
#ifndef TRAY_BASELINE
    check_sparse_and_dpi();
    check_idle_release();
#endif
    TrayShutdown();
#ifndef TRAY_BASELINE
    assert(!g_tray.dc && !g_tray.d2d_factory && !g_tray.slot.hicon);
    for (const auto &entry : g_tray.saved) assert(!entry.pixels);
#endif
    assert(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)<=initial+1);
    DestroyWindow(host);CoUninitialize();if(output) assert(fclose(output)==0);
    printf("%u images, %u shell changes, shutdown OK\n",images,changes);
}
