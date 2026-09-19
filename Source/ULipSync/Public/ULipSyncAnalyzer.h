#pragma once

#include "CoreMinimal.h"
#include "ULipSyncTypes.h"

class UULipSyncProfile;

/** Value-only snapshot: workers never access UObjects. */
struct ULIPSYNC_API FULipSyncAnalysisSettings
{
	int32 TargetSampleRate = 16000;
	int32 SampleCount = 1024;
	int32 MelChannels = 30;
	EULipSyncCompareMethod CompareMethod = EULipSyncCompareMethod::L2Norm;
	TArray<FName> Names;
	TArray<TArray<float>> References;
	TArray<float> Means;
	TArray<float> StandardDeviations;

	static bool FromProfile(const UULipSyncProfile& Profile, FULipSyncAnalysisSettings& Out, FString& Error);
};

namespace ULipSync
{
	/** Input is chronological mono PCM, oldest sample first. */
	ULIPSYNC_API FULipSyncResult Analyze(TConstArrayView<float> Mono, int32 SampleRate,
	                                     const FULipSyncAnalysisSettings& Settings);
	ULIPSYNC_API int32 InputWindowSize(int32 SampleRate, const FULipSyncAnalysisSettings& Settings);
}
