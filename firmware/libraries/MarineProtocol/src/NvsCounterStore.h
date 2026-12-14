#pragma once
#include <nvs.h>
#include "SequenceAllocator.h"

namespace marineCounter {

// Shared high-water storage. Platform initializes NVS; provisioning is separate.
// One serialized owner per key; never create/reset state during startup.
class NvsCounterStore : public Store {
protected:
  NvsCounterStore(const char* key, uint64_t maximum)
      : key_(key), maximum_(maximum) {}
public:
  bool load(uint64_t& exclusiveHigh) override {
    nvs_handle_t handle;
    if (nvs_open("marine-sec", NVS_READONLY, &handle) != ESP_OK)
      return false;
    uint64_t value = 0;
    const esp_err_t rc = nvs_get_u64(handle, key_, &value);
    nvs_close(handle);
    if (rc != ESP_OK || value == 0 || value > maximum_) return false;
    exclusiveHigh = value;
    return true;
  }

  bool reserve(uint64_t expected, uint64_t exclusiveHigh) override {
    if (expected == 0 || exclusiveHigh <= expected || exclusiveHigh > maximum_) return false;
    // First confirm that provisioning exists, without creating a namespace.
    uint64_t old = 0;
    if (!load(old) || old != expected) return false;

    nvs_handle_t handle;
    if (nvs_open("marine-sec", NVS_READWRITE, &handle) != ESP_OK)
      return false;
    uint64_t current = 0;
    bool ok = nvs_get_u64(handle, key_, &current) == ESP_OK &&
              current == expected;
    if (ok) ok = nvs_set_u64(handle, key_, exclusiveHigh) == ESP_OK;
    if (ok) ok = nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    if (!ok) return false;

    // Reopen to verify the committed high-water mark. The allocator also
    // checks this before issuing any sequence number.
    uint64_t verified = 0;
    return load(verified) && verified == exclusiveHigh;
  }
private:
  const char* const key_;
  const uint64_t maximum_;
};

}
