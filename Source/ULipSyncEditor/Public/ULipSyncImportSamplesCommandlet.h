#pragma once
#include "Commandlets/Commandlet.h"
#include "ULipSyncImportSamplesCommandlet.generated.h"

/** Creates bundled profile assets; existing packages are skipped. */
UCLASS()
class UULipSyncImportSamplesCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UULipSyncImportSamplesCommandlet();
    virtual int32 Main(const FString& Params) override;
};
