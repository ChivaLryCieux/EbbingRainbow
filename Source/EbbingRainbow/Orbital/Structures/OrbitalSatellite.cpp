#include "Orbital/Structures/OrbitalSatellite.h"
#include "Orbital/Player/OrbitalCharacter.h"
#include "Orbital/Framework/OrbitalGravityZone.h"
#include "Orbital/Framework/OrbitalMovementComponent.h"
#include "Orbital/Framework/OrbitalReferenceFrameComponent.h"
#include "Orbital/World/OrbitalSceneBuilder.h"
#include "Orbital/World/OrbitalTerrainMesh.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraSystem.h"

namespace OasisSatellite
{
	constexpr double OrbitRadius = 78000.;
	constexpr double Rate = -UE_DOUBLE_TWO_PI / 360.;
	constexpr double Wall = 600., End = 1080., Lip = 155.;
	constexpr double Track = 230., BallRadius = 26.;
	constexpr double WingStart = 960., Bay = 820., SparX = -440.;
	constexpr int32 Bays = 8;
	constexpr double WingLength = Bay * Bays;
	constexpr double HalfAngle = UE_DOUBLE_PI / 8.;
	const FVector X = FVector::ForwardVector;
	const FVector Y = FVector::RightVector;
	const FVector Z = FVector::UpVector;

	FVector Radial(double A) { return Y * FMath::Cos(A) + Z * FMath::Sin(A); }
	FVector Offset(double T) { return Radial(Rate * T - UE_DOUBLE_PI / 2.) * OrbitRadius; }
	FVector BallCenter(double A) { return X * (End + 7.) + Radial(A) * Track; }

	// Every contour shares the 8 x 12 angular stations of the pressure cabin.
	// The upper and lower half-spans are independent. The split at the tail
	// sweeps both cheeks aft while the centreline stays close to the end wall.
	constexpr int32 Stations = 96;
	struct FContour
	{
		double Station, Width, Crown, Keel;
		double Power = 2., Rake = 0., Split = 0.;

		FVector Point(int32 I) const
		{
			const FVector D = Radial(I*UE_DOUBLE_TWO_PI/Stations);
			const double Height = D.Z >= 0. ? Crown : Keel;
			const double V = FMath::Pow(FMath::Abs(D.Y),Power) + FMath::Pow(FMath::Abs(D.Z)*Width/Height,Power);
			const double Radius = Width/FMath::Pow(V,1./Power);
			const double Fork = 1.-FMath::Exp(-12.*D.Y*D.Y);
			return X*(Station + Rake*D.Z + Split*Fork) + D*Radius;
		}
	};

	double PortCenter(int32 Face)
	{
		return (Face%2 ? 420. : 230.) + (Face%4 < 2 ? -55. : 55.);
	}

	// Keep the centre of each splayed skylight aligned with its interior pane.
	// Blend the axial offsets between adjacent windows, away from the jambs.
	FVector PortRim(int32 I, bool Aft)
	{
		I = (I+Stations)%Stations;
		const int32 Face = I/12;
		const double T = FMath::Clamp((I%12-1.)/10.,0.,1.);
		const double C = FMath::Lerp(PortCenter(Face),PortCenter((Face+1)%8),T*T*(3.-2.*T));
		return FContour{C+(Aft ? 85. : -48.),765.,1050.,734.,2.65}.Point(I);
	}

	// Batches are in satellite space. Keep glass and the flat walking surfaces collidable,
	// while seams and fasteners never catch the capsule.
	struct FSurface
	{
		TArray<FVector> Vertices, Normals;
		TArray<int32> Indices;
		TArray<FProcMeshTangent> Tangents;

		void Quad(FVector A, FVector B, FVector C, FVector D, FVector Facing)
		{
			const FVector U = (B - A).GetSafeNormal();
			FVector N = (U ^ (D - A)).GetSafeNormal();
			const bool bFlip = (N | Facing) < 0.;
			if (bFlip) N *= -1.;
			const int32 I = Vertices.Num();
			Vertices.Append({A,B,C,D});
			for (int32 K = 0; K < 4; ++K)
			{
				Normals.Add(N);
				Tangents.Emplace(U, bFlip);
			}
			if (bFlip) Indices.Append({I,I+1,I+2, I,I+2,I+3});
			else Indices.Append({I,I+2,I+1, I,I+3,I+2});
		}

		// Smooth normals within each quadratic sweep. Duplicate the two banks
		// at every change of material or crease, keeping the cut edges crisp.
		template<typename Sample, typename Mask>
		void Sweep(int32 Rows, Sample At, Mask Omit)
		{
			const int32 Base = Vertices.Num();
			for (int32 J=0; J<=Rows; ++J)
			{
				const double T = double(J)/Rows;
				for (int32 I=0; I<Stations; ++I)
				{
					const FVector Along = (At(I,T+.001)-At(I,T-.001)).GetSafeNormal();
					const FVector Around = At((I+1)%Stations,T)-At((I+Stations-1)%Stations,T);
					Vertices.Add(At(I,T));
					Normals.Add((Around^Along).GetSafeNormal());
					Tangents.Emplace(Along,false);
					if (!J || Omit(I,J)) continue;
					const int32 A = Base+(J-1)*Stations+I;
					const int32 B = Base+(J-1)*Stations+(I+1)%Stations;
					Indices.Append({A,A+Stations,B+Stations, A,B+Stations,B});
				}
			}
		}

		template<typename Sample>
		void Sweep(int32 Rows, Sample At)
		{
			Sweep(Rows,At,[](int32, int32) { return false; });
		}

		void Join(FContour A, FContour B)
		{
			Sweep(1,[=](int32 I, double T){ return FMath::Lerp(A.Point(I),B.Point(I),T); });
		}

		void Arc(FContour A, FContour Control, FContour B)
		{
			Sweep(8,[=](int32 I, double T)
			{
				const double S = 1.-T;
				return A.Point(I)*(S*S) + Control.Point(I)*(2.*S*T) + B.Point(I)*(T*T);
			});
		}

