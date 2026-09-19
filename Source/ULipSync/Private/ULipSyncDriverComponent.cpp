#include "ULipSyncDriverComponent.h"
#include "ULipSyncComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    float SmoothDamp(float Current, float Target, float& Velocity, float SmoothTime, float Dt)
    {
        if (SmoothTime <= 0) { Velocity = 0; return Target; }
        if (Dt <= 0) return Current;
        const float Omega = 2.f / FMath::Max(.0001f, SmoothTime);
        const float X = Omega * Dt;
        const float E = 1.f / (1.f + X + .48f * X * X + .235f * X * X * X);
        const float Change = Current - Target;
        const float Temp = (Velocity + Omega * Change) * Dt;
        Velocity = (Velocity - Omega * Temp) * E;
        float Out = Target + (Change + Temp) * E;
        if ((Target - Current > 0) == (Out > Target)) { Out = Target; Velocity = 0; }
        return Out;
    }
}

UULipSyncDriverComponent::UULipSyncDriverComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    bTickInEditor = true;
}

void UULipSyncDriverComponent::OnRegister()
{
    Super::OnRegister();
    if (!Mesh && GetOwner()) Mesh = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
    if (!Source && GetOwner()) Source = GetOwner()->FindComponentByClass<UULipSyncComponent>();
    BindSource(Source);
}

void UULipSyncDriverComponent::OnUnregister()
{
    BindSource(nullptr);
    ResetDriver();
    Super::OnUnregister();
}

void UULipSyncDriverComponent::BindSource(UULipSyncComponent* NewSource)
{
    if (BoundSource) { BoundSource->OnLipSyncUpdated.RemoveDynamic(this, &UULipSyncDriverComponent::ReceiveResult); RemoveTickPrerequisiteComponent(BoundSource); }
    Source = NewSource; BoundSource = NewSource;
    if (BoundSource) { BoundSource->OnLipSyncUpdated.AddUniqueDynamic(this, &UULipSyncDriverComponent::ReceiveResult); AddTickPrerequisiteComponent(BoundSource); }
}

void UULipSyncDriverComponent::ReceiveResult(const FULipSyncResult& NewResult)
{
    SetTargetResult(NewResult);
    if (!GetWorld() || !GetWorld()->IsGameWorld() || (Source && Source->IsSequencerControlled())) Apply(0, true);
}

void UULipSyncDriverComponent::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Dt, TickType, TickFunction);
    if (BoundSource != Source) BindSource(Source);
    if (Source && Source->IsSequencerControlled()) return;
    SinceUpdate += Dt;
    if (SinceUpdate > .2f) Target = FULipSyncResult();
    Apply(Dt);
}

void UULipSyncDriverComponent::Apply(float Dt, bool bImmediate)
{
    FULipSyncResult Info = Target;
    Info.UpdateDerived(MinLogVolume, MaxLogVolume);
    const float Smoothing = bImmediate ? 0 : Smoothness;
    Volume = SmoothDamp(Volume, Info.Volume, VolumeVelocity, Smoothing, Dt);
    TSet<FName> Names;
    for (const auto& Mapping : Mappings) Names.Add(Mapping.Phoneme);
    for (const auto& Pair : Info.PhonemeRatios) Names.Add(Pair.Key);
    for (const auto& Pair : Ratios) Names.Add(Pair.Key);
    float Total = 0;
    for (FName Name : Names)
    {
        const float TargetRatio = bBlendPhonemes ? Info.PhonemeRatios.FindRef(Name) : (Name == Info.Phoneme && !Name.IsNone() ? 1.f : 0.f);
        float& Ratio = Ratios.FindOrAdd(Name);
        Ratio = SmoothDamp(Ratio, TargetRatio, Velocities.FindOrAdd(Name), Smoothing, Dt);
        Total += Ratio;
    }
    Weights.Reset();
    for (const auto& Pair : Ratios) Weights.Add(Pair.Key, Total > SMALL_NUMBER ? Pair.Value / Total * Volume : 0.f);
    TMap<FName, float> MorphWeights;
    for (const auto& Mapping : Mappings) if (!Mapping.MorphTarget.IsNone()) MorphWeights.FindOrAdd(Mapping.MorphTarget) += Weights.FindRef(Mapping.Phoneme) * Mapping.MaxWeight;
    if (Mesh)
    {
        for (const auto& Pair : MorphWeights)
        {
            if (!OriginalMorphWeights.Contains(Pair.Key)) OriginalMorphWeights.Add(Pair.Key, Mesh->GetMorphTarget(Pair.Key));
            Mesh->SetMorphTarget(Pair.Key, FMath::Clamp(Pair.Value, 0.f, 1.f));
        }
    }
    if (TextureMesh && Textures.Num() > 0)
    {
        if (!Material)
        {
            Material = TextureMesh->CreateDynamicMaterialInstance(MaterialIndex);
            if (Material)
            {
                UTexture* Texture = nullptr;
                Material->GetTextureParameterValue(TextureParameter, Texture);
                InitialTexture = Texture;
                Material->GetVectorParameterValue(UVParameter, InitialUV);
            }
        }
        TextureTime += Dt;
        const FName Name = Info.Volume > 0 ? Info.Phoneme : NAME_None;
        if (Material && (bImmediate || TextureTime >= MinimumTextureDuration || Name.IsNone()))
        {
            if (Name != CurrentTexturePhoneme || bImmediate)
            {
                CurrentTexturePhoneme = Name; TextureTime = 0;
                const auto* Mapping = Textures.FindByPredicate([Name](const FULipSyncTextureMapping& M) { return M.Phoneme == Name; });
                Material->SetTextureParameterValue(TextureParameter, Mapping && Mapping->Texture ? Mapping->Texture.Get() : InitialTexture.Get());
                Material->SetVectorParameterValue(UVParameter, Mapping ? FLinearColor(Mapping->UV.X, Mapping->UV.Y, Mapping->UV.Z, Mapping->UV.W) : InitialUV);
            }
        }
    }
}

void UULipSyncDriverComponent::ResetDriver()
{
    if (Mesh) for (const auto& Pair : OriginalMorphWeights) Mesh->SetMorphTarget(Pair.Key, Pair.Value);
    if (Material) { Material->SetTextureParameterValue(TextureParameter, InitialTexture); Material->SetVectorParameterValue(UVParameter, InitialUV); }
    OriginalMorphWeights.Reset(); Material = nullptr; InitialTexture = nullptr;
    Target = FULipSyncResult(); Ratios.Reset(); Velocities.Reset(); Weights.Reset();
    Volume = VolumeVelocity = 0; CurrentTexturePhoneme = NAME_None;
}
