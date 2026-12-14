#pragma once
#include <nvs.h>
#include "SequenceAllocator.h"

namespace marineCounter {

// Node-wide outgoing counter. NVS must already be initialized by the platform.
// Provisioning is separate; never create/reset seq_hi during ordinary startup.
// Single owner, serialized access, and no concurrent writers are required.
class NvsSequenceStore final : public Store {
public:
  bool load(uint64_t& exclusiveHigh) override {
    nvs_handle_t handle;
    if (nvs_open("marine-sec", NVS_READONLY, &handle) != ESP_OK)
      return false;
    uint64_t value = 0;
    const esp_err_t rc = nvs_get_u64(handle, "seq_hi", &value);
    nvs_close(handle);
    if (rc != ESP_OK || value == 0) return false;
    exclusiveHigh = value;
    return true;
  }

  bool reserve(uint64_t expected, uint64_t exclusiveHigh) override {
    if (expected == 0 || exclusiveHigh <= expected) return false;
    // First confirm that provisioning exists, without creating a namespace.
    uint64_t old = 0;
    if (!load(old) || old != expected) return false;

    nvs_handle_t handle;
    if (nvs_open("marine-sec", NVS_READWRITE, &handle) != ESP_OK)
      return false;
    uint64_t current = 0;
    bool ok = nvs_get_u64(handle, "seq_hi", &current) == ESP_OK &&
              current == expected;
    if (ok) ok = nvs_set_u64(handle, "seq_hi", exclusiveHigh) == ESP_OK;
    if (ok) ok = nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    if (!ok) return false;

    // Reopen to verify the committed high-water mark. The allocator also
    // checks this before issuing any sequence number.
    uint64_t verified = 0;
    return load(verified) && verified == exclusiveHigh;
  }
};

}
