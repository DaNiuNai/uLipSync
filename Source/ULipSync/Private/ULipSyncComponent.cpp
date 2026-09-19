#include "ULipSyncComponent.h"
#include "ULipSyncAnalyzer.h"
#include "ULipSyncBakedData.h"
#include "ULipSyncProfile.h"
#include "Async/Async.h"
#include "Audio.h"
#include "AudioCaptureCore.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "ISubmixBufferListener.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeLock.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

namespace
{
    struct FPCMBuffer
    {
        FCriticalSection Mutex;
        TArray<float> Ring;
        int32 Write = 0, Rate = 0;
        int32 WindowSamples = 1024, TargetRate = 16000;
        bool bDirty = false;
        void Push(const float* Data, int32 Count, int32 Channels, int32 SampleRate)
        {
            if (!Data || Channels < 1 || Channels > 32 || Count <= 0 || Count % Channels || SampleRate < 8000 || SampleRate > 192000) return;
            FScopeLock Lock(&Mutex);
            const int32 Capacity = FMath::CeilToInt(static_cast<double>(WindowSamples) * SampleRate / TargetRate);
            if (Rate != SampleRate || Ring.Num() != Capacity)
            {
                Rate = SampleRate; Ring.Init(0, Capacity); Write = 0;
            }
            const int32 First = FMath::Max(0, Count / Channels - Capacity) * Channels;
            for (int32 I = First; I < Count; I += Channels)
            {
                Ring[Write] = Data[I];
                Write = (Write + 1) % Capacity;
            }
            bDirty = true;
        }
        bool Read(TArray<float>& Out, int32& OutRate)
        {
            FScopeLock Lock(&Mutex);
            if (!bDirty || Ring.IsEmpty()) return false;
            Out.SetNumUninitialized(Ring.Num());
            for (int32 I = 0; I < Ring.Num(); ++I) Out[I] = Ring[(Write + I) % Ring.Num()];
            OutRate = Rate; bDirty = false;
            return true;
        }
    };
    class FSourceListener : public ISourceBufferListener
    {
    public:
        TSharedRef<FPCMBuffer, ESPMode::ThreadSafe> Buffer;
        explicit FSourceListener(TSharedRef<FPCMBuffer, ESPMode::ThreadSafe> InBuffer) : Buffer(InBuffer) {}
        virtual void OnNewBuffer(const FOnNewBufferParams& P) override { Buffer->Push(P.AudioData, P.NumSamples, P.NumChannels, P.SampleRate); }
        virtual void OnSourceReleased(int32) override {}
    };
    class FSubmixListener : public ISubmixBufferListener
    {
    public:
        TSharedRef<FPCMBuffer, ESPMode::ThreadSafe> Buffer;
        explicit FSubmixListener(TSharedRef<FPCMBuffer, ESPMode::ThreadSafe> InBuffer) : Buffer(InBuffer) {}
        virtual void OnNewSubmixBuffer(const USoundSubmix*, float* Data, int32 Count, int32 Channels, int32 Rate, double) override { Buffer->Push(Data, Count, Channels, Rate); }
    };
}

struct FULipSyncInputState
{
    TSharedRef<FPCMBuffer, ESPMode::ThreadSafe> Buffer = MakeShared<FPCMBuffer, ESPMode::ThreadSafe>();
    TSharedPtr<FSourceListener, ESPMode::ThreadSafe> SourceListener;
    TSharedPtr<FSubmixListener, ESPMode::ThreadSafe> SubmixListener;
    TWeakObjectPtr<UAudioComponent> Source;
    TWeakObjectPtr<USoundSubmix> Submix;
    FAudioDeviceHandle AudioDevice;
    TUniquePtr<Audio::FAudioCapture> Capture;
    FULipSyncAnalysisSettings Settings;
    TFuture<FULipSyncResult> Work;
    bool bSettingsValid = false;
    uint64 SettingsRevision = 0, WorkRevision = 0;
    ~FULipSyncInputState()
    {
        if (Capture) Capture->AbortStream();
        if (Source.IsValid() && Source->GetSourceBufferListener() == SourceListener) Source->SetSourceBufferListener(nullptr, false);
        if (AudioDevice.IsValid() && Submix.IsValid() && SubmixListener) AudioDevice->UnregisterSubmixBufferListener(SubmixListener.ToSharedRef(), *Submix.Get());
        // Work owns only PCM/settings; it may safely finish after this state is released.
    }
};

UULipSyncComponent::UULipSyncComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
    bTickInEditor = true;
}

