#include "ULipSyncActor.h"
#include "ULipSyncComponent.h"
#include "ULipSyncDriverComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"

AULipSyncActor::AULipSyncActor()
{
    Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
    SetRootComponent(Mesh);
    Voice = CreateDefaultSubobject<UAudioComponent>(TEXT("Voice"));
    Voice->SetupAttachment(Mesh);
    Voice->bAutoActivate = false;
    LipSync = CreateDefaultSubobject<UULipSyncComponent>(TEXT("LipSync"));
    LipSync->AudioSource = Voice;
    LipSync->bAnalyzeAudioSourceOnBeginPlay = false;
    Driver = CreateDefaultSubobject<UULipSyncDriverComponent>(TEXT("Driver"));
    Driver->Source = LipSync;
    Driver->Mesh = Mesh;
}
void AULipSyncActor::BeginPlay()
{
    Super::BeginPlay();
    if (bPlayVoiceOnBeginPlay) PlayVoice();
}
bool AULipSyncActor::PlayVoice(float StartTime)
{
    if (!Voice->Sound || !FMath::IsFinite(StartTime) || StartTime < 0) return false;
    Voice->Stop();
    if (!LipSync->StartAudioSource(Voice)) return false;
    Voice->Play(StartTime);
    return true;
}
