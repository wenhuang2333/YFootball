#include "Match3D/BernabeuCapture.h"
#if WITH_EDITOR
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/SlateViewportProvider.h"
#include "RHICommandList.h"
#include "RHIGPUReadback.h"
#include "Async/Async.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"

namespace BernabeuCapture
{
struct FQueue
{
    TQueue<FString> Requests;
    FString Name;
    FIntPoint Size;
    bool TenBit=false;
    TUniquePtr<FRHIGPUTextureReadback> Pending;
    void Present(ISlateViewportProvider& Provider)
    {
        if(Pending && Pending->IsReady())
        {
            int32 Stride=0;
            const auto* Data=static_cast<const FColor*>(Pending->Lock(Stride));
            TArray<FColor> Pixels;
            if(Data && Stride>=Size.X)
            {
                Pixels.SetNumUninitialized(Size.X*Size.Y);
                for(int Y=0;Y<Size.Y;++Y)
                    FMemory::Memcpy(Pixels.GetData()+Y*Size.X,Data+Y*Stride,sizeof(FColor)*Size.X);
            }
            Pending->Unlock();
            Pending.Reset();
            Async(EAsyncExecution::ThreadPool,[File=Name,Extent=Size,RGB10=TenBit,Buffer=MoveTemp(Pixels)]() mutable
            {
                if(Buffer.IsEmpty()) return;
                for(auto& P:Buffer)
                {
                    if(RGB10)
                    {
                        uint32 Packed;
                        FMemory::Memcpy(&Packed,&P,sizeof(Packed));
                        auto ToByte=[](uint32 V){return uint8(((V&1023u)*255u+511u)/1023u);};
                        P=FColor(ToByte(Packed),ToByte(Packed>>10),ToByte(Packed>>20),255);
                    }
                    else P.A=255;
                }
                TArray64<uint8> PNG;
                FImageUtils::PNGCompressImageArray(Extent.X,Extent.Y,Buffer,PNG);
                if(FFileHelper::SaveArrayToFile(PNG,*(FPaths::ProjectSavedDir()/File+TEXT(".png"))))
                    UE_LOG(LogTemp,Display,TEXT("Madrid saved %s %dx%d"),*File,Extent.X,Extent.Y);
            });
        }
        if(Pending || !Requests.Dequeue(Name)) return;
        FRHITexture* Tex=Provider.GetBackBufferResource();
        TenBit=Tex && Tex->GetFormat()==PF_A2B10G10R10;
        if(!Tex || (!TenBit && Tex->GetFormat()!=PF_B8G8R8A8))
        {
            UE_LOG(LogTemp,Error,TEXT("Madrid unexpected backbuffer format %d"),Tex?int32(Tex->GetFormat()):-1);
            return;
        }
        Size=Tex->GetSizeXY();
        Pending=MakeUnique<FRHIGPUTextureReadback>(TEXT("MadridAudit"));
        auto& Cmd=FRHICommandListExecutor::GetImmediateCommandList();
        Cmd.Transition(FRHITransitionInfo(Tex,ERHIAccess::Unknown,ERHIAccess::CopySrc));
        Pending->EnqueueCopy(Cmd,Tex);
        Cmd.Transition(FRHITransitionInfo(Tex,ERHIAccess::CopySrc,ERHIAccess::Present));
    }
};

void Request(const FString& Name)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("Bern40Capture")) || !GEngine || !GEngine->GameViewport)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Name+TEXT(".png"),false,false);
        return;
    }
    static TWeakPtr<FQueue,ESPMode::ThreadSafe> Weak;
    auto State=Weak.Pin();
    if(!State)
    {
        State=MakeShared<FQueue,ESPMode::ThreadSafe>();
        Weak=State;
        auto* Window=GEngine->GameViewport->GetWindow().Get();
        FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddLambda(
            [State,Window](SWindow& W,ISlateViewportProvider& Provider)
            {
                if(&W==Window) State->Present(Provider);
            });
    }
    State->Requests.Enqueue(Name);
    UE_LOG(LogTemp,Display,TEXT("Madrid queued %s frame=%llu"),*Name,GFrameCounter);
}
}
#endif
