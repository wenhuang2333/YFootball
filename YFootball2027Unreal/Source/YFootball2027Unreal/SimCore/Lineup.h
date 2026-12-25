#pragma once
#include <array>
#include <vector>
#include "SimCore/MatchTactics.h"

namespace YSim
{
    // Rectangular assignment: one footballer per slot. Only used for the CPU
    // roster and in-match reshapes. Never auto-select the user's starting XI.
    struct FXISelection
    {
        std::array<int, 11> Player{};
        float Value = -1.e9f;
    };
    using FSlotFit = std::array<float, 11>;
    inline FXISelection FitXI(const std::vector<FSlotFit>& Ratings)
    {
        FXISelection R;
        R.Player.fill(-1);
        if (Ratings.size() < 11) return R;
        const int N = int(Ratings.size());
        // Each augmenting path can reassign an earlier choice (e.g. save
        // the only natural left-back for that flank). Ties keep input order.
        std::array<float, 12> U{};
        std::vector<float> V(N + 1);
        std::vector<int> Assigned(N + 1), Prev(N + 1);
        for (int S = 1; S <= 11; ++S)
        {
            std::vector<float> Gap(N + 1, 1.e9f);
            std::vector<bool> Visited(N + 1);
            int J = 0;
            Assigned[0] = S;
            do
            {
                Visited[J] = true;
                int Next = 0;
                const int I = Assigned[J];
                float Step = 1.e9f;
                for (int K = 1; K <= N; ++K)
                {
                    if (Visited[K]) continue;
                    const float Cost = -Ratings[K - 1][I - 1] - U[I] - V[K];
                    if (Cost < Gap[K])
                    {
                        Gap[K] = Cost;
                        Prev[K] = J;
                    }
                    if (Gap[K] < Step)
                    {
                        Step = Gap[K];
                        Next = K;
                    }
                }
                for (int K = 0; K <= N; ++K)
                {
                    if (Visited[K])
                    {
                        U[Assigned[K]] += Step;
                        V[K] -= Step;
                    }
                    else
                        Gap[K] -= Step;
                }
                J = Next;
            } while (Assigned[J]);
            do
            {
                const int K = Prev[J];
                Assigned[J] = Assigned[K];
                J = K;
            } while (J);
        }
        R.Value = 0;
        for (int I = 1; I <= N; ++I)
            if (Assigned[I])
            {
                const int S = Assigned[I] - 1;
                R.Player[S] = I - 1;
                R.Value += Ratings[I - 1][S];
            }
        return R;
    }
}
