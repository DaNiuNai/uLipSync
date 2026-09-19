#pragma once
#include "Engine/DataAsset.h"
#include "ULipSyncTypes.h"
#include "ULipSyncBakedData.generated.h"

class USoundWave;
class UULipSyncProfile;
class USkeleton;

USTRUCT(BlueprintType)
struct ULIPSYNC_API FULipSyncBakedFrame
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    float RawVolume = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    TMap<FName, float> PhonemeRatios;
};

UCLASS(BlueprintType)
class ULIPSYNC_API UULipSyncBakedData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bake")
    TObjectPtr<UULipSyncProfile> Profile;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bake")
    TObjectPtr<USoundWave> Sound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bake", meta=(ClampMin="1", ClampMax="240"))
    int32 FramesPerSecond = 60;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Bake")
    float Duration = 0;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Bake")
    TArray<FULipSyncBakedFrame> Frames;
#if WITH_EDITORONLY_DATA
    UPROPERTY(EditAnywhere, Category="Animation Export") TObjectPtr<USkeleton> ExportSkeleton;
    UPROPERTY(EditAnywhere, Category="Animation Export") TArray<FULipSyncMorphMapping> ExportMappings;
    UPROPERTY(EditAnywhere, Category="Animation Export") FString ExportPackagePath = TEXT("/Game/LipSync/AS_LipSync");
    UPROPERTY(EditAnywhere, Category="Animation Export", meta=(ClampMin="0", ClampMax="0.3")) float ExportSmoothness = .05f;
    UPROPERTY(EditAnywhere, Category="Animation Export") bool bExportBlendPhonemes = false;
#endif
    UFUNCTION(BlueprintPure, Category="uLipSync|Bake")
    FULipSyncResult Evaluate(float TimeSeconds) const;
    /** Also usable for runtime PCM from TTS or other decoders. */
    UFUNCTION(BlueprintCallable, Category="uLipSync|Bake")
    bool BakePCM(const TArray<float>& InterleavedPCM, int32 SampleRate, int32 Channels, FString& Error);
};
