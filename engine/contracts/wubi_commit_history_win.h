#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <algorithm>
#include <string>
#include <vector>
#include "wubi_quick_recent.h"
#include "wubi_app_policy.h"
#pragma comment(lib, "crypt32.lib")

namespace WubiHistory
{
#ifdef MSIME_TEST_HISTORY
#define MSIME_HISTORY_KEY L"Software\\MetasequoiaIME.Tests\\CommitHistoryCI"
#else
#define MSIME_HISTORY_KEY L"Software\\MetasequoiaIME\\CommitHistoryV1"
#endif
inline constexpr wchar_t Control[] = MSIME_HISTORY_KEY;
inline constexpr wchar_t Data[] = MSIME_HISTORY_KEY L"\\Days";
#undef MSIME_HISTORY_KEY
constexpr ULONGLONG Day = 864000000000ULL;
inline ULONGLONG Now()
{
    FILETIME ft{};
    GetSystemTimePreciseAsFileTime(&ft);
    return (ULONGLONG(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}
inline DWORD Number(const wchar_t *key, DWORD fallback)
{
    DWORD value{}, n = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, Control, key, RRF_RT_REG_DWORD, nullptr, &value, &n) == ERROR_SUCCESS ? value : fallback;
}
inline bool SetNumber(const wchar_t *key, DWORD value)
{
    return RegSetKeyValueW(HKEY_CURRENT_USER, Control, key, REG_DWORD, &value, sizeof(value)) == ERROR_SUCCESS;
}
inline bool Exclusions(std::string &out)
{
    char buf[1026]{};
    DWORD n = sizeof(buf);
    auto rc = RegGetValueW(HKEY_CURRENT_USER, Control, L"Excluded",
                           RRF_RT_REG_BINARY, nullptr, buf, &n);
    if (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND) { out.clear(); return true; }
    if (rc != ERROR_SUCCESS || n > sizeof(buf)) return false;
    if(!n || buf[n-1] || strlen(buf)!=n-1) return false;
    out.assign(buf,n-1);
    return WubiAppPolicy::Check(out, {}, true);
}
inline bool Allowed(const std::string &app)
{
    std::string list;
    return !app.empty() && Number(L"Enabled",0) == 1 && Exclusions(list) && !WubiAppPolicy::Check(list,app);
}
struct Guard
{
    HANDLE handle = CreateMutexW(nullptr,FALSE,L"Local\\MetasequoiaIME.CommitHistoryV1");
    bool owned{};
    Guard() { if(handle) { auto rc = WaitForSingleObject(handle,1500); owned = rc == WAIT_OBJECT_0 || rc == WAIT_ABANDONED; } }
    ~Guard() { if(owned) ReleaseMutex(handle); if(handle) CloseHandle(handle); }
};
inline bool Change(const wchar_t *key, DWORD value)
{
    Guard g;
    return g.owned && SetNumber(L"Generation", Number(L"Generation",0)+1) && SetNumber(key,value);
}
inline bool SetExclusions(const std::string &s)
{
    if (!WubiAppPolicy::Check(s,{},true)) return false;
    Guard g;
    return g.owned && SetNumber(L"Generation", Number(L"Generation",0)+1) &&
        RegSetKeyValueW(HKEY_CURRENT_USER,Control,L"Excluded",
            REG_BINARY,s.c_str(),static_cast<DWORD>(s.size()+1)) == ERROR_SUCCESS;
}
inline bool Clear()
{
    Guard g;
    if (!g.owned || !SetNumber(L"Generation", Number(L"Generation",0)+1)) return false;
    const auto rc = RegDeleteTreeW(HKEY_CURRENT_USER,Data);
    return rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND;
}
inline unsigned Days() { auto n = Number(L"Retention",7); return n == 1 || n == 30 ? n : 7; }
struct Key { HKEY h{}; ~Key(){if(h)RegCloseKey(h);} };
inline std::vector<unsigned> Buckets(bool prune)
{
    Key key;
    std::vector<unsigned> result;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,Data,0,KEY_ENUMERATE_SUB_KEYS,&key.h) != ERROR_SUCCESS) return result;
    unsigned today = static_cast<unsigned>(Now()/Day), days = Days();
    std::vector<std::wstring> expired;
    for(DWORD i=0;;++i)
    {
        wchar_t name[64]{}; DWORD n = 64;
        if(RegEnumKeyExW(key.h,i,name,&n,nullptr,nullptr,nullptr,nullptr) != ERROR_SUCCESS) break;
        wchar_t *end{};
        auto d = wcstoul(name,&end,10);
        if(*end || !d) continue;
        if(d <= today && today-d < days) result.push_back(d);
        else if(prune) expired.emplace_back(std::wstring(Data)+L"\\"+name);
    }
    for(auto &path:expired) RegDeleteTreeW(HKEY_CURRENT_USER,path.c_str());
    std::sort(result.rbegin(),result.rend());
    return result;
}
// A separate encrypted value for each actual commit. Never store key strokes,
// the host's selection, or a document snapshot. Daily slots bound disk use.
struct Event
{
    ULONGLONG stamp{}, session{};
    DWORD pid{}, generation{};
    std::string app;
    std::wstring word;
};
struct Header { ULONGLONG stamp, session; DWORD pid, units; };
template<class F> inline void AppendRuns(std::wstring &suffix,const std::wstring &word,F found)
{
    bool han=false;
    for(size_t i=0;i<word.size();)
    {
        auto end=(std::min)(word.size(),WubiQuickWord::Next(word,i));
        auto len=static_cast<unsigned>(end-i);
        if(WubiQuickWord::Valid(word.data()+i,len,1))
        { WubiQuickWord::Append(suffix,word.substr(i,len)); han=true; }
        else
        { if(han) found(suffix); suffix.clear(); han=false; }
        i=end;
    }
    if(han) found(suffix);
}
inline void Write(const Event &e)
{
    if(e.word.empty() || e.word.size()>8192) return;
    Guard g;
    if(!g.owned || Number(L"Generation",0)!=e.generation || !Allowed(e.app)) return;
    const auto today=Now()/Day;
    if(e.stamp/Day>today || today-e.stamp/Day>=Days()) return;
    Buckets(true);
    const auto path=std::wstring(Data)+L"\\"+std::to_wstring(e.stamp/Day);
    DWORD next{}, n=sizeof(next);
    RegGetValueW(HKEY_CURRENT_USER,path.c_str(),L"Next",RRF_RT_REG_DWORD,nullptr,&next,&n);
    Header h{e.stamp,e.session,e.pid,static_cast<DWORD>(e.word.size())};
    std::vector<BYTE> bytes(sizeof(h)+e.word.size()*sizeof(wchar_t));
    memcpy(bytes.data(),&h,sizeof(h)); memcpy(bytes.data()+sizeof(h),e.word.data(),bytes.size()-sizeof(h));
    DATA_BLOB plain{static_cast<DWORD>(bytes.size()),bytes.data()}, cipher{};
    if(!CryptProtectData(&plain,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&cipher)) return;
    auto slot=std::to_wstring(next%8192);
    if(RegSetKeyValueW(HKEY_CURRENT_USER,path.c_str(),slot.c_str(),REG_BINARY,cipher.pbData,cipher.cbData)==ERROR_SUCCESS)
    { ++next; RegSetKeyValueW(HKEY_CURRENT_USER,path.c_str(),L"Next",REG_DWORD,&next,sizeof(next)); }
    LocalFree(cipher.pbData);
}
inline std::vector<std::wstring> Choices()
{
    std::vector<Event> events;
    std::vector<std::wstring> choices;
    Guard g;
    if(!g.owned || Number(L"Enabled",0)!=1) return choices;
    for(auto d:Buckets(true))
    {
        auto path=std::wstring(Data)+L"\\"+std::to_wstring(d);
        DWORD next{}, n=sizeof(next);
        if(RegGetValueW(HKEY_CURRENT_USER,path.c_str(),L"Next",RRF_RT_REG_DWORD,nullptr,&next,&n)!=ERROR_SUCCESS) continue;
        for(DWORD k=0;k<next && k<8192 && events.size()<160;++k)
        {
            auto slot=std::to_wstring((next-1-k)%8192);
            BYTE buf[18000]; n=sizeof(buf);
            if(RegGetValueW(HKEY_CURRENT_USER,path.c_str(),slot.c_str(),RRF_RT_REG_BINARY,nullptr,buf,&n)!=ERROR_SUCCESS) continue;
            DATA_BLOB cipher{n,buf}, plain{};
            if(!CryptUnprotectData(&cipher,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&plain)) continue;
            Header h{};
            if(plain.cbData>=sizeof(h)) memcpy(&h,plain.pbData,sizeof(h));
            if(h.units && h.units<=8192 && h.stamp/Day==d && plain.cbData==sizeof(h)+sizeof(wchar_t)*h.units)
                events.push_back({h.stamp,h.session,h.pid,0,{},std::wstring(reinterpret_cast<wchar_t*>(plain.pbData+sizeof(h)),h.units)});
            SecureZeroMemory(plain.pbData,plain.cbData); LocalFree(plain.pbData);
        }
        if(events.size()>=160) break;
    }
    std::stable_sort(events.begin(),events.end(),[](const auto &a,const auto &b){return a.stamp<b.stamp;});
    std::wstring suffix;
    DWORD pid{}; ULONGLONG session{};
    for(auto &e:events)
    {
        if(pid!=e.pid || session!=e.session) suffix.clear();
        pid=e.pid; session=e.session;
        AppendRuns(suffix,e.word,[&](const std::wstring &s){
            if(WubiQuickWord::Valid(s.data(),static_cast<unsigned>(s.size()))) choices.push_back(s);
        });
    }
    std::reverse(choices.begin(),choices.end());
    return choices;
}
}
