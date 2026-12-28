#pragma once

// The keys are owned slots, never footballer / catalogue IDs. The caller
// supplies starters followed by substitutes and a zero-filled output.
namespace YFSquadNumbers
{
    constexpr bool Valid(int N) { return N >= 1 && N <= 99; }

    template<class List, class Numbers>
    void Reconcile(const List& Active, const Numbers& Previous, int Count, Numbers& Result)
    {
        bool Used[100]{}, Retiring[100]{};
        for (int N : Previous)
            if (Valid(N)) Retiring[N] = true;
        // Reserve every survivor first, including late bench slots. A new
        // starter must never steal a substitute's saved number.
        for (int I : Active)
        {
            if (I < 0 || I >= Count) continue;
            const int N = Previous[I];
            if (Valid(N) && !Used[N]) { Result[I] = N; Used[N] = true; }
        }
        for (int I : Active)
        {
            if (I < 0 || I >= Count || Result[I]) continue;
            // Leave the just-vacated number free for the manager to choose.
            for (int Pass = 0; Pass < 2 && !Result[I]; ++Pass)
                for (int N = 1; N <= 99; ++N)
                    if (!Used[N] && (Pass || !Retiring[N]))
                    {
                        Result[I] = N;
                        Used[N] = true;
                        break;
                    }
        }
    }

    template<class Numbers>
    bool Assign(Numbers& Values, int Count, int Index, int Wanted, int ExpectedOwner)
    {
        if (Index < 0 || Index >= Count || !Valid(Values[Index]) || !Valid(Wanted)) return false;
        int Owner = -1;
        for (int I = 0; I < Count; ++I)
            if (Values[I] == Wanted) { Owner = I; break; }
        if (Owner != ExpectedOwner) return false;
        if (Owner >= 0) Values[Owner] = Values[Index];
        Values[Index] = Wanted;
        return true;
    }
}
