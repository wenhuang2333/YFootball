// Add small local rotations on top of the measured arm and chest curves.
// No second animation clock, IK goals or history. All angles are radians.
// Positive lateral values are relative to the standing leg.
struct FStrikeBalance
{
    float Flex=0, Lean=0, Twist=0, Reach=0, Sweep=0, Open=0, Elbow=0, LiftEyes=0;
    using T=YSim::EStrikeTechnique;
    using Family=YSim::EStrikeFamily;
    static float Ramp(float Low,float High,float X)
    {
        X=YSim::StrikeUnit((X-Low)/(High-Low));
        return X*X*(3.f-2.f*X);
    }
    static FStrikeBalance Sample(T Form,float Beat,float Speed,float Fatigue,float Collision,float SideLoad)
    {
        FStrikeBalance Result;
        const auto& Pose=YSim::StrikePose(Form);
        if(Form==T::Auto || Form>=T::Count || Pose.Family==Family::Heading ||
           Pose.Family==Family::Acrobatic || Beat<=-11.f || Beat>=17.5f)return Result;
        const float Swing=Ramp(-8.f,6.f,Beat);
        const float At=Ramp(-11.f,-2.f,Beat)*(1.f-Ramp(4.f,17.5f,Beat));
        const float Set=Ramp(-11.f,-5.5f,Beat)*(1.f-Ramp(-5.5f,.65f,Beat));
        const float After=Ramp(-1.1f,7.2f,Beat)*(1.f-Ramp(7.2f,17.5f,Beat));
        const float Effort=Ramp(8.f,29.f,Speed);
        const bool Backswing=Pose.Family==Family::Heel;
        const bool Wrapped=Pose.Family==Family::Crossed;
        const bool Bend=Form==T::WingCross || Form==T::CurlPass || Form==T::CurlShot ||
            Form==T::CornerIn || Form==T::CornerOut || Form==T::FreeCurl || Form==T::OutsidePass;
        const bool High=Form==T::SwitchPlay || Form==T::GoalKick || Form==T::ClearLong;
        const bool Guide=Form==T::ScanPass || Form==T::ReturnPass || Form==T::CornerShort;
        const bool Feint=Form==T::Panenka || Form==T::ToeLift || Form==T::SpotPause;
        const bool Pushed=Form==T::Inside || Form==T::Place || Form==T::FreeShort || Form==T::KickOff;
        const bool Toe=Form==T::Poke || Form==T::Poach;
        const float Force=YSim::StrikeUnit(Collision);
        const float Work=1.f-.18f*YSim::StrikeUnit(Fatigue);
        // The hands open before the foot hits. The opposite arm balances
        // the swing. A heel release starts with the shoulders already open.
        const float Rotation=Bend?.225f:High?.124f:Guide?.082f:Pushed?.11f:.14f;
        const float Response=Wrapped?.6f:Backswing?-.91f:1.f;
        Result.Twist=Response*Work*((.9f-1.6f*Swing)*At*Rotation+
            Rotation*.58f*Set-Rotation*.81f*After);
        Result.Lean=At*(Wrapped?-.038f:Backswing?.028f:High?.146f:Bend?.146f:Guide?.055f:.071f)
            +.042f*After+.072f*Force*At*std::clamp(SideLoad,-1.f,1.f);
        const float Fold=Toe?.165f:High?-.059f:Feint?-.042f:Guide?.022f:
            Wrapped?.035f:Pose.Shot?.16f:Pushed?.064f:.11f;
        Result.Flex=At*Fold+.044f*Set+After*(.065f+.1f*Effort);
        const float Arc=Backswing?.76f:Wrapped?.36f:Guide?.65f:Toe?.82f:1.f;
        Result.Reach=Arc*Work*((.13f+Effort*.24f)*At+.115f*Set-.083f*After);
        Result.Sweep=Response*Work*(.25f+.17f*Effort)*(-Set+.33f*At+.8f*After);
        Result.Open=Arc*Work*(.08f+.08f*Effort+.062f*Force)*At;
        Result.Elbow=(.18f+.126f*Force+.072f*Effort)*At;
        // Glance to the target before release, return to the ball at
        // contact, then track the departing ball without lifting the chin early.
        Result.LiftEyes=(Guide?.23f:.051f)*Set+After*(High?.31f:.15f);
        return Result;
    }
};
