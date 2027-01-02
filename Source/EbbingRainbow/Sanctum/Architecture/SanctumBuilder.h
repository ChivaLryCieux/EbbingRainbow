#pragma once

#include "CoreMinimal.h"
#include "Sanctum/Architecture/SanctumPlan.h"

class AActor;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

namespace ER::Sanctum
{
	enum EFinish : int32
	{
		Slab, Onyx, Stone, Collider, Guard, Paving, Ink, Porcelain, Metal, Lamp, Amber, Ice, Water,
		StairCore, WallPanel, CeilingPanel,
		// Keep existing finish IDs stable: they seed the panel detailing.
		Oculus, Arcade, Tower, Rib, Vault = Rib + 2, Lantern, Votive, Clepsydra, Flowers,
		Halo, Sun, Nucleus, Grip, Wire, Shoe, HelixL, HelixR, Spindle, TreadCap, Sector, SectorL, Tetra, Calyx, Count
	};

	// Geometry tier controls visibility and cost only. Each tier batches by
	// the actual material instance of the surface that supports it.
	enum class EPanelLayer : uint8 { Mass, Relief, Chip, Count };

	inline const FLinearColor Cool(.67f, .84f, 1.f);
	inline const FLinearColor Warm(1.f, .79f, .53f);

	struct FMonolithSpawn
	{
		FVector WorldPos = FVector::ZeroVector;
		double WorldYaw = 0.0;
		double Scale = 20.0;
		float BobAmp = 48.0f;
		float BobSpeed = 0.72f;
		float YawSpeed = 4.0f;
		float TiltAmp = 1.6f;
		float Phase = 0.0f;
		TArray<FTransform> SatelliteLocalTransforms;
	};

	struct FRoomBuildContext
	{
		const FFloor& Floor;
		const FRoom& Room;
		int32 RoomIndex = INDEX_NONE;
		FInterior Interior;
		FRoomAssembly Assembly;
		FRandomStream DetailRng;
		int32 PosterWallDir = INDEX_NONE;
		int32 PosterLocalSide = INDEX_NONE;
	};

	/**
	 * 「无天穹」模块化箱庭构建器：
	 * 承载材质/网格资产表、ISMC 实例批处理、碰撞/导航分离以及跨房型通用建筑原语。
	 */
	class FSanctumBuilder
	{
	public:
		explicit FSanctumBuilder(AActor* InOwner, TSubclassOf<UInstancedStaticMeshComponent> InMovingBatch = nullptr,
			bool bInOrbitalMaterials = false);

		void Frame(FVector P, double Yaw = 0.0);
		FVector World(FVector P) const { return Origin + Basis.RotateVector(P); }

		void Part(EFinish M, FVector P, FVector Size, double Yaw = 0.0);
		void Ramp(FVector From, FVector To, double Width);
		void OrientedBox(EFinish M, FVector P, FVector Size, const FQuat& LocalRot);
		void Box(EFinish M, double X, double Y, double Z, double L, double W, double H);
		void ArcadeWithCollision(FVector P, FVector Scale, double Yaw = 0.0);

		void Atmosphere();
		void Light(FVector P, FLinearColor Color, float Power, float Radius, bool bKey = false);
		void Flush();
		UStaticMeshComponent* Movable(EFinish M);

		void Footlight(double X, double Y);
		void Hallway(const FRoom& A, const FRoom& B);
		void Relief(double X, double Y, int32 Side, double H, FRandomStream& Cuts);
		void Envelope(const FRoom& R, int32 PosterWallDir);
		void WallPanels(const FRoom& R, int32 Direction, bool bPoster);
		void PilasterPanels(FVector Foot, double Height, int32 Seed);
		void CeilingPanels(const FRoom& R);
		void HallwayPanels(double Length, double LightWidth, int32 Seed);
		void DetailBlocks(const FRoom& R, const TStaticArray<int32, Count>& First);
		void DetailOrders(const FRoom& R, const TStaticArray<int32, Count>& First);
		void StairPanels(FVector Foot, FVector Run, double Width, int32 Steps);
		void FasciaPanels(FVector Start, FVector End, double Width, double Height, EFinish Host);
		void Balustrade(FVector A, FVector B, bool bDeck = false);
		void StepBlock(FVector Top, double Run, double Width, double Depth, double Yaw, double Rise);
		void Flight(FVector Start, int32 Direction, int32 Steps, double Tread, double Width);
		void PerlinFloor(const FRoom& R, const FInterior& Interior, const FRoomAssembly& Assembly, bool bDark, bool bHasSunkenPit);
		void Grove(double X, double Y, double Scale, FRandomStream& Rng, int32 TreeSeed);
		void SideAisle(const FRoom& R);
		void FurnishPerimeter(const FRoom& Room);
		void Chapel(const FRoom& Room, int32 Side);
		void SeedVessel(FVector P, double Scale, double Yaw);
		void LightWell(const FRoom& R);

		AActor* Owner = nullptr;
		TSubclassOf<UInstancedStaticMeshComponent> MovingBatch;
		bool bOrbitalMaterials = false;
		TArray<FTransform> Parts[Count];
		TMap<UMaterialInterface*, TArray<FTransform>> PanelParts[int32(EPanelLayer::Count)];
		UStaticMesh* Mesh[Count] = {};
		UMaterialInterface* Mat[Count] = {};
		static constexpr int32 FirTreeCount = 4;
		UStaticMesh* FirMeshes[FirTreeCount] = {};
		TArray<FTransform> FirParts[FirTreeCount];
		TArray<FMonolithSpawn> MonolithSpawns;
		FVector Origin = FVector::ZeroVector;
		FQuat Basis = FQuat::Identity;
		double Extent = 0.0;
		int32 DetailSeed = 0;
		TSet<FIntVector> EndPosts;
	};
}
