#pragma once
#include <windows.h>
#include "wubi_habit_model.h"

namespace WubiHabit
{
class StoreLock
{
  public:
    StoreLock()
    {
        if (handle)
        {
            DWORD result = WaitForSingleObject(handle, 0);
            owned = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        }
    }
    ~StoreLock()
    {
        if (owned) ReleaseMutex(handle);
        if (handle) CloseHandle(handle);
    }
    bool owned = false;
  private:
    HANDLE handle = CreateMutexW(nullptr, FALSE, L"Local\\MetasequoiaIME.LocalWubiPairsV1");
};
inline LONG Clear()
{
    StoreLock lock;
    return lock.owned ? RegDeleteTreeW(HKEY_CURRENT_USER, RegistryKey) : ERROR_BUSY;
}
inline Word Observe(const wchar_t *app, Word previous, Word current, const Recent &recent, Word confirmedTo = {})
{
    if (!app || !*app || !current.letters[0]) return {};
    StoreLock lock;
    if (!lock.owned) return {};
    Pair rows[Capacity]{};
    DWORD bytes = sizeof(rows);
    auto rc = RegGetValueW(HKEY_CURRENT_USER, RegistryKey, app, RRF_RT_REG_BINARY,
                           nullptr, rows, &bytes);
    if (rc != ERROR_FILE_NOT_FOUND && rc != ERROR_PATH_NOT_FOUND &&
        (rc != ERROR_SUCCESS || bytes != sizeof(rows))) return {};
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER ticks{};
    ticks.LowPart = ft.dwLowDateTime;
    ticks.HighPart = ft.dwHighDateTime;
    auto now = static_cast<unsigned>(ticks.QuadPart / 36000000000ULL);
    if (previous.letters[0] && confirmedTo.letters[0])
    {
        Learn(rows, Capacity, previous, confirmedTo, now);
        RegSetKeyValueW(HKEY_CURRENT_USER, RegistryKey, app, REG_BINARY, rows, sizeof(rows));
    }
    return Predict(rows, Capacity, current, now, recent);
}
}
