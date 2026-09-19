#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ULipSyncTypes.h"
#include "ULipSyncEditorLibrary.generated.h"

class UULipSyncProfile;
class UULipSyncBakedData;
class USoundWave;
class UAnimSequence;
class USkeleton;
class ULevelSequence;
class AActor;
class UULipSyncSection;

UCLASS()
class ULIPSYNCEDITOR_API UULipSyncEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="uLipSync|Editor")
	static bool BakeSound(UULipSyncBakedData* Data, FString& Error);
	UFUNCTION(BlueprintCallable, Category="uLipSync|Editor")
	static bool CalibrateFromSound(UULipSyncProfile* Profile, int32 PhonemeIndex, USoundWave* Sound, float StartTime,
	                               float Duration, FString& Error);
	UFUNCTION(BlueprintCallable, Category="uLipSync|Editor")
	static UAnimSequence* ExportAnimation(UULipSyncBakedData* Data, USkeleton* Skeleton,
	                                      const TArray<FULipSyncMorphMapping>& Mappings, const FString& PackagePath,
	                                      float Smoothness, bool bBlendPhonemes, FString& Error);
	/** Adds matching lip-sync and audio sections at the same start time. */
	UFUNCTION(BlueprintCallable, Category="uLipSync|Editor")
	static UULipSyncSection* AddToSequence(ULevelSequence* Sequence, AActor* Actor, UULipSyncBakedData* Data,
	                                       float StartTime, bool bAddAudio, FString& Error);
	static bool ReadSoundPCM(USoundWave* Sound, TArray<float>& PCM, int32& SampleRate, int32& Channels, FString& Error);
};