		void Box(FVector P, FVector Size, FQuat Orientation = FQuat::Identity)
		{
			const FVector Axis[] = {Orientation.GetAxisX()*Size.X*.5, Orientation.GetAxisY()*Size.Y*.5, Orientation.GetAxisZ()*Size.Z*.5};
			for (int32 I = 0; I < 3; ++I)
			{
				const FVector U = Axis[(I+1)%3], V = Axis[(I+2)%3];
				for (double S : {-1., 1.})
				{
					const FVector N = Axis[I]*S, O = P+N;
					Quad(O-U-V,O+U-V,O+U+V,O-U+V,N);
				}
			}
		}

		// Lathe a section of the hull, or a flat annulus when both stations coincide.
		void Band(double A, double R, double B, double S, FVector Facing)
		{
			for (int32 I = 0; I < 96; ++I)
			{
				const FVector U = Radial(I*UE_DOUBLE_TWO_PI/96.), V = Radial((I+1)*UE_DOUBLE_TWO_PI/96.);
				Quad(X*A+U*R, X*B+U*S, X*B+V*S, X*A+V*R, X*Facing.X + U*Facing.Y);
			}
		}
	};

	// Thin layers of scattered light and the footprint on the receiver share
	// a ray grid. No world-space texture lookup or per-frame mesh update.
	struct FDaylight
	{
		TArray<FVector> Points;
		TArray<int32> Indices;
		TArray<FLinearColor> Colors;

		int32 Add(FVector P, FLinearColor Tint, float Alpha)
		{
			Colors.Add(Tint.CopyWithNewOpacity(Alpha));
			return Points.Add(P);
		}

		void Quad(int32 A, int32 B, int32 C, int32 D)
		{
			Indices.Append({A,B,C,A,C,D});
		}
	};

	struct FAssembly
	{
		USceneComponent* Parent;
		TArray<TObjectPtr<USceneComponent>>* Preview;
		FSurface Concrete, Glass, Hull, Graphite, Silver, Cells, Bus, Amber, Ice, Screens;
		FDaylight Haze, Pools;
		TArray<FVector> Centers, Axes;

		FAssembly(USceneComponent* InParent, TArray<TObjectPtr<USceneComponent>>* InPreview)
			: Parent(InParent), Preview(InPreview) {}

		template<class T> T* Part(FName Tag)
		{
			auto* C = NewObject<T>(Parent->GetOwner(), NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
#if WITH_EDITORONLY_DATA
			C->bIsEditorOnly = Preview != nullptr;
#endif
			if (Preview) Preview->Add(C);
			C->ComponentTags.Add(Tag);
			C->SetMobility(EComponentMobility::Movable);
			C->SetCanEverAffectNavigation(false);
			C->SetupAttachment(Parent);
			return C;
		}

		void Install(const FSurface& S, FName Tag, UMaterialInterface* Mat, bool Solid)
		{
			auto* M = Part<UOrbitalTerrainMesh>(Tag);
			const bool Collision = !Preview && Solid;
			M->SetGenerateOverlapEvents(false);
			M->SetCollisionProfileName(Collision ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
			M->SetCastShadow(&S != &Glass && &S != &Amber && &S != &Ice);
			M->bUseComplexAsSimpleCollision = true;
			M->bUseAsyncCooking = false;
			if (Collision) M->IdentifySurface(S.Vertices, S.Indices);
			M->CreateMeshSection_LinearColor(0, S.Vertices, S.Indices, S.Normals, {}, {}, S.Tangents, Collision, false);
			// The player's normal 60-degree slope limit would let them stay on the
			// old bevel after a quarter orbit. Adjacent normals are 45 degrees apart.
			if (&S==&Concrete || &S==&Screens) M->SetLightingChannels(false,true,false);
			if (Collision && (&S==&Concrete || &S==&Glass || &S==&Screens))
				M->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Decrease,27.f));
			M->SetMaterial(0, Mat);
			M->RegisterComponent();
		}

		// A deep structural joint with recessed metal shoulders, a dark bottom
		// and one narrow bronze spline. All surfaces share the swept cut plane.
		void Joint(FContour Left, FContour Right, double At, double Rake)
		{
			auto Neck = [&](double Offset, double Radius)
			{
				return FContour{At+Offset,Radius,Radius,Radius,2.35,Rake};
			};
			const FContour A = Neck(-52.,685.), B = Neck(-36.,685.);
			const FContour C = Neck(-27.,664.), D = Neck(27.,664.);
			const FContour E = Neck(36.,685.), F = Neck(52.,685.);
			Hull.Join(Left,A);
			Silver.Join(A,B);
			Graphite.Join(B,C);
			Graphite.Join(C,D);
			Graphite.Join(D,E);
			Silver.Join(E,F);
			Hull.Join(F,Right);
			Bus.Join(Neck(-5.,668.),Neck(5.,668.));
		}

