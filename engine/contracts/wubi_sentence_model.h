#pragma once
namespace WubiSentence
{
constexpr unsigned Limit = 32, Capacity = 64, Lifetime = 7 * 24;
struct Sentence { char16_t text[Limit + 1]{}; };
struct Event { Sentence from, to; unsigned hour{}, analyzed{}; unsigned long long group{}; };
struct Batch { unsigned first{}, last{}, modelPass{}; Event events[Capacity]{}; };
inline bool End(unsigned c) { return c == 0x3002 || c == 0xff01 || c == 0xff1f; }
inline bool Body(unsigned c) { return (c >= 0x3400 && c <= 0x4dbf) || (c >= 0x4e00 && c <= 0x9fff) || c == 0xff0c || c == 0x3001; }
template<class C> Sentence Make(const C *s, unsigned n)
{
    Sentence result{};
    if (!s || n < 3 || n > Limit || !End(s[n-1])) return result;
    for (unsigned i = 0; i < n-1; ++i) if (!Body(s[i])) return {};
    for (unsigned i = 0; i < n; ++i) result.text[i] = static_cast<char16_t>(s[i]);
    return result;
}
inline bool Equal(const Sentence &a, const Sentence &b)
{
    for (unsigned i = 0; i <= Limit; ++i) if (a.text[i] != b.text[i]) return false;
    return true;
}
inline bool Live(const Event &e, unsigned now) { return e.hour && e.hour <= now && now-e.hour < Lifetime; }
inline unsigned long long Id(const Sentence &s)
{
    unsigned long long h = 14695981039346656037ULL;
    for (char16_t c : s.text) { if (!c) break; h = (h ^ c) * 1099511628211ULL; }
    return h;
}
inline void Record(Batch &b, Sentence a, Sentence z, unsigned now)
{
    if (!a.text[0] || !z.text[0] || !now) return;
    if (!b.first || b.first > now) b.first = now;
    unsigned slot = 0;
    for (unsigned i = 0; i < Capacity; ++i)
    {
        if (!Live(b.events[i], now)) { slot = i; break; }
        if (b.events[i].hour < b.events[slot].hour) slot = i;
    }
    b.events[slot] = {a, z, now, 0};
}
inline bool Maintain(Batch &b, unsigned now, bool analyze)
{
    bool changed = false;
    const bool due = analyze && b.first && now >= b.first && now-b.first >= 24 &&
                     (!b.last || (now >= b.last && now-b.last >= 24));
    for (auto &e : b.events)
    {
        if (e.hour && !Live(e, now)) { e = {}; changed = true; }
        else if (due && e.hour && !e.analyzed) { e.analyzed = 1; b.last = now; changed = true; }
    }
    return changed;
}
inline unsigned Evidence(const Batch &b, const Event &e, unsigned now, bool groups = false)
{
    unsigned n = 0;
    for (const auto &other : b.events)
        if (other.analyzed && Live(other, now) && Equal(e.to, other.to) &&
            (Equal(e.from, other.from) || (groups && e.group && other.group == e.group))) ++n;
    return n;
}
inline Sentence Predict(const Batch &b, Sentence from, unsigned now)
{
    unsigned best = 1, recent = 0;
    unsigned long long group = 0;
    for (const auto &e : b.events)
        if (e.analyzed && Live(e, now) && Equal(e.from, from) && e.group) { group = e.group; break; }
    Sentence answer{};
    for (const auto &e : b.events)
        if (e.analyzed && Live(e, now) && (Equal(from, e.from) || (group && group == e.group)))
        {
            unsigned n = Evidence(b, e, now, true);
            if (n >= 2 && (n > best || (n == best && e.hour > recent)))
            { answer = e.to; best = n; recent = e.hour; }
        }
    return answer;
}
}