void UULipSyncComponent::BeginPlay()
{
    Super::BeginPlay();
    if (bAnalyzeAudioSourceOnBeginPlay && AudioSource) StartAudioSource(AudioSource);
}

void UULipSyncComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopInput(); StopBaked(); Super::EndPlay(Reason);
}

void UULipSyncComponent::OnUnregister()
{
    StopInput(); StopBaked(); Super::OnUnregister();
}

bool UULipSyncComponent::RefreshProfile()
{
    if (!Input) Input = MakeShared<FULipSyncInputState, ESPMode::ThreadSafe>();
    ++Input->SettingsRevision;
    Input->bSettingsValid = Profile && FULipSyncAnalysisSettings::FromProfile(*Profile, Input->Settings, LastError);
    if (!Profile) LastError = TEXT("Assign a uLipSync Profile.");
    if (Input->bSettingsValid)
    {
        FScopeLock Lock(&Input->Buffer->Mutex);
        Input->Buffer->WindowSamples = Input->Settings.SampleCount;
        Input->Buffer->TargetRate = Input->Settings.TargetSampleRate;
        Input->Buffer->Ring.Reset(); Input->Buffer->bDirty = false;
    }
    return Input->bSettingsValid;
}

bool UULipSyncComponent::StartAudioSource(UAudioComponent* Source, bool bMuteOutput)
{
    if (!Source) { LastError = TEXT("Audio source is null."); return false; }
    if (Source->IsPlaying()) { LastError = TEXT("Attach uLipSync before AudioComponent.Play (disable Auto Activate)."); return false; }
    if (Source->GetSourceBufferListener() && (!Input || Source->GetSourceBufferListener() != Input->SourceListener))
    {
        LastError = TEXT("Audio source already has another buffer listener."); return false;
    }
    StopInput(); StopBaked();
    if (!RefreshProfile()) return false;
    Input->Source = Source;
    Input->SourceListener = MakeShared<FSourceListener, ESPMode::ThreadSafe>(Input->Buffer);
    Source->SetSourceBufferListener(Input->SourceListener, bMuteOutput);
    AudioSource = Source;
    return true;
}

bool UULipSyncComponent::StartSubmix(USoundSubmix* Submix)
{
    if (!Submix || !GetWorld() || !GetWorld()->GetAudioDevice().IsValid()) { LastError = TEXT("Submix or world audio device unavailable."); return false; }
    StopInput(); StopBaked();
    if (!RefreshProfile()) return false;
    Input->Submix = Submix;
    Input->AudioDevice = GetWorld()->GetAudioDevice();
    Input->SubmixListener = MakeShared<FSubmixListener, ESPMode::ThreadSafe>(Input->Buffer);
    Input->AudioDevice->RegisterSubmixBufferListener(Input->SubmixListener.ToSharedRef(), *Submix);
    return true;
}

bool UULipSyncComponent::StartMicrophone(int32 DeviceIndex)
{
    StopInput(); StopBaked();
    if (!RefreshProfile()) return false;
    Input->Capture = MakeUnique<Audio::FAudioCapture>();
    Audio::FAudioCaptureDeviceParams Params;
    Params.DeviceIndex = DeviceIndex;
    const auto Buffer = Input->Buffer;
    if (!Input->Capture->OpenAudioCaptureStream(Params, [Buffer](const void* Data, int32 Frames, int32 Channels, int32 Rate, double, bool)
        { Buffer->Push(static_cast<const float*>(Data), Frames * Channels, Channels, Rate); }, 1024) || !Input->Capture->StartStream())
    {
        LastError = TEXT("Cannot start microphone. Check device index and Windows microphone access.");
        Input.Reset(); return false;
    }
    return true;
}

TArray<FString> UULipSyncComponent::GetMicrophoneDevices()
{
    Audio::FAudioCapture Capture;
    TArray<Audio::FCaptureDeviceInfo> Devices;
    Capture.GetCaptureDevicesAvailable(Devices);
    TArray<FString> Names;
    for (const auto& Device : Devices) Names.Add(Device.DeviceName);
    return Names;
}

bool UULipSyncComponent::SubmitPCM(const TArray<float>& PCM, int32 Rate, int32 Channels)
{
    if (Channels < 1 || Channels > 32 || Rate < 8000 || Rate > 192000 || PCM.IsEmpty() || PCM.Num() % Channels)
    {
        LastError = TEXT("Invalid interleaved PCM."); return false;
    }
    if ((!Input || !Input->bSettingsValid) && !RefreshProfile()) return false;
    Input->Buffer->Push(PCM.GetData(), PCM.Num(), Channels, Rate);
    return true;
}

