#pragma once

#include "CoreMinimal.h"
#include "Components/ComboBoxString.h"
#include "NXTChoice.generated.h"

// InitFont and InitForegroundColor are construction-only on UE 5.8.
UCLASS()
class UNXTChoice : public UComboBoxString
{
 GENERATED_BODY()
public:
 UNXTChoice(const FObjectInitializer& ObjectInitializer);
};
