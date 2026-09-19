#pragma once
#include "MovieSceneNameableTrack.h"
#include "MovieSceneSection.h"
#include "EntitySystem/IMovieSceneEntityProvider.h"
#include "EntitySystem/TrackInstance/MovieSceneTrackInstance.h"
#include "ULipSyncTypes.h"
#include "ULipSyncSequencer.generated.h"

class UULipSyncBakedData;
class UULipSyncComponent;

UCLASS()
class ULIPSYNC_API UULipSyncSection : public UMovieSceneSection, public IMovieSceneEntityProvider
{
    GENERATED_BODY()
public:
    UULipSyncSection();
    UPROPERTY(EditAnywhere, Category="uLipSync") TObjectPtr<UULipSyncBakedData> BakedData;
    UPROPERTY(EditAnywhere, Category="uLipSync", meta=(ClampMin="0")) float StartOffset = 0;
    UPROPERTY(EditAnywhere, Category="uLipSync", meta=(ClampMin="0.001")) float PlayRate = 1;
    UPROPERTY(EditAnywhere, Category="uLipSync", meta=(ClampMin="0")) float VolumeMultiplier = 1;
    UPROPERTY(EditAnywhere, Category="uLipSync") bool bLoop = false;
    FULipSyncResult EvaluateAt(const FMovieSceneContext& Context) const;
    virtual void TrimSection(FQualifiedFrameTime TrimTime, bool bTrimLeft, bool bDeleteKeys) override;
    virtual UMovieSceneSection* SplitSection(FQualifiedFrameTime SplitTime, bool bDeleteKeys) override;
private:
    virtual void ImportEntityImpl(UMovieSceneEntitySystemLinker* Linker, const FEntityImportParams& Params, FImportedEntity* OutEntity) override;
};

UCLASS()
class ULIPSYNC_API UULipSyncTrack : public UMovieSceneNameableTrack
{
    GENERATED_BODY()
public:
    virtual bool SupportsType(TSubclassOf<UMovieSceneSection> Class) const override { return Class == UULipSyncSection::StaticClass(); }
    virtual UMovieSceneSection* CreateNewSection() override;
    virtual const TArray<UMovieSceneSection*>& GetAllSections() const override { return Sections; }
    virtual void AddSection(UMovieSceneSection& Section) override { Sections.AddUnique(&Section); }
    virtual void RemoveSection(UMovieSceneSection& Section) override { Sections.Remove(&Section); }
    virtual void RemoveSectionAt(int32 Index) override { Sections.RemoveAt(Index); }
    virtual bool HasSection(const UMovieSceneSection& Section) const override { return Sections.Contains(&Section); }
    virtual bool IsEmpty() const override { return Sections.IsEmpty(); }
    virtual void RemoveAllAnimationData() override { Sections.Reset(); }
    virtual bool SupportsMultipleRows() const override { return true; }
    virtual EMovieSceneTrackEasingSupportFlags SupportsEasing(FMovieSceneSupportsEasingParams&) const override { return EMovieSceneTrackEasingSupportFlags::All; }
private:
    UPROPERTY(Instanced) TArray<TObjectPtr<UMovieSceneSection>> Sections;
};

UCLASS()
class ULIPSYNC_API UULipSyncTrackInstance : public UMovieSceneTrackInstance
{
    GENERATED_BODY()
private:
    virtual void OnInitialize() override;
    virtual void OnAnimate() override;
    virtual void OnEndUpdateInputs() override;
    virtual void OnDestroyed() override;
    void Restore();
    UPROPERTY(Transient) TObjectPtr<UULipSyncComponent> Target;
    FULipSyncResult PreviousResult;
    bool bHasControl = false;
};
