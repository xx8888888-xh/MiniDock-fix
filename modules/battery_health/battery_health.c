/* MiniDock battery-health provider: Windows WMI namespace ROOT\\WMI.
 * Values map to battery-report fields: Designed Capacity, Full Charge Capacity,
 * and Cycle Count. Firmware may omit any field; missing data stays unavailable.
 * MUST be called on a background worker thread, never from a window procedure.
 */
#define COBJMACROS
#include <windows.h>
#include <wbemidl.h>
#include <oleauto.h>
#include <stdint.h>
#include <wchar.h>
#include "battery_health.h"

static BOOL ReadU32(IWbemClassObject *obj, const WCHAR *name, DWORD *out) {
    VARIANT v; VariantInit(&v);
    HRESULT hr = IWbemClassObject_Get(obj, (WCHAR *)name, 0, &v, NULL, NULL);
    BOOL ok = SUCCEEDED(hr);
    if (ok) {
        if (v.vt == VT_I4) *out = (DWORD)v.lVal;
        else if (v.vt == VT_UI4) *out = v.ulVal;
        else if (v.vt == VT_I2) *out = (DWORD)(USHORT)v.iVal;
        else if (v.vt == VT_UI2) *out = v.uiVal;
        else ok = FALSE;
    }
    VariantClear(&v); return ok;
}
static BOOL QueryOne(IWbemServices *svc, const WCHAR *cls, const WCHAR *field,
                     DWORD *total, BOOL *present) {
    WCHAR query[192]; wsprintfW(query, L"SELECT %s FROM %s", field, cls);
    BSTR lang = SysAllocString(L"WQL"), q = SysAllocString(query);
    IEnumWbemClassObject *en = NULL;
    HRESULT hr = IWbemServices_ExecQuery(svc, lang, q,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, NULL, &en);
    SysFreeString(lang); SysFreeString(q);
    if (FAILED(hr) || !en) return FALSE;
    BOOL any = FALSE;
    for (;;) {
        IWbemClassObject *obj = NULL; ULONG got = 0;
        hr = IEnumWbemClassObject_Next(en, 2500, 1, &obj, &got);
        if (FAILED(hr) || !got) break;
        DWORD v = 0;
        if (ReadU32(obj, field, &v)) {
            /* Capacities are additive across batteries; cycle count is not. */
            if (!wcscmp(field, L"CycleCount")) { if (!any || v > *total) *total = v; }
            else if (0xFFFFFFFFu - *total < v) *total = 0xFFFFFFFFu;
            else *total += v;
            any = TRUE;
        }
        IWbemClassObject_Release(obj);
    }
    IEnumWbemClassObject_Release(en);
    if (any) *present = TRUE;
    return any;
}
BOOL MiniDockQueryBatteryHealth(MiniDockBatteryHealth *out) {
    if (!out) return FALSE;
    ZeroMemory(out, sizeof(*out));
    HRESULT ci = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    BOOL uninit = SUCCEEDED(ci);
    if (FAILED(ci) && ci != RPC_E_CHANGED_MODE) return FALSE;
    HRESULT cs = CoInitializeSecurity(NULL, -1, NULL, NULL,
        RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE, NULL);
    if (FAILED(cs) && cs != RPC_E_TOO_LATE) { if (uninit) CoUninitialize(); return FALSE; }
    IWbemLocator *loc = NULL; IWbemServices *svc = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_WbemLocator, NULL, CLSCTX_INPROC_SERVER,
                                  &IID_IWbemLocator, (void **)&loc);
    BSTR ns = SysAllocString(L"ROOT\\WMI");
    if (SUCCEEDED(hr)) hr = IWbemLocator_ConnectServer(loc, ns, NULL, NULL, NULL, 0, NULL, NULL, &svc);
    SysFreeString(ns);
    if (SUCCEEDED(hr) && svc)
        hr = CoSetProxyBlanket((IUnknown *)svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE,
            NULL, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE);
    if (SUCCEEDED(hr) && svc) {
        out->has_battery = TRUE;
        QueryOne(svc, L"BatteryStaticData", L"DesignedCapacity",
                 &out->design_capacity_mWh, &out->has_design_capacity);
        QueryOne(svc, L"BatteryFullChargedCapacity", L"FullChargedCapacity",
                 &out->full_charge_capacity_mWh, &out->has_full_charge_capacity);
        QueryOne(svc, L"BatteryCycleCount", L"CycleCount",
                 &out->cycle_count, &out->has_cycle_count);
        if (out->has_design_capacity && out->has_full_charge_capacity && out->design_capacity_mWh) {
            ULONGLONG p = (ULONGLONG)out->full_charge_capacity_mWh * 100ULL / out->design_capacity_mWh;
            out->health_percent = (DWORD)(p > 100ULL ? 100ULL : p);
        }
    }
    if (svc) IWbemServices_Release(svc);
    if (loc) IWbemLocator_Release(loc);
    if (uninit) CoUninitialize();
    return out->has_battery && (out->has_design_capacity || out->has_full_charge_capacity || out->has_cycle_count);
}
