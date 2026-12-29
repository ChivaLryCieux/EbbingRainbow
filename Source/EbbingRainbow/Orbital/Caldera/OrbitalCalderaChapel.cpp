#include "Orbital/Caldera/OrbitalCalderaChapel.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Orbital/Caldera/OrbitalCalderaRift.h"
#include "Orbital/World/OrbitalEditableActors.h"
#include "Orbital/World/OrbitalTerrain.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace OrbitalCalderaRift
{
namespace Chapel
{
	// Metres, +X from the stair foot into the nave. The threshold is z=0.
	constexpr double Front = -11., Back = 22., Spring = 4.35;
	constexpr double OuterArch = 3.8, Door = 1.7, Reveal = 2.45;
	constexpr double Foot = -36., Run = .41, Rise = .155;
	constexpr int32 Steps = 52;
	constexpr double Landing = Foot + Steps * Run, Bottom = -Steps * Rise;
	constexpr double Base = -12.;
	const FVector X(1,0,0), Y(0,1,0), Z(0,0,1);

	// Smooth within a patch and keep crisp concrete arrises between patches.
	struct FSkin
	{
		TArray<FVector> Points, Normals;
		TArray<int32> Indices;
		TArray<FProcMeshTangent> Tangents;

		template<class F>
		void Patch(int32 U, int32 V, FVector Outside, F Sample)
		{
			const int32 Start = Points.Num(), Stride = U + 1;
			for (int32 J = 0; J <= V; ++J)
			for (int32 I = 0; I <= U; ++I)
				Points.Add(Sample(double(I)/U, double(J)/V) * 100.);

			const int32 Mid = Start + (V/2)*Stride + U/2;
			const bool Flip = (((Points[Mid+1]-Points[Mid]) ^ (Points[Mid+Stride]-Points[Mid])) | Outside) < 0.;
			for (int32 J = 0; J <= V; ++J)
			for (int32 I = 0; I <= U; ++I)
			{
				const int32 K = Start + J*Stride + I;
				FVector Du = (Points[K+(I<U)] - Points[K-(I>0)]).GetSafeNormal();
				// The last row of each rear half-gable converges to a point.
				if (Du.IsNearlyZero() && J>0) Du = Tangents[K-Stride].TangentX;
				const FVector Dv = Points[K+(J<V ? Stride : 0)] - Points[K-(J>0 ? Stride : 0)];
				Normals.Add((Du ^ Dv).GetSafeNormal() * (Flip ? -1. : 1.));
				Tangents.Emplace(Du, Flip);
				if (I && J)
				{
					const int32 A = K-Stride-1, B = K-Stride, C = K-1;
					if (Flip) Indices.Append({A,B,K});
					else Indices.Append({A,K,B});
					if (!Points[C].Equals(Points[K], .001))
					{
						if (Flip) Indices.Append({A,K,C});
						else Indices.Append({A,C,K});
					}
				}
			}
		}

		void Quad(FVector A, FVector B, FVector C, FVector D, FVector Outside)
		{
			Patch(1, 1, Outside, [&](double U, double V)
			{
				return FMath::Lerp(FMath::Lerp(A, B, U), FMath::Lerp(D, C, U), V);
			});
		}

		void Block(FVector Lo, FVector Hi)
		{
			const FVector D = Hi-Lo;
			for (const FVector& Axis : {X,Y,Z})
			{
				const FVector U(Axis.Z,Axis.X,Axis.Y), V(Axis.Y,Axis.Z,Axis.X);
				for (double S : {-1.,1.})
				{
					const FVector P = S < 0 ? Lo : Lo + Axis*D;
					Quad(P, P+U*D, P+(U+V)*D, P+V*D, S*Axis);
				}
			}
		}
	};

	struct FVault
	{
		FSkin Stone, Glass, Bronze, Light;
		const double Peak, HalfMouth, RearRise, Reach, Eye;

		explicit FVault(const AOrbitalCalderaChapel& Settings)
			: Peak(FMath::Clamp(Settings.ChapelHeight, 33.f, 54.f)),
			  HalfMouth(.5 * FMath::Clamp(Settings.ChapelStairWidth, 12.f, 21.f)),
			  RearRise(FMath::Clamp(Settings.ApseRise, 0.f, 18.f)),
			  Reach(FMath::Clamp(Settings.ButtressReach, 3.f, 12.f)),
			  Eye(.5 * FMath::Clamp(Settings.OculusWidth, 2.f, 8.f)) {}

		// Two unequal peaks joined by a saddle. The lens opens above the nave
		// and contracts again before folding down the back of the sanctuary.
		double Eave(double T, bool Inside) const
		{
			return 20.5 + 3.5*T - 6.*FMath::Sin(UE_PI*T) - (Inside ? .72 : 0.);
		}

		double Slit(double T) const
		{
			const double Rim = T<.5 ? .14 : .92;
			return FMath::Lerp(Rim, Eye, FMath::Square(FMath::Sin(UE_PI*T)));
		}

		FVector Wall(double T, double H, double S, bool Inside) const
		{
			const double Flare = FMath::Clamp(1. - H/Eave(T,Inside), 0., 1.);
			const double Width = 10.7 - 2.*FMath::Sin(UE_PI*T) - .8*T + 1.4*Flare*Flare*Flare;
			// Tuck in the ends only, keeping the window axes common to both skins.
			const double Inset = Reveal*FMath::Square(FMath::Max(0.,1.-5.*T))
				- 1.3*FMath::Square(FMath::Max(0.,5.*T-4.));
			return {FMath::Lerp(Front,Back,T) + (Inside ? Inset : 0.),
				S*(Width - (Inside ? 1.35 : 0.)), H};
		}

		FVector Roof(double T, double K, double S, bool Inside) const
		{
			FVector P = Wall(T, Eave(T,Inside), S, Inside);
			const double Ridge = Peak*(1.-.36*FMath::Square(FMath::Sin(UE_PI*T)))
				+ RearRise*T*T*(3.-2.*T) - (Inside ? 1.85 : 0.);
			P.Y = FMath::Lerp(P.Y, S*Slit(T), K);
			P.Z = FMath::Lerp(P.Z, Ridge, K*(.58+.42*K));
			return P;
		}

		// Cut each opening through both skins, then return the reveals to a recessed pane.
		void WindowBay(int32 Index, double S)
		{
			const double A = .2*Index, B = A+.2;
			auto Edge = [&](double Side, double V)
			{
				const double Span = .013 + .033*FMath::Sin(UE_PI*V);
				return A+.1 + .04*(A-.4)*(V-.5) + Side*Span;
			};
			auto Surface = [&](double T, double V, bool Inside)
			{
				return Wall(T, V*Eave(T,Inside), S, Inside);
			};
			auto Pane = [&](double Side, double V, double D)
			{
				const double T = Edge(Side,V), H = .12+.79*V;
				return FMath::Lerp(Surface(T,H,false),Surface(T,H,true),D);
			};
			for (bool Inside : {false,true})
			{
				const FVector Face = S*Y*(Inside ? -1. : 1.);
				for (double Side : {-1.,1.})
				{
					Stone.Patch(5,24,Face,[&](double U,double V)
					{
						return Surface(FMath::Lerp(Side<0 ? A : B,Edge(Side,V),U),.12+.79*V,Inside);
					});
				}
				// Match all three runs at the sill and head to avoid cracks on the curved wall.
				for (double V : {0.,1.})
				{
					const double Cuts[] = {A,Edge(-1.,V),Edge(1.,V),B};
					for (int32 I=0; I<3; ++I)
						Stone.Patch(I==1 ? 4 : 5,3,Face,[&](double U,double H)
						{
							return Surface(FMath::Lerp(Cuts[I],Cuts[I+1],U),FMath::Lerp(V,.12+.79*V,H),Inside);
						});
				}
			}
			for (double Side : {-1.,1.})
			{
				Stone.Patch(1,24,-Side*X,[&](double D,double V){return Pane(Side,V,D);});
				Bronze.Patch(4,1,-Side*Z,[&](double U,double D){return Pane(2.*U-1.,.5+.5*Side,D);});
			}
			Glass.Patch(4,24,S*Y,[&](double U,double V){return Pane(2.*U-1.,V,.68);});
		}

		// A swept concrete fin rooted in the regolith. Its nose bends inwards
		// while the narrow tip climbs the vault between adjacent windows.
		void Buttress(double T, double S)
		{
			auto Rib = [&](double U, double V, double D)
			{
				const double K = FMath::Max(0., (V-.68)/.32);
				const double H = FMath::Lerp(Base,Eave(T,false),FMath::Min(1.,V/.68));
				FVector P = K>0. ? Roof(T,K*.57,S,false) : Wall(T,H,S,false);
				const double Footing = FMath::Square(1.-V);
				P.X += (T-.5)*9.*Footing + U*(.28+.87*Footing);
				P.Y += S*FMath::Lerp(-.46,.12+Reach*Footing*(1.2+T),D);
				return P;
			};
			for (double Side : {-1.,1.})
			{
				Stone.Patch(1,50,Side*X,[&](double D,double V){return Rib(Side,V,D);});
				Stone.Patch(1,50,Side*S*Y,[&](double U,double V){return Rib(2.*U-1.,V,.5+.5*Side);});
				Stone.Patch(1,1,Side*Z,[&](double U,double D){return Rib(2.*U-1.,.5+.5*Side,D);});
			}
		}

		double Lance(double K) const { return Slit(0.) + .86*FMath::Sin(UE_PI*K); }

		void Gable(double T, double S, bool Inside)
		{
			const bool Rear = T > .5;
			const FVector Face = ((Rear != Inside) ? X : -X);
			const double Radius = Rear ? Slit(T) : (Inside ? Door : OuterArch);
			const double High = Eave(T,Inside);
			const double EndX = Wall(T,0,S,Inside).X;
			// Full jambs on the front and a full-height, recessed window at the back.
			Stone.Patch(1, 20, Face, [&](double U, double V)
			{
				const double H = High*V;
				return FMath::Lerp(FVector(EndX,S*Radius,H), Wall(T,H,S,Inside), U);
			});
			if (!Rear)
			{
				Stone.Patch(32, 1, Face, [&](double U, double V)
				{
					const double A = U*UE_HALF_PI;
					return FVector(EndX, S*Radius*FMath::Sin(A), FMath::Lerp(Spring+Radius*FMath::Cos(A),High,V));
				});
			}
			Stone.Patch(1, 28, Face, [&](double U, double K)
			{
				FVector P = Roof(T,K,S,Inside);
				P.Y = FMath::Lerp(S*(Rear ? Slit(T) : Lance(K)), P.Y, U);
				return P;
			});
		}

		void Shell()
		{
			for (double S : {-1.,1.})
			{
				for (int32 I=0; I<5; ++I) WindowBay(I,S);
				for (int32 I=1; I<5; ++I) Buttress(.2*I,S);
				for (bool Inside : {false,true})
				{
					Stone.Patch(40,28, Inside ? -Z : Z, [&](double T, double K)
					{
						return Roof(T,K,S,Inside);
					});
					Gable(0.,S,Inside);
					Gable(1.,S,Inside);
				}
				Stone.Patch(40,1,-S*Y,[&](double T, double D)
				{
					return FMath::Lerp(Roof(T,1,S,false),Roof(T,1,S,true),D);
				});
				Stone.Patch(1,1,-S*Y,[&](double D, double V)
				{
					const FVector P = FMath::Lerp(Roof(1,1,S,false),Roof(1,1,S,true),D);
					return FVector(P.X,P.Y,P.Z*V);
				});
				// The foundation follows the exact footprint at the threshold.
				Stone.Patch(40,1,S*Y,[&](double T, double V)
				{
					return Wall(T,0,S,false) + Z*(Base*V);
				});
				Stone.Patch(1,1,S*X,[&](double U, double V)
				{
					return Wall(.5+.5*S,0,2*U-1,false) + Z*(Base*V);
				});
			}
			Stone.Patch(40,1,Z,[&](double T,double U){return Wall(T,0,2*U-1,false);});
			auto Pane = [&](double T,double S)
			{
				return FMath::Lerp(Roof(T,1,S,false),Roof(T,1,S,true),.58);
			};
			Glass.Patch(40,1,Z,[&](double T,double U){return Pane(T,2.*U-1.);});
			Glass.Patch(1,1,X,[&](double U,double V)
			{
				const FVector P = Pane(1,2*U-1);
				return FVector(P.X,P.Y,P.Z*V);
			});
			// A narrow lancet in the gable continues the roof cut above the portal.
			auto GableCut = [&](double S,double K,double D)
			{
				FVector P = FMath::Lerp(Roof(0,K,S,false),Roof(0,K,S,true),D);
				P.Y = S*Lance(K);
				return P;
			};
			for (double S : {-1.,1.})
				Stone.Patch(1,28,-S*Y,[&](double D,double K){return GableCut(S,K,D);});
			Bronze.Patch(1,1,Z,[&](double U,double D){return GableCut(2*U-1,0,D);});
			Glass.Patch(1,28,-X,[&](double U,double K){return GableCut(2*U-1,K,.58);});
		}

		// Sweep a stepped and bevelled profile around the true through-opening.
		void Portal()
		{
			auto Band = [](FSkin& Skin, double A, double B, double R0, double R1)
			{
				for (double S : {-1.,1.})
				{
					Skin.Quad({A,S*R0,0},{B,S*R1,0},{B,S*R1,Spring},{A,S*R0,Spring},
						-FVector(R0-R1, S*(B-A), 0.));
				}
				Skin.Patch(64,1, -FVector(R0-R1,0.,B-A), [&](double U,double V)
				{
					const double Theta = (U-.5)*UE_PI, R = FMath::Lerp(R0,R1,V);
					return FVector(FMath::Lerp(A,B,V), R*FMath::Sin(Theta), Spring+R*FMath::Cos(Theta));
				});
			};
			constexpr int32 Rings = 7;
			for (int32 I=0; I<Rings; ++I)
			{
				const double A = Front + I*Reveal/Rings, B = Front + (I+1)*Reveal/Rings;
				const double R = OuterArch - I*(OuterArch-Door)/Rings;
				const double Next = OuterArch - (I+1)*(OuterArch-Door)/Rings;
				Band(Stone,A,B-.065,R,R);
				Band(Bronze,B-.065,B-.03,R,R);
				Band(Stone,B-.03,B-.03,R,Next+.03);
				Band(Stone,B-.03,B,Next+.03,Next);
			}
		}

		// The same path trims all treads and the inner face of the cheek walls.
		double StairHalf(double A) const
		{
			const double T = FMath::Clamp((A-Foot)/(Landing-Foot),0.,1.);
			return 4.35 + (HalfMouth-4.35)*(1.-T)*(1.-T);
		}

		void Stairs(double GroundRadius)
		{
			auto Edge = [&](double A, double H, double S)
			{
				return FVector(A,S*(StairHalf(A)+.13),H);
			};
			for (int32 I=0; I<Steps; ++I)
			{
				const double A = Foot + I*Run, B = A+Run, H = Bottom + (I+1)*Rise;
				// A narrow bevel catches the light along each leading edge.
				Stone.Quad(Edge(A,H-Rise,-1),Edge(A,H-Rise,1),Edge(A,H-.018,1),Edge(A,H-.018,-1),-X);
				Stone.Quad(Edge(A,H-.018,-1),Edge(A,H-.018,1),Edge(A+.018,H,1),Edge(A+.018,H,-1),Z-X);
				Stone.Quad(Edge(A+.018,H,-1),Edge(A+.018,H,1),Edge(B,H,1),Edge(B,H,-1),Z);
			}
			Stone.Quad(Edge(Landing,0,-1),Edge(Landing,0,1),Edge(Front,0,1),Edge(Front,0,-1),Z);
			// Ease the approach down into the spherical ground. At the far edge
			// the slab disappears below both the intact and the coarser broken crust.
			auto Apron = [&](double U,double V)
			{
				const double A = Foot - 4.*(1.-U), B = (2.*V-1.)*HalfMouth;
				const double Drop = FMath::Sqrt(GroundRadius*GroundRadius-A*A-B*B)
					- FMath::Sqrt(GroundRadius*GroundRadius-Foot*Foot);
				return FVector(A,B,Bottom+(1.-U)*(Drop-.58));
			};
			Stone.Patch(8,12,Z,Apron);
			for (double S : {-1.,1.})
			{
				Stone.Patch(8,1,S*Y,[&](double U,double V)
				{
					return Apron(U,.5+.5*S)-Z*V;
				});
				auto Rail = [&](double A, double Offset, double H)
				{
					return FVector(A,S*(StairHalf(A)+Offset),H);
				};
				auto Top = [&](double A)
				{
					const double T = FMath::Clamp((A-Foot)/(Landing-Foot),0.,1.);
					return Bottom*(1.-T) + 3.95 - 1.84*T + .78*FMath::Sin(T*UE_PI);
				};
				// Vertical folded shuttering becomes a continuous guard wall.
				const int32 Panels = FMath::CeilToInt((Front-Foot)/Run);
				for (int32 I=0; I<Panels; ++I)
				{
					const double A = FMath::Min(Front,Foot+I*Run);
					const double B = FMath::Min(Front,Foot+(I+1)*Run);
					auto Fold = [&](double U0,double D0,double U1,double D1)
					{
						const double L = FMath::Lerp(A,B,U0), R = FMath::Lerp(A,B,U1);
						Stone.Quad(Rail(L,D0,Base),Rail(R,D1,Base),Rail(R,D1,Top(R)),Rail(L,D0,Top(L)),-S*Y);
						Stone.Quad(Rail(L,D0,Top(L)),Rail(R,D1,Top(R)),Rail(R,1.,Top(R)),Rail(L,1.,Top(L)),Z);
					};
					Fold(0.,0.,.17,.11);
					Fold(.17,.11,.84,.11);
					Fold(.84,.11,1.,0.);
					Stone.Quad(Rail(A,1.,Base),Rail(B,1.,Base),Rail(B,1.,Top(B)),Rail(A,1.,Top(A)),S*Y);
				}
				Stone.Quad(Rail(Foot,0.,Base),Rail(Foot,1.,Base),Rail(Foot,1.,Top(Foot)),Rail(Foot,0.,Top(Foot)),-X);
			}
		}

		void Sanctuary()
		{
			// Low stone table on two recessed bronze feet, directly below the slit.
			Stone.Block({12.,-4.4,0.},{18.,4.4,.16});
			Stone.Block({12.6,-3.85,.16},{17.6,3.85,.32});
			for (double S : {-1.,1.})
			{
				Bronze.Block({14.45,1.45*S-.12,.32},{15.55,1.45*S+.12,1.09});
			}
			Stone.Block({14.24,-2.2,1.09},{15.76,2.2,1.41});
			// One suspended eclipse, seen through the concentric portal from below.
			auto Arc = [](double A,double R,double T)
			{
				return FVector(A,R*FMath::Sin(UE_TWO_PI*T),6.1+R*FMath::Cos(UE_TWO_PI*T));
			};
			for (double A : {15.8,16.12})
				Bronze.Patch(96,1,A<16. ? -X : X,[&](double T,double V){return Arc(A,3.24+.18*V,T);});
			for (double R : {3.24,3.42})
			{
				FSkin& Skin = R<3.3 ? Light : Bronze;
				Skin.Patch(96,1,R<3.3 ? Z : -Z,[&](double T,double V){return Arc(15.8+.32*V,R,T);});
			}
			Light.Patch(96,1,-X,[&](double T,double V){return Arc(15.792,3.255+.042*V,T);});
		}
	};

	constexpr EObjectFlags Flags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;

	void Install(USceneComponent& Support, const FSkin& Skin,
		UMaterialInterface* Material, FName Tag, bool bPreview, bool bSolid)
	{
		if (!ensure(Material)) return;
		auto* Mesh = NewObject<UOrbitalTerrainMesh>(Support.GetOwner(), NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		Mesh->bIsEditorOnly = bPreview;
#endif
		Mesh->ComponentTags.Add(TEXT("CalderaRift"));
		Mesh->ComponentTags.Add(Tag);
		Mesh->SetupAttachment(&Support);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(bSolid && Tag != ChapelGlassTag);
		Mesh->bCastShadowAsTwoSided = Mesh->CastShadow;
		const bool bCollide = !bPreview && bSolid;
		Mesh->SetCollisionProfileName(bCollide ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		if (bCollide)
		{
			Mesh->IdentifySurface(Skin.Points, Skin.Indices);
			Mesh->bUseComplexAsSimpleCollision = true;
			Mesh->bUseAsyncCooking = false;
		}
		Mesh->CreateMeshSection_LinearColor(0,Skin.Points,Skin.Indices,Skin.Normals,{}, {},Skin.Tangents,bCollide,false);
		Mesh->SetMaterial(0,Material);
		Mesh->RegisterComponent();
	}
	UOrbitalTerrainMesh* FindPlate(AActor* Owner, const FVector& Location)
	{
		TInlineComponentArray<UOrbitalTerrainMesh*> Meshes(Owner);
		UOrbitalTerrainMesh* Best = nullptr;
		double BestDot = -DBL_MAX;
		for (UOrbitalTerrainMesh* Mesh : Meshes)
		{
			if (Mesh->PlateSiteDir.IsZero()) continue; // excludes disappearing breach plugs
			const double Dot = Mesh->PlateSiteDir | Location;
			if (Dot > BestDot)
			{
				Best = Mesh;
				BestDot = Dot;
			}
		}
		return Best;
	}
}
}

AOrbitalCalderaChapel::AOrbitalCalderaChapel()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	// Planet scale is baked into the simulation radius. Keep authored sizes in metres.
	RootComponent->SetAbsolute(false,false,true);
}

void AOrbitalCalderaChapel::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	Rebuild();
}

