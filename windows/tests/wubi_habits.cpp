#include "../../engine/contracts/wubi_habit_model.h"
#include "../../engine/contracts/wubi_sentence_model.h"
#include "../../engine/contracts/wubi_quick_word.h"
#include "../../engine/contracts/wubi_hint_space.h"

int main()
{
    using namespace WubiHabit;
    const Word from = Token(u"确认", 2), del = Token(u"删除", 2), save = Token(u"保存", 2);
    Pair rows[3]{};
    if (Token(u"1234", 4).letters[0] || Token(u"确认p", 3).letters[0]) return 1;
    Learn(rows, 3, from, del, 100);
    if (Predict(rows, 3, from, 100).letters[0]) return 2;
    Learn(rows, 3, from, del, 100);
    if (!(Predict(rows, 3, from, 100) == del)) return 3;
    Learn(rows, 3, from, save, 101);
    Learn(rows, 3, from, save, 101);
    if (!(Predict(rows, 3, from, 101) == save)) return 4;
    Recent current{};
    current.Push(del);
    if (!(Predict(rows, 3, from, 101, current) == del)) return 5;
    if (Predict(rows, 3, from, 101 + 91 * 24, current).letters[0]) return 6;
    if (Predict(rows, 3, save, 101, current).letters[0]) return 7;
    Learn(rows, 3, {}, del, 101);
    if (Predict(rows, 3, {}, 101).letters[0]) return 8;
    if (!CanLink(true, true, true, true, 100)) return 9;
    if (CanLink(false, true, true, true, 100) || CanLink(true, false, true, true, 100) ||
        CanLink(true, true, false, true, 100) || CanLink(true, true, true, false, 100) ||
        CanLink(true, true, true, true, 120000)) return 10;
    Pair otherApp[1]{};
    if (Predict(otherApp, 1, from, 101, current).letters[0]) return 11;
    static_assert(WubiQuickWord::Valid(u"无轨电车", 4));
    static_assert(!WubiQuickWord::Valid(u"甲\n乙", 3));
    static_assert(!WubiQuickWord::Valid(u"甲1乙", 3));
    static_assert(!WubiQuickWord::Valid(u"甲", 1));
    using namespace WubiSentence;
    static Batch b{};
    auto a = Make(u"查进度。", 4), z = Make(u"明天再看。", 5);
    if (Make(u"密码123。", 6).text[0] || Make(u"没有句号", 4).text[0]) return 12;
    Record(b, a, z, 100);
    Record(b, a, z, 101);
    if (Maintain(b, 123, true) || Maintain(b, 124, false) || Predict(b, a, 124).text[0]) return 13;
    if (!Maintain(b, 124, true) || !Equal(Predict(b, a, 124), z)) return 14;
    Record(b, a, z, 125);
    if (Maintain(b, 125, true) || Evidence(b, b.events[0], 125) != 2) return 15;
    if (!Maintain(b, 149, true) || Evidence(b, b.events[0], 149) != 3) return 16;
    if (Predict(b, a, 294).text[0] || !Maintain(b, 294, false)) return 17;
    auto alt = Make(u"看进度。", 4);
    Record(b, a, z, 300);
    Record(b, alt, z, 301);
    Maintain(b, 325, true);
    if (Predict(b, a, 325).text[0]) return 18;
    b.events[0].group = b.events[1].group = Id(a);
    if (!Equal(Predict(b, alt, 325), z)) return 19;
    using namespace WubiHintSpace;
    static_assert(Decide(true,true,true,false,false)==Action::Accept);
    static_assert(Decide(true,false,true,false,false)==Action::Pass);
    static_assert(Decide(false,true,true,false,false)==Action::Pass);
    static_assert(Decide(true,true,false,false,false)==Action::Pass);
    static_assert(Decide(true,true,true,true,false)==Action::IgnoreRepeat);
    static_assert(Decide(true,true,false,true,true)==Action::IgnoreRepeat);
    Probe probe;
    if(probe.Check(false,10,1,Action::Pass)!=Action::Pass ||
       probe.Check(true,10,2,Action::Accept)!=Action::Pass) return 20;
    if(probe.Check(false,11,2,Action::Accept)!=Action::Accept ||
       probe.Check(false,11,2,Action::Accept)!=Action::Accept ||
       probe.Check(true,11,3,Action::Accept)!=Action::Pass) return 21;
    if(probe.Check(true,12,3,Action::Accept)!=Action::Accept) return 22;
    // Candidate selection on the first down, a held repeat, then a separate tap.
    if(probe.Check(false,20,4,Decide(true,false,false,false,false))!=Action::Pass ||
       probe.Check(true,20,5,Decide(true,true,true,false,false))!=Action::Pass ||
       probe.Check(false,21,5,Decide(true,true,true,true,false))!=Action::IgnoreRepeat ||
       probe.Check(true,21,5,Decide(true,true,true,true,false))!=Action::IgnoreRepeat) return 23;
    probe={}; // Physical key release.
    if(probe.Check(false,22,5,Action::Accept)!=Action::Accept ||
       probe.Check(true,22,5,Action::Accept)!=Action::Accept) return 24;
    if(probe.Check(false,23,6,Action::Accept)!=Action::Accept ||
       probe.Check(true,23,6,Action::Pass)!=Action::Pass) return 25;
    // An ordinary space hold and modified spaces must still reach the host.
    static_assert(Decide(true,true,false,true,false)==Action::Pass);
    static_assert(Decide(false,true,true,true,true)==Action::Pass);
    static_assert(Decide(true,false,true,true,true)==Action::Pass);
    if(probe.Check(false,24,7,Action::IgnoreRepeat)!=Action::IgnoreRepeat ||
       probe.Check(true,24,7,Action::Pass)!=Action::Pass) return 26;
    return 0;
}
