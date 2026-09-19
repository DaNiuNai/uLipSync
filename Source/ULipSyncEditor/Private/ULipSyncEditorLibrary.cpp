#include "ULipSyncEditorLibrary.h"
#include "ULipSyncAnalyzer.h"
#include "ULipSyncBakedData.h"
#include "ULipSyncProfile.h"
#include "ULipSyncDriverComponent.h"
#include "ULipSyncComponent.h"
#include "ULipSyncSequencer.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/CurveIdentifier.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "GameFramework/Actor.h"
#include "LevelSequence.h"
#include "Misc/PackageName.h"
#include "MovieScene.h"
#include "Sections/MovieSceneAudioSection.h"
#include "Sound/SoundWave.h"
#include "Tracks/MovieSceneAudioTrack.h"
#include "UObject/Package.h"

bool UULipSyncEditorLibrary::ReadSoundPCM(USoundWave* Sound, TArray<float>& PCM, int32& Rate, int32& Channels,
                                          FString& Error)
{
	TArray<uint8> Bytes;
	uint32 SampleRate = 0;
	uint16 ChannelCount = 0;
	if (!Sound || !Sound->GetImportedSoundWaveData(Bytes, SampleRate, ChannelCount) || Bytes.IsEmpty() || !ChannelCount
		|| Bytes.Num() % (sizeof(int16) * ChannelCount))
	{
		Error = TEXT("Cannot read imported PCM16 SoundWave data. Import a WAV audio asset first.");
		return false;
	}
	Rate = SampleRate;
	Channels = ChannelCount;
	PCM.SetNumUninitialized(Bytes.Num() / sizeof(int16));
	for (int32 I = 0; I < PCM.Num(); ++I)
	{
		int16 Sample;
		FMemory::Memcpy(&Sample, Bytes.GetData() + I * sizeof(int16), sizeof(int16));
		PCM[I] = Sample / 32768.f;
	}
	Error.Reset();
	return true;
}

bool UULipSyncEditorLibrary::BakeSound(UULipSyncBakedData* Data, FString& Error)
{
	if (!Data)
	{
		Error = TEXT("Baked data is null.");
		return false;
	}
	TArray<float> PCM;
	int32 Rate, Channels;
	if (!ReadSoundPCM(Data->Sound, PCM, Rate, Channels, Error) || !Data->BakePCM(PCM, Rate, Channels, Error)) return
		false;
	Data->MarkPackageDirty();
	return true;
}

bool UULipSyncEditorLibrary::CalibrateFromSound(UULipSyncProfile* Profile, int32 Index, USoundWave* Sound, float Start,
                                                float Duration, FString& Error)
{
	if (!Profile || !Profile->Phonemes.IsValidIndex(Index) || !FMath::IsFinite(Start) || !FMath::IsFinite(Duration) ||
		Start < 0 || Duration <= 0)
	{
		Error = TEXT("Choose a valid phoneme, nonnegative start and positive calibration duration.");
		return false;
	}
	FULipSyncAnalysisSettings Settings;
	if (!FULipSyncAnalysisSettings::FromProfile(*Profile, Settings, Error)) return false;
	TArray<float> PCM;
	int32 Rate, Channels;
	if (!ReadSoundPCM(Sound, PCM, Rate, Channels, Error)) return false;
	const double AudioDuration = static_cast<double>(PCM.Num()) / Channels / Rate;
	if (Start >= AudioDuration)
	{
		Error = TEXT("Calibration start is outside the audio.");
		return false;
	}
	const int32 Window = ULipSync::InputWindowSize(Rate, Settings);
	TArray<TArray<float>> Samples;
	TArray<float> Mono;
	Mono.SetNumUninitialized(Window);
	const double EndTime = FMath::Min(static_cast<double>(Start + Duration), AudioDuration);
	for (int32 Frame = 0; Frame < Profile->CalibrationHistory; ++Frame)
	{
		const double Time = Start + (Frame + .5) / Profile->CalibrationHistory * (EndTime - Start);
		const int32 End = FMath::Min(FMath::RoundToInt(Time * Rate), PCM.Num() / Channels);
		for (int32 I = 0; I < Window; ++I)
		{
			const int32 Source = End - Window + I;
			Mono[I] = Source >= 0 ? PCM[Source * Channels] : 0;
		}
		auto Result = ULipSync::Analyze(Mono, Rate, Settings);
		if (Result.RawVolume > 1.e-8f) Samples.Add(MoveTemp(Result.MFCC));
	}
	if (Samples.IsEmpty())
	{
		Error = TEXT("Selected audio interval is silent.");
		return false;
	}
	for (const auto& Sample : Samples) Profile->AddCalibrationSample(Index, Sample);
	Profile->MarkPackageDirty();
	Error.Reset();
	return true;
}

