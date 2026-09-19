#include "ULipSyncImportSamplesCommandlet.h"
#include "ULipSyncProfile.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UULipSyncImportSamplesCommandlet::UULipSyncImportSamplesCommandlet()
{
    IsClient = false; IsServer = false; IsEditor = true; LogToConsole = true;
}
int32 UULipSyncImportSamplesCommandlet::Main(const FString&)
{
    const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("uLipSync"));
    if (!Plugin) return 1;
    TArray<FString> Files;
    const FString Directory = Plugin->GetBaseDir() / TEXT("Resources/Profiles");
    IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
    if (Files.IsEmpty()) { UE_LOG(LogTemp, Error, TEXT("No bundled profiles found.")); return 1; }
    for (const FString& File : Files)
    {
        FString Name = FPaths::GetBaseFilename(File).Replace(TEXT("-"), TEXT("_"));
        const FString PackageName = TEXT("/uLipSync/Profiles/") + Name;
        if (FPackageName::DoesPackageExist(PackageName)) { UE_LOG(LogTemp, Display, TEXT("Skip existing %s"), *PackageName); continue; }
        UPackage* Package = CreatePackage(*PackageName);
        auto* Profile = NewObject<UULipSyncProfile>(Package, *Name, RF_Public | RF_Standalone);
        FString Error;
        if (!Profile->ImportJsonFile(Directory / File, Error)) { UE_LOG(LogTemp, Error, TEXT("%s: %s"), *File, *Error); return 1; }
        const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
        FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone; Args.SaveFlags = SAVE_NoError;
        if (!UPackage::SavePackage(Package, Profile, *Filename, Args)) return 1;
        UE_LOG(LogTemp, Display, TEXT("Created %s"), *PackageName);
    }
    return 0;
}
