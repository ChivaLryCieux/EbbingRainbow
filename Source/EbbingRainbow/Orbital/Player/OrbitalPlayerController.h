#pragma once

#include "CoreMinimal.h"
#include "Campaign/Host/ERLayerPlayerController.h"
#include "OrbitalPlayerController.generated.h"

/**
 * Custom PlayerController that extends AERLayerPlayerController and bypasses
 * world-Z pitch clamping for unrestricted 6DOF rotation in Zero-G and arbitrary gravity.
 */
UCLASS()
class EBBINGRAINBOW_API AOrbitalPlayerController : public AERLayerPlayerController
{
	GENERATED_BODY()

public:
	AOrbitalPlayerController();
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void UpdateRotation(float DeltaTime) override;

	/** Cosmos 标题/暂停前端输入：显示光标、允许点击 UI，同时保留 Esc 键的 GameAndUI 路由。 */
	void SetFrontEndInputMode(bool bStopMovement = true);

private:
	void OnEscapePressed();
};