void AOrbitalCalderaChapel::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void AOrbitalCalderaChapel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (NightLightStrength <= 0.f)
	{
		if (USpotLightComponent* Beam = NightLight.Get(); Beam && Beam->IsVisible())
		{
			Beam->SetIntensity(0.f);
			Beam->SetVisibility(false);
		}
		return;
	}
	if (!SolarLight.IsValid() && !bSearchedSolarLight)
	{
		bSearchedSolarLight = true;
		if (UWorld* World = GetWorld())
		{
			TActorIterator<AOrbitalSolarPointLight> It(World);
			if (It) SolarLight = *It;
		}
	}
	UpdateNightLight();
}

void AOrbitalCalderaChapel::UpdateNightLight()
{
	USpotLightComponent* Beam = NightLight.Get();
	if (!Beam || !Geometry.IsValid()) return;
	// The authored parent and the runtime orbit pivot both sit at the planet centre.
	// Use the displaced plate position, independent of any manual tilt of the chapel.
	const AActor* Planet = GetAttachParentActor();
	const FVector Site = Geometry->GetComponentLocation();
	const FVector Up = Planet ? (Site-Planet->GetActorLocation()).GetSafeNormal() : GetActorUpVector();
	const FVector Sun = SolarLight.IsValid() ? SolarLight->GetActorLocation() : FVector::ZeroVector;
	const double ElevationSin = Up | (Sun-Site).GetSafeNormal();
	const float Night = float(FMath::SmoothStep(0., .24, -ElevationSin)) * NightLightStrength;
	const float Scale = float(Geometry->GetComponentScale().GetAbsMax());
	// Preserve illuminance and penumbra width relative to the building when scaled.
	Beam->SetAttenuationRadius(18500.f*Scale);
	Beam->SetSourceRadius(160.f*Scale);
	Beam->SetIntensity(78000.f*Scale*Scale*Night);
	Beam->SetVisibility(Night > 0.f);
}

