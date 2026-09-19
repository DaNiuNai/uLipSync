#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ULipSyncAnalyzer.h"
#include "ULipSyncBakedData.h"
#include "ULipSyncComponent.h"
#include "ULipSyncDriverComponent.h"
#include "ULipSyncProfile.h"
#include "ULipSyncSequencer.h"
#include "ULipSyncEditorLibrary.h"
#include "Interfaces/IPluginManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Evaluation/MovieScenePlayback.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LevelSequence.h"
#include "LevelSequencePlayer.h"
#include "LevelSequenceActor.h"
#include "MovieScene.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Audio.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "AssetCompilingManager.h"
#include "Sound/SoundWave.h"

namespace
{
    FString ResourcePath(const FString& Path) { return IPluginManager::Get().FindPlugin(TEXT("uLipSync"))->GetBaseDir() / TEXT("Resources") / Path; }
    TArray<float> Signal(int32 Rate, int32 Count)
    {
        TArray<float> PCM; PCM.SetNumUninitialized(Count);
        for (int32 I = 0; I < Count; ++I)
        {
            const double T = static_cast<double>(I) / Rate;
            PCM[I] = .12 * FMath::Sin(2. * UE_DOUBLE_PI * 173. * T) + .08 * FMath::Sin(2. * UE_DOUBLE_PI * 719. * T + .3) + .04 * FMath::Sin(2. * UE_DOUBLE_PI * 1963. * T + .7);
        }
        return PCM;
    }
    UULipSyncBakedData* MakeBaked()
    {
        auto* Data = NewObject<UULipSyncBakedData>();
        Data->Duration = 1; Data->FramesPerSecond = 2;
        Data->Frames.SetNum(3);
        Data->Frames[0].RawVolume = .01f; Data->Frames[0].PhonemeRatios.Add(TEXT("A"), 1);
        Data->Frames[1].RawVolume = .03f; Data->Frames[1].PhonemeRatios.Add(TEXT("I"), 1);
        Data->Frames[2] = Data->Frames[1];
        return Data;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncProfileTest, "ULipSync.Profile.ImportCalibrationValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncProfileTest::RunTest(const FString&)
{
    auto* Profile = NewObject<UULipSyncProfile>(); FString Error;
    TestTrue(TEXT("Import original Unity profile"), Profile->ImportJsonFile(ResourcePath(TEXT("Profiles/uLipSync-Profile-Sample.json")), Error));
    TestEqual(TEXT("Preserve repeated phoneme references"), Profile->Phonemes.Num(), 12);
    const FString Before = Profile->ExportJson();
    TestFalse(TEXT("Reject malformed JSON"), Profile->ImportJson(TEXT("{}"), Error));
    TestEqual(TEXT("Failed import is atomic"), Profile->ExportJson(), Before);
    auto* Copy = NewObject<UULipSyncProfile>();
    TestTrue(TEXT("JSON round trip"), Copy->ImportJson(Before, Error));
    TestEqual(TEXT("Round trip preserves data"), Copy->ExportJson(), Before);
    TestFalse(TEXT("Reject wrong coefficient count"), Profile->AddCalibrationSample(0, {1, 2}));
    TArray<float> Sample; Sample.Init(2, 12);
    for (int32 I = 0; I < 20; ++I) TestTrue(TEXT("Calibration"), Profile->AddCalibrationSample(0, Sample));
    TestEqual(TEXT("Calibration history bounded"), Profile->Phonemes[0].Samples.Num(), Profile->CalibrationHistory);
    Profile->SampleCount = 1000;
    TestFalse(TEXT("Reject non-radix2 window"), Profile->Validate(Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncReferenceTest, "ULipSync.Analysis.UnityReference", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncReferenceTest::RunTest(const FString&)
{
    auto* Profile = NewObject<UULipSyncProfile>();
    FULipSyncAnalysisSettings Settings; FString Error;
    TestTrue(TEXT("Valid defaults"), FULipSyncAnalysisSettings::FromProfile(*Profile, Settings, Error));
    FString Json; if (!TestTrue(TEXT("Load independent NumPy reference"), FFileHelper::LoadFileToString(Json, *ResourcePath(TEXT("Tests/mfcc_reference.json"))))) return false;
    TArray<TSharedPtr<FJsonValue>> Fixtures;
    if (!TestTrue(TEXT("Parse reference"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Fixtures))) return false;
    for (const auto& Fixture : Fixtures)
    {
        const auto Obj = Fixture->AsObject(); const int32 Rate = Obj->GetIntegerField(TEXT("rate"));
        const auto PCM = Signal(Rate, ULipSync::InputWindowSize(Rate, Settings));
        const auto Result = ULipSync::Analyze(PCM, Rate, Settings);
        TestEqual(TEXT("MFCC dimensions"), Result.MFCC.Num(), 12);
        TestTrue(TEXT("RMS matches reference"), FMath::Abs(Result.RawVolume - Obj->GetNumberField(TEXT("rawVolume"))) < 1.e-6);
        const auto Expected = Obj->GetArrayField(TEXT("mfcc"));
        for (int32 I = 0; I < 12; ++I)
        {
            const float Difference = FMath::Abs(Result.MFCC[I] - Expected[I]->AsNumber());
            TestTrue(FString::Printf(TEXT("%d Hz MFCC[%d] difference %.6f < 0.04"), Rate, I, Difference), Difference < .04f);
        }
    }
    TArray<float> Silence; Silence.Init(0, 3072);
    const auto Silent = ULipSync::Analyze(Silence, 48000, Settings);
    TestEqual(TEXT("Silence closes mouth"), Silent.Volume, 0.f);
    for (float Value : Silent.MFCC) TestTrue(TEXT("Silence finite"), FMath::IsFinite(Value));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncClassificationTest, "ULipSync.Analysis.ClassificationAndStandardization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncClassificationTest::RunTest(const FString&)
{
    auto* Profile = NewObject<UULipSyncProfile>(); FString Error; FULipSyncAnalysisSettings Settings;
    FULipSyncAnalysisSettings::FromProfile(*Profile, Settings, Error);
    const auto PCM = Signal(48000, 3072);
    const auto MFCC = ULipSync::Analyze(PCM, 48000, Settings).MFCC;
    FULipSyncPhoneme A; A.Name = TEXT("A"); A.Samples.Add(FULipSyncMFCC{MFCC});
    FULipSyncPhoneme I = A; I.Name = TEXT("I");
    for (float& V : I.Samples[0].Values) V = -V + 10;
    Profile->Phonemes = {A, A, I};
    for (const auto Method : {EULipSyncCompareMethod::L1Norm, EULipSyncCompareMethod::L2Norm, EULipSyncCompareMethod::CosineSimilarity})
    {
        Profile->CompareMethod = Method;
        FULipSyncAnalysisSettings::FromProfile(*Profile, Settings, Error);
        const auto Result = ULipSync::Analyze(PCM, 48000, Settings);
        TestEqual(TEXT("Calibrated audio classifies as A"), Result.Phoneme, FName(TEXT("A")));
        TestEqual(TEXT("Duplicate names merged"), Result.PhonemeRatios.Num(), 2);
        float Total = 0; for (const auto& Pair : Result.PhonemeRatios) Total += Pair.Value;
        TestTrue(TEXT("Ratios normalized"), FMath::IsNearlyEqual(Total, 1.f));
    }
    Profile->Phonemes = {A}; Profile->bUseStandardization = true;
    FULipSyncAnalysisSettings::FromProfile(*Profile, Settings, Error);
    const auto Result = ULipSync::Analyze(PCM, 48000, Settings);
    for (float SD : Settings.StandardDeviations) TestTrue(TEXT("Zero variance protected"), SD > 0 && FMath::IsFinite(SD));
    for (const auto& Pair : Result.PhonemeRatios) TestTrue(TEXT("Scores finite"), FMath::IsFinite(Pair.Value));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncBakeTest, "ULipSync.Baking.PCMAndPlaybackBounds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncBakeTest::RunTest(const FString&)
{
    auto* Data = NewObject<UULipSyncBakedData>(); Data->Profile = NewObject<UULipSyncProfile>(); FString Error;
    TestTrue(TEXT("Bake fractional 44.1kHz input"), Data->BakePCM(Signal(44100, 44100), 44100, 1, Error));
    TestEqual(TEXT("Duration"), Data->Duration, 1.f);
    TestEqual(TEXT("Includes interpolation endpoint"), Data->Frames.Num(), 61);
    TestEqual(TEXT("Start has zero causal history"), Data->Evaluate(0).RawVolume, 0.f);
    TestTrue(TEXT("Final interval retained"), Data->Evaluate(.999f).RawVolume > .01f);
    TestEqual(TEXT("Negative time silent"), Data->Evaluate(-.1f).Volume, 0.f);
    TestEqual(TEXT("End time silent"), Data->Evaluate(1).Volume, 0.f);
    TestFalse(TEXT("Invalid channel layout rejected"), Data->BakePCM({1, 2, 3}, 48000, 2, Error));
    TestEqual(TEXT("Failed bake preserves previous data"), Data->Frames.Num(), 61);
    const auto* Interpolation = MakeBaked();
    const auto Middle = Interpolation->Evaluate(.25f);
    TestTrue(TEXT("Volume interpolated"), FMath::IsNearlyEqual(Middle.RawVolume, .02f));
    TestEqual(TEXT("Name-based A interpolation"), Middle.PhonemeRatios.FindRef(TEXT("A")), .5f);
    TestEqual(TEXT("Name-based I interpolation"), Middle.PhonemeRatios.FindRef(TEXT("I")), .5f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncDriverTest, "ULipSync.Driver.SmoothingAndSilence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncDriverTest::RunTest(const FString&)
{
    auto* Driver = NewObject<UULipSyncDriverComponent>(); Driver->bBlendPhonemes = true;
    FULipSyncResult Result; Result.RawVolume = .1f; Result.PhonemeRatios.Add(TEXT("A"), .75f); Result.PhonemeRatios.Add(TEXT("I"), .25f); Result.UpdateDerived();
    Driver->SetTargetResult(Result); Driver->Apply(1.f / 60, true);
    TestEqual(TEXT("A weight"), Driver->GetWeight(TEXT("A")), .75f);
    TestEqual(TEXT("I weight"), Driver->GetWeight(TEXT("I")), .25f);
    Driver->SetTargetResult(FULipSyncResult());
    for (int32 I = 0; I < 120; ++I) Driver->Apply(1.f / 60);
    TestTrue(TEXT("Silence decays to neutral"), Driver->GetWeight(TEXT("A")) < .0001f);
    Driver->ResetDriver(); TestTrue(TEXT("Reset clears weights"), Driver->Weights.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncSectionTest, "ULipSync.Sequencer.OffsetRateLoop", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncSectionTest::RunTest(const FString&)
{
    auto* Section = NewObject<UULipSyncSection>(); Section->BakedData = MakeBaked();
    Section->SetRange(TRange<FFrameNumber>(60, 240));
    Section->StartOffset = .1f; Section->PlayRate = 2;
    FMovieSceneContext Context(FMovieSceneEvaluationRange(FFrameTime(66), FFrameRate(60, 1)));
    TestTrue(TEXT("Offset and speed applied"), FMath::IsNearlyEqual(Section->EvaluateAt(Context).RawVolume, Section->BakedData->Evaluate(.3f).RawVolume));
    FMovieSceneContext Later(FMovieSceneEvaluationRange(FFrameTime(126), FFrameRate(60, 1)));
    TestEqual(TEXT("Past end silent"), Section->EvaluateAt(Later).Volume, 0.f);
    Section->bLoop = true;
    TestTrue(TEXT("Loop wraps"), FMath::IsNearlyEqual(Section->EvaluateAt(Later).RawVolume, Section->BakedData->Evaluate(.3f).RawVolume));
    Section->TrimSection(FQualifiedFrameTime(FFrameTime(66), FFrameRate(60, 1)), true, false);
    TestTrue(TEXT("Left trim preserves source offset"), FMath::IsNearlyEqual(Section->StartOffset, .3f));
    return true;
}
class FULipSyncAudioBridgeCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<UULipSyncComponent> Component;
    TStrongObjectPtr<UAudioComponent> Audio;
    UWorld* World = nullptr;
    FSharedISourceBufferListenerPtr Listener;
    double Deadline = 0;
    int32 Phase = 0;
public:
    explicit FULipSyncAudioBridgeCommand(FAutomationTestBase* InTest) : Test(InTest), Component(NewObject<UULipSyncComponent>()), Audio(NewObject<UAudioComponent>())
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        Component->RegisterComponentWithWorld(World);
    }
    virtual ~FULipSyncAudioBridgeCommand() override
    {
        Component->UnregisterComponent();
        World->DestroyWorld(false);
    }
    virtual bool Update() override
    {
        if (Phase == 0)
        {
            Component->Profile = NewObject<UULipSyncProfile>();
            Test->TestTrue(TEXT("Attach source listener"), Component->StartAudioSource(Audio.Get()));
            Listener = Audio->GetSourceBufferListener();
            if (!Listener) return true;
            const auto PCM = Signal(48000, 3072);
            ISourceBufferListener::FOnNewBufferParams Params; Params.AudioData = PCM.GetData(); Params.NumSamples = PCM.Num(); Params.NumChannels = 1; Params.SampleRate = 48000;
            Listener->OnNewBuffer(Params);
            Deadline = FPlatformTime::Seconds() + 5;
            Phase = 1;
        }
        static_cast<UActorComponent*>(Component.Get())->TickComponent(1.f / 60, LEVELTICK_All, nullptr);
        if (Phase == 1 && Component->Result.RawVolume > 0)
        {
            Test->TestEqual(TEXT("Async MFCC delivered"), Component->Result.MFCC.Num(), 12);
            Component->StopInput();
            Test->TestFalse(TEXT("Listener detached"), Audio->GetSourceBufferListener().IsValid());
            // The mixer can retain a listener after the component has stopped. It must remain safe.
            TArray<float> Late; Late.Init(0, 128);
            ISourceBufferListener::FOnNewBufferParams Params; Params.AudioData = Late.GetData(); Params.NumSamples = Late.Num(); Params.NumChannels = 1; Params.SampleRate = 48000;
            Listener->OnNewBuffer(Params);
            Test->TestEqual(TEXT("Late callback cannot reopen mouth"), Component->Result.Volume, 0.f);
            Component->PlayBaked(MakeBaked(), false);
            Component->SeekBaked(.25f);
            Test->TestTrue(TEXT("Baked seek"), FMath::IsNearlyEqual(Component->Result.RawVolume, .02f));
            Component->SetBakedPaused(true); static_cast<UActorComponent*>(Component.Get())->TickComponent(.5f, LEVELTICK_All, nullptr);
            Test->TestTrue(TEXT("Baked pause"), FMath::IsNearlyEqual(Component->Result.RawVolume, .02f));
            Component->StopBaked();
            return true;
        }
        if (FPlatformTime::Seconds() > Deadline) { Test->AddError(TEXT("Audio callback analysis timed out.")); return true; }
        return false;
    }
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncBridgeTest, "ULipSync.Audio.CallbackLifetimeAndPlayback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncBridgeTest::RunTest(const FString&) { ADD_LATENT_AUTOMATION_COMMAND(FULipSyncAudioBridgeCommand(this)); return true; }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncSequenceIntegrationTest, "ULipSync.Sequencer.PlayerIntegration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncSequenceIntegrationTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    AActor* Actor = World->SpawnActor<AActor>();
    auto* Component = NewObject<UULipSyncComponent>(Actor); Actor->AddInstanceComponent(Component); Component->RegisterComponent();
    auto* Sequence = NewObject<ULevelSequence>(); Sequence->Initialize();
    Sequence->GetMovieScene()->SetPlaybackRange(0, 48000);
    FString Error;
    auto* Section = UULipSyncEditorLibrary::AddToSequence(Sequence, Actor, MakeBaked(), .1f, false, Error);
    TestNotNull(TEXT("Create sequence section"), Section);
    ALevelSequenceActor* SequenceActor = nullptr;
    FMovieSceneSequencePlaybackSettings Settings;
    auto* Player = ULevelSequencePlayer::CreateLevelSequencePlayer(World, Sequence, Settings, SequenceActor);
    if (TestNotNull(TEXT("Create player"), Player))
    {
        Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(.35f, EUpdatePositionMethod::Jump));
        TestTrue(TEXT("Entity-system track acquires component"), Component->IsSequencerControlled());
        TestTrue(TEXT("Player evaluates interpolated frame"), FMath::IsNearlyEqual(Component->Result.RawVolume, .02f, .001f));
        Player->SetPlaybackPosition(FMovieSceneSequencePlaybackParams(1.5f, EUpdatePositionMethod::Jump));
        TestFalse(TEXT("Leaving section restores control"), Component->IsSequencerControlled());
        TestEqual(TEXT("Previous neutral result restored"), Component->Result.Volume, 0.f);
        Player->Stop();
    }
    World->DestroyWorld(false); GEngine->DestroyWorldContext(World);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncAnimationTest, "ULipSync.Baking.AnimationCurves", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncAnimationTest::RunTest(const FString&)
{
    auto* TemplateSkeleton = LoadObject<USkeleton>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube_Skeleton.SkeletalCube_Skeleton"));
    if (!TestNotNull(TEXT("Engine test skeleton"), TemplateSkeleton)) return false;
    auto* Skeleton = DuplicateObject<USkeleton>(TemplateSkeleton, GetTransientPackage());
    FULipSyncMorphMapping Mapping; Mapping.Phoneme = TEXT("A"); Mapping.MorphTarget = TEXT("Mouth_A");
    FString Error;
    const FString Package = TEXT("/Game/ULipSyncTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    TestNull(TEXT("Reject empty skeleton safely"), UULipSyncEditorLibrary::ExportAnimation(MakeBaked(), NewObject<USkeleton>(), {Mapping}, Package, 0, true, Error));
    auto* Animation = UULipSyncEditorLibrary::ExportAnimation(MakeBaked(), Skeleton, {Mapping}, Package, 0, true, Error);
    if (TestNotNull(TEXT("Export animation"), Animation))
    {
        const FAnimationCurveIdentifier Id(Mapping.MorphTarget, ERawCurveTrackTypes::RCT_Float);
        const auto& Curve = Animation->GetDataModel()->GetFloatCurve(Id);
        TestTrue(TEXT("Curve populated"), Curve.FloatCurve.GetNumKeys() == 3);
        TestTrue(TEXT("Start drives A"), Curve.FloatCurve.Eval(0) > 0);
        TestEqual(TEXT("End neutral"), Curve.FloatCurve.Eval(1), 0.f);
        TestTrue(TEXT("Morph metadata on skeleton"), Skeleton->GetCurveMetaDataMorphTarget(Mapping.MorphTarget));
        FAssetCompilingManager::Get().FinishAllCompilation();
        Animation->ClearFlags(RF_Standalone); Animation->GetPackage()->SetDirtyFlag(false);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FULipSyncSoundBakeTest, "ULipSync.Baking.ImportedSoundAndCalibration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FULipSyncSoundBakeTest::RunTest(const FString&)
{
    const auto PCM = Signal(48000, 24000);
    TArray<int16> PCM16; for (float V : PCM) PCM16.Add(static_cast<int16>(V * 32767));
    TArray<uint8> Wave;
    SerializeWaveFile(Wave, reinterpret_cast<const uint8*>(PCM16.GetData()), PCM16.Num() * sizeof(int16), 1, 48000);
    auto* Sound = NewObject<USoundWave>(); Sound->NumChannels = 1; Sound->SetSampleRate(48000); Sound->Duration = .5f;
    Sound->RawData.UpdatePayload(FSharedBuffer::Clone(Wave.GetData(), Wave.Num()));
    auto* Profile = NewObject<UULipSyncProfile>(); FULipSyncPhoneme Phoneme; Phoneme.Name = TEXT("A"); Profile->Phonemes.Add(Phoneme);
    FString Error;
    TestTrue(TEXT("Calibrate imported SoundWave"), UULipSyncEditorLibrary::CalibrateFromSound(Profile, 0, Sound, .1f, .2f, Error));
    TestEqual(TEXT("Calibration history populated"), Profile->Phonemes[0].Samples.Num(), Profile->CalibrationHistory);
    auto* Data = NewObject<UULipSyncBakedData>(); Data->Profile = Profile; Data->Sound = Sound;
    TestTrue(TEXT("Bake imported sound"), UULipSyncEditorLibrary::BakeSound(Data, Error));
    TestEqual(TEXT("Imported duration"), Data->Duration, .5f);
    TestEqual(TEXT("Calibrated result"), Data->Evaluate(.2f).Phoneme, FName(TEXT("A")));
    return true;
}
#endif
