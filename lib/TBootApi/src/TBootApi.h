#pragma once
// TBootApi - include this in a firmware that should cooperate with T-Boot.
//
//  * tbootReturnToLauncher(): jump back to the T-Boot launcher (e.g. on a hotkey)
//  * tbootActiveSlot():       slot index this firmware was started from (-1 = unknown)
//  * tbootDataDir():          private folder on the shared "storage" LittleFS ("/slotN")
//  * tbootNvsNamespace():     private NVS namespace ("nvs_slotN")
//
// The shared LittleFS partition has the label "storage". Mount it e.g. with
//    LittleFS.begin(false, "/fs", 10, "storage");
// and keep all files below tbootDataDir() (or "/shared" for shared data).

#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <nvs.h>
#include <stdio.h>

static inline void tbootReturnToLauncher() {
    const esp_partition_t* factory =
        esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!factory) return;
    // Selecting the factory partition erases otadata -> bootloader starts T-Boot.
    if (esp_ota_set_boot_partition(factory) == ESP_OK) esp_restart();
}

static inline int tbootActiveSlot() {
    nvs_handle_t h;
    int8_t slot = -1;
    if (nvs_open("tboot", NVS_READONLY, &h) == ESP_OK) {
        nvs_get_i8(h, "active", &slot);
        nvs_close(h);
    }
    if (slot >= 0) return slot;
    // Fallback: derive the slot from the running partition.
    const esp_partition_t* run = esp_ota_get_running_partition();
    if (run && run->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_0 && run->subtype <= ESP_PARTITION_SUBTYPE_APP_OTA_15)
        return run->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_0;
    return -1;
}

static inline const char* tbootDataDir() {
    static char buf[12];
    int s = tbootActiveSlot();
    snprintf(buf, sizeof(buf), s >= 0 ? "/slot%d" : "/shared", s);
    return buf;
}

static inline const char* tbootNvsNamespace() {
    static char buf[16];
    int s = tbootActiveSlot();
    snprintf(buf, sizeof(buf), "nvs_slot%d", s < 0 ? 9 : s);
    return buf;
}