void UULipSyncComponent::StopInput()
{
    Input.Reset(); AnalysisTimer = 0; InputIdleTime = 0;
    if (!bSequencerControlled) ApplyResult(FULipSyncResult());
}

bool UULipSyncComponent::CalibratePhoneme(int32 Index)
{
    if (!Profile || Result.RawVolume < 1.e-8f || !Profile->AddCalibrationSample(Index, Result.MFCC)) return false;
    return RefreshProfile();
}

void UULipSyncComponent::ApplyResult(const FULipSyncResult& NewResult)
{
    Result = NewResult;
    OnLipSyncUpdated.Broadcast(Result);
}

float UULipSyncComponent::GetPhonemeWeight(FName Name, bool bMultiplyVolume) const
{
    return Result.PhonemeRatios.FindRef(Name) * (bMultiplyVolume ? Result.Volume : 1.f);
}

bool UULipSyncComponent::PlayBaked(UULipSyncBakedData* Data, bool bPlaySound, bool bLoop, float StartTime)
{
    if (!Data || Data->Frames.IsEmpty() || Data->Duration <= 0 || !FMath::IsFinite(StartTime)) return false;
    StopInput(); StopBaked();
    PlayingData = Data; bLoopPlayback = bLoop; bPlaybackPaused = false;
    PlaybackTime = FMath::Clamp(StartTime, 0.f, Data->Duration);
    if (bPlaySound && Data->Sound && GetWorld())
    {
        PlaybackAudio = UGameplayStatics::CreateSound2D(this, Data->Sound, 1.f, 1.f, PlaybackTime, nullptr, false, false);
        if (PlaybackAudio) PlaybackAudio->Play(PlaybackTime);
    }
    ApplyResult(Data->Evaluate(PlaybackTime));
    return true;
}

void UULipSyncComponent::StopBaked()
{
    if (PlaybackAudio) { PlaybackAudio->Stop(); PlaybackAudio->DestroyComponent(); PlaybackAudio = nullptr; }
    PlayingData = nullptr; bPlaybackPaused = false;
    if (!bSequencerControlled) ApplyResult(FULipSyncResult());
}

void UULipSyncComponent::SeekBaked(float Time)
{
    if (!PlayingData || !FMath::IsFinite(Time)) return;
    PlaybackTime = FMath::Clamp(Time, 0.f, PlayingData->Duration);
    if (PlaybackAudio) { PlaybackAudio->Play(PlaybackTime); PlaybackAudio->SetPaused(bPlaybackPaused); }
    if (!bSequencerControlled) ApplyResult(PlayingData->Evaluate(PlaybackTime));
}

void UULipSyncComponent::SetBakedPaused(bool bPaused)
{
    bPlaybackPaused = bPaused;
    if (PlaybackAudio) PlaybackAudio->SetPaused(bPaused);
}

void UULipSyncComponent::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Dt, TickType, TickFunction);
    if (bSequencerControlled) return;
    if (PlayingData)
    {
        if (!bPlaybackPaused) PlaybackTime += Dt;
        if (PlaybackTime >= PlayingData->Duration)
        {
            if (!bLoopPlayback) { StopBaked(); return; }
            PlaybackTime = FMath::Fmod(PlaybackTime, PlayingData->Duration);
            if (PlaybackAudio) PlaybackAudio->Play(PlaybackTime);
        }
        ApplyResult(PlayingData->Evaluate(PlaybackTime));
        return;
    }
    if (!Input || !Input->bSettingsValid) return;
    InputIdleTime += Dt;
    if (Input->Work.IsValid())
    {
        if (!Input->Work.IsReady()) return;
        const auto CurrentInput = Input;
        const FULipSyncResult Completed = Input->Work.Consume();
        if (Input->SettingsRevision == Input->WorkRevision) ApplyResult(Completed);
        if (Input != CurrentInput || !Input->bSettingsValid || bSequencerControlled) return;
    }
    AnalysisTimer += Dt;
    if (AnalysisTimer < 1.f / FMath::Clamp(AnalysisRate, 1.f, 120.f)) return;
    AnalysisTimer = 0;
    TArray<float> PCM;
    int32 Rate = 0;
    if (Input->Buffer->Read(PCM, Rate))
    {
        InputIdleTime = 0;
        Input->WorkRevision = Input->SettingsRevision;
        Input->Work = Async(EAsyncExecution::ThreadPool, [PCM = MoveTemp(PCM), Rate, Settings = Input->Settings]()
            { return ULipSync::Analyze(PCM, Rate, Settings); });
    }
    else if (InputIdleTime > .15f && Result.RawVolume > 0) ApplyResult(FULipSyncResult());
}
