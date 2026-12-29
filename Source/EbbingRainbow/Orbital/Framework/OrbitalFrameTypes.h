#pragma once

#include "CoreMinimal.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Framework/OrbitalKinematics.h"

class AActor;
class UPrimitiveComponent;

/**
 * Pure C++ read-only provider interface bridging Orbital/Framework reference-frame consumers
 * (such as UOrbitalReferenceFrameComponent) with a game's stage or solar-system manager.
 */
class EBBINGRAINBOW_API IOrbitalFrameProvider
{
public:
	virtual ~IOrbitalFrameProvider() = default;

	virtual const FOrbitalBodyRuntime* GetBody(int32 Index) const = 0;
	virtual const FOrbitalBodyRuntime* FindBodyForActor(const AActor* QueryActor) const = 0;
	virtual int32 FindReferenceBody(
		const FVector& WorldPoint,
		int32 CurrentBodyIndex,
		bool& bOutCoRotate,
		FOrbitalGravitySample* OutGravity = nullptr,
		const AOrbitalGravityZone* CurrentZone = nullptr) const = 0;
	virtual FVector GetBodyVelocityAt(int32 BodyIndex, const FVector& WorldPoint, bool bIncludeSpin) const = 0;
	virtual AActor* GetBodyHostActor(int32 BodyIndex) const = 0;

	/** Optional override to resolve a capture body key + display label for HUD/events (e.g. Sun fallback). */
	virtual bool ResolveGravityCaptureInfo(const AOrbitalGravityZone* Zone, int32& OutKey, FString& OutLabel) const
	{
		return false;
	}
};

/** Optional query for a body-local moving platform/slab that carries a grounded character. */
using FOrbitalMovingFloorQuery = TFunction<bool(
	const FOrbitalBodyRuntime& Body,
	const UPrimitiveComponent* FloorComponent,
	FTransform& OutPrevLocalTransform,
	FTransform& OutCurrLocalTransform)>;

/** Optional per-frame context passed from a character/pawn into UOrbitalReferenceFrameComponent. */
struct FOrbitalFrameStepOptions
{
	/** Force 6DOF mode even inside a biped gravity zone (e.g. while piloting a spacecraft). */
	bool bForceSixDof = false;
	/** Suppress built-in gravity/Zero-G movement mode transitions (e.g. while riding a rail or zipline). */
	bool bSuppressMovementModeChanges = false;
	/** Skip body-to-view smooth lag in Zero-G (snap BodyQuat directly to ViewQuat, e.g. rigid vehicle cockpit). */
	bool bSnapBodyToViewInZeroG = false;
	/** Optional actor ignored during analytic altimeter trace (e.g. piloted vehicle). */
	const AActor* IgnoredAltimeterActor = nullptr;
	/** Optional roll input override (e.g. automated tests or external pilot controls). */
	bool bHasRollInputOverride = false;
	float RollInputOverride = 0.f;
};