		// Paired deep cuts in the shoulder of the fore and aft vaults. Terminate
		// them inside the vault so the frontal profile retains a heavy edge.
		void CarvedArc(FContour A, FContour Control, FContour B, bool bStern)
		{
			constexpr int32 Rows = 12;
			auto Surface = [&](int32 I, double T)
			{
				const double S = 1.-T;
				return A.Point(I)*(S*S) + Control.Point(I)*(2.*S*T) + B.Point(I)*(T*T);
			};
			auto Cut = [bStern](int32 I, int32 J)
			{
				if (J<2 || J>Rows-2) return false;
				// Mirror each slit about the vertical plane of the ship.
				const int32 K = I<48 ? FMath::Min(I,47-I) : -1-FMath::Min(I-48,95-I);
				if (bStern) return (K==5 || K==3) || (K==-5 && J<=7);
				return (K==23 || K==6) || (K==5 && J>=5);
			};
			Hull.Sweep(Rows,Surface,Cut);
			for (int32 I=0; I<Stations; ++I)
			for (int32 J=2; J<=Rows-2; ++J)
			{
				if (!Cut(I,J)) continue;
				const double L = (J-1.)/Rows, H = double(J)/Rows;
				const FVector P[] = {Surface(I,L),Surface(I+1,L),Surface(I+1,H),Surface(I,H)};
				const FVector N = Radial((I+.5)*UE_DOUBLE_TWO_PI/Stations);
				const FVector U = Radial(I*UE_DOUBLE_TWO_PI/Stations)*72.;
				const FVector V = Radial((I+1)*UE_DOUBLE_TWO_PI/Stations)*72.;
				const FVector Q[] = {P[0]-U,P[1]-V,P[2]-V,P[3]-U};
				Graphite.Quad(Q[0],Q[1],Q[2],Q[3],N);
				if (!Cut(I,J-1)) Hull.Quad(P[0],P[1],Q[1],Q[0],X);
				if (!Cut(I,J+1)) Hull.Quad(P[2],P[3],Q[3],Q[2],-X);
				if (!Cut((I+1)%Stations,J)) Hull.Quad(P[1],P[2],Q[2],Q[1],N^X);
				if (!Cut((I+Stations-1)%Stations,J)) Hull.Quad(P[3],P[0],Q[0],Q[3],X^N);
			}
		}

		void Vaults()
		{
			// 1. The forward porch folds back around the axial hatch. Its high
			// brow projects beyond the collar, leaving the lower approach open.
			const FContour Front{-1160.,516.,516.,516.};
			const FContour Soffit{-1370.,576.,650.,548.,2.55,-175.};
			const FContour Brow{-1440.,730.,962.,666.,3.7,-260.};
			const FContour Bow{-721.,837.,830.,757.,3.65,108.};
			Graphite.Arc(Front,{-1170.,582.,608.,535.,2.3,-10.},Soffit);
			Hull.Join(Soffit,Brow);
			CarvedArc(Brow,{-990.,912.,1022.,738.,3.8,-110.},Bow,false);
			const FContour Shoulder{-577.,780.,760.,851.,2.8,108.};
			Joint(Bow,Shoulder,-649.,108.);

			// 2. A low, broad cantilever receives both photovoltaic spars.
			const FContour Saddle{-352.,887.,698.,944.,3.25,25.};
			const FContour Hip{-74.,784.,780.,897.,3.3,-54.};
			Hull.Arc(Shoulder,{-470.,865.,708.,934.,3.05,69.},Saddle);
			Hull.Arc(Saddle,{-210.,893.,690.,954.,3.4,-13.},Hip);
			const FContour Sill{70.,722.,830.,706.,2.55,-54.};
			Joint(Hip,Sill,-2.,-54.);

			// 3. Taller glazed vault. The two contours bordering the apertures
			// double as the outer edges of the concrete light wells.
			const FContour Gallery{631.,733.,928.,714.,2.9,40.};
			Hull.Sweep(7,[&](int32 I, double T)
			{
				const FVector A = Sill.Point(I), B = PortRim(I,false);
				const FVector C(B.X*.5+A.X*.5,B.Y,B.Z);
				return A*((1.-T)*(1.-T))+C*(2.*T*(1.-T))+B*(T*T);
			});
			Hull.Sweep(1,[](int32 I, double T) { return FMath::Lerp(PortRim(I,false),PortRim(I,true),T); },
				[](int32 I, int32) { return I%12==11 || I%12==0; });
			Hull.Sweep(7,[&](int32 I, double T)
			{
				const FVector A = PortRim(I,true), B = Gallery.Point(I);
				const FVector C(B.X*.5+A.X*.5,A.Y,A.Z);
				return A*((1.-T)*(1.-T))+C*(2.*T*(1.-T))+B*(T*T);
			});
			const FContour Haunch{775.,853.,795.,819.,3.65,40.};
			Joint(Gallery,Haunch,703.,40.);

			// 4. Split stern. The long return surfaces frame a shadowed axial
			// court instead of closing the craft with a flat circular cap.
			const FContour Eave{1310.,932.,880.,780.,4.2,84.,565.};
			const FContour Return{1282.,728.,706.,637.,3.3,58.,495.};
			const FContour Throat{1235.,630.,602.,568.,2.7,18.,148.};
			const FContour Back{1200.,516.,516.,516.};
			CarvedArc(Haunch,{992.,988.,1080.,936.,4.5,107.,275.},Eave,true);
			Hull.Join(Eave,Return);
			Graphite.Arc(Return,{1260.,632.,676.,593.,3.,45.,376.},Throat);
			Hull.Join(Throat,Back);
		}

		// Fill the eight interior facets, returning the concrete to each aperture.
		void Sides()
		{
			for (int32 I = 0; I < 8; ++I)
			{
				const double A = I*2.*HalfAngle;
				const FVector N = Radial(A), T = X ^ N;
				const double W = Wall*FMath::Tan(HalfAngle);
				const double Center = PortCenter(I);
				auto Inside = [&](double U, double V) { return X*U + N*Wall + T*V; };
				const double InnerX[] = {-End,Center-85.,Center+85.,End};
				for (int32 J = 0; J < 12; ++J)
				{
					const double L = W*(J-6)/6., H = W*(J-5)/6.;
					const bool Opening = J==5 || J==6;
					for (int32 K = 0; K < 3; ++K)
					{
						const double U = InnerX[K], V = InnerX[K+1];
						if (Opening && K==1)
						{
							if (J==5) Glass.Quad(Inside(U,L),Inside(V,L),Inside(V,-L),Inside(U,-L),-N);
							const int32 Lo = 12*I+J-6, Hi = Lo+1;
							Concrete.Quad(Inside(U,L),PortRim(Lo,false),PortRim(Hi,false),Inside(U,H),X);
							Concrete.Quad(Inside(V,L),PortRim(Lo,true),PortRim(Hi,true),Inside(V,H),-X);
							const double Edge = J==5 ? L : H;
							const int32 Side = J==5 ? Lo : Hi;
							Concrete.Quad(Inside(U,Edge),Inside(V,Edge),PortRim(Side,true),PortRim(Side,false),-T*Edge);
							continue;
						}
						Concrete.Quad(Inside(U,L),Inside(V,L),Inside(V,H),Inside(U,H),-N);
					}
				}

				const FQuat Q(X,A);
				for (double S : {-1.,1.})
				{
					Bus.Box(Inside(Center+86.*S,0.)-N*1.,{4.,3.,174.},Q);
					Bus.Box(Inside(Center, S*W/6.)-N*1.,{174.,3.,4.},Q);
				}
			}
		}

