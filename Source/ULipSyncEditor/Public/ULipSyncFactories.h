#pragma once
#include "Factories/Factory.h"
#include "ULipSyncFactories.generated.h"

UCLASS()
class UULipSyncProfileFactory : public UFactory
{
	GENERATED_BODY()

public:
	UULipSyncProfileFactory();
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context,
	                                  FFeedbackContext* Warn) override;
};

UCLASS()
class UULipSyncProfileImportFactory : public UFactory
{
	GENERATED_BODY()

public:
	UULipSyncProfileImportFactory();
	virtual bool FactoryCanImport(const FString& Filename) override;
	virtual UObject* FactoryCreateFile(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags,
	                                   const FString& Filename, const TCHAR* Parms, FFeedbackContext* Warn,
	                                   bool& bCancelled) override;
};

UCLASS()
class UULipSyncBakedDataFactory : public UFactory
{
	GENERATED_BODY()

public:
	UULipSyncBakedDataFactory();
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context,
	                                  FFeedbackContext* Warn) override;
};
