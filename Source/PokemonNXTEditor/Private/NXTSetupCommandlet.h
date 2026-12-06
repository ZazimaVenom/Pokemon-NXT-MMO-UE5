#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NXTSetupCommandlet.generated.h"

// The commandlet runs the same importer as the editor's Tools menu.
UCLASS()
class UNXTSetupCommandlet : public UCommandlet
{
 GENERATED_BODY()
public:
 UNXTSetupCommandlet();
 virtual int32 Main(const FString& Params) override;
};
