/* Test the actual selected objects, separately from upstream's full catalog tests. */
#include "family_request.h"
#include "merge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_kind(octans_device_kind_t kind, size_t expected) {
    octans_merge_state_t m;
    octans_proto_reading_t r;
    octans_device_view_t result;
    octans_merge_init(&m);
    octans_reading_init(&r);
    strcpy(r.stable_id, "profile-test");
    r.kind = kind;
    r.valid = 1;
    r.conn = OCTANS_CONN_BLUETOOTH;
    r.power_state = OCTANS_PWR_DISCHARGING;
    r.battery_percent = 73;
    octans_merge_apply(&m, &r, 1, 1000);
    assert(octans_merge_export(&m, &result, 1) == expected);
    if (expected) assert(result.battery_percent == 73 && result.kind == kind);
}

int main(void) {
    size_t pads = 0;
    int dualsense = 0;
    for (size_t i = 0; i < g_protocols_count; i++) {
        const proto_entry_t *p = &g_protocols[i];
        if (p->kind == OCTANS_DEV_GAMEPAD) ++pads;
        if (p->variant == VAR_INDEP_DUALSENSE) dualsense = 1;
    }
    assert(pads >= 38 && dualsense);
    if (dualsense) {
        octans_proto_reading_t r;
        uint8_t report[64] = {1};
        report[53] = 0x17;
        octans_reading_init(&r);
        assert(octans_proto_parse_indep(report, sizeof(report), VAR_INDEP_DUALSENSE, &r));
        assert(r.battery_percent == 75 && r.power_state == OCTANS_PWR_CHARGING);
    }
    check_kind(OCTANS_DEV_STYLUS, 0);
    check_kind(OCTANS_DEV_SPEAKER, 0);
    check_kind(OCTANS_DEV_HEADSET, 1);
    check_kind(OCTANS_DEV_EARBUDS, 1);
    check_kind(OCTANS_DEV_GAMEPAD, 1);
    check_kind(OCTANS_DEV_MOUSE, 1);
    check_kind(OCTANS_DEV_KEYBOARD, 1);
    printf("Personal build: %zu automatic rules, %zu controller rules, kind filters OK\n",
           g_protocols_count, pads);
    return 0;
}
