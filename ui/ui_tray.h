#ifndef OCTANS_UI_TRAY_H
#define OCTANS_UI_TRAY_H

#include "ui_internal.h"

namespace octans_ui {

bool TrayInit(HWND host_hwnd);
void TrayShutdown();

void TraySyncAll(
    const octans_device_view_t *devices,
    size_t count
);

/* Re-add all active tray icons after Explorer restart ("TaskbarCreated"). */
void TrayHandleTaskbarCreated();

/* Fall back to the cursor when the tray icon is hidden. */
POINT TrayGetAnchorPoint();

/* Drop cached Direct2D/DirectWrite factories when resident idle in tray (recreated lazily on next icon change). */
void TrayReleaseRenderCache();

void TrayShowWarningBalloon(const wchar_t *title, const wchar_t *body);

} /* namespace octans_ui */

#endif /* OCTANS_UI_TRAY_H */
