#include "CoreMinimal.h"
#include "Mac/MacSystemIncludes.h"
#import <AVFAudio/AVFAudio.h>

// AVSpeechSynthesizer queues changes in order. Only the host main queue
// touches the synthesizer, even when UE runs gameplay on another thread.
namespace EnglishPA
{
static AVSpeechSynthesizer* Voice=nil;
void Stop()
{
    dispatch_async(dispatch_get_main_queue(), ^{
        [Voice stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
#if !__has_feature(objc_arc)
        [Voice release];
#endif
        Voice=nil;
    });
}

void Speak(const FString& Off,const FString& On,int OutNumber,int InNumber)
{
    const FString First=FString::Printf(TEXT("Substitution! Leaving the pitch, number %d, %s."),OutNumber,*Off);
    const FString Second=FString::Printf(TEXT("Make some noise for number %d... %s!"),InNumber,*On);
    NSString* A=[NSString stringWithUTF8String:TCHAR_TO_UTF8(*First)];
    NSString* B=[NSString stringWithUTF8String:TCHAR_TO_UTF8(*Second)];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!Voice) Voice=[[AVSpeechSynthesizer alloc] init];
        AVSpeechSynthesisVoice* English=[AVSpeechSynthesisVoice voiceWithLanguage:@"en-GB"] ?:
            [AVSpeechSynthesisVoice voiceWithLanguage:@"en-US"];
        for (NSString* Line in @[A,B])
        {
            AVSpeechUtterance* U=[AVSpeechUtterance speechUtteranceWithString:Line];
            U.voice=English;
            U.rate=Line==A?.51f:.47f;
            U.pitchMultiplier=Line==A?1.03f:1.17f;
            U.volume=Line==A?.81f:.96f;
            U.preUtteranceDelay=Line==A?.05:.18;
            [Voice speakUtterance:U];
        }
    });
}
}