		// Two pairs of folded, load-bearing screens. Their outer corners stay
		// within r=385 so even the reverse side has standing room in 0.8 g.
		// Keep the two faces planar: either one can become a walking surface.
		void Screen(double Degrees, double Root, double LowX, double HighX,
			double RootDepth, double RootWidth, double TipDepth, double Thickness)
		{
			const FVector N = Radial(Degrees*UE_DOUBLE_PI/180.), T = X^N;
			const double Sign = Root<0. ? 1. : -1.;
			const double Run = FMath::Max(FMath::Abs(LowX-Root),FMath::Abs(HighX-Root));
			// A broad, clipped apex and a sharp return reveal the slab thickness
			// from both the axial hall and the passage behind it.
			const double Station[] = {Root,LowX,(LowX+HighX)*.5+Sign*143.,HighX,Root};
			const double Across[] = {-RootWidth,-RootWidth,RootWidth*.17,RootWidth,RootWidth};
			const double Reach = FMath::Max(Run,FMath::Abs(Station[2]-Root));
			FVector Inner[5], Outer[5];
			for (int32 I=0; I<5; ++I)
			{
				const double D = FMath::Abs(Station[I]-Root)/Reach;
				const double W = Across[I]*(1.+D*.22);
				Inner[I] = X*Station[I]+N*FMath::Lerp(RootDepth,TipDepth,D)+T*W;
				Outer[I] = Inner[I]+N*Thickness;
			}
			// Split each pentagon at the root midpoint to avoid thin triangles.
			const FVector A = (Inner[0]+Inner[4])*.5, B = A+N*Thickness;
			for (int32 I : {0,2})
			{
				Screens.Quad(A,Inner[I],Inner[I+1],Inner[I+2],-N);
				Screens.Quad(B,Outer[I],Outer[I+1],Outer[I+2],N);
			}
			for (int32 I=0; I<4; ++I)
			{
				const FVector Out = ((Inner[I+1]-Inner[I])^N)*(-Sign);
				Screens.Quad(Inner[I],Inner[I+1],Outer[I+1],Outer[I],Out);
			}
		}

		// The sloping roots tie the screens back to the octagon, closing off
		// acute pockets at the end walls. Keep the long side passages open.
		void Abutment(double Degrees, double Root, double Depth, double Run, double Skew)
		{
			const FVector N = Radial(Degrees*UE_DOUBLE_PI/180.), T = X^N;
			const double In = Root<0. ? 1. : -1.;
			auto Corner = [&](double S, double R, double U)
			{
				const double W = FMath::Lerp(73.,121.,R);
				return X*(Root+In*U*(Run+Skew*S+R*67.))
					+ N*FMath::Lerp(Depth,647.,R)+T*(W*S);
			};
			for (double S : {-1.,1.})
				Screens.Quad(Corner(S,0.,0.),Corner(S,1.,0.),Corner(S,1.,1.),Corner(S,0.,1.),T*S);
			Screens.Quad(Corner(-1.,0.,1.),Corner(1.,0.,1.),Corner(1.,1.,1.),Corner(-1.,1.,1.),X*In);
			Screens.Quad(Corner(-1.,0.,0.),Corner(1.,0.,0.),Corner(1.,0.,1.),Corner(-1.,0.,1.),-N);
		}

		void Interior()
		{
			// Opposed rakes at the entry, then a quarter-turn into the high
			// gallery. The aft pair clears the full diameter of the ball track.
			Screen(162.,-End, 40.,-525.,212.,212.,158.,95.);
			Screen( 12.,-End,-118.,-639.,219.,198.,166.,98.);
			Screen( 64., End, 422., 724.,306.,135.,218.,53.);
			Screen(166., End, 830., 592.,301.,144.,245.,52.);
			Abutment(162.,-End,276.,221., 48.);
			Abutment( 12.,-End,281.,143.,-52.);
			Abutment( 64., End,315.,168.,-54.);
			Abutment(166., End,313.,158., 41.);
		}