#if WITH_EDITOR
void AOrbitalCalderaChapel::PostEditUndo()
{
	Super::PostEditUndo();
	Rebuild();
}

void AOrbitalCalderaChapel::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	RefreshPreviewPose();
}
#endif

void AOrbitalCalderaChapel::SnapToCaldera()
{
#if WITH_EDITOR
	using namespace OrbitalCalderaRift::Chapel;
	auto* Planet = Cast<AOrbitalPlanetActor>(GetAttachParentActor());
	if (!Planet || Planet->bIceWorld || !GetWorld() || GetWorld()->IsGameWorld()) return;

	const FVector Center = Planet->GetActorLocation();
	const FVector Up = (GetActorLocation()-Center).GetSafeNormal();
	if (Up.IsZero()) return;
	FVector Forward = FVector::VectorPlaneProject(GetActorForwardVector(),Up).GetSafeNormal();
	if (Forward.IsZero()) Forward = (GetActorRightVector() ^ Up).GetSafeNormal();

	FOrbitalTerrain Terrain;
	const double Radius = Planet->GetEffectiveRadius();
	if (!Terrain.Load(*Planet->HeightFile, Planet->GetEffectiveRelief(), Radius)) return;
	// Solve for the stair foot, not the threshold. The curvature alone accounts
	// for ~2.5 m at default scale, even before sampling the local relief.
	const FVector Along = Forward*(Foot*100.*GetActorScale3D().X);
	double H = Radius;
	for (int32 I=0; I<6; ++I)
	{
		const FVector Dir = Planet->GetActorQuat().UnrotateVector(Up*H+Along).GetSafeNormal();
		const double R = Radius + Terrain.Offset(Dir);
		if (R*R <= Along.SizeSquared()) return;
		H = FMath::Sqrt(R*R-Along.SizeSquared());
	}
	Modify();
	RootComponent->Modify();
	SetActorLocationAndRotation(Center+Up*(H-Bottom*100.*GetActorScale3D().Z),
		FRotationMatrix::MakeFromZX(Up,Forward).ToQuat());
	RefreshPreviewPose();
#endif
}

