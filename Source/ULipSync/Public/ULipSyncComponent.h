#pragma once
#include "Components/ActorComponent.h"
#include "ULipSyncTypes.h"
#include "ULipSyncComponent.generated.h"

class UAudioComponent;
class USoundSubmix;
class UULipSyncProfile;
class UULipSyncBakedData;
struct FULipSyncInputState;

/** Analysis and result publisher. All Blueprint calls/events are game-thread only. */
UCLASS(ClassGroup=(Audio), meta=(BlueprintSpawnableComponent), BlueprintType)
class ULIPSYNC_API UULipSyncComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UULipSyncComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    TObjectPtr<UULipSyncProfile> Profile;
    /** Attach before AudioComponent.Play. Disable its Auto Activate when configuring in a Blueprint. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    TObjectPtr<UAudioComponent> AudioSource;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    bool bAnalyzeAudioSourceOnBeginPlay = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync", meta=(ClampMin="1", ClampMax="120"))
    float AnalysisRate = 60;
    UPROPERTY(BlueprintReadOnly, Transient, Category="uLipSync")
    FULipSyncResult Result;
    UPROPERTY(BlueprintAssignable, Category="uLipSync")
    FULipSyncUpdate OnLipSyncUpdated;
    UPROPERTY(BlueprintReadOnly, Transient, Category="uLipSync")
    FString LastError;

    UFUNCTION(BlueprintCallable, Category="uLipSync|Input")
    bool StartAudioSource(UAudioComponent* Source, bool bMuteOutput = false);
    /** Explicit submix; no implicit master-output recording. */
    UFUNCTION(BlueprintCallable, Category="uLipSync|Input")
    bool StartSubmix(USoundSubmix* Submix);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Input")
    bool StartMicrophone(int32 DeviceIndex = -1);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Input")
    static TArray<FString> GetMicrophoneDevices();
    UFUNCTION(BlueprintCallable, Category="uLipSync|Input")
    bool SubmitPCM(const TArray<float>& InterleavedPCM, int32 SampleRate, int32 Channels = 1);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Input")
    void StopInput();
    UFUNCTION(BlueprintCallable, Category="uLipSync|Calibration")
    bool RefreshProfile();
    UFUNCTION(BlueprintCallable, Category="uLipSync|Calibration")
    bool CalibratePhoneme(int32 PhonemeIndex);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Playback")
    bool PlayBaked(UULipSyncBakedData* Data, bool bPlaySound = true, bool bLoop = false, float StartTime = 0);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Playback")
    void StopBaked();
    UFUNCTION(BlueprintCallable, Category="uLipSync|Playback")
    void SeekBaked(float TimeSeconds);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Playback")
    void SetBakedPaused(bool bPaused);
    UFUNCTION(BlueprintCallable, Category="uLipSync")
    void ApplyResult(const FULipSyncResult& NewResult);
    UFUNCTION(BlueprintPure, Category="uLipSync")
    float GetPhonemeWeight(FName Phoneme, bool bMultiplyVolume = true) const;

    // Sequencer takes precedence over live / baked evaluation while its sections are active.
    void SetSequencerControlled(bool bControlled) { bSequencerControlled = bControlled; }
    bool IsSequencerControlled() const { return bSequencerControlled; }
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnUnregister() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
private:
    TSharedPtr<FULipSyncInputState, ESPMode::ThreadSafe> Input;
    UPROPERTY(Transient) TObjectPtr<UULipSyncBakedData> PlayingData;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> PlaybackAudio;
    float PlaybackTime = 0;
    float AnalysisTimer = 0;
    float InputIdleTime = 0;
    bool bLoopPlayback = false;
    bool bPlaybackPaused = false;
    bool bSequencerControlled = false;
};
