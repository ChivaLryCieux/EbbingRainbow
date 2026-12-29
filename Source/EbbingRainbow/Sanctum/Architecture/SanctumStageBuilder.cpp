#include "Sanctum/Architecture/SanctumBuilder.h"
#include "Environment/ERLightFilaments.h"
#include "Campaign/Host/ERLayerGameModeBase.h"
#include "Sanctum/Architecture/SanctumRoomRegistry.h"
#include "Sanctum/Combat/SanctumEnemy.h"
#include "Sanctum/Encounter/SanctumEncounter.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

namespace ER::Sanctum
{
namespace
{
	void SpawnMonoliths(
		AActor* Stage,
		USceneComponent* Root,
		const FSanctumBuilder& B,
		const TArray<FMonolithSpawn>& Spawns,
		TArray<TObjectPtr<UStaticMeshComponent>>& OutMonoliths,
		TArray<ASanctumEncounter::FMonolithAnim>& OutAnims)
	{
		for (const FMonolithSpawn& Spawn : Spawns)
		{
			if (!B.Mesh[Tetra]) continue;
			auto* Main = NewObject<UStaticMeshComponent>(Stage);
			Main->SetupAttachment(Root);
			Main->SetMobility(EComponentMobility::Movable);
			Main->SetStaticMesh(B.Mesh[Tetra]);
			Main->SetMaterialByName(TEXT("Ivory"), B.Mat[Porcelain]);
			Main->SetMaterialByName(TEXT("Aurum"), B.Mat[Metal]);
			Main->SetMaterialByName(TEXT("Basalt"), B.Mat[Ink]);
			Main->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Main->SetCanEverAffectNavigation(false);
			Main->SetCastShadow(true);
			Main->SetRelativeTransform(FTransform(FRotator(0, Spawn.WorldYaw, 0), Spawn.WorldPos, FVector(Spawn.Scale)));
			Main->RegisterComponent();

			for (const FTransform& SatLocal : Spawn.SatelliteLocalTransforms)
			{
				auto* Sat = NewObject<UStaticMeshComponent>(Stage);
				Sat->SetupAttachment(Main);
				Sat->SetMobility(EComponentMobility::Movable);
				Sat->SetStaticMesh(B.Mesh[Tetra]);
				Sat->SetMaterialByName(TEXT("Ivory"), B.Mat[Porcelain]);
				Sat->SetMaterialByName(TEXT("Aurum"), B.Mat[Metal]);
				Sat->SetMaterialByName(TEXT("Basalt"), B.Mat[Ink]);
				Sat->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
				Sat->SetCanEverAffectNavigation(false);
				Sat->SetCastShadow(false);
				Sat->SetRelativeTransform(SatLocal);
				Sat->RegisterComponent();
			}

			ASanctumEncounter::FMonolithAnim Anim;
			Anim.BaseLoc = Spawn.WorldPos;
			Anim.BaseYaw = float(Spawn.WorldYaw);
			Anim.BobAmp = Spawn.BobAmp;
			Anim.BobSpeed = Spawn.BobSpeed;
			Anim.YawSpeed = Spawn.YawSpeed;
			Anim.TiltAmp = Spawn.TiltAmp;
			Anim.Phase = Spawn.Phase;
			OutMonoliths.Add(Main);
			OutAnims.Add(Anim);
		}
	}

	void SpawnReliquaries(
		FSanctumBuilder& B,
		const FFloor& Floor,
		TArray<TObjectPtr<UStaticMeshComponent>>& OutRelics)
	{
		OutRelics.SetNum(Floor.Rooms.Num());
		for (int32 I = 0; I < Floor.Rooms.Num(); ++I)
		{
			const FRoom& Room = Floor.Rooms[I];
			if (Room.Hall != EHall::Towers) continue;
			const FTowerGallery Gallery = PlanTowerGallery(Room);
			if (!Gallery.HasReliquary()) continue;
			auto* Relic = B.Movable(Gallery.Relic == 1 ? Amber : Gallery.Relic == 2 ? Ice : Lamp);
			Relic->SetRelativeTransform(FTransform(FRotator(29, 42, 45), Gallery.Point(Room, Gallery.RelicPoint()), FVector(.31, .31, .78)));
			Relic->SetVisibility(true);
			OutRelics[I] = Relic;
		}
	}

	FVector KeyPosition(ASanctumEncounter& Stage, const FRoom& Room)
	{
		const FVector Anchor = Stage.ToWorld(TrialKeyAnchor(Room));
		FHitResult Hit;
		const bool bFloor = Stage.GetWorld()->LineTraceSingleByChannel(
			Hit, Anchor + FVector(0, 0, 180), Anchor - FVector(0, 0, 240), ECC_WorldStatic);
		return Stage.ToLocal(FVector(Anchor.X, Anchor.Y, (bFloor ? Hit.ImpactPoint.Z : Anchor.Z - 20.) + 125.));
	}

