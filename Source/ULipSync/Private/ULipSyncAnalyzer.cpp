// Algorithm adapted from hecomi/uLipSync, Copyright (c) 2021 hecomi, MIT.
#include "ULipSyncAnalyzer.h"
#include "ULipSyncProfile.h"

void FULipSyncResult::UpdateDerived(float MinLogVolume, float MaxLogVolume)
{
    RawVolume = FMath::IsFinite(RawVolume) ? FMath::Max(0.f, RawVolume) : 0.f;
    Volume = RawVolume > 0 ? FMath::Clamp((FMath::LogX(10.f, RawVolume) - MinLogVolume) / FMath::Max(MaxLogVolume - MinLogVolume, 1.e-4f), 0.f, 1.f) : 0.f;
    Phoneme = NAME_None;
    float Best = 0;
    for (const auto& Pair : PhonemeRatios) if (Pair.Value > Best) { Best = Pair.Value; Phoneme = Pair.Key; }
}

bool FULipSyncAnalysisSettings::FromProfile(const UULipSyncProfile& Profile, FULipSyncAnalysisSettings& Out, FString& Error)
{
    if (!Profile.Validate(Error)) return false;
    Out = FULipSyncAnalysisSettings();
    Out.TargetSampleRate = Profile.TargetSampleRate;
    Out.SampleCount = Profile.SampleCount;
    Out.MelChannels = Profile.MelFilterBankChannels;
    Out.CompareMethod = Profile.CompareMethod;
    Out.Means.Init(0, 12);
    Out.StandardDeviations.Init(1, 12);
    int32 Total = 0;
    for (const auto& Phoneme : Profile.Phonemes)
    {
        if (Phoneme.Samples.IsEmpty()) continue;
        Out.Names.Add(Phoneme.Name);
        TArray<float> Average;
        Average.Init(0, 12);
        const int32 Start = FMath::Max(0, Phoneme.Samples.Num() - Profile.CalibrationHistory);
        for (int32 S = Start; S < Phoneme.Samples.Num(); ++S)
        {
            ++Total;
            for (int32 I = 0; I < 12; ++I)
            {
                Average[I] += Phoneme.Samples[S].Values[I];
                Out.Means[I] += Phoneme.Samples[S].Values[I];
            }
        }
        for (float& Value : Average) Value /= Phoneme.Samples.Num() - Start;
        Out.References.Add(MoveTemp(Average));
    }
    if (!Profile.bUseStandardization || Total == 0) { Out.Means.Init(0, 12); return true; }
    for (float& Value : Out.Means) Value /= Total;
    Out.StandardDeviations.Init(0, 12);
    for (const auto& Phoneme : Profile.Phonemes)
        for (int32 S = FMath::Max(0, Phoneme.Samples.Num() - Profile.CalibrationHistory); S < Phoneme.Samples.Num(); ++S)
            for (int32 I = 0; I < 12; ++I) Out.StandardDeviations[I] += FMath::Square(Phoneme.Samples[S].Values[I] - Out.Means[I]);
    for (float& Value : Out.StandardDeviations) Value = FMath::Max(FMath::Sqrt(Value / Total), 1.e-6f);
    return true;
}

int32 ULipSync::InputWindowSize(int32 SampleRate, const FULipSyncAnalysisSettings& Settings)
{
    return SampleRate > 0 && Settings.TargetSampleRate > 0 ? FMath::CeilToInt(static_cast<double>(Settings.SampleCount) * SampleRate / Settings.TargetSampleRate) : 0;
}

