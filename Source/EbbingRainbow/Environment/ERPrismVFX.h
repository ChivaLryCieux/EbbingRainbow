#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ERPrismVFX.generated.h"

class UNiagaraComponent;
class USceneComponent;

UENUM(BlueprintType)
enum class EERPrism : uint8
{
	Mirage, Pyre, Aureole, Helix, Lance, Cinders, Aurum,
	Petals, Distortion, Detonation, Plume
};

/** Parent-local centimetres. For a beam use (A+B)/2 and B-A. */
USTRUCT(BlueprintType)
struct FERPrismSprite
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Prism")
	FVector Center = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Prism")
	FVector Axis = FVector(0, 0, 144);
};

UCLASS()
class EBBINGRAINBOW_API UERPrismVFX : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Persistent local batch. Destroy the returned component when a pooled owner retires. */
	UFUNCTION(BlueprintCallable, Category="VFX|Prism")
	static UNiagaraComponent* AttachPrism(USceneComponent* Parent, EERPrism Effect,
		const TArray<FERPrismSprite>& Sprites, float WidthCm = 144.f,
		FLinearColor Tint = FLinearColor::White, float Gain = 1.f);

	/** Reuse a batch for moving segments. The emitter bursts again only when the count changes. */
	UFUNCTION(BlueprintCallable, Category="VFX|Prism")
	static bool UpdatePrism(UNiagaraComponent* Batch, const TArray<FERPrismSprite>& Sprites,
		float WidthCm = 144.f, FLinearColor Tint = FLinearColor::White, float Gain = 1.f);
};
