#pragma once

namespace WubiHabit
{
inline constexpr wchar_t RegistryKey[] = L"Software\\MetasequoiaIME\\LocalWubiPairsV1";
constexpr unsigned MaxLetters = 8, Capacity = 384;

// Fixed-width, versioned on-disk format. No raw keystrokes, sentences or event log.
struct Word
{
    char16_t letters[MaxLetters]{};
    bool operator==(const Word &other) const
    {
        for (unsigned i = 0; i < MaxLetters; ++i)
            if (letters[i] != other.letters[i])
                return false;
        return true;
    }
};
template <class Char> Word Token(const Char *s, unsigned n)
{
    Word w{};
    if (!s || !n || n > MaxLetters)
        return {};
    for (unsigned i = 0; i < n; ++i)
    {
        if (s[i] < 0x3400 || s[i] > 0x9fff || (s[i] > 0x4dbf && s[i] < 0x4e00))
            return {};
        w.letters[i] = static_cast<char16_t>(s[i]);
    }
    return w;
}
struct Pair
{
    Word from, to;
    unsigned count{}, hour{};
};
static_assert(sizeof(Pair) == 40);
inline bool CanLink(bool sameContext, bool sameControl, bool adjacent, bool verifiedPrevious,
                    unsigned long long elapsedMs)
{
    return sameContext && sameControl && adjacent && verifiedPrevious && elapsedMs < 120000;
}
inline unsigned Score(const Pair &p, unsigned now)
{
    if (!p.count || now < p.hour || now - p.hour > 24 * 90)
        return 0;
    unsigned weeks = (now - p.hour) / (24 * 7);
    return (p.count > 100 ? 100 : p.count) * 1024 / (weeks + 1);
}
inline void Learn(Pair *rows, unsigned n, Word from, Word to, unsigned now)
{
    if (!from.letters[0] || !to.letters[0] || !n)
        return;
    unsigned weakest = 0;
    for (unsigned i = 0; i < n; ++i)
    {
        auto &p = rows[i];
        if (p.count && p.from == from && p.to == to)
        {
            unsigned count = Score(p, now) / 1024;
            p = {from, to, count < 100 ? count + 1 : 100, now};
            return;
        }
        if (Score(p, now) < Score(rows[weakest], now))
            weakest = i;
    }
    rows[weakest] = {from, to, 1, now};
}
struct Recent
{
    Word words[6]{};
    void Push(Word w)
    {
        for (unsigned i = 5; i; --i) words[i] = words[i - 1];
        words[0] = w;
    }
};
inline Word Predict(const Pair *rows, unsigned n, Word from, unsigned now, const Recent &recent = {})
{
    const Pair *best = nullptr;
    unsigned high = 0;
    for (unsigned i = 0; i < n; ++i)
    {
        const Pair &p = rows[i];
        unsigned score = Score(p, now);
        if (!(p.from == from) || p.count < 2 || !score)
            continue;
        for (unsigned j = 0; j < 6; ++j)
            if (p.to == recent.words[j])
            {
                score += score / (2 + j);
                break;
            }
        if (score > high || (score == high && best && p.hour > best->hour))
        {
            best = &p;
            high = score;
        }
    }
    return best ? best->to : Word{};
}
} // namespace WubiHabit
