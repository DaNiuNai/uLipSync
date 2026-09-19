#include "ULipSyncProfile.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool UULipSyncProfile::Validate(FString& Error) const
{
    Error.Reset();
    if (TargetSampleRate < 8000 || TargetSampleRate > 48000 || SampleCount < 64 || SampleCount > 8192 || !FMath::IsPowerOfTwo(SampleCount)
        || MelFilterBankChannels < 13 || MelFilterBankChannels > 128 || CalibrationHistory < 1 || CalibrationHistory > 256
        || static_cast<uint8>(CompareMethod) > 2 || Phonemes.Num() > 256)
    {
        Error = TEXT("Invalid analysis settings: window must be a power of two (64..8192), rate 8000..48000, mel channels 13..128, history 1..256.");
        return false;
    }
    for (const auto& Phoneme : Phonemes)
    {
        if (Phoneme.Name.IsNone() || Phoneme.Samples.Num() > 256)
        {
            Error = TEXT("Phoneme needs a name and at most 256 calibration samples.");
            return false;
        }
        for (const auto& Sample : Phoneme.Samples)
        {
            if (Sample.Values.Num() != 12)
            {
                Error = TEXT("Every calibration sample must have exactly 12 MFCC coefficients.");
                return false;
            }
            for (float Value : Sample.Values)
            {
                if (!FMath::IsFinite(Value) || FMath::Abs(Value) > 1.e6f)
                {
                    Error = TEXT("MFCC coefficients must be finite and within +/-1000000.");
                    return false;
                }
            }
        }
    }
    return true;
}

bool UULipSyncProfile::AddCalibrationSample(int32 Index, const TArray<float>& MFCC)
{
    if (!Phonemes.IsValidIndex(Index) || MFCC.Num() != 12 || CalibrationHistory < 1 || CalibrationHistory > 256) return false;
    for (float Value : MFCC) if (!FMath::IsFinite(Value) || FMath::Abs(Value) > 1.e6f) return false;
    Modify();
    auto& Samples = Phonemes[Index].Samples;
    Samples.Add(FULipSyncMFCC{MFCC});
    if (Samples.Num() > CalibrationHistory) Samples.RemoveAt(0, Samples.Num() - CalibrationHistory);
    return true;
}

