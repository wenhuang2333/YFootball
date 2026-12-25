#pragma once
#include "CoreMinimal.h"

struct FMatchLook
{
    FName Name, Head, Hair;
    FLinearColor Complexion, HairColour, Iris, Beard, Zones, Upper;
    FString Portrait;
    FVector PreviewSize=FVector::OneVector;
    float Build[6]{};
    static FName FromCard(const struct FFootballPlayerCard& Card);
    static FName FromRoster(int32 Id,const FString& Player,const FString& Position,float HeightM,float WeightKg);
    static int32 Number(int32 PlayerId,int32 SquadIndex);
    static const FMatchLook* Find(int32 PlayerId,int32 SquadIndex,FName Override);
};

struct FMatchFace
{
    FName Requested, Roster;
    int32 LastId=MIN_int32,LastIndex=MIN_int32;
    const FMatchLook* Style=nullptr;
    TMap<FName,FName> Channels;
    TMap<FName,FName> EyeKeys;
    void BindPortrait(class USkeletalMeshComponent* Portrait);
    void Express(class USkeletalMeshComponent* Portrait,float Clock,float Effort,float Smile,float Gaze,bool Showcase=false) const;
    void Bind(class USkeletalMesh* Geometry);
    void Evaluate(class USkeletalMeshComponent* Body,const struct FPlayerPresentation& View,
        float Speed,float Reaction,float Strength,float Stamina,bool Celebration);
};