	void SpawnTrialKeys(
		ASanctumEncounter* Stage,
		FSanctumBuilder& B,
		const FFloor& Floor,
		TArray<TObjectPtr<UStaticMeshComponent>>& OutTrialKeys,
		TArray<TObjectPtr<UPointLightComponent>>& OutTrialKeyLights,
		TArray<FVector>& OutBaseLocs)
	{
		OutTrialKeys.SetNum(Floor.Rooms.Num());
		OutTrialKeyLights.SetNum(Floor.Rooms.Num());
		OutBaseLocs.Init(FVector::ZeroVector, Floor.Rooms.Num());

		for (int32 I = 0; I < Floor.Rooms.Num(); ++I)
		{
			const FRoom& Room = Floor.Rooms[I];
			if (!Room.Encounter()) continue;

			const FVector KeyLoc = KeyPosition(*Stage, Room);
			UStaticMeshComponent* KeyMesh = B.Movable(Amber);
			KeyMesh->SetRelativeTransform(FTransform(FRotator(28.f, 45.f, 35.f), KeyLoc, FVector(0.58f, 0.58f, 0.58f)));
			KeyMesh->SetVisibility(true);

			UPointLightComponent* KeyLight = NewObject<UPointLightComponent>(Stage);
			KeyLight->SetupAttachment(KeyMesh);
			KeyLight->SetMobility(EComponentMobility::Movable);
			KeyLight->SetCastShadows(false);
			KeyLight->SetUseInverseSquaredFalloff(false);
			KeyLight->SetLightFalloffExponent(2.f);
			KeyLight->SetLightColor(FLinearColor(1.0f, 0.72f, 0.16f));
			KeyLight->SetIntensity(4.5f);
			KeyLight->SetAttenuationRadius(680.f);
			KeyLight->MaxDrawDistance = 9000.f;
			KeyLight->MaxDistanceFadeRange = 1600.f;
			KeyLight->RegisterComponent();

			OutTrialKeys[I] = KeyMesh;
			OutTrialKeyLights[I] = KeyLight;
			OutBaseLocs[I] = KeyLoc;
		}
	}
}
}