UAnimSequence* UULipSyncEditorLibrary::ExportAnimation(UULipSyncBakedData* Data, USkeleton* Skeleton,
                                                       const TArray<FULipSyncMorphMapping>& Mappings,
                                                       const FString& PackagePath, float Smoothness, bool bBlend,
                                                       FString& Error)
{
	if (!Data || Data->Frames.IsEmpty() || Data->FramesPerSecond < 1 || Data->FramesPerSecond > 240 || Data->Duration <=
		0
		|| !Skeleton || Skeleton->GetReferenceSkeleton().GetNum() == 0 || Mappings.IsEmpty() || !
		FPackageName::IsValidLongPackageName(PackagePath)
		|| FindPackage(nullptr, *PackagePath) || FPackageName::DoesPackageExist(PackagePath))
	{
		Error = TEXT(
			"Choose valid baked data, a skeleton with reference bones, mappings and a new /Game/... package path.");
		return nullptr;
	}
	UPackage* Package = CreatePackage(*PackagePath);
	UAnimSequence* Animation = NewObject<UAnimSequence>(Package, *FPackageName::GetLongPackageAssetName(PackagePath),
	                                                    RF_Public | RF_Standalone | RF_Transactional);
	Animation->SetSkeleton(Skeleton);
	auto& Controller = Animation->GetController();
	Controller.OpenBracket(NSLOCTEXT("ULipSync", "BakeAnimation", "Bake uLipSync animation"));
	Controller.InitializeModel();
	Controller.SetFrameRate(FFrameRate(Data->FramesPerSecond, 1));
	const int32 FrameCount = FMath::Max(1, FMath::CeilToInt(Data->Duration * Data->FramesPerSecond));
	Controller.SetNumberOfFrames(FrameCount);
	TMap<FName, TArray<FRichCurveKey>> Curves;
	for (const auto& Mapping : Mappings) if (!Mapping.MorphTarget.IsNone()) Curves.FindOrAdd(Mapping.MorphTarget);
	UULipSyncDriverComponent* Driver = NewObject<UULipSyncDriverComponent>();
	Driver->Mappings = Mappings;
	Driver->Smoothness = Smoothness;
	Driver->bBlendPhonemes = bBlend;
	for (int32 Frame = 0; Frame <= FrameCount; ++Frame)
	{
		const float Time = static_cast<float>(Frame) / Data->FramesPerSecond;
		const auto Result = Data->Evaluate(Time);
		Driver->SetTargetResult(Result);
		Driver->Apply(1.f / Data->FramesPerSecond);
		TMap<FName, float> Values;
		for (const auto& Mapping : Mappings)
		{
			Values.FindOrAdd(Mapping.MorphTarget) += Driver->GetWeight(Mapping.Phoneme) * Mapping.MaxWeight;
		}
		for (auto& Pair : Curves)
		{
			float Value = FMath::Clamp(Values.FindRef(Pair.Key), 0.f, 1.f);
			if (Frame == FrameCount) Value = 0; // Neutral at clip end.
			FRichCurveKey Key(Time, Value);
			Key.InterpMode = RCIM_Linear;
			Pair.Value.Add(Key);
		}
	}
	for (const auto& Pair : Curves)
	{
		const FAnimationCurveIdentifier Id(Pair.Key, ERawCurveTrackTypes::RCT_Float);
		Skeleton->AccumulateCurveMetaData(Pair.Key, false, true);
		Controller.AddCurve(Id, AACF_DefaultCurve);
		Controller.SetCurveKeys(Id, Pair.Value);
	}
	Controller.NotifyPopulated();
	Controller.CloseBracket();
	FAssetRegistryModule::AssetCreated(Animation);
	Animation->MarkPackageDirty();
	Error.Reset();
	return Animation;
}

UULipSyncSection* UULipSyncEditorLibrary::AddToSequence(ULevelSequence* Sequence, AActor* Actor,
                                                        UULipSyncBakedData* Data, float Start, bool bAddAudio,
                                                        FString& Error)
{
	if (!Sequence || !Sequence->GetMovieScene() || !Actor || !Actor->FindComponentByClass<UULipSyncComponent>() || !Data
		|| Data->Duration <= 0 || !FMath::IsFinite(Start) || Start < 0)
	{
		Error = TEXT("Choose a LevelSequence, actor with uLipSync component, baked data and nonnegative start.");
		return nullptr;
	}
	UMovieScene* Scene = Sequence->GetMovieScene();
	Scene->Modify();
	Sequence->Modify();
	const FGuid Binding = Scene->AddPossessable(Actor->GetActorLabel(), Actor->GetClass());
	Sequence->BindPossessableObject(Binding, *Actor, Actor->GetWorld());
	UULipSyncTrack* Track = Scene->AddTrack<UULipSyncTrack>(Binding);
	UULipSyncSection* Section = CastChecked<UULipSyncSection>(Track->CreateNewSection());
	const FFrameNumber Begin = (Start * Scene->GetTickResolution()).RoundToFrame();
	const FFrameNumber End = Begin + FMath::Max(1, (Data->Duration * Scene->GetTickResolution()).CeilToFrame().Value);
	Section->BakedData = Data;
	Section->SetRange(TRange<FFrameNumber>(Begin, End));
	Track->AddSection(*Section);
	if (bAddAudio && Data->Sound)
	{
		auto* AudioTrack = Scene->AddTrack<UMovieSceneAudioTrack>();
		auto* AudioSection = CastChecked<UMovieSceneAudioSection>(AudioTrack->CreateNewSection());
		AudioSection->SetSound(Data->Sound);
		AudioSection->SetRange(TRange<FFrameNumber>(Begin, End));
		AudioTrack->AddSection(*AudioSection);
	}
	Sequence->MarkPackageDirty();
	Error.Reset();
	return Section;
}
