// Offline C++20 unit test for TrainingDrillCore + SimMatchCore corner/aerial upgrades
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
#include "SimCore/SimMatchCore.cpp"

using namespace YSim;
using namespace YDrill;

static FSimPlayerProfile MakePlayer(int id, const char* name, float base, bool gk=false, bool left=false, float h=1.82f) {
    FSimPlayerProfile p;
    p.Id = id;
    p.Name = name;
    p.bIsGK = gk;
    p.LeftFoot = left;
    p.HeightM = h;
    p.Speed = p.Burst = p.Strength = p.Agility = p.Balance = p.Jumping = p.FootPower = base;
    p.ShortPass = p.LongPass = p.ThroughPass = p.Crossing = base;
    p.Finishing = p.ShotPower = p.Heading = p.Vision = p.Positioning = base;
    p.Tackling = p.Interception = p.DefAwareness = p.DefEngagement = base;
    p.GKAwareness = p.GKCatching = p.GKReflexes = p.GKReach = p.GKSaving = gk ? base : 40.f;
    return p;
}

int main() {
    // 1. Derived ratings monotonicity & skill bonuses
    auto weak = MakePlayer(1, "Weak", 42.f, false, false, 1.72f);
    auto elite = MakePlayer(2, "Elite", 92.f, false, true, 1.93f);
    elite.bHasCurveShot = elite.bHasOutsideCurve = elite.bHasPinpointCross = true;
    elite.bHasPenaltySpec = elite.bHasHeadingSkill = true;
    auto rw = ComputeDrillRatings(weak);
    auto re = ComputeDrillRatings(elite);
    assert(re.CurveSkill > rw.CurveSkill + 45.f);
    assert(re.AerialPassSkill > rw.AerialPassSkill + 40.f);
    assert(re.PenaltySkill > rw.PenaltySkill + 45.f);
    assert(re.AerialDuelSkill > rw.AerialDuelSkill + 50.f);
    assert(re.ClearanceSkill > rw.ClearanceSkill + 40.f);

    auto weakGK = MakePlayer(3, "WeakGK", 42.f, true, false, 1.78f);
    auto eliteGK = MakePlayer(4, "EliteGK", 92.f, true, false, 1.96f);
    eliteGK.bHasGKPenalty = true;
    assert(ComputeDrillRatings(eliteGK).GKPenaltySkill > ComputeDrillRatings(weakGK).GKPenaltySkill + 50.f);

    // 2. Penalty 5-second timeout & Euclidean-length power monotonicity
    auto shortSw = EvaluatePenaltySwipe(500.f, 360.f, 540.f, 350.f, 0.4f, 220.f, true);
    auto longSw  = EvaluatePenaltySwipe(500.f, 360.f, 680.f, 120.f, 6.8f, 220.f, true);
    assert(!shortSw.bTimedOut && shortSw.HoldSec < 1.f);
    assert(longSw.bTimedOut && std::fabs(longSw.HoldSec - 5.0f) < 1e-4f);
    assert(longSw.EuclideanLen > shortSw.EuclideanLen * 3.f);
    assert(longSw.Power > shortSw.Power);
    // UE5 left-handed (+X forward, +Y right, +Z up): swipe right (+dx) -> +Y, swipe left (-dx) -> -Y
    assert(longSw.TargetY > shortSw.TargetY && longSw.TargetY > 0.f);
    auto leftSw = EvaluatePenaltySwipe(500.f, 360.f, 380.f, 340.f, 0.6f, 220.f, true);
    auto leftGK = EvaluatePenaltySwipe(500.f, 360.f, 380.f, 340.f, 0.6f, 220.f, false);
    assert(leftSw.TargetY < 0.f && leftGK.TargetY < 0.f);
    assert(longSw.TargetZ > shortSw.TargetZ); // screen up (-dy) -> higher Z

    // 3. Penalty outcome spectrum: Goal, GoalThroughHands (漏勺), Saved, Skied, Wide, LimitSave
    int cntGoal = 0, cntSpill = 0, cntSaved = 0, cntWide = 0, cntSkied = 0, cntLimit = 0, cntWood = 0;
    FRng rng(42);
    // Test weak GK diving RIGHT direction against medium-hard shots -> must produce "漏勺"
    auto goodTaker = MakePlayer(10, "Taker", 86.f);
    goodTaker.bHasPenaltySpec = true;
    auto hardShot = EvaluatePenaltySwipe(500.f, 360.f, 625.f, 290.f, 1.1f, 180.f, true);
    for (int i = 0; i < 400; ++i) {
        auto res = ResolvePenaltyKick(goodTaker, weakGK, hardShot, +1.9f, 1.0f, 0.95f, rng);
        if (res.Outcome == EPenaltyOutcome::Goal) ++cntGoal;
        if (res.Outcome == EPenaltyOutcome::GoalThroughHands) ++cntSpill;
        if (res.Outcome == EPenaltyOutcome::SavedClean || res.Outcome == EPenaltyOutcome::SavedParried) ++cntSaved;
        if (res.Outcome == EPenaltyOutcome::Wide) ++cntWide;
        if (res.Outcome == EPenaltyOutcome::Skied) ++cntSkied;
        if (res.Outcome == EPenaltyOutcome::Post || res.Outcome == EPenaltyOutcome::Crossbar) ++cntWood;
    }
    assert(cntSpill > 0);
    // Test weak taker with overpowered swipe even when GK dives opposite side -> must produce Skied/Wide!
    int missWhenFooled = 0;
    auto overSwipe = EvaluatePenaltySwipe(500.f, 360.f, 710.f, 140.f, 2.0f, 175.f, true);
    for (int i = 0; i < 300; ++i) {
        auto res = ResolvePenaltyKick(weak, weakGK, overSwipe, -2.8f, 1.0f, 0.8f, rng);
        if (res.bFooledKeeper && (res.Outcome == EPenaltyOutcome::Skied || res.Outcome == EPenaltyOutcome::Wide)) ++missWhenFooled;
        if (res.Outcome == EPenaltyOutcome::Skied) ++cntSkied;
        if (res.Outcome == EPenaltyOutcome::Wide) ++cntWide;
    }
    assert(missWhenFooled > 0 && cntSkied > 0 && cntWide > 0);
    // Test elite GK diving wrong side / mid-range -> can pull off miracle limit save
    auto mildShot = EvaluatePenaltySwipe(500.f, 360.f, 560.f, 325.f, 0.8f, 180.f, true);
    for (int i = 0; i < 600; ++i) {
        auto res = ResolvePenaltyKick(weak, eliteGK, mildShot, -0.9f, 1.0f, 0.9f, rng);
        if (res.bLimitSave) ++cntLimit;
    }
    assert(cntLimit > 0);
    // Test 5-round shootout reuse
    Shootout27::Series s;
    for (int i = 0; i < 3; ++i) { s.Record(Shootout27::Result::Goal); s.Record(Shootout27::Result::Saved); }
    assert(s.Winner == 0);

    // 4. Corner trajectory: raw -> standard arc -> deviation -> "负负得正"
    std::vector<Vec3> goodLeftRaw;
    for (int i = 0; i <= 10; ++i) {
        float t = i / 10.f;
        Vec3 p = CornerSpotWorld(true, 1.f) * (1.f - t) + Vec3(45.2f, 0.0f, BallRadius) * t;
        p.X += std::sin(t * PI_D) * 2.8f; // smooth inswinger
        goodLeftRaw.push_back(p);
    }
    // Check average deviation across 120 samples: elite < weak
    float sumEliteDev = 0.f, sumWeakDev = 0.f;
    for (int i = 0; i < 120; ++i) {
        sumEliteDev += BuildCornerDeliveryPlan(elite, true, goodLeftRaw, 1.4f, rng).DeviationDistM;
        sumWeakDev  += BuildCornerDeliveryPlan(weak,  true, goodLeftRaw, 1.4f, rng).DeviationDistM;
    }
    assert(sumEliteDev / 120.f < sumWeakDev / 120.f * 0.45f);
    // Check left/right corner Magnus bend consistency in UE5 left-handed coords (LEFT = -Y, RIGHT = +Y)
    assert(CornerSpotWorld(true, 1.f).Y < 0.f && CornerSpotWorld(false, 1.f).Y > 0.f);
    auto stdL = BuildCornerDeliveryPlan(elite, true, goodLeftRaw, 1.4f, rng);
    assert(stdL.bRawIsProper && stdL.StandardSpinZ < 0.f); // left corner (-Y -> +Y): negative wz bends +X inward
    std::vector<Vec3> goodRightRaw;
    for (int i = 0; i <= 10; ++i) {
        float t = i / 10.f;
        Vec3 p = CornerSpotWorld(false, 1.f) * (1.f - t) + Vec3(45.2f, 0.0f, BallRadius) * t;
        p.X += std::sin(t * PI_D) * 2.8f; // smooth inswinger from right
        goodRightRaw.push_back(p);
    }
    auto stdR = BuildCornerDeliveryPlan(elite, false, goodRightRaw, 1.4f, rng);
    assert(stdR.bRawIsProper && stdR.StandardSpinZ > 0.f); // right corner (+Y -> -Y): positive wz bends +X inward

    // Screen-space 3D swipe polyline + taker facing yaw mapping test
    std::vector<std::pair<float, float>> screenArc = {
        {640.f, 520.f}, {690.f, 440.f}, {700.f, 340.f}, {640.f, 220.f}
    };
    const Vec3 cL = CornerSpotWorld(true, 1.f);
    const float yawL = std::atan2(0.f - cL.Y, 45.5f - cL.X);
    auto worldFromScreen = MapScreenSwipeToCornerWorldPts(screenArc, 1280.f, 720.f, cL, yawL, true);
    assert(worldFromScreen.size() == screenArc.size());
    assert((worldFromScreen.back() - cL).Len2D() > 15.f);
    auto fittedPlan = BuildCornerDeliveryPlan(elite, true, worldFromScreen, 1.5f, rng, 0.f, 0.f, false, yawL, true);
    assert(fittedPlan.StandardWorldPts.size() > 10 && fittedPlan.ActualWorldPts.size() > 10);

    // Explicit "负负得正" assertion: bad raw stroke (deep outside golden zone, laser straight)
    // + large player deviation pulling it right into golden danger zone (45.2, 0.0)!
    std::vector<Vec3> badStraightRaw = { CornerSpotWorld(true, 1.f), { 37.0f, -11.2f, BallRadius } };
    auto dn = BuildCornerDeliveryPlan(weak, true, badStraightRaw, 1.2f, rng, +8.2f, +11.2f, true);
    assert(!dn.bRawIsProper);
    assert(dn.bActualInGoldenZone);
    assert(dn.DeviationDistM >= 1.65f);
    assert(dn.bDoubleNegative);

    // 5. Corner formation, aerial duel & clearance
    std::vector<FSimPlayerProfile> attXI, defXI;
    for (int i = 0; i < 11; ++i) {
        attXI.push_back(MakePlayer(100 + i, "A", 70.f + i, i == 0));
        defXI.push_back(MakePlayer(200 + i, "D", 70.f + i, i == 0));
    }
    auto attSlots = BuildAttackingCornerSlots(1.f, 1.f, 7, attXI);
    auto defSlots = BuildDefendingCornerSlots(1.f, 1.f, defXI, attSlots, 7);
    assert(attSlots[0].Pos.X < -40.f); // own GK stays back
    assert(attSlots[7].Pos.X > 50.f && attSlots[7].Pos.Y > 30.f); // taker at corner (SideSign=+1 right)
    assert(defSlots[0].Pos.X > 50.f); // def GK at goal

    int cntClaim = 0, cntPunch = 0, cntHeadShot = 0, cntClear = 0;
    for (int i = 0; i < 400; ++i) {
        auto d = ResolveAerialDuel(9, elite, 0.9f, 1.0f, 4, weak, 0.6f, 1.0f, 0, &eliteGK, 1.5f, Vec3(46.5f, 0.5f, 2.25f), 1.f, rng);
        if (d.Outcome == EAerialOutcome::GKClaim) ++cntClaim;
        else if (d.Outcome == EAerialOutcome::GKPunch) ++cntPunch;
        else if (d.Outcome == EAerialOutcome::AttackHeaderShot || d.Outcome == EAerialOutcome::AttackFlickOn) ++cntHeadShot;
        else if (d.Outcome == EAerialOutcome::DefHeaderClear || d.Outcome == EAerialOutcome::DefFootClear) ++cntClear;
    }
    assert(cntClaim > 0 && cntPunch > 0 && cntHeadShot > 0);
    // Out-of-reach GK -> elite defender beats weak attacker for headed clearance
    for (int i = 0; i < 200; ++i) {
        auto d = ResolveAerialDuel(9, weak, 0.5f, 1.0f, 4, elite, 0.95f, 1.0f, 0, &weakGK, 6.0f, Vec3(43.2f, 1.5f, 2.15f), 1.f, rng);
        if (d.Outcome == EAerialOutcome::DefHeaderClear || d.Outcome == EAerialOutcome::DefFootClear) ++cntClear;
    }
    assert(cntClear > 150);

    // 6. Formal SimMatchCore integration smoke test with corner kick triggered
    FSimMatchWorld world;
    FSimMatchConfig cfg; cfg.RealDurationMinutes = 2; cfg.RandomSeed = 12345; cfg.bHumanControlsHome = false;
    std::vector<std::pair<float, float>> anchors = {
        {-0.45f,0.f},{-0.28f,0.28f},{-0.30f,0.10f},{-0.30f,-0.10f},{-0.28f,-0.28f},
        {-0.08f,0.18f},{-0.10f,0.f},{-0.08f,-0.18f},{0.16f,0.24f},{0.20f,0.f},{0.16f,-0.24f}
    };
    world.Initialize(cfg, attXI, defXI, anchors, anchors);
    world.bAutoResumeHalfTime = true;
    // Match the transitions harness: presentation and added time are part of wall ticks.
    const int tickBudget = cfg.RealDurationMinutes * 7000 + 10000;
    int wallTicks = 0;
    for (; wallTicks < tickBudget && world.Phase != EMatchPhase::FullTime; ++wallTicks) {
        if (wallTicks == 15000)
            std::cout << "training42 at tick 15000: minute=" << world.MatchMinutes
                      << " half=" << world.Half << " phase=" << int(world.Phase) << std::endl;
        world.Step(SimFixedDt, FPlayerInputCmd{});
    }
    std::cout << "training42 total ticks=" << wallTicks << " minute=" << world.MatchMinutes << std::endl;
    assert(world.Phase == EMatchPhase::FullTime && world.MatchMinutes == 90);

    std::cout << "TRAINING42 PASS "
              << "spill=" << cntSpill << " limit=" << cntLimit
              << " wide=" << cntWide << " skied=" << cntSkied << " wood=" << cntWood
              << " avgDevE=" << (sumEliteDev / 120.f) << " avgDevW=" << (sumWeakDev / 120.f)
              << " claim=" << cntClaim << " punch=" << cntPunch << " head=" << cntHeadShot << " clear=" << cntClear
              << " corners=" << (world.TeamStats[0].Corners + world.TeamStats[1].Corners)
              << " score=" << world.HomeGoals << "-" << world.AwayGoals << "\n";
    return 0;
}
