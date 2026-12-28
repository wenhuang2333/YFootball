#pragma once
#include "SimCore/SimMatchCore.h"

namespace YSim
{
// A match stat row identifies one appearance, including two opponents
// with the same database ID. Slots may move when a keeper is dismissed.
struct FMatchTracking
{
    enum class Change { None, Successor, Dismissed, Substituted, Treatment, Returned, Keeper };
    int Target=-1, Appearance=-1;
    bool BySlot=false, Waiting=false;

    void Select(const FSimMatchWorld& W,int Index)
    {
        Target=Index>=0 && Index<22 && !W.Players[Index].bSentOff?Index:-1;
        Appearance=Target<0?-1:W.Players[Target].StatIdx;
        Waiting=false;
    }

    Change Update(const FSimMatchWorld& W)
    {
        if (Target<0) return Change::None;
        auto Motion=Change::None;
        const int Team=Target/11;
        const auto& Slot=W.Players[Target];
        if (!BySlot && Slot.StatIdx!=Appearance)
        {
            Target=-1;
            for (const auto& Q:W.Players)
                if (Q.Team==Team && Q.StatIdx==Appearance) { Target=Q.Index; break; }
            if (Target<0) { Waiting=false; Appearance=-1; return Change::Substituted; }
            Motion=Change::Keeper;
        }
        const auto& P=W.Players[Target];
        if (P.bSentOff)
        {
            Select(W,-1);
            return Change::Dismissed;
        }
        if (P.StatIdx!=Appearance)
        {
            Appearance=P.StatIdx;
            Waiting=false;
            Motion=Change::Successor;
        }
        if (Waiting!=P.Care.Outside())
        {
            Waiting=P.Care.Outside();
            return Waiting?Change::Treatment:Change::Returned;
        }
        return Motion;
    }
};
}
