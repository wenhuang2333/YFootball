#pragma once
#include "PlayerContactFrame.h"

namespace PlayerContact
{
// Additional muscle effort over the performer's existing identity, breathing
// and eye motion. Pure curves. No extra ticks, shared state or random input.
struct Expression
{
    float Shut=0,Jaw=0,Brow=0,Tension=0,Pull=0,Exhale=0,Side=0;
    static Expression Read(const View& Body,bool Shirt=false)
    {
        Expression E;
        const auto& R=Body.Event;
        if(R.Part==Role::None){
            const Wing& W=Body.Sides[Body.Sides[1].Impact>Body.Sides[0].Impact];
            const float Load=std::max(Body.Sides[0].Press,Body.Sides[1].Press);
            E.Tension=.14f*Load+.43f*W.Impact;
            E.Shut=.27f*W.Impact;
            E.Pull=.18f*Load;
            E.Side=W.Side;
        }else{
            E.Side=R.Sign;
            const float K=R.Strength;
            if(R.Part==Role::Witness){
                // Notice the incident with a delayed glance. No sympathetic hit.
                const float Notice=R.Envelope(.03f,.21f,.46f,1.08f);
                E.Brow=(.18f+.21f*K)*Notice;
                E.Jaw=(R.Sign>0.f?.18f:.08f)*Notice;
            }else if(R.Part==Role::Receiver){
                if(!R.Contact){
                    // A boot that missed can cause a protective blink. Do not
                    // simulate a compressed jaw, a strike or pain.
                    E.Shut=.42f*R.Envelope(-.01f,.047f,.079f,.146f);
                    E.Brow=.33f*R.Envelope(.05f,.18f,.30f,.77f);
                }else{
                    const bool Upper=R.Why==Cause::HighKick || R.Why==Cause::KeeperChallenge;
                    const float Contact=R.Envelope(-.013f,.049f,.104f,.24f);
                    const float Load=R.Envelope(.005f,.15f,.24f,R.Benefit?.57f:.81f);
                    E.Shut=(Upper?.94f:.74f)*K*Contact;
                    E.Tension=K*(.36f*Contact+.51f*Load);
                    E.Exhale=(.22f+.46f*K)*R.Envelope(.12f,.31f,.43f,R.Benefit?.58f:.79f);
                    E.Jaw=.57f*E.Exhale;
                    E.Pull=.24f*K*Load;
                    if(Shirt)E.Pull+=.31f*R.Envelope(.02f,.145f,.31f,.55f);
                    if(!R.Benefit){
                        E.Brow=.23f*R.Envelope(.35f,.68f,.96f,1.53f);
                        if(R.Serious)E.Tension+=.21f*K*R.Envelope(.35f,.67f,.83f,1.25f);
                    }
                }
            }else{
                const float Stop=R.Envelope(.01f,.10f,.22f,.47f);
                E.Tension=R.Contact?.30f*K*Stop:0.f;
                E.Pull=R.Contact?.15f*K*Stop:0.f;
                if(!R.Benefit){
                    const float Look=R.Envelope(.23f,.52f,.71f,1.47f);
                    E.Brow=(R.Serious?.16f:.32f)*Look;
                    E.Jaw=.14f*Look+.08f*R.Envelope(.83f,.97f,1.08f,1.23f);
                }
            }
        }
        return E;
    }
};
}
