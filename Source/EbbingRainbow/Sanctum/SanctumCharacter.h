#pragma once

#include "CoreMinimal.h"
#include "Legacy/Hall/HallFirstPersonCharacter.h"
#include "SanctumCharacter.generated.h"

class ASanctumRifle;

UCLASS()
class EBBINGRAINBOW_API ASanctumCharacter : public AHallFirstPersonCharacter
{
	GENERATED_BODY()

public:
	ASanctumCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void SetSprinting(bool bSprint) override;

	void DoReload();
	ASanctumRifle* GetSanctumRifle() const;
	bool IsSprinting() const { return bSprinting; }

protected:
	virtual bool CanFireWeapon() const override;

private:
	bool bSprinting = false;
	float BaseFOV = 94.0f;
	float SprintFOV = 102.0f;
};