		void InstallLightMesh(FDaylight& Batch, FName Tag, const TCHAR* Path)
		{
			auto* Mesh = Part<UProceduralMeshComponent>(Tag);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(false);
			Mesh->SetVisibleInRayTracing(false);
			Mesh->SetGenerateOverlapEvents(false);
			TArray<FVector2D> UV;
			UV.Init(FVector2D(.5,.5),Batch.Points.Num());
			Mesh->CreateMeshSection_LinearColor(0,Batch.Points,Batch.Indices,{},UV,Batch.Colors,{},false,false);
			Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,Path));
			Mesh->RegisterComponent();
		}

		// Evaluate the first receiver in local space while building the geometry.
		// The editor preview has no physics scene for the transient cabin.
		FVector Receiver(FVector Start, FVector Direction) const
		{
			double Distance = (FMath::Abs(Direction.X) > 1.e-4)
				? ((End - FMath::Sign(Direction.X) * Start.X) / FMath::Abs(Direction.X))
				: 1.e6;
			for (int32 I=0; I<8; ++I)
			{
				const FVector N = Radial(I*2.*HalfAngle);
				const double Den = Direction|N;
				if (Den>1.e-5) Distance = FMath::Min(Distance,(Wall-(Start|N))/Den);
			}
			FVector Hit = Start+Direction*Distance;
			const auto& Tri = Screens.Indices;
			const auto& P = Screens.Vertices;
			for (int32 I=0; I<Tri.Num(); I+=3)
			{
				FVector Point, Normal;
				if (FMath::SegmentTriangleIntersection(Start,Hit,P[Tri[I]],P[Tri[I+1]],P[Tri[I+2]],Point,Normal))
					Hit = Point;
			}
			return Hit;
		}

		void WindowLight(int32 Face, FVector Aim, FLinearColor Tint, float Strength)
		{
			const FVector N = Radial(Face*2.*HalfAngle), Tangent = X^N;
			const FVector Origin = X*PortCenter(Face)+N*(Wall-3.);
			const FVector Direction = Aim.GetSafeNormal();
			auto* Key = Part<USpotLightComponent>(TEXT("SatelliteShaft"));
			Key->SetRelativeLocation(Origin);
			Key->SetRelativeRotation(Direction.Rotation());
			Key->SetLightingChannels(true,true,false);
			Key->SetIntensityUnits(ELightUnits::Candelas);
			Key->SetIntensity(1780.f*Strength);
			Key->SetLightColor(Tint);
			Key->SetAttenuationRadius(1830.f);
			Key->SetSourceRadius(3.f);
			Key->SetInnerConeAngle(4.f);
			Key->SetOuterConeAngle(10.f);
			Key->SetCastShadows(true);
			Key->SetMaxDrawDistance(6500.f);
			Key->RegisterComponent();

			// Sample a rectangular aperture. Clip every ribbon at the nearer
			// endpoint when a shadow edge crosses it, never bridge to a far wall.
			constexpr int32 Columns = 20, Rows = 12;
			struct FRay
			{
				FVector Start, Hit;
				int32 Patch;
				float Weight;
			};
			FRay Rays[Rows+1][Columns+1];
			for (int32 J=0; J<=Rows; ++J)
			for (int32 I=0; I<=Columns; ++I)
			{
				const double U = 2.*I/Columns-1., V = 2.*J/Rows-1.;
				auto& Ray = Rays[J][I];
				Ray.Start = Origin+X*(U*81.)+Tangent*(V*39.);
				Ray.Hit = Receiver(Ray.Start,Direction);
				Ray.Weight = Strength*float(FMath::Clamp((1.-FMath::Max(FMath::Abs(U),FMath::Abs(V)))*7.,0.,1.));
				Ray.Patch = Pools.Add(Ray.Hit-Direction*.65,Tint,.30f*Ray.Weight);
				if (!I || !J) continue;
				const FRay& L = Rays[J][I-1];
				const FRay& H = Rays[J-1][I];
				const FRay& D = Rays[J-1][I-1];
				if (FVector::DistSquared(Ray.Hit,D.Hit)<2500. && FVector::DistSquared(H.Hit,L.Hit)<2500.)
					Pools.Quad(D.Patch,H.Patch,Ray.Patch,L.Patch);
			}

			auto Strip = [&](const FRay& A, const FRay& B)
			{
				const double Run = FMath::Min(FVector::Dist(A.Start,A.Hit),FVector::Dist(B.Start,B.Hit));
				const FVector Travel = Direction*FMath::Max(0.,Run-2.);
				const int32 First = Haze.Add(A.Start,Tint,.037f*A.Weight);
				Haze.Add(B.Start,Tint,.037f*B.Weight);
				Haze.Add(B.Start+Travel,Tint,.012f*B.Weight);
				Haze.Add(A.Start+Travel,Tint,.012f*A.Weight);
				Haze.Quad(First,First+1,First+2,First+3);
			};
			for (int32 J : {2,4,6,8,10})
				for (int32 I=0; I<Columns; ++I) Strip(Rays[J][I],Rays[J][I+1]);
			for (int32 I : {3,7,10,13,17})
				for (int32 J=0; J<Rows; ++J) Strip(Rays[J][I],Rays[J+1][I]);
		}

		void Daylight()
		{
			WindowLight(2, {-.56,.035,-1.}, {1.f,.96f,.83f},1.f);
			WindowLight(1, {-.96,-1.,-.72}, {.87f,.96f,1.f},.82f);
			WindowLight(4, {.54,1.,.42}, {1.f,.87f,.68f},.63f);
			InstallLightMesh(Haze,TEXT("SatelliteRays"),TEXT("/Game/EbbingRainbow/VFX/Environment/M_ERFilament.M_ERFilament"));
			InstallLightMesh(Pools,TEXT("SatelliteSunPatches"),TEXT("/Game/Orbital/Skiff/M_SkiffContact.M_SkiffContact"));
		}

		void EndWalls()
		{
			for (double Sign : {-1.,1.})
			{
				const double Inner = Sign*End, Outer = Sign<0. ? -1160. : 1200.;
				const FVector Normal = Sign*X;
				for (int32 I=0; I<96; ++I)
				{
					const double A = I*UE_DOUBLE_TWO_PI/96., B = (I+1)*UE_DOUBLE_TWO_PI/96.;
					const FVector U = Radial(A), V = Radial(B);
					const FVector Face = Radial(FMath::RoundToDouble((A+B)*.5/(2.*HalfAngle))*2.*HalfAngle);
					auto Rim = [&](FVector D) { return X*Inner+D*(Wall/(Face|D)); };
					const double R = Sign<0. ? Lip : Track+36.;
					Concrete.Quad(X*Inner+U*R,X*Inner+V*R,X*Inner+V*406.,X*Inner+U*406.,-Normal);
					Concrete.Quad(X*Inner+U*516.,X*Inner+V*516.,Rim(V),Rim(U),-Normal);
					const double OuterR = Sign<0. ? 358. : 326.;
					Hull.Quad(X*Outer+U*OuterR,X*Outer+V*OuterR,X*Outer+V*406.,X*Outer+U*406.,Normal);
					const bool Window = I>=22 && I<26;
					auto Pane = [&](FSurface& S, double At, FVector Dir)
					{
						S.Quad(X*At+U*406.,X*At+V*406.,X*At+V*516.,X*At+U*516.,Dir);
					};
					Pane(Window ? Glass : Concrete, Inner, -Normal);
					if (!Window) Pane(Hull,Outer,Normal);
					else
					{
						for (double D : {406.,516.})
							Concrete.Quad(X*Inner+U*D,X*Inner+V*D,X*Outer+V*D,X*Outer+U*D,D<450. ? U : -U);
						if (I==22 || I==25)
						{
							const FVector Dir = I==22 ? U : V;
							Concrete.Quad(X*Inner+Dir*406.,X*Inner+Dir*516.,X*Outer+Dir*516.,X*Outer+Dir*406.,Z-Dir);
						}
					}
				}
			}

			// Funnel from the narrow docking collar into the zero-g throat.
			Graphite.Band(-1160.,358.,-1440.,224.,Y);
			Silver.Band(-1440.,224.,-1540.,210.,Y);
			Graphite.Band(-1540.,210.,-1540.,Lip,-X);
			Amber.Band(-1541.,193.,-1541.,181.,-X);
			Graphite.Band(-1540.,Lip,-End,Lip,-Y);
			for (double D : {-1500.,-1360.,-1220.,-1100.}) Ice.Band(D,154.,D+5.,154.,-Y);
			for (int32 I=0; I<12; ++I)
			{
				const double A = I*UE_DOUBLE_TWO_PI/12.;
				const FVector N = Radial(A);
				Silver.Box(X*(-1488.)+N*227.,{85.,28.,42.},FQuat(X,A));
				Amber.Box(X*(-1533.)+N*227.,{6.,17.,32.},FQuat(X,A));
			}
			Graphite.Band(1200.,326.,1250.,303.,Y);
			Graphite.Band(1250.,303.,1250.,4.,X);
			Hull.Box({1249.,0.,0.},{4.,10.,10.});

			// The race is physically recessed 52 cm. The central plug stays flush.
			Concrete.Band(End,Track-36.,End,3.,-X);
			Concrete.Box({End+1.,0.,0.},{2.,7.,7.});
			Concrete.Band(End,Track-36.,End+52.,Track-36.,Y);
			Concrete.Band(End,Track+36.,End+52.,Track+36.,-Y);
			Graphite.Band(End+52.,Track-36.,End+52.,Track+36.,-X);
			Bus.Band(End-.5,Track+36.,End-.5,Track+39.,-X);
			Amber.Band(End+51.,Track-2.,End+51.,Track+2.,-X);
			for (int32 I=0; I<48; ++I)
			{
				const double A = I*UE_DOUBLE_TWO_PI/48.;
				const bool Major = I%6==0;
				(Major ? Ice : Bus).Box(X*(End-1.)+Radial(A)*282.,{1.,Major ? 19. : 8.,Major ? 4. : 2.},FQuat(X,A));
			}
		}

		void Wings()
		{
			for (double Sign : {-1.,1.})
			{
				auto P = [Sign](double U, double V, double H=0.) { return FVector(SparX+U,Sign*V,H); };
				Graphite.Box(P(0.,821.),{225.,320.,160.});
				for (double D : {871.,912.,950.}) Silver.Box(P(0.,D),{240.,16.,181.});
				for (double S : {-1.,1.})
				{
					Silver.Box(P(S*46.,WingStart+WingLength*.5),{12.,WingLength,22.});
					Bus.Box(P(S*33.,WingStart+WingLength*.5),{5.,WingLength,12.});
				}
				for (int32 J=0; J<Bays; ++J)
				{
					const double Start = WingStart+J*Bay;
					for (double S : {-1.,1.})
					{
						Cells.Box(P(S*293.,Start+Bay*.5),{480.,Bay-16.,12.});
						for (int32 C=1; C<=4; ++C)
							Graphite.Box(P(S*(53.+C*120.),Start+Bay*.5),{C==4 ? 8. : 2.6,Bay-12.,15.});
						for (int32 K=1; K<6; ++K)
							Graphite.Box(P(S*293.,Start+K*Bay/6.),{480.,2.4,14.});
					}
					Graphite.Box(P(0.,Start),{1080.,15.,22.});
					Silver.Box(P(0.,Start),{1080.,5.,25.});
					Graphite.Box(P(0.,Start),{145.,64.,45.});
					Bus.Box(P(0.,Start),{88.,40.,48.});
				}
				Silver.Box(P(0.,WingStart+WingLength),{1080.,18.,26.});
				for (double S : {-1.,1.}) Ice.Box(P(514.*S,WingStart+WingLength),{30.,23.,31.});
				Centers.Add(P(0.,WingStart+WingLength*.5));
				Axes.Add(-Sign*Y*WingLength);
			}
		}

		void Charge()
		{
			auto* System = LoadObject<UNiagaraSystem>(nullptr,TEXT("/Game/Orbital/VFX/NS_Zipline.NS_Zipline"));
			if (!System) return;
			auto* FX = Part<UNiagaraComponent>(TEXT("SatelliteCharge"));
			FX->SetAutoActivate(false);
			FX->SetAutoDestroy(false);
			FX->SetAsset(System);
			FX->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			FX->SetVisibleInRayTracing(false);
			FX->SetCastShadow(false);
			FX->RegisterComponent();
			FX->SetSystemFixedBounds(FBox(FVector(SparX-200.,-7800.,-200.),FVector(SparX+200.,7800.,200.)));
			FX->SetVariableLinearColor(TEXT("User.Style"),FLinearColor(.45f,1.25f,1.15f,.48f));
			using FArrays = UNiagaraDataInterfaceArrayFunctionLibrary;
			FArrays::SetNiagaraArrayPosition(FX,TEXT("User.Centers"),Centers);
			FArrays::SetNiagaraArrayVector(FX,TEXT("User.Axes"),Axes);
			FX->Activate(true);
		}

		UStaticMeshComponent* Build()
		{
			Vaults();
			Sides();
			EndWalls();
			Interior();
			Daylight();
			Wings();
			Charge();
			auto Material = [](const TCHAR* Path)
			{
				return LoadObject<UMaterialInterface>(nullptr,Path);
			};
			auto* Metal = Material(TEXT("/Game/Orbital/Materials/M_OrbitalInlay.M_OrbitalInlay"));
			auto* Paint = Material(TEXT("/Game/Orbital/Materials/M_OrbitalAshlar.M_OrbitalAshlar"));
			auto* Glow = Material(TEXT("/Game/Orbital/Materials/M_OrbitalGlow.M_OrbitalGlow"));
			UObject* MatOuter = (Parent && Parent->GetOwner())
				? static_cast<UObject*>(Parent->GetOwner())
				: static_cast<UObject*>(GetTransientPackage());
			auto Finish = [&](UMaterialInterface* Base, FLinearColor Color, float Roughness) -> UMaterialInterface*
			{
				if (!Base) return nullptr;
				auto* MID = UMaterialInstanceDynamic::Create(Base, MatOuter);
				if (!MID) return Base;
				if (Base==Glow)
				{
					MID->SetVectorParameterValue(TEXT("ColorA"),Color);
					MID->SetVectorParameterValue(TEXT("ColorB"),Color*.7f);
					MID->SetScalarParameterValue(TEXT("EmissiveStrength"),3.6f);
					MID->SetScalarParameterValue(TEXT("FlowSpeed"),0.f);
				}
				else
				{
					MID->SetVectorParameterValue(TEXT("Tint"),Color);
					MID->SetScalarParameterValue(TEXT("Roughness"),Roughness);
				}
				return MID;
			};
			auto* Precast = Material(TEXT("/Game/Orbital/Materials/MI_HallPrecast.MI_HallPrecast"));
			Install(Concrete,TEXT("SatelliteCabin"),Finish(Precast,{.38f,.41f,.395f},.72f),true);
			Install(Screens,TEXT("SatelliteScreens"),Finish(Precast,{.58f,.585f,.55f},.76f),true);
			Install(Glass,TEXT("SatelliteGlass"),Material(TEXT("/Game/Orbital/Materials/M_HallClearGlass.M_HallClearGlass")),true);
			Install(Hull,TEXT("SatelliteHull"),Finish(Precast,{.79f,.785f,.73f},.62f),true);
			Install(Graphite,TEXT("SatelliteCollar"),Finish(Paint,{.052f,.054f,.058f},.31f),true);
			Install(Cells,TEXT("SatelliteCells"),Finish(Paint,{.94f,.94f,.94f},.31f),true);
			Install(Silver,TEXT("SatelliteFrame"),Finish(Metal,{.56f,.65f,.7f},.28f),true);
			Install(Bus,TEXT("SatelliteInlay"),Finish(Metal,{.76f,.42f,.14f},.25f),false);
			Install(Amber,TEXT("SatelliteAmber"),Finish(Glow,{1.f,.29f,.035f},0.f),false);
			Install(Ice,TEXT("SatelliteIce"),Finish(Glow,{.62f,.88f,1.f},0.f),false);

			auto* Bead = Part<UStaticMeshComponent>(TEXT("SatelliteBall"));
			Bead->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
			Bead->SetMaterial(0,Finish(Metal,{1.f,.31f,.045f},.18f));
			Bead->SetRelativeLocation(BallCenter(-UE_DOUBLE_PI/2.));
			Bead->SetRelativeScale3D(FVector(BallRadius/50.));
			Bead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Bead->RegisterComponent();

			// Warm reflected light along the return passage, opposite the cold clerestory.
			auto* Bounce = Part<UPointLightComponent>(TEXT("SatelliteReveal"));
			Bounce->SetRelativeLocation({-550.,432.,-105.});
			Bounce->SetLightingChannels(true,true,false);
			Bounce->SetIntensityUnits(ELightUnits::Candelas);
			Bounce->SetLightColor(FLinearColor(1.f,.31f,.095f));
			Bounce->SetIntensity(31.f);
			Bounce->SetAttenuationRadius(470.f);
			Bounce->SetSourceRadius(18.f);
			Bounce->SetCastShadows(false);
			Bounce->SetMaxDrawDistance(6500.f);
			Bounce->RegisterComponent();

			for (double D : {-690.,770.})
			{
				auto* Lamp = Part<UPointLightComponent>(TEXT("SatelliteFill"));
				Lamp->SetRelativeLocation(X*D+Z*90.);
				Lamp->SetLightingChannels(true,true,false);
				Lamp->SetIntensityUnits(ELightUnits::Candelas);
				Lamp->SetIntensity(D<0. ? 42.f : 93.f);
				Lamp->SetLightColor(D<0. ? FLinearColor(.68f,.84f,1.f) : FLinearColor(1.f,.84f,.64f));
				Lamp->SetSourceRadius(36.f);
				Lamp->SetAttenuationRadius(1380.f);
				Lamp->SetCastShadows(false);
				Lamp->SetMaxDrawDistance(6500.f);
				Lamp->RegisterComponent();
			}
			return Bead;
		}
	};
}