void AOrbitalCalderaChapel::RefreshPreviewPose()
{
#if WITH_EDITOR
	if (!Geometry.IsValid() || !GetWorld() || GetWorld()->IsGameWorld()) return;
	FTransform Offset = FTransform::Identity;
	auto* Planet = Cast<AOrbitalPlanetActor>(GetAttachParentActor());
	if (Planet && Planet->CalderaPreviewMode == ECalderaEditorPreviewMode::Shattered)
	{
		const FTransform Local = GetActorTransform().GetRelativeTransform(Planet->GetActorTransform());
		if (const auto* Support = OrbitalCalderaRift::Chapel::FindPlate(Planet,Local.GetLocation()))
			Offset = (Local * Support->GetRelativeTransform()).GetRelativeTransform(Local);
	}
	Geometry->SetRelativeTransform(Offset);
	UpdateNightLight();
#endif
}

void AOrbitalCalderaChapel::BindToCrust(UOrbitalTerrainMesh& Intact)
{
	IntactSurface = &Intact;
	RestPose = GetActorTransform().GetRelativeTransform(Intact.GetComponentTransform());
	Plate = OrbitalCalderaRift::Chapel::FindPlate(Intact.GetOwner(),RestPose.GetLocation());
}

void AOrbitalCalderaChapel::SetShattered(bool bShattered)
{
	auto* Support = bShattered && Plate.IsValid() ? Plate.Get() : IntactSurface.Get();
	if (!Support || RootComponent->GetAttachParent() == Support) return;
	AttachToComponent(Support,FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeTransform(RestPose,false,nullptr,ETeleportType::TeleportPhysics);
}

void AOrbitalCalderaChapel::Rebuild()
{
	using namespace OrbitalCalderaRift::Chapel;
	if (IsTemplate() || !GetWorld() || !RootComponent || !RootComponent->IsRegistered()) return;
	const TArray<float> Shape = {ChapelHeight,ChapelStairWidth,ApseRise,ButtressReach,OculusWidth};
	if (Geometry.IsValid() && BuiltShape == Shape)
	{
		RefreshPreviewPose();
		return;
	}
	if (Geometry.IsValid())
	{
		TArray<USceneComponent*> Parts;
		Geometry->GetChildrenComponents(true,Parts);
		for (USceneComponent* Child : Parts) Child->DestroyComponent();
		Geometry->DestroyComponent();
	}
	const bool bPreview = !GetWorld()->IsGameWorld();
	auto* Anchor = NewObject<USceneComponent>(this, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
	Anchor->bIsEditorOnly = bPreview;
#endif
	Anchor->SetupAttachment(RootComponent);
	Anchor->RegisterComponent();
	Geometry = Anchor;
	BuiltShape = Shape;
	RefreshPreviewPose();

	FVault ChapelMesh(*this);
	ChapelMesh.Shell();
	ChapelMesh.Portal();
	ChapelMesh.Stairs(OrbitalCalderaRift::ReferenceRadius);
	ChapelMesh.Sanctuary();

	auto MakeMID = [&](const TCHAR* Path)
	{
		auto* Parent = LoadObject<UMaterialInterface>(nullptr, Path);
		return Parent ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
	};
	auto* Precast = MakeMID(TEXT("/Game/Orbital/Materials/MI_HallPrecast.MI_HallPrecast"));
	auto* Brass = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"));
	auto* Halo = MakeMID(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
	auto* Pane = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Orbital/Materials/M_HallClearGlass.M_HallClearGlass"));
	// The texture and formwork shader can multiply the linear albedo by up to 1.37.
	if (Precast) Precast->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.27f,.252f,.23f));
	if (Brass) Brass->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.24f,.115f,.045f));
	if (Halo)
	{
		Halo->SetVectorParameterValue(TEXT("ColorA"), FLinearColor(1.f,.54f,.20f));
		Halo->SetVectorParameterValue(TEXT("ColorB"), FLinearColor(1.f,.7f,.37f));
		Halo->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.5f);
		Halo->SetScalarParameterValue(TEXT("FlowSpeed"), 0.f);
	}
	Install(*Anchor,ChapelMesh.Stone,Precast,OrbitalCalderaRift::ChapelTag,bPreview,true);
	Install(*Anchor,ChapelMesh.Glass,Pane,OrbitalCalderaRift::ChapelGlassTag,bPreview,true);
	Install(*Anchor,ChapelMesh.Bronze,Brass,TEXT("CalderaChapelBronze"),bPreview,true);
	Install(*Anchor,ChapelMesh.Light,Halo,TEXT("CalderaChapelLight"),bPreview,false);

	// Local architectural wash on the night side. The solar point light alone
	// supplies daylight and casts the moving silhouette across the regolith.
	auto* Beam = NewObject<USpotLightComponent>(this, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
	Beam->bIsEditorOnly = bPreview;
#endif
	Beam->ComponentTags.Add(TEXT("CalderaChapelNight"));
	Beam->SetupAttachment(Anchor);
	Beam->SetMobility(EComponentMobility::Movable);
	const FVector Mount(-4600.,8100.,6400.);
	Beam->SetRelativeLocationAndRotation(Mount,(FVector(0.,0.,700.)-Mount).Rotation());
	Beam->SetIntensityUnits(ELightUnits::Candelas);
	Beam->SetUseTemperature(true);
	Beam->SetTemperature(6800.f);
	Beam->SetInnerConeAngle(19.f);
	Beam->SetOuterConeAngle(34.f);
	Beam->SetCastShadows(true);
	Beam->SetIndirectLightingIntensity(0.f);
	Beam->SetVolumetricScatteringIntensity(0.f);
	NightLight = Beam;
	UpdateNightLight();
	Beam->RegisterComponent();

	for (const FVector& P : {FVector(-9.75,0.,4.9), FVector(14.,0.,4.35)})
	{
		auto* Lamp = NewObject<UPointLightComponent>(this, NAME_None, Flags);
#if WITH_EDITORONLY_DATA
		Lamp->bIsEditorOnly = bPreview;
#endif
		Lamp->ComponentTags.Add(TEXT("CalderaRift"));
		Lamp->SetupAttachment(Anchor);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetRelativeLocation(P*100.);
		Lamp->SetCastShadows(true);
		// Fade the short-range portal/altar shadow maps before orbital fly-bys.
		Lamp->SetMaxDrawDistance(9000.f);
		Lamp->SetMaxDistanceFadeRange(3500.f);
		Lamp->SetLightColor(FLinearColor(1.f,.68f,.39f));
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(P.X<0 ? 32.f : 90.f);
		Lamp->SetAttenuationRadius(float((P.X<0 ? 6. : 9.)*100.));
		Lamp->RegisterComponent();
	}
}
