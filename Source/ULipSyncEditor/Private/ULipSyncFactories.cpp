#include "ULipSyncFactories.h"
#include "ULipSyncProfile.h"
#include "ULipSyncBakedData.h"
#include "Misc/FileHelper.h"
#include "Misc/FeedbackContext.h"

UULipSyncProfileFactory::UULipSyncProfileFactory()
{
	SupportedClass = UULipSyncProfile::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UULipSyncProfileFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags,
                                                   UObject*, FFeedbackContext*)
{
	auto* Profile = NewObject<UULipSyncProfile>(Parent, Class, Name, Flags);
	for (const TCHAR* Phoneme : {TEXT("A"), TEXT("I"), TEXT("U"), TEXT("E"), TEXT("O"), TEXT("N")})
	{
		FULipSyncPhoneme Entry;
		Entry.Name = Phoneme;
		Profile->Phonemes.Add(Entry);
	}
	return Profile;
}

UULipSyncBakedDataFactory::UULipSyncBakedDataFactory()
{
	SupportedClass = UULipSyncBakedData::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UULipSyncBakedDataFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags,
                                                     UObject*, FFeedbackContext*)
{
	return NewObject<UULipSyncBakedData>(Parent, Class, Name, Flags);
}

UULipSyncProfileImportFactory::UULipSyncProfileImportFactory()
{
	SupportedClass = UULipSyncProfile::StaticClass();
	bEditorImport = true;
	Formats.Add(TEXT("json;Unity uLipSync Profile"));
}

bool UULipSyncProfileImportFactory::FactoryCanImport(const FString& Filename)
{
	auto* Profile = NewObject<UULipSyncProfile>();
	FString Error;
	return Profile->ImportJsonFile(Filename, Error);
}

UObject* UULipSyncProfileImportFactory::FactoryCreateFile(UClass* Class, UObject* Parent, FName Name,
                                                          EObjectFlags Flags, const FString& Filename, const TCHAR*,
                                                          FFeedbackContext* Warn, bool& bCancelled)
{
	bCancelled = false;
	auto* Profile = NewObject<UULipSyncProfile>(Parent, Class, Name, Flags);
	FString Error;
	if (!Profile->ImportJsonFile(Filename, Error))
	{
		if (Warn) Warn->Logf(ELogVerbosity::Error, TEXT("%s"), *Error);
		return nullptr;
	}
	return Profile;
}
