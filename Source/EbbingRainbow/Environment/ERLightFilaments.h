#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "ERLightFilaments.generated.h"

/** One translucent mesh per source. Everything, including animation, is in the parent's space. */
UCLASS()
class UERLightFilaments final : public UProceduralMeshComponent
{
	GENERATED_BODY()
public:
	UERLightFilaments(const FObjectInitializer& Init);
	static UERLightFilaments* Solar(USceneComponent* Parent, double Radius);
	static void Skylight(USceneComponent* Parent, const TArray<FVector>& Apertures, FName ShellTag);
	static UERLightFilaments* Halo(USceneComponent* Parent);
	static void Shatter(USceneComponent* Parent, const FVector& Hit);
	virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* Tick) override;

private:
	enum class ESource : uint8 { Sun, Glass, Seal, Burst };
	static UERLightFilaments* Make(USceneComponent* Parent, ESource Source);
	void Refresh();
	void BuildSun();
	void BuildGlass();
	void BuildSeal(bool bBurst);
	void Strand(FVector A, FVector B, FVector WidthA, FVector WidthB, FLinearColor From, FLinearColor To);
	void Crystal(FVector P, FVector Axis, double Width, FLinearColor Tint);
	ESource Kind = ESource::Seal;
	double Size = 1.;
	double Age = 0.;
	TArray<FVector> Windows;
	TArray<FVector> Points;
	TArray<FLinearColor> Light;
	TArray<int32> Triangles;
};
