#include "Orbital/Glacier/OrbitalGlacierOcean.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Core/ERLog.h"
#include "Materials/MaterialInterface.h"

namespace OrbitalGlacierOcean
{
namespace
{
	using OrbitalGlacierSite::ReferenceRadius;
	// Plane phases sampled on the unit sphere have no pole or longitude singularity.
	const FVector K[] = {
		FVector(.94, .21, -.26).GetSafeNormal() * (UE_TWO_PI / 112.),
		FVector(.35, -.42, .83).GetSafeNormal() * (UE_TWO_PI / 67.),
		FVector(-.51, .79, -.33).GetSafeNormal() * (UE_TWO_PI / 38.)
	};

	FVector Phase(double Seconds)
	{
		FVector Result;
		for (int32 I = 0; I < 3; ++I)
		{
			const double Omega = FMath::Sqrt(9.81 * 1.15 * K[I].Size());
			Result[I] = FMath::Fmod(2.1 * I - Seconds * Omega, UE_TWO_PI);
		}
		return Result;
	}

	FVector Amplitude(double Storm)
	{
		return FMath::Lerp(FVector(1.32, .68, .38), FVector(4.2, 1.8, .85),
			FMath::SmoothStep(.08, 1., Storm));
	}

	// A train of long swells passing the derelict's berth. In deep water the
	// packet travels at half crest speed. Fade before the weather clock wraps.
	const FVector Travel = (Basin ^ FVector::UpVector).GetSafeNormal();
	constexpr double WaveNumber = UE_TWO_PI / 248.;
	FVector Packet(double Seconds, double Storm)
	{
		const double T = FMath::Fmod(Seconds, OrbitalGlacierSite::TidePeriodSeconds) - 115.;
		const double Speed = FMath::Sqrt(9.81 * 1.15 / WaveNumber);
		const double Strength = FMath::SmoothStep(.75, .95, Storm) * (1. - FMath::SmoothStep(12., 24., FMath::Abs(T)));
		return FVector(.5 * Speed * T, -WaveNumber * Speed * T, 18. * Strength);
	}

	FVector2D PacketFootprint(const FVector& Direction, double DepthM)
	{
		const double Dist = FVector::Dist(Direction, Basin) * SeaRadiusM;
		return FVector2D((Direction | Travel) * SeaRadiusM,
			(1. - FMath::SmoothStep(76., 195., Dist)) * FMath::SmoothStep(18., 60., DepthM));
	}
}

double SculptOffsetM(const FVector& Direction, double HeightM)
{
	const double City = FVector::Dist(Direction, OrbitalGlacierSite::SiteNormal) * ReferenceRadius;
	const double Poles = ReferenceRadius * FMath::Sqrt(FMath::Max(0., 2. - 2. * FMath::Abs(Direction.Z)));
	double Open = FMath::SmoothStep(110., 165., City) * FMath::SmoothStep(32., 65., Poles);
	for (const FVector& Island : Monoliths)
	{
		Open *= FMath::SmoothStep(24., 62., FVector::Dist(Direction, Island) * ReferenceRadius);
	}
	// A continuous shelf at the shoreline opens out into deep water. Retain the
	// original high ridges and reserve a sheltered foundation for each landmark.
	const double Delta = HeightM - 1.65;
	const double Relief = Delta * (2. + FMath::SmoothStep(0., 14., -Delta) * 1.8);
	const double Trench = 1. - FMath::SmoothStep(105., 175., FVector::Dist(Direction, Basin) * ReferenceRadius);
	const double Bed = FMath::Lerp(Relief, FMath::Min(Relief, -68. + HeightM * .35), Trench);
	return FMath::Lerp(HeightM, SeaRadiusM - ReferenceRadius + Bed, Open);
}

double SampleHeightM(const FVector& Direction, double DepthM, double Seconds, double Storm)
{
	const FVector P = Direction * SeaRadiusM;
	const FVector T = Phase(Seconds), A = Amplitude(Storm);
	double H = 0.;
	for (int32 I = 0; I < 3; ++I) H += A[I] * FMath::Sin((P | K[I]) + T[I]);
	const FVector Front = Packet(Seconds, Storm);
	const FVector2D UV = PacketFootprint(Direction, DepthM);
	const double Envelope = 1. - FMath::SmoothStep(42., 188., FMath::Abs(UV.X - Front.X));
	return H * FMath::SmoothStep(0., 18., DepthM) + UV.Y * Front.Z * Envelope * FMath::Cos(UV.X * WaveNumber + Front.Y);
}

void Update(UPrimitiveComponent& Ocean, double Seconds, double Storm)
{
	Ocean.SetCustomPrimitiveDataVector3(0, Phase(Seconds));
	Ocean.SetCustomPrimitiveDataVector3(4, Amplitude(Storm));
	Ocean.SetCustomPrimitiveDataVector3(28, Packet(Seconds, Storm));
}

UPrimitiveComponent* Build(UOrbitalTerrainMesh& Terrain, double Radius, bool bPreview)
{
	const auto* Ground = Terrain.GetProcMeshSection(0);
	auto* Water = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_GlacierOcean.M_GlacierOcean"));
	if (!Water || !Ground || Radius <= 0.)
	{
		UE_LOG(LogERWFC, Error, TEXT("[Orbital] Glacier ocean missing material or terrain"));
		return nullptr;
	}
	const double Unit = Radius / ReferenceRadius;
	auto* Ocean = NewObject<UProceduralMeshComponent>(Terrain.GetOwner(), NAME_None,
		RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
	Ocean->bIsEditorOnly = bPreview;
#endif
	Ocean->ComponentTags.Append({TEXT("GlacierSite"), TEXT("GlacierOcean")});
	Ocean->SetMobility(EComponentMobility::Movable);
	Ocean->SetupAttachment(&Terrain);
	Ocean->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ocean->SetGenerateOverlapEvents(false);
	Ocean->SetCanEverAffectNavigation(false);
	Ocean->SetCastShadow(false);
	Ocean->SetBoundsScale(1.07f);
	Ocean->SetMaterial(0, Water);
	// Reuse welded indices. Each water vertex carries the signed depth directly
	// above its terrain vertex so a dry coast stays fixed even at peak wind.
	FProcMeshSection Sea;
	Sea.ProcIndexBuffer = Ground->ProcIndexBuffer;
	Sea.ProcVertexBuffer.Reserve(Ground->ProcVertexBuffer.Num());
	for (const FProcMeshVertex& Rock : Ground->ProcVertexBuffer)
	{
		auto& V = Sea.ProcVertexBuffer.AddDefaulted_GetRef();
		V.Normal = Rock.Position.GetSafeNormal();
		V.Position = V.Normal * (SeaRadiusM * Unit);
		V.UV0 = FVector2D(SeaRadiusM - Rock.Position.Size() / Unit, SeaRadiusM);
		V.UV1 = PacketFootprint(V.Normal, V.UV0.X);
		FVector Binormal;
		V.Normal.FindBestAxisVectors(V.Tangent.TangentX, Binormal);
		Sea.SectionLocalBox += V.Position;
	}
	Sea.bEnableCollision = false;
	Ocean->SetProcMeshSection(0, Sea);
	for (int32 I = 0; I < 3; ++I) Ocean->SetCustomPrimitiveDataVector3(8 + 4 * I, K[I]);
	Ocean->SetCustomPrimitiveDataFloat(20, float(Unit * Terrain.GetComponentScale().X));
	Ocean->SetCustomPrimitiveDataVector3(24, Travel * WaveNumber);
	Update(*Ocean, 0., .08);
	Ocean->RegisterComponent();
	return Ocean;
}
}