FULipSyncResult ULipSync::Analyze(TConstArrayView<float> Mono, int32 SampleRate, const FULipSyncAnalysisSettings& Settings)
{
    FULipSyncResult Result;
    Result.MFCC.Init(0, 12);
    const int32 N = Settings.SampleCount;
    if (SampleRate < 8000 || SampleRate > 192000 || Settings.TargetSampleRate < 8000 || Settings.TargetSampleRate > 48000
        || N < 64 || N > 8192 || !FMath::IsPowerOfTwo(N) || Settings.MelChannels < 13 || Settings.MelChannels > 128
        || Settings.Means.Num() != 12 || Settings.StandardDeviations.Num() != 12) return Result;
    const int32 Window = InputWindowSize(SampleRate, Settings);
    TArray<float> Input;
    Input.Init(0, Window);
    const int32 Count = FMath::Min(Mono.Num(), Window);
    double SumSquares = 0;
    for (int32 I = 0; I < Count; ++I)
    {
        const float V = Mono[Mono.Num() - Count + I];
        const float Safe = FMath::IsFinite(V) ? FMath::Clamp(V, -1.f, 1.f) : 0.f;
        Input[Window - Count + I] = Safe;
        SumSquares += static_cast<double>(Safe) * Safe;
    }
    Result.RawVolume = FMath::Sqrt(SumSquares / Window);
    if (Result.RawVolume < 1.e-10f) return Result;

    // Preserve upstream's even-length sinc FIR added to the original buffer.
    const TArray<float> Original = Input;
    const float Cutoff = (Settings.TargetSampleRate * .5f - 500.f) / SampleRate;
    int32 Taps = FMath::RoundToInt(3.1f * SampleRate / 500.f);
    if ((Taps + 1) % 2 == 0) ++Taps;
    for (int32 J = 0; J < Taps; ++J)
    {
        const float Angle = 2.f * PI * Cutoff * (J - (Taps - 1) * .5f);
        const float B = FMath::IsNearlyZero(Angle) ? 2.f * Cutoff : 2.f * Cutoff * FMath::Sin(Angle) / Angle;
        for (int32 I = J; I < Window; ++I) Input[I] += B * Original[I - J];
    }
    TArray<float> Re, Im;
    Re.SetNumUninitialized(N);
    Im.Init(0, N);
    const double Ratio = static_cast<double>(SampleRate) / Settings.TargetSampleRate;
    for (int32 I = 0; I < N; ++I)
    {
        // Upstream DownSample2 selects floor(position); retain that for profile compatibility.
        Re[I] = Input[FMath::Min(FMath::FloorToInt(I * Ratio), Window - 1)];
    }
    for (int32 I = N - 1; I > 0; --I) Re[I] -= .97f * Re[I - 1];
    float Peak = 0;
    for (int32 I = 0; I < N; ++I)
    {
        Re[I] *= .54f - .46f * FMath::Cos(2.f * PI * I / (N - 1));
        Peak = FMath::Max(Peak, FMath::Abs(Re[I]));
    }
    if (Peak > 1.e-10f) for (float& V : Re) V /= Peak;
    // Iterative radix-2 FFT avoids the original recursive temporary allocations.
    for (int32 I = 1, J = 0; I < N; ++I)
    {
        int32 Bit = N >> 1;
        for (; J & Bit; Bit >>= 1) J ^= Bit;
        J ^= Bit;
        if (I < J) Swap(Re[I], Re[J]);
    }
    for (int32 Length = 2; Length <= N; Length <<= 1)
        for (int32 Base = 0; Base < N; Base += Length)
            for (int32 J = 0; J < Length / 2; ++J)
            {
                const float Angle = -2.f * PI * J / Length;
                const int32 A = Base + J, B = A + Length / 2;
                const float Real = FMath::Cos(Angle) * Re[B] - FMath::Sin(Angle) * Im[B];
                const float Imag = FMath::Sin(Angle) * Re[B] + FMath::Cos(Angle) * Im[B];
                Re[B] = Re[A] - Real; Im[B] = Im[A] - Imag;
                Re[A] += Real; Im[A] += Imag;
            }
    for (int32 I = 0; I < N; ++I) Re[I] = FMath::Sqrt(Re[I] * Re[I] + Im[I] * Im[I]);
    TArray<float> Mel;
    Mel.SetNumUninitialized(Settings.MelChannels);
    const float Df = static_cast<float>(Settings.TargetSampleRate) / N;
    const float DMel = 1127.f * FMath::Loge(Settings.TargetSampleRate * .5f / 700.f + 1.f) / (Settings.MelChannels + 1);
    const auto Hz = [](float V) { return 700.f * (FMath::Exp(V / 1127.f) - 1.f); };
    for (int32 M = 0; M < Mel.Num(); ++M)
    {
        const float Begin = Hz(DMel * M), Center = Hz(DMel * (M + 1)), End = Hz(DMel * (M + 2));
        const int32 CenterBin = FMath::RoundToInt(Center / Df);
        float Sum = 0;
        for (int32 I = FMath::CeilToInt(Begin / Df) + 1; I <= FMath::Min(FMath::FloorToInt(End / Df), N / 2); ++I)
        {
            float A = I < CenterBin ? (Df * I - Begin) / (Center - Begin) : (End - Df * I) / (End - Center);
            Sum += A / ((End - Begin) * .5f) * Re[I];
        }
        Mel[M] = 10.f * FMath::LogX(10.f, FMath::Max(Sum, 1.e-20f));
    }
    for (int32 C = 1; C <= 12; ++C)
        for (int32 M = 0; M < Mel.Num(); ++M) Result.MFCC[C - 1] += Mel[M] * FMath::Cos((M + .5f) * C * PI / Mel.Num());

    // Evaluate in log space to prevent sharp cosine / distance scores from underflowing.
    TArray<double> LogScores;
    double Maximum = -DBL_MAX;
    for (const auto& Reference : Settings.References)
    {
        if (Reference.Num() != 12) return Result;
        double Distance = 0, Dot = 0, XNorm = 0, YNorm = 0;
        for (int32 I = 0; I < 12; ++I)
        {
            const double SD = FMath::Max(Settings.StandardDeviations[I], 1.e-6f);
            const double X = (Result.MFCC[I] - Settings.Means[I]) / SD;
            const double Y = (Reference[I] - Settings.Means[I]) / SD;
            Distance += Settings.CompareMethod == EULipSyncCompareMethod::L1Norm ? FMath::Abs(X - Y) : (X - Y) * (X - Y);
            Dot += X * Y; XNorm += X * X; YNorm += Y * Y;
        }
        double Score;
        if (Settings.CompareMethod == EULipSyncCompareMethod::CosineSimilarity)
        {
            const double Similarity = XNorm * YNorm > 1.e-20 ? FMath::Clamp(Dot / FMath::Sqrt(XNorm * YNorm), 0., 1.) : 0.;
            Score = Similarity > 0 ? 100. * FMath::Loge(Similarity) : -DBL_MAX;
        }
        else
        {
            Distance /= 12;
            if (Settings.CompareMethod == EULipSyncCompareMethod::L2Norm) Distance = FMath::Sqrt(Distance);
            Score = -Distance * FMath::Loge(10.);
        }
        Maximum = FMath::Max(Maximum, Score);
        LogScores.Add(Score);
    }
    if (Maximum > -DBL_MAX && Settings.Names.Num() == LogScores.Num())
    {
        double Total = 0;
        for (double& Score : LogScores) { Score = FMath::Exp(Score - Maximum); Total += Score; }
        for (int32 I = 0; I < LogScores.Num(); ++I) Result.PhonemeRatios.FindOrAdd(Settings.Names[I]) += LogScores[I] / Total;
    }
    Result.UpdateDerived();
    return Result;
}
