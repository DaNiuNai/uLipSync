#pragma once
#include "GameFramework/Actor.h"
#include "ULipSyncActor.generated.h"

class UAudioComponent;
class USkeletalMeshComponent;
class UULipSyncComponent;
class UULipSyncDriverComponent;

/** Ready-to-configure actor for the AudioComponent -> lip sync -> Morph Target workflow. */
UCLASS(Blueprintable)
class ULIPSYNC_API AULipSyncActor : public AActor
{
    GENERATED_BODY()
public:
    AULipSyncActor();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync") TObjectPtr<USkeletalMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync") TObjectPtr<UAudioComponent> Voice;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync") TObjectPtr<UULipSyncComponent> LipSync;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="uLipSync") TObjectPtr<UULipSyncDriverComponent> Driver;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync") bool bPlayVoiceOnBeginPlay = false;
    UFUNCTION(BlueprintCallable, Category="uLipSync") bool PlayVoice(float StartTime = 0);
protected:
    virtual void BeginPlay() override;
};