#if WITH_EDITOR
void FOrbitalSatellite::Preview(USceneComponent* Parent, TArray<TObjectPtr<USceneComponent>>& Parts)
{
	using namespace OasisSatellite;
	FAssembly Assembly(Parent,&Parts);
	auto* Root = Assembly.Part<USceneComponent>(TEXT("SatellitePreview"));
	Root->SetRelativeLocation(Offset(0.));
	Root->RegisterComponent();
	Assembly.Parent = Root;
	Assembly.Build();
}
#endif

void FOrbitalSatellite::Initialize(AOrbitalStageActor& Stage, const FOrbitalBodyRuntime& Oasis, int32 FrameIndex)
{
	using namespace OasisSatellite;
	Frame.BodyKind = EOrbitalBodyKind::Satellite;
	Frame.Label = TEXT("伴飞卫星");
	Frame.AccentColor = FLinearColor(1.f,.48f,.12f);
	Frame.FrameCaptureRadius = 11500.f;
	Evaluate(Oasis,0.,1.);
	Frame.PrevTransform = Frame.CurrTransform;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Location = Frame.CurrTransform.GetLocation();
	const FRotator Rotation = Frame.CurrTransform.Rotator();
	auto* Pivot = Stage.GetWorld()->SpawnActor<AOrbitalOrbitPivot>(Location,Rotation,Params);
	if (!Pivot) return;
	auto* Zone = Stage.GetWorld()->SpawnActor<AOrbitalGravityZone>(Location,Rotation,Params);
	if (!Zone)
	{
		Pivot->Destroy();
		return;
	}

	Frame.Pivot = Pivot;
	Frame.BodyIndex = Pivot->BodyIndex = FrameIndex;
	Frame.PrimaryZone = Zone;
	Frame.Zones.Add(Zone);
	Zone->AttachToActor(Pivot,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	// Leave a capsule length of drift before the front wall, clear of the lip.
	Zone->SetActorRelativeLocation(X*60.);
	Zone->ConfigureZone({End-60.,Wall,Wall},LocalDown,.80f,8,Frame.Label,Frame.AccentColor);
	Zone->SetCabinDown(LocalDown);
	Ball = FAssembly(Pivot->GetRootComponent(),nullptr).Build();
	Angle = -UE_DOUBLE_PI/2.;
	Speed = Roll = 0.;
}

void FOrbitalSatellite::Evaluate(const FOrbitalBodyRuntime& Oasis, double Time, double Scale)
{
	using namespace OasisSatellite;
	const FTransform& T = Oasis.CurrTransform;
	const FVector Delta = T.TransformVectorNoScale(Offset(Time));
	const FVector P = T.GetLocation()+Delta;
	Frame.PrevTransform = Frame.CurrTransform;
	Frame.CurrTransform = FTransform(T.GetRotation(),P);
	Frame.AngularVelocityWorld = Oasis.AngularVelocityWorld;
	Frame.LinearVelocity = Oasis.GetVelocityAtPoint(P,true) + (T.GetUnitAxis(EAxis::X)^Delta)*(Rate*Scale);
	LocalDown = T.InverseTransformVectorNoScale(P-T.GetLocation()).GetSafeNormal();
}

void FOrbitalSatellite::Publish(double Dt)
{
	using namespace OasisSatellite;
	auto* Field = Frame.PrimaryZone.Get();
	if (!Field || !Frame.Pivot.IsValid()) return;
	Field->SetCabinDown(LocalDown);
	Frame.Pivot->SetActorLocationAndRotation(Frame.CurrTransform.GetLocation(),Frame.CurrTransform.GetRotation());
	auto* Bead = Ball.Get();
	if (!Bead) return;
	if (const UWorld* World = Frame.Pivot->GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* Viewer = PC->GetPawn();
				Viewer && FVector::DistSquared(Viewer->GetActorLocation(), Frame.CurrTransform.GetLocation()) > FMath::Square(150000.0))
			{
				return;
			}
		}
	}

	// Tangential component of gravity on a rolling solid sphere (I = 2mr²/5).
	// Integrate in the groove's frame, independent of the star-relative orbital speed.
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt*120.),1,60);
	const double H = FMath::Min(Dt,.5)/Steps;
	for (int32 I=0; I<Steps; ++I)
	{
		const FVector Tangent = X ^ Radial(Angle);
		const double Accel = (5./7.)*980.*Field->GetGravityScale()*(LocalDown|Tangent)/Track;
		Speed += (Accel - 1.8*Speed)*H;
		Angle += Speed*H;
		Roll -= Speed*H*Track/BallRadius;
	}
	Bead->SetRelativeLocationAndRotation(BallCenter(Angle),FQuat(X,Roll));
}