bool UULipSyncProfile::ImportJson(const FString& Json, FString& Error)
{
    TSharedPtr<FJsonObject> Root;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
    {
        Error = TEXT("Invalid JSON object.");
        return false;
    }
    // Parse into a temporary asset so invalid imports cannot partially change this profile.
    UULipSyncProfile* Temp = NewObject<UULipSyncProfile>();
    int32 MFCCNum = 12, Method = 1;
    const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
    if (!Root->TryGetNumberField(TEXT("mfccNum"), MFCCNum) || MFCCNum != 12
        || !Root->TryGetNumberField(TEXT("targetSampleRate"), Temp->TargetSampleRate)
        || !Root->TryGetNumberField(TEXT("sampleCount"), Temp->SampleCount)
        || !Root->TryGetNumberField(TEXT("melFilterBankChannels"), Temp->MelFilterBankChannels)
        || !Root->TryGetNumberField(TEXT("mfccDataCount"), Temp->CalibrationHistory)
        || !Root->TryGetBoolField(TEXT("useStandardization"), Temp->bUseStandardization)
        || !Root->TryGetNumberField(TEXT("compareMethod"), Method) || Method < 0 || Method > 2
        || !Root->TryGetArrayField(TEXT("mfccs"), Entries) || Entries->Num() > 256)
    {
        Error = TEXT("Expected a Unity uLipSync Profile JSON with 12 MFCC coefficients and all analysis settings.");
        return false;
    }
    Temp->CompareMethod = static_cast<EULipSyncCompareMethod>(Method);
    for (const auto& Entry : *Entries)
    {
        const TSharedPtr<FJsonObject>* Obj = nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
        FString Name;
        if (!Entry->TryGetObject(Obj) || !Obj->IsValid() || !(*Obj)->TryGetStringField(TEXT("name"), Name)
            || Name.IsEmpty() || !(*Obj)->TryGetArrayField(TEXT("mfccCalibrationDataList"), Samples) || Samples->Num() > 256)
        {
            Error = TEXT("Invalid phoneme or calibration list."); return false;
        }
        FULipSyncPhoneme Phoneme;
        Phoneme.Name = FName(Name);
        for (const auto& Sample : *Samples)
        {
            const TSharedPtr<FJsonObject>* SampleObj = nullptr;
            const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
            if (!Sample->TryGetObject(SampleObj) || !SampleObj->IsValid() || !(*SampleObj)->TryGetArrayField(TEXT("array"), Values) || Values->Num() != 12)
            {
                Error = TEXT("Invalid MFCC array."); return false;
            }
            FULipSyncMFCC Data;
            for (const auto& Value : *Values)
            {
                double Number;
                if (!Value->TryGetNumber(Number) || !FMath::IsFinite(Number) || FMath::Abs(Number) > 1.e6)
                {
                    Error = TEXT("Invalid MFCC number."); return false;
                }
                Data.Values.Add(static_cast<float>(Number));
            }
            Phoneme.Samples.Add(MoveTemp(Data));
        }
        Temp->Phonemes.Add(MoveTemp(Phoneme));
    }
    if (!Temp->Validate(Error)) return false;
    Modify();
    TargetSampleRate = Temp->TargetSampleRate;
    SampleCount = Temp->SampleCount;
    MelFilterBankChannels = Temp->MelFilterBankChannels;
    CalibrationHistory = Temp->CalibrationHistory;
    bUseStandardization = Temp->bUseStandardization;
    CompareMethod = Temp->CompareMethod;
    Phonemes = MoveTemp(Temp->Phonemes);
    return true;
}

FString UULipSyncProfile::ExportJson() const
{
    auto Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("mfccNum"), 12);
    Root->SetNumberField(TEXT("mfccDataCount"), CalibrationHistory);
    Root->SetNumberField(TEXT("melFilterBankChannels"), MelFilterBankChannels);
    Root->SetNumberField(TEXT("targetSampleRate"), TargetSampleRate);
    Root->SetNumberField(TEXT("sampleCount"), SampleCount);
    Root->SetBoolField(TEXT("useStandardization"), bUseStandardization);
    Root->SetNumberField(TEXT("compareMethod"), static_cast<uint8>(CompareMethod));
    TArray<TSharedPtr<FJsonValue>> Entries;
    for (const auto& Phoneme : Phonemes)
    {
        auto Obj = MakeShared<FJsonObject>();
        Obj->SetStringField(TEXT("name"), Phoneme.Name.ToString());
        TArray<TSharedPtr<FJsonValue>> Samples;
        for (const auto& Sample : Phoneme.Samples)
        {
            auto SampleObj = MakeShared<FJsonObject>();
            TArray<TSharedPtr<FJsonValue>> Values;
            for (float Value : Sample.Values) Values.Add(MakeShared<FJsonValueNumber>(Value));
            SampleObj->SetArrayField(TEXT("array"), Values);
            Samples.Add(MakeShared<FJsonValueObject>(SampleObj));
        }
        Obj->SetArrayField(TEXT("mfccCalibrationDataList"), Samples);
        Entries.Add(MakeShared<FJsonValueObject>(Obj));
    }
    Root->SetArrayField(TEXT("mfccs"), Entries);
    FString Json;
    FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
    return Json;
}

bool UULipSyncProfile::ImportJsonFile(const FString& Filename, FString& Error)
{
    FString Json;
    if (!FFileHelper::LoadFileToString(Json, *Filename)) { Error = TEXT("Cannot read profile file."); return false; }
    return ImportJson(Json, Error);
}

bool UULipSyncProfile::ExportJsonFile(const FString& Filename) const
{
    return FFileHelper::SaveStringToFile(ExportJson(), *Filename, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
