#pragma once

#if !UE_BUILD_SHIPPING
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/ERLog.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Orbital/Caldera/OrbitalCalderaChapel.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "UnrealClient.h"

// One offscreen game process. Repeat each moving shot in reverse order to
// reduce warm-up and thermal bias. Fixed simulation step, real elapsed clock.
namespace OrbitalShadowBench
{
	inline bool Step(APlayerController& PC, AOrbitalStageActor& Stage)
	{
		static int32 Frame = -180;
		static TWeakObjectPtr<AOrbitalCalderaChapel> Building;
		static TWeakObjectPtr<ACameraActor> Camera;
		static TWeakObjectPtr<UPointLightComponent> Key;
		static TWeakObjectPtr<UMaterialInstanceDynamic> Stone;
		static FLinearColor Tint;
		static float Wash, Radius;
		static double Last = 0.;
		static TArray<double> Times;
		const double Now = FPlatformTime::Seconds();
		const double Ms = (Now-Last)*1000.;
		Last = Now;
		auto* World = PC.GetWorld();
		auto* View = World->GetGameViewport() ? World->GetGameViewport()->Viewport : nullptr;
		auto& Vars = IConsoleManager::Get();
		static auto* Coarse = Vars.FindConsoleVariable(TEXT("r.Shadow.Virtual.MarkCoarsePagesLocal"));
		static auto* Rays = Vars.FindConsoleVariable(TEXT("r.Shadow.Virtual.SMRT.RayCountLocal"));
		if (Frame == -180)
		{
			TActorIterator<AOrbitalCalderaChapel> It(World);
			TActorIterator<AOrbitalSolarPointLight> Sun(World);
			if (!It || !Sun || !View || !Coarse || !Rays || FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
			{
				UE_LOG(LogERWFC, Error, TEXT("[ShadowBench] Requires a rendered Cosmos world"));
				return true;
			}
			Building = *It;
			Key = Sun->PointLightComponent.Get();
			auto* Mesh = CastChecked<UOrbitalTerrainMesh>(Building->FindComponentByTag(
				UOrbitalTerrainMesh::StaticClass(), OrbitalCalderaRift::ChapelTag));
			Stone = CastChecked<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
			Tint = Stone->K2_GetVectorParameterValue(TEXT("Tint"));
			Wash = Building->NightLightStrength;
			Radius = Key->SourceRadius;
			Camera = World->SpawnActor<ACameraActor>();
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			Camera->GetCameraComponent()->SetFieldOfView(72.f);
			Camera->AttachToActor(Building.Get(),FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			const FVector Eye(-4900.,-10700.,4300.);
			Camera->SetActorRelativeLocation(Eye);
			Camera->SetActorRelativeRotation((FVector(-500.,0.,1300.)-Eye).Rotation());
			PC.SetViewTarget(Camera.Get());
			Stage.SetOrbitsPaused(false);
			UE_LOG(LogERWFC, Log, TEXT("[ShadowBench] size=%s screen=%.1f vsync=%d VSM=%d coarse=%d rays=%d"),
				*View->GetSizeXY().ToString(), Vars.FindConsoleVariable(TEXT("r.ScreenPercentage"))->GetFloat(),
				Vars.FindConsoleVariable(TEXT("r.VSync"))->GetInt(), Vars.FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable"))->GetInt(),
				Coarse->GetInt(),Rays->GetInt());
		}
		// Keep the streaming viewpoint near the camera, including during orbital jumps.
		if (APawn* Pawn = PC.GetPawn())
		{
			Pawn->SetActorLocation(Camera->GetActorLocation()-Camera->GetActorForwardVector()*500.,false,nullptr,ETeleportType::TeleportPhysics);
		}
		constexpr int32 Cases = 5, Shots = 2, Frames = 144, Warm = 48;
		if (Frame < 0) { ++Frame; return false; }
		const int32 Block = Frame/Frames, Index = Frame%Frames;
		if (Block >= Cases*Shots*2)
		{
			if (++Frame < Cases*Shots*2*Frames+120) return false; // allow CSV writer to finish
			UE_LOG(LogERWFC, Log, TEXT("[ShadowBench] PASS"));
			return true;
		}
		const int32 Shot = Block/(Cases*2);
		const int32 Mode = (Block/Cases)%2 ? Cases-1-Block%Cases : Block%Cases;
		if (Index==0)
		{
			Times.Reset();
			Stage.SetSmokeSolarSimTime(Shot ? 430. : 0.);
			// 0/1 = previous rig off/on. 2/4 = shipping settings off/on.
			// 3 isolates the cost of leaving both small point lights active at range.
			Key->SetCastShadows(Mode!=0 && Mode!=2);
			Key->SetSourceRadius(Mode<2 ? OrbitalLighting::PhotosphereRadius : Radius);
			Building->NightLightStrength = Mode<2 ? 1.f : Wash;
			Stone->SetVectorParameterValue(TEXT("Tint"),Mode<2 ? FLinearColor(.76f,.73f,.665f) : Tint);
			TInlineComponentArray<UPointLightComponent*> Lamps(Building.Get());
			for (UPointLightComponent* Lamp : Lamps)
			{
				if (Lamp->IsA<USpotLightComponent>()) continue;
				Lamp->SetMaxDrawDistance((Mode==2 || Mode==4) ? 9000.f : 30000.f);
				Lamp->SetMaxDistanceFadeRange((Mode==2 || Mode==4) ? 3500.f : 0.f);
			}
		}
		if (Index>=Warm)
		{
			CSV_CUSTOM_STAT_GLOBAL(ShadowBlock,Block+1,ECsvCustomStatOp::Set);
			Times.Add(Ms);
		}
		if (Index==Frames-1)
		{
			if (PC.GetViewTarget()!=Camera.Get() || !View || Stage.AreOrbitsPaused())
			{
				UE_LOG(LogERWFC, Error, TEXT("[ShadowBench] Invalid view or paused orbit"));
				return true;
			}
			Times.Sort();
			double Sum = 0.;
			for (double T : Times) Sum += T;
			UE_LOG(LogERWFC, Log, TEXT("[ShadowBench] block=%d shot=%d mode=%d n=%d t=%.3f shadow=%d coarse=%d rays=%d mean=%.3f median=%.3f p95=%.3f fps=%.2f"),
				Block+1,Shot,Mode,Times.Num(),Stage.GetSolarSimTime(),int32(Key->CastShadows),Coarse->GetInt(),Rays->GetInt(),
				Sum/Times.Num(),Times[Times.Num()/2],Times[FMath::CeilToInt(.95*Times.Num())-1],1000.*Times.Num()/Sum);
			// Sample only small luminance probes after timing. No images are saved.
			static FDelegateHandle ProbeHandle;
			ProbeHandle = UGameViewportClient::OnViewportRendered().AddLambda([&PC, View](FViewport* Drawn)
			{
				if (Drawn != View) return;
				FString Probes;
				for (const FVector& Local : {FVector(-1100,-600,1400), FVector(220,-880,1100), FVector(0,-1550,-700), FVector(3200,-1550,-1000)})
				{
					FVector2D P;
					if (!PC.ProjectWorldLocationToScreen(Building->GetActorTransform().TransformPosition(Local),P)) continue;
					const FIntPoint XY = P.IntPoint();
					TArray<FColor> Samples;
					if (XY.X<4 || XY.Y<4 || XY.X+4>=View->GetSizeXY().X || XY.Y+4>=View->GetSizeXY().Y) continue;
					if (View->ReadPixels(Samples,FReadSurfaceDataFlags(), FIntRect(XY.X-4,XY.Y-4,XY.X+4,XY.Y+4)) && Samples.Num()==64)
					{
						double Y = 0.;
						for (FColor C : Samples) Y += .2126*C.R+.7152*C.G+.0722*C.B;
						Probes += FString::Printf(TEXT(" %.1f"), Y/64.);
					}
				}
				UE_LOG(LogERWFC,Log,TEXT("[ShadowBench] luma front/flank/near/far%s"), *Probes);
				UGameViewportClient::OnViewportRendered().Remove(ProbeHandle);
			});
		}
		++Frame;
		return false;
	}
}
#endif
