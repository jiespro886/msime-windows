#pragma once
#include <cstdint>

namespace WubiHintSpace
{
enum class Action { Pass, IgnoreRepeat, Accept };
constexpr Action Decide(bool plain, bool idle, bool visible, bool repeat, bool held)
{
    if (!plain || !idle) return Action::Pass;
    if (repeat) return (visible || held) ? Action::IgnoreRepeat : Action::Pass;
    return visible ? Action::Accept : Action::Pass;
}
// A host can query the same event repeatedly, or skip the test callback.
// A suggestion that appeared between the test and delivery does not own the space.
struct Probe
{
    bool pending{};
    unsigned time{};
    std::uintptr_t token{};
    Action action{Action::Pass};
    Action Check(bool apply, unsigned now, std::uintptr_t generation, Action current)
    {
        if (apply)
        {
            const bool matched=pending && time==now;
            pending=false;
            if (matched && (action!=current || (current==Action::Accept && token!=generation))) return Action::Pass;
            return current;
        }
        if (pending && time==now)
            return (action==current && (current!=Action::Accept || token==generation)) ? current : Action::Pass;
        pending=true; time=now; token=generation; action=current;
        return current;
    }
};
}
