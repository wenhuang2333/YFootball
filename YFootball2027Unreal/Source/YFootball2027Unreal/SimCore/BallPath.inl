// One ball integrator for live play, interception forecasts and shot accounting.
// A copied FSimBall receives its own landing events. No match state or RNG is read.
static bool AdvanceFreeBall(FSimBall& Ball, float SubDt, float Water, float LooseSnow, bool Trap = false)
{
    bool HitFrame = false;
    // RK2 Midpoint Integration
    const Vec3 A1 = ComputeAccel(Ball.Vel, Ball.Spin);
    const Vec3 MidVel = Ball.Vel + A1 * (SubDt * 0.5f);
    const Vec3 A2 = ComputeAccel(MidVel, Ball.Spin);

    Ball.Pos += MidVel * SubDt;
    Ball.Vel += A2 * SubDt;
    Ball.Spin = Ball.Spin * std::exp(-0.55f * SubDt);

    // Ground collision & rolling friction
    if (Ball.Pos.Z <= BallRadius)
    {
        Ball.Pos.Z = BallRadius;
        if (Trap)
        {
            // Controlled ground pass preparation absorbs the first rebound.
            Ball.Vel.Z = 0;
        }
        else if (Ball.Vel.Z < -std::max(.6f, (GravityZ + .5f) * SubDt))
        {
            // Damp blades skid on a thin film. Local standing water and snow absorb energy.
            const float Pool = StandingWater(Ball.Pos, Water);
            Ball.LandingPos = Ball.Pos;
            Ball.LandingVel = Ball.Vel;
            ++Ball.LandingSerial;
            const float Impact = -Ball.Vel.Z;
            Ball.Vel.Z = Impact * (.56f - .105f * Water * Water - .17f * LooseSnow - .058f * Pool);
            // Slip at the bottom of a thin shell. Limit impulse by normal load and no-slip speed.
            const Vec3 Slip(Ball.Vel.X - BallRadius * Ball.Spin.Y, Ball.Vel.Y + BallRadius * Ball.Spin.X, 0);
            const float Grip = .31f - .13f * Water + .05f * LooseSnow;
            const Vec3 J = Slip * std::min(.4f, Grip * (Impact + Ball.Vel.Z) / std::max(.001f, Slip.Len2D()));
            Ball.Vel.X = (Ball.Vel.X - J.X) * (1.f - .072f * Pool - .09f * LooseSnow);
            Ball.Vel.Y = (Ball.Vel.Y - J.Y) * (1.f - .072f * Pool - .09f * LooseSnow);
            Ball.Spin.X -= 1.5f * J.Y / BallRadius;
            Ball.Spin.Y += 1.5f * J.X / BallRadius;
        }
        else
        {
            Ball.Vel.Z = 0.f;
            // Turf rolling friction
            const float Spd2D = Ball.Vel.Len2D();
            if (Spd2D > 0.05f)
            {
                const float Pool = StandingWater(Ball.Pos, Water);
                const float Decel =
                    (2.45f - .56f * Water + LooseSnow * 1.78f + Pool * (1.3f + .23f * Spd2D)) * SubDt;
                const float NewSpd = std::max(0.f, Spd2D - Decel);
                Ball.Vel.X *= (NewSpd / Spd2D);
                Ball.Vel.Y *= (NewSpd / Spd2D);
            }
            else
            {
                Ball.Vel.X = 0.f;
                Ball.Vel.Y = 0.f;
            }
        }
    }

    // Goalpost & Crossbar cylindrical rebound checks (both goals at X = ±52.5)
    for (float Side : {-1.f, 1.f})
    {
        const float GoalX = Side * PitchHalfX;
        if (std::fabs(Ball.Pos.X - GoalX) < 0.25f)
        {
            // Left & Right vertical posts
            for (float PostY : {-Goal::PostY, Goal::PostY})
            {
                if (Ball.Pos.Z <= Goal::BarZ + Goal::PostRadius)
                {
                    const float dx = Ball.Pos.X - GoalX;
                    const float dy = Ball.Pos.Y - PostY;
                    const float dist = std::sqrt(dx * dx + dy * dy);
                    if (dist < BallRadius + Goal::PostRadius && dist > 1e-4f)
                    {
                        const float nx = dx / dist, ny = dy / dist;
                        const float vn = Ball.Vel.X * nx + Ball.Vel.Y * ny;
                        if (vn < 0.f)
                        {
                            HitFrame = true;
                            Ball.Vel.X -= 1.72f * vn * nx;
                            Ball.Vel.Y -= 1.72f * vn * ny;
                            Ball.Pos.X = GoalX + nx * (BallRadius + Goal::PostRadius + .005f);
                            Ball.Pos.Y = PostY + ny * (BallRadius + Goal::PostRadius + .005f);
                        }
                    }
                }
            }
            // Crossbar
            if (std::fabs(Ball.Pos.Y) <= Goal::PostY + Goal::PostRadius)
            {
                const float dx = Ball.Pos.X - GoalX;
                const float dz = Ball.Pos.Z - Goal::BarZ;
                const float dist = std::sqrt(dx * dx + dz * dz);
                if (dist < BallRadius + Goal::PostRadius && dist > 1e-4f)
                {
                    const float nx = dx / dist, nz = dz / dist;
                    const float vn = Ball.Vel.X * nx + Ball.Vel.Z * nz;
                    if (vn < 0.f)
                    {
                        HitFrame = true;
                        Ball.Vel.X -= 1.72f * vn * nx;
                        Ball.Vel.Z -= 1.72f * vn * nz;
                        Ball.Pos.X = GoalX + nx * (BallRadius + Goal::PostRadius + .005f);
                        Ball.Pos.Z = Goal::BarZ + nz * (BallRadius + Goal::PostRadius + .005f);
                    }
                }
            }
        }
    }

    return HitFrame;
}

