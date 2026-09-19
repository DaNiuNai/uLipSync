#include "ULipSyncBakedData.h"
#include "ULipSyncAnalyzer.h"
#include "ULipSyncProfile.h"

FULipSyncResult UULipSyncBakedData::Evaluate(float Time) const
{
    FULipSyncResult Result;
    if (!FMath::IsFinite(Time) || Time < 0 || Time >= Duration || Frames.IsEmpty() || FramesPerSecond <= 0) return Result;
    const float Position = Time * FramesPerSecond;
    const int32 I = FMath::Clamp(FMath::FloorToInt(Position), 0, Frames.Num() - 1);
    const int32 J = FMath::Min(I + 1, Frames.Num() - 1);
    const float Alpha = FMath::Clamp(Position - I, 0.f, 1.f);
    Result.RawVolume = FMath::Lerp(Frames[I].RawVolume, Frames[J].RawVolume, Alpha);
    for (const auto& Pair : Frames[I].PhonemeRatios) Result.PhonemeRatios.Add(Pair.Key, Pair.Value * (1 - Alpha));
    for (const auto& Pair : Frames[J].PhonemeRatios) Result.PhonemeRatios.FindOrAdd(Pair.Key) += Pair.Value * Alpha;
    Result.UpdateDerived();
    return Result;
}

bool UULipSyncBakedData::BakePCM(const TArray<float>& PCM, int32 Rate, int32 Channels, FString& Error)
{
    FULipSyncAnalysisSettings Settings;
    if (!Profile) { Error = TEXT("Set a calibration profile before baking."); return false; }
    if (!FULipSyncAnalysisSettings::FromProfile(*Profile, Settings, Error)) return false;
    if (Rate < 8000 || Rate > 192000 || Channels < 1 || Channels > 32 || PCM.IsEmpty() || PCM.Num() % Channels != 0 || FramesPerSecond < 1 || FramesPerSecond > 240)
    {
        Error = TEXT("Invalid PCM rate, channel count, length or bake frame rate."); return false;
    }
    const int32 TotalSamples = PCM.Num() / Channels;
    const float NewDuration = static_cast<float>(TotalSamples) / Rate;
    const int32 FrameCount = FMath::CeilToInt(NewDuration * FramesPerSecond) + 1;
    const int32 Window = ULipSync::InputWindowSize(Rate, Settings);
    TArray<FULipSyncBakedFrame> NewFrames;
    NewFrames.Reserve(FrameCount);
    TArray<float> Mono;
    Mono.SetNumUninitialized(Window);
    for (int32 Frame = 0; Frame < FrameCount; ++Frame)
    {
        // Sample at the exact frame time; independent of audio callback size and fractional rate.
        const int64 End = FMath::Min<int64>(FMath::RoundToInt64(static_cast<double>(Frame) * Rate / FramesPerSecond), TotalSamples);
        for (int32 I = 0; I < Window; ++I)
        {
            const int64 Index = End - Window + I;
            Mono[I] = Index >= 0 ? PCM[Index * Channels] : 0.f; // Unity analyzes channel zero.
        }
        const auto Result = ULipSync::Analyze(Mono, Rate, Settings);
        FULipSyncBakedFrame& BakedFrame = NewFrames.AddDefaulted_GetRef();
        BakedFrame.RawVolume = Result.RawVolume;
        BakedFrame.PhonemeRatios = Result.PhonemeRatios;
    }
    Modify();
    Duration = NewDuration;
    Frames = MoveTemp(NewFrames);
    Error.Reset();
    return true;
}
