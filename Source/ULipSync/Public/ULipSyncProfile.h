#pragma once

#include "Engine/DataAsset.h"
#include "ULipSyncTypes.h"
#include "ULipSyncProfile.generated.h"

/** Calibration assets use the same 12 MFCC coefficients and JSON schema as Unity uLipSync. */
UCLASS(BlueprintType)
class ULIPSYNC_API UULipSyncProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analysis", meta=(ClampMin="8000", ClampMax="48000"))
    int32 TargetSampleRate = 16000;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analysis", meta=(ClampMin="64", ClampMax="8192"))
    int32 SampleCount = 1024;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analysis", meta=(ClampMin="13", ClampMax="128"))
    int32 MelFilterBankChannels = 30;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Calibration", meta=(ClampMin="1", ClampMax="256"))
    int32 CalibrationHistory = 16;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analysis")
    bool bUseStandardization = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Analysis")
    EULipSyncCompareMethod CompareMethod = EULipSyncCompareMethod::L2Norm;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Calibration")
    TArray<FULipSyncPhoneme> Phonemes;

    UFUNCTION(BlueprintCallable, Category="uLipSync|Profile")
    bool Validate(FString& Error) const;
    UFUNCTION(BlueprintCallable, Category="uLipSync|Profile")
    bool AddCalibrationSample(int32 PhonemeIndex, const TArray<float>& MFCC);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Profile")
    bool ImportJson(const FString& Json, FString& Error);
    UFUNCTION(BlueprintPure, Category="uLipSync|Profile")
    FString ExportJson() const;
    UFUNCTION(BlueprintCallable, Category="uLipSync|Profile")
    bool ImportJsonFile(const FString& Filename, FString& Error);
    UFUNCTION(BlueprintCallable, Category="uLipSync|Profile")
    bool ExportJsonFile(const FString& Filename) const;
};