static bool InsideGoalMouth(Vec3 Pos)
{
    // Contact with the cylindrical frame was resolved before this test.
    return std::fabs(Pos.Y)<GoalHalfY && Pos.Z<GoalHeightZ;
}

// Shorten the step at the posts and at the net. Away from the goals the
// existing 120 Hz path, ground events and interception forecasts stay intact.
static bool AdvanceBall(FSimBall& Ball,float Dt,float Water,float Snow,bool Trap=false,FGoalNet* Net=nullptr)
{
    const float Near=std::fabs(Ball.Pos.X)-PitchHalfX;
    if((!Net || !Net->End) && (Near < -(.24f+std::fabs(Ball.Vel.X)*Dt) ||
            std::fabs(Ball.Pos.Y)>Goal::PostY+.22f+std::fabs(Ball.Vel.Y)*Dt || Ball.Pos.Z>Goal::BarZ+.22f+std::fabs(Ball.Vel.Z)*Dt))
        return AdvanceFreeBall(Ball,Dt,Water,Snow,Trap);
    const int Steps=std::max(1,int(std::ceil(Dt*std::max(480.f,Ball.Vel.Len()/.046f)-.00001f)));
    const float H=Dt/Steps;
    bool Frame=false;
    for(int I=0;I<Steps;++I)
    {
        const Vec3 Old=Ball.Pos;
        Frame|=AdvanceFreeBall(Ball,H,Water,Snow,Trap);
        const int End=Ball.Pos.X>0?1:-1;
        const float Line=PitchHalfX+BallRadius;
        if(Net && !Net->End && End*Old.X<=Line && End*Ball.Pos.X>Line)
        {
            const float Fraction=(End*Line-Old.X)/(Ball.Pos.X-Old.X);
            if(InsideGoalMouth(Old+(Ball.Pos-Old)*Fraction)) Net->Enter(End);
        }
        if(Net && Net->End) Net->Solve(Ball.Pos,Ball.Vel,Ball.Spin,H);
    }
    return Frame;
}

void FGoalFlight::AdvanceTo(float Seconds,float Water,float Snow)
{
    const int Until=int(std::min(3.f,std::max(0.f,Seconds))*120.f+.0001f);
    while(Steps<Until)
    {
        AdvanceBall(Ball,1.f/120,Water,Snow,false,&Net);
        ++Steps;
    }
}

bool FSimMatchWorld::DoesShotHitTarget(const Vec3& FromPos, const Vec3& ShotVel, int32_t AttackDir) const
{
    if (ShotVel.X * AttackDir <= .5f) return false;
    FSimBall Path;
    Path.Pos = FromPos;
    Path.Vel = ShotVel;
    Path.Spin = Ball.Spin;
    for (int I = 0; I < 420; ++I)
    {
        AdvanceBall(Path, SimFixedDt * .5f, Water, LooseSnow);
        if (Path.Pos.X * AttackDir > PitchHalfX + BallRadius) return InsideGoalMouth(Path.Pos);
        if (std::fabs(Path.Pos.Y) > PitchHalfY + BallRadius || Path.Vel.X * AttackDir <= .15f) return false;
    }
    return false;
}
