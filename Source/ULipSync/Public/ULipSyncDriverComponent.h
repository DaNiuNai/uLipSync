#pragma once
#include "Components/ActorComponent.h"
#include "ULipSyncTypes.h"
#include "ULipSyncDriverComponent.generated.h"

class UULipSyncComponent;
class USkeletalMeshComponent;
class UMeshComponent;
class UTexture;
class UMaterialInstanceDynamic;

USTRUCT(BlueprintType)
struct ULIPSYNC_API FULipSyncTextureMapping
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync") FName Phoneme;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync") TObjectPtr<UTexture> Texture;
    /** XY = scale, ZW = offset. Connect this vector parameter to your material UV calculation. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync") FVector4 UV = FVector4(1, 1, 0, 0);
};

/** Morph Targets, material textures and smoothed weights for Animation Blueprints. */
UCLASS(ClassGroup=(Animation), meta=(BlueprintSpawnableComponent), BlueprintType)
class ULIPSYNC_API UULipSyncDriverComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UULipSyncDriverComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync") TObjectPtr<UULipSyncComponent> Source;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Morph") TObjectPtr<USkeletalMeshComponent> Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Morph") TArray<FULipSyncMorphMapping> Mappings;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Morph") bool bBlendPhonemes = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Morph", meta=(ClampMin="0", ClampMax="0.3")) float Smoothness = .05f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Morph") float MinLogVolume = -2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Morph") float MaxLogVolume = -1.5f;
    UPROPERTY(BlueprintReadOnly, Transient, Category="uLipSync|Animation") TMap<FName, float> Weights;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Texture") TObjectPtr<UMeshComponent> TextureMesh;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Texture", meta=(ClampMin="0")) int32 MaterialIndex = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Texture") FName TextureParameter = TEXT("LipSyncTexture");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Texture") FName UVParameter = TEXT("LipSyncUV");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Texture") TArray<FULipSyncTextureMapping> Textures;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="uLipSync|Texture", meta=(ClampMin="0")) float MinimumTextureDuration = .1f;

    UFUNCTION(BlueprintCallable, Category="uLipSync") void BindSource(UULipSyncComponent* NewSource);
    UFUNCTION(BlueprintCallable, Category="uLipSync") void ReceiveResult(const FULipSyncResult& NewResult);
    UFUNCTION(BlueprintCallable, Category="uLipSync") void Apply(float DeltaTime, bool bImmediate = false);
    UFUNCTION(BlueprintCallable, Category="uLipSync") void ResetDriver();
    UFUNCTION(BlueprintPure, Category="uLipSync|Animation") float GetWeight(FName Phoneme) const { return Weights.FindRef(Phoneme); }
    void SetTargetResult(const FULipSyncResult& NewResult) { Target = NewResult; SinceUpdate = 0; }
protected:
    virtual void OnRegister() override;
    virtual void OnUnregister() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
private:
    UPROPERTY(Transient) TObjectPtr<UULipSyncComponent> BoundSource;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
    UPROPERTY(Transient) TObjectPtr<UTexture> InitialTexture;
    FLinearColor InitialUV = FLinearColor(1, 1, 0, 0);
    FULipSyncResult Target;
    TMap<FName, float> Ratios, Velocities;
    TMap<FName, float> OriginalMorphWeights;
    float Volume = 0, VolumeVelocity = 0, SinceUpdate = 0, TextureTime = 0;
    FName CurrentTexturePhoneme;
};
