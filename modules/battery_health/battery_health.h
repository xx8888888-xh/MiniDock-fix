#ifndef MINIDOCK_BATTERY_HEALTH_H
#define MINIDOCK_BATTERY_HEALTH_H
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct MiniDockBatteryHealth {
    DWORD design_capacity_mWh;
    DWORD full_charge_capacity_mWh;
    DWORD cycle_count;
    BOOL has_design_capacity;
    BOOL has_full_charge_capacity;
    BOOL has_cycle_count;
    BOOL has_battery;
    DWORD health_percent;
} MiniDockBatteryHealth;
/* Worker-thread API: WMI may block for seconds on faulty ACPI/firmware. */
BOOL MiniDockQueryBatteryHealth(MiniDockBatteryHealth *out);
#ifdef __cplusplus
}
#endif
#endif