void ASanctumEncounter::WakeRoom(int32 RoomIdx)
{
	using namespace ER::Sanctum;
	UWorld* World = GetWorld();
	const FRoom& Room = Floor.Rooms[RoomIdx];
	if (Motion && TrialKeys[RoomIdx]) TrialKeyBaseLocs[RoomIdx] = KeyPosition(*this, Room);
	const FVector WorldCenter = ToWorld(Room.Center());
	auto WorldPoint = [&](const FVector& P) { return ToWorld(Room.InteriorPoint(P)); };
	if (Room.Hall == EHall::Arrival || Room.Hall == EHall::Garden) return;

	FRandomStream DroneRng(Room.DetailSeed ^ 0xD204E1);
	const int32 DroneCount = (Room.Hall == EHall::Gate)
		? 6
		: ((Room.Hall == EHall::Hollow || Room.Hall == EHall::Towers) ? 5 : 4);
	TArray<FVector> RoomDronePositions;

	for (int32 DIdx = 0; DIdx < DroneCount; ++DIdx)
	{
		const EDroneKind Kind = (DIdx % 3 == 1) ? EDroneKind::SciFi : EDroneKind::Concept;
		const float CheckRadius = (Kind == EDroneKind::Concept) ? 145.f : 175.f;
		const float MinRad = (Room.Hall == EHall::Towers) ? 1250.f : 700.f;
		const float MaxRad = FMath::Max(MinRad + 350.f, float(Room.Half) * 0.62f);

		FVector ChosenPos = WorldPoint(FVector(MinRad, 0.f, 440.f));
		bool bFoundClear = false;
		FVector BestFallback = ChosenPos;

		for (int32 Attempt = 0; Attempt < 24; ++Attempt)
		{
			const float Angle = float(DIdx) * (2.f * PI / float(DroneCount)) + float(Attempt) * 0.68f + DroneRng.FRandRange(-0.4f, 0.4f);
			const float Rad = DroneRng.FRandRange(MinRad, MaxRad);
			FVector LocalXY(Rad * FMath::Cos(Angle), Rad * FMath::Sin(Angle), 0.f);
			if (Room.Hall == EHall::Gate && LocalXY.X > float(Room.Half) - 1400.f)
			{
				LocalXY.X = float(Room.Half) - 1500.f;
			}

			const FVector ProbeTop = WorldPoint(FVector(LocalXY.X, LocalXY.Y, FMath::Min(float(Room.Height) - 340.f, 1150.f)));
			const FVector ProbeBot = WorldPoint(FVector(LocalXY.X, LocalXY.Y, -650.f));

			FHitResult FloorHit;
			float LocalFloorZ = float(WorldCenter.Z);
			if (World->SweepSingleByChannel(
					FloorHit, ProbeTop, ProbeBot, FQuat::Identity, ECC_WorldStatic,
					FCollisionShape::MakeSphere(CheckRadius * 0.65f)))
			{
				LocalFloorZ = FloorHit.Location.Z - CheckRadius * 0.65f;
			}

			const FVector CeilStart(ProbeTop.X, ProbeTop.Y, LocalFloorZ + 120.f);
			const FVector CeilEnd(ProbeTop.X, ProbeTop.Y, float(WorldCenter.Z) + float(Room.Height) - 180.f);
			FHitResult CeilHit;
			float LocalCeilZ = float(WorldCenter.Z) + float(Room.Height);
			if (World->SweepSingleByChannel(
					CeilHit, CeilStart, CeilEnd, FQuat::Identity, ECC_WorldStatic,
					FCollisionShape::MakeSphere(CheckRadius * 0.65f)))
			{
				LocalCeilZ = CeilHit.Location.Z + CheckRadius * 0.65f;
			}

			if (LocalCeilZ - LocalFloorZ < CheckRadius * 2.f + 160.f)
			{
				continue;
			}

			const float MinSafeZ = LocalFloorZ + CheckRadius + 75.f;
			const float MaxSafeZ = FMath::Max(MinSafeZ + 20.f, LocalCeilZ - CheckRadius - 75.f);
			const float SpawnZ = FMath::Clamp(LocalFloorZ + DroneRng.FRandRange(240.f, 620.f), MinSafeZ, MaxSafeZ);
			const FVector Candidate(ProbeTop.X, ProbeTop.Y, SpawnZ);
			BestFallback = Candidate;

			const FCollisionShape ProbeShape = FCollisionShape::MakeSphere(CheckRadius);
			if (World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_WorldStatic, ProbeShape) ||
				World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_WorldDynamic, ProbeShape))
			{
				continue;
			}

			bool bNearMonolith = false;
			for (const TObjectPtr<UStaticMeshComponent>& MonoPtr : Monoliths)
			{
				if (const UStaticMeshComponent* Mono = MonoPtr.Get())
				{
					const float SafeMonoDist = Mono->Bounds.SphereRadius + CheckRadius + 100.f;
					if (FVector::DistSquared(Candidate, Mono->GetComponentLocation()) < FMath::Square(SafeMonoDist))
					{
						bNearMonolith = true;
						break;
					}
				}
			}
			if (bNearMonolith) continue;

			bool bNearSibling = false;
			for (const FVector& PrevPos : RoomDronePositions)
			{
				if (FVector::DistSquared(Candidate, PrevPos) < FMath::Square(360.f))
				{
					bNearSibling = true;
					break;
				}
			}
			if (bNearSibling) continue;

			ChosenPos = Candidate;
			bFoundClear = true;
			break;
		}

		if (!bFoundClear)
		{
			ChosenPos = BestFallback;
		}
		RoomDronePositions.Add(ChosenPos);

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASanctumDrone* Drone = World->SpawnActor<ASanctumDrone>(ChosenPos, FRotator::ZeroRotator, SpawnParams))
		{
			if (Motion)
			{
				Drone->SetOrbitHost(this);
				Drone->AddTickPrerequisiteActor(Host);
			}
			// Match a floor built all at once, independent of the player's route.
			Drone->InitDrone(Kind, WorldCenter, float(Room.Half), float(Room.Height), RoomIdx,
				Room.DetailSeed ^ (0x91A0 + DIdx * 131), Motion ? 0 : Run.Pressure);
			Drones.Add(Drone);
		}
	}
}

void ASanctumEncounter::Build(const TArray<ER::Sanctum::FMonolithSpawn>* EmbeddedMonolithSpawns)
{
	using namespace ER::Sanctum;
	FSanctumBuilder B(this, nullptr, Motion != nullptr);
	if (!Motion)
	{
		B.Atmosphere();
		FSanctumStructure(Floor).BuildAll(B);
	}
	// A streamed floor keeps its builder records outside this actor while the
	// sections are still arriving. A direct floor consumes the current builder.
	SpawnMonoliths(this, GetRootComponent(), B,
		Motion && EmbeddedMonolithSpawns ? *EmbeddedMonolithSpawns : B.MonolithSpawns,
		Monoliths, MonolithAnims);
	SpawnReliquaries(B, Floor, Relics);

	const FRoom& End = Floor.Rooms[Floor.Exit];
	const FVector P = End.Center() - FVector(End.Half - 20, 0, -DoorHeight * .5);
	Door = B.Movable(Onyx);
	Door->SetRelativeTransform(FTransform(FQuat::Identity, P, FVector(.5, 6.4, 4.4)));
	SetDoor();
	for (int32 J = 0; J < 6; ++J) Cores.Add(B.Movable(Amber));
	for (auto& Core : Cores) UERLightFilaments::Halo(Core.Get());
	for (int32 J = 0; J < 32; ++J) Warning.Add(B.Movable(Amber));

	SpawnTrialKeys(this, B, Floor, TrialKeys, TrialKeyLights, TrialKeyBaseLocs);
	if (!Motion)
	{
		for (int32 I = 0; I < Floor.Rooms.Num(); ++I) WakeRoom(I);
	}
}
