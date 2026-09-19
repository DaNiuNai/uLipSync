// Port of hecomi/uLipSync (MIT). See LICENSE.md.
#pragma once

#include "CoreMinimal.h"
#include "ULipSyncTypes.generated.h"

UENUM(BlueprintType)
enum class EULipSyncCompareMethod : uint8 { L1Norm, L2Norm, CosineSimilarity };

USTRUCT(BlueprintType)
struct ULIPSYNC_API FULipSyncMFCC
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    TArray<float> Values;
};

USTRUCT(BlueprintType)
struct ULIPSYNC_API FULipSyncPhoneme
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    FName Name;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    TArray<FULipSyncMFCC> Samples;
};

USTRUCT(BlueprintType)
struct ULIPSYNC_API FULipSyncResult
{
    GENERATED_BODY()
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync")
    FName Phoneme;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync")
    float Volume = 0;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync")
    float RawVolume = 0;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync")
    TMap<FName, float> PhonemeRatios;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync")
    TArray<float> MFCC;

    void UpdateDerived(float MinLogVolume = -2.5f, float MaxLogVolume = -1.5f);
};

USTRUCT(BlueprintType)
struct ULIPSYNC_API FULipSyncMorphMapping
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    FName Phoneme;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync")
    FName MorphTarget;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync", meta=(ClampMin="0", ClampMax="1"))
    float MaxWeight = 1;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FULipSyncUpdate, const FULipSyncResult&, Result);