void FOrbitalSatellite::Shutdown()
{
	if (auto* Field = Frame.PrimaryZone.Get()) Field->Destroy();
	if (Frame.Pivot.IsValid()) Frame.Pivot->Destroy();
	Frame = FOrbitalBodyRuntime();
	Ball.Reset();
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdVisitSatellite(
	TEXT("Orbital.VisitSatellite"),
	TEXT("Approach the companion from the hatch side. Optional argument: inside."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
	{
		auto* PC = World ? World->GetFirstPlayerController() : nullptr;
		auto* Hero = PC ? Cast<AOrbitalCharacter>(PC->GetPawn()) : nullptr;
		if (!Hero || Hero->IsPiloting() || Hero->IsRidingZipline()) return;
		const auto* Stage = Hero->GetStageActor();
		const auto* Body = Stage ? Stage->FindBodyByKind(EOrbitalBodyKind::Satellite) : nullptr;
		if (!Body || !Body->PrimaryZone.IsValid()) return;
		const bool Inside = !Args.IsEmpty() && Args[0].Equals(TEXT("inside"),ESearchCase::IgnoreCase);
		const FQuat Pose = FRotationMatrix::MakeFromXZ(Body->CurrTransform.GetUnitAxis(EAxis::X),
			-Body->PrimaryZone->GetWorldGravityDirection()).ToQuat();
		const FVector Pos = Body->CurrTransform.TransformPosition({Inside ? -670. : -3800.,0.,0.});
		Hero->SetActorLocationAndRotation(Pos,Pose,false,nullptr,ETeleportType::TeleportPhysics);
		Hero->GetReferenceFrameComponent()->ResetPose(Pose);
		Hero->GetOrbitalMovement()->StopMovementImmediately();
		Hero->RefreshOrbitalFrameAfterTeleport();
	}),ECVF_Cheat);
#endif
