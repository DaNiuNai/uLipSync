#include "ULipSyncSequencer.h"
#include "ULipSyncBakedData.h"
#include "ULipSyncComponent.h"
#include "EntitySystem/BuiltInComponentTypes.h"
#include "EntitySystem/MovieSceneEntityBuilder.h"
#include "EntitySystem/MovieSceneEntitySystemLinker.h"
#include "EntitySystem/MovieSceneSequenceInstance.h"
#include "GameFramework/Actor.h"
#include "Evaluation/MovieScenePlayback.h"

UULipSyncSection::UULipSyncSection()
{
	SetFlags(RF_Public);
	SetBlendType(EMovieSceneBlendType::Absolute);
	EvalOptions.CompletionMode = EMovieSceneCompletionMode::RestoreState;
}

void UULipSyncSection::ImportEntityImpl(UMovieSceneEntitySystemLinker*, const FEntityImportParams& Params,
                                        FImportedEntity* OutEntity)
{
	using namespace UE::MovieScene;
	auto* BuiltIn = FBuiltInComponentTypes::Get();
	const FGuid Binding = Params.GetObjectBindingID();
	OutEntity->AddBuilder(FEntityBuilder()
	                      .Add(BuiltIn->TrackInstance, FMovieSceneTrackInstanceComponent{
		                           decltype(FMovieSceneTrackInstanceComponent::Owner)(this),
		                           UULipSyncTrackInstance::StaticClass()
	                           })
	                      .AddConditional(BuiltIn->GenericObjectBinding, Binding, Binding.IsValid()));
}

FULipSyncResult UULipSyncSection::EvaluateAt(const FMovieSceneContext& Context) const
{
	if (!BakedData || !HasStartFrame()) return FULipSyncResult();
	float Time = Context.GetFrameRate().AsSeconds(Context.GetTime() - GetInclusiveStartFrame()) *
		FMath::Max(PlayRate, .001f) + StartOffset;
	if (bLoop && BakedData->Duration > 0 && Time >= 0) Time = FMath::Fmod(Time, BakedData->Duration);
	FULipSyncResult Result = BakedData->Evaluate(Time);
	Result.RawVolume *= FMath::Max(0.f, VolumeMultiplier);
	Result.UpdateDerived();
	return Result;
}

UMovieSceneSection* UULipSyncTrack::CreateNewSection()
{
	return NewObject<UULipSyncSection>(this, NAME_None, RF_Transactional);
}

void UULipSyncSection::TrimSection(FQualifiedFrameTime Time, bool bTrimLeft, bool bDeleteKeys)
{
	if (!TryModify()) return;
	if (bTrimLeft && HasStartFrame())
	{
		StartOffset += Time.Rate.AsSeconds(Time.Time - GetInclusiveStartFrame()) * FMath::Max(PlayRate, .001f);
		StartOffset = FMath::Max(0.f, StartOffset);
	}
	Super::TrimSection(Time, bTrimLeft, bDeleteKeys);
}

UMovieSceneSection* UULipSyncSection::SplitSection(FQualifiedFrameTime Time, bool bDeleteKeys)
{
	const float OriginalOffset = StartOffset;
	const float Offset = HasStartFrame()
		                     ? OriginalOffset + Time.Rate.AsSeconds(Time.Time - GetInclusiveStartFrame()) * FMath::Max(
			                     PlayRate, .001f)
		                     : OriginalOffset;
	auto* NewSection = Cast<UULipSyncSection>(Super::SplitSection(Time, bDeleteKeys));
	if (NewSection) NewSection->StartOffset = FMath::Max(0.f, Offset);
	StartOffset = OriginalOffset;
	return NewSection;
}

void UULipSyncTrackInstance::OnInitialize()
{
	Target = Cast<UULipSyncComponent>(GetAnimatedObject());
	if (!Target) if (const AActor* Actor = Cast<AActor>(GetAnimatedObject())) Target = Actor->FindComponentByClass<
		UULipSyncComponent>();
}

void UULipSyncTrackInstance::OnAnimate()
{
	if (!Target) return;
	if (GetInputs().IsEmpty())
	{
		Restore();
		return;
	}
	if (!bHasControl)
	{
		PreviousResult = Target->Result;
		bHasControl = true;
		Target->SetSequencerControlled(true);
	}
	FULipSyncResult Mixed;
	float TotalWeight = 0;
	const auto* Registry = GetLinker()->GetInstanceRegistry();
	for (const auto& Input : GetInputs())
	{
		const auto* Section = Cast<UULipSyncSection>(Input.Section);
		if (!Section || !Registry->IsHandleValid(Input.InstanceHandle)) continue;
		const auto& Context = Registry->GetInstance(Input.InstanceHandle).GetContext();
		const auto Result = Section->EvaluateAt(Context);
		const float Weight = Section->EvaluateEasing(Context.GetTime());
		Mixed.RawVolume += Result.RawVolume * Weight;
		for (const auto& Pair : Result.PhonemeRatios) Mixed.PhonemeRatios.FindOrAdd(Pair.Key) += Pair.Value * Weight;
		TotalWeight += Weight;
	}
	if (TotalWeight > 0) for (auto& Pair : Mixed.PhonemeRatios) Pair.Value /= TotalWeight;
	Mixed.UpdateDerived();
	Target->ApplyResult(Mixed);
}

void UULipSyncTrackInstance::Restore()
{
	if (Target && bHasControl)
	{
		Target->ApplyResult(PreviousResult);
		Target->SetSequencerControlled(false);
	}
	bHasControl = false;
}

void UULipSyncTrackInstance::OnEndUpdateInputs() { if (GetInputs().IsEmpty()) Restore(); }
void UULipSyncTrackInstance::OnDestroyed() { Restore(); }
