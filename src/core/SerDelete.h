#pragma once
// ============================================================
// SerDelete.h -- phase 203.5: the Windows half of deleting a SER
// ============================================================
//
// Where a delete would go, and the delete itself. The decision is
// core/SerDeleteGuard.h (DeleteCleared); this file only touches the disk.
//
// The Recycle Bin: only a fixed drive whose bin SHQueryRecycleBinW answers
// for counts as having one. A removable drive (a USB stick), a network
// share, a CD and anything Windows will not name count as none, because
// there SHFileOperationW with FOF_ALLOWUNDO deletes for good without a
// word. FOF_WANTNUKEWARNING is set as well: a file too large for the bin
// makes Windows ask before it destroys it, rather than doing it silently.
// No other prompt is shown by Windows (FOF_NOCONFIRMATION): the owner
// already confirmed on the delete screen.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <string>

#include "SerDeleteGuard.h"

namespace raduk::core::telemetry {

inline std::wstring WidenAcp(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

inline Bin RecycleBinFor(const std::string& path) {
    if (path.size() < 3 || path[1] != ':' || (path[2] != '\\' && path[2] != '/')) return Bin::Off;  // UNC or relative
    const wchar_t root[4] = { (wchar_t)path[0], L':', L'\\', 0 };
    const UINT type = GetDriveTypeW(root);
    if (type != DRIVE_FIXED) return type == DRIVE_UNKNOWN || type == DRIVE_NO_ROOT_DIR ? Bin::Unknown : Bin::Off;
    SHQUERYRBINFO info{};
    info.cbSize = sizeof(info);
    return SHQueryRecycleBinW(root, &info) == S_OK ? Bin::On : Bin::Unknown;
}

// toBin: to the Recycle Bin; false: for good (only after the owner's word).
inline bool RemoveSerFile(const std::string& path, bool toBin, std::string& why) {
    std::wstring from = WidenAcp(path);
    if (from.empty()) { why = "the file name could not be read"; return false; }
    from.push_back(L'\0');                       // SHFileOperationW wants a double NUL
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | (toBin ? (FOF_ALLOWUNDO | FOF_WANTNUKEWARNING) : 0);
    const int rc = SHFileOperationW(&op);
    if (rc != 0 || op.fAnyOperationsAborted) {
        why = op.fAnyOperationsAborted ? "the delete was cancelled" : "Windows could not delete it (code " + std::to_string(rc) + ")";
        return false;
    }
    return true;
}

} // namespace raduk::core::telemetry
