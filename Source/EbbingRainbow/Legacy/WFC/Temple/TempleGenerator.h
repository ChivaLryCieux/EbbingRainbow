// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Legacy/WFC/WFC3DArenaGeneratorBase.h"
#include "TempleGenerator.generated.h"

/** Fixed 76 m arena. The playable court graph is independent of its architectural dressing. */
UCLASS()
class EBBINGRAINBOW_API ATempleGenerator : public AWFC3DArenaGeneratorBase
{
	GENERATED_BODY()

public:
	virtual bool Generate(const FWFCGenerationRequest& Request) override;
	virtual void ClearGenerated() override;

protected:
	virtual FVector GetCellWorldSize() const override { return FVector(400.f); }

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Batches;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> Atmosphere;
};
