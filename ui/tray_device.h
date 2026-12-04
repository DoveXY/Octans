#ifndef OCTANS_TRAY_DEVICE_H
#define OCTANS_TRAY_DEVICE_H

#include "octans_ui_api.h"

/* Use the panel's visible devices, including cached sleeping readings.
 * Equal percentages keep panel order. Returning count selects the app logo. */
static inline size_t lowest_battery_index(const octans_device_view_t *devices, size_t count) {
    size_t best = count;
    for (size_t i = 0; i < count; ++i) {
        int pct = devices[i].battery_percent;
        if (devices[i].power_state == OCTANS_PWR_OFFLINE || pct < 0 || pct > 100) continue;
        if (best == count || pct < devices[best].battery_percent) best = i;
    }
    return best;
}

#endif
