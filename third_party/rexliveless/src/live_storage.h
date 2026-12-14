#pragma once
// Xbox LIVE storage (XStorage*), backed by RexLiveless (live_storage.cpp). The
// upload, download and enumerate calls are public (guide.h).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace rexglue_guide::storage {

// XStorageBuildServerPath and XStorageBuildServerPathByXuid (XLiveBase
// 0x58035, in-process; arg1 points at their arguments). Returns an HRESULT.
uint32_t BuildServerPath(uint32_t args_ptr);

// Host-only title file read. The payload is valid during finish, which runs
// under the cancellation lock and must not re-enter these functions.
bool StartTitleDownload(uint32_t user, const std::string& path, uint32_t key,
                        std::function<void(uint32_t error, const uint8_t* bytes, size_t size)> finish);
// Retire a pending or completed key. No callback can still be using it on return.
bool CancelTitleDownload(uint32_t key);

}  // namespace rexglue_guide::storage
