#include "Sanctum/SanctumGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"

void ASanctumHUD::DrawHUD()
{
	Super::DrawHUD();
	using namespace ER::Sanctum;
	auto* G=GetWorld()->GetAuthGameMode<ASanctumGameMode>();
	if (!Canvas || !G || !G->Stage || !PlayerOwner || !PlayerOwner->GetPawn()) return;
	if (!Typeface) Typeface=LoadObject<UFont>(nullptr,TEXT("/Game/UI/Fonts/F_ERUI_Composite.F_ERUI_Composite"));
	const auto& Floor=G->Floor;
	const auto& Run=G->Run;
	const float W=Canvas->SizeX,H=Canvas->SizeY,S=FMath::Min(W/1520.f,H/870.f);
	const float X=W*.5f,Y=H*.5f;
	const FLinearColor Chalk(.93f,.94f,.88f), Ash(.57f,.62f,.59f), Gold(1,.67f,.29f), Mint(.45f,.96f,.85f), Panel(.009f,.012f,.014f,.85f);
	auto Text=[&](const FString& T,float U,float V,float Size,FLinearColor Color,bool Centered=false)
	{
		float TW,TH;
		GetTextSize(T,TW,TH,Typeface,1.f);
		const float Scale=S*Size/FMath::Max(1.f,TH);
		if (Centered) U-=TW*Scale*.5f;
		DrawText(T,FLinearColor(0,0,0,.7f),U+S,V+S,Typeface,Scale);
		DrawText(T,Color,U,V,Typeface,Scale);
	};
	auto Diamond=[&](float U,float V,float R,FLinearColor Color)
	{
		for (int32 I : {-1,1}) for (int32 J : {-1,1})
			DrawLine(U+I*R,V,U,V+J*R,Color,1.7f*S);
	};
	const int32 I=G->Current;
	const FRoom* Room=Floor.Rooms.IsValidIndex(I) ? &Floor.Rooms[I] : nullptr;
	const bool bPlaying=!Run.bWon && Run.Vigor>0 && !Run.bReward;
	DrawRect(Panel,32*S,32*S,303*S,86*S);
	DrawRect(Mint,32*S,32*S,3*S,86*S);
	Text(FString::Printf(TEXT("无天穹   /   %s"),Room ? Room->Name() : TEXT("连接廊")),51*S,41*S,25,Chalk);
	Text(FString::Printf(TEXT("印记  %d / 2      共鸣  %02d      Tab  地图"),Run.Seals,Run.Pressure),51*S,82*S,17,Gold);
	DrawRect(Panel,32*S,H-100*S,303*S,65*S);
	Text(FString::Printf(TEXT("生命   %d / %d     ·     强化  %d"),Run.Vigor,Run.Capacity,Run.Power+Run.Haste+Run.Vitality),49*S,H-92*S,19,Chalk);
	DrawRect(Ash,50*S,H-54*S,265*S,4*S);
	DrawRect(Mint,50*S,H-54*S,265*S*Run.Vigor/Run.Capacity,4*S);

	if (bPlaying && !G->bMap)
	{
		Diamond(X,Y,(G->Feedback>0 ? 13 : 7)*S,G->Focus>=0 ? Gold : Chalk);
		DrawRect(Chalk,X-S,Y-S,2*S,2*S);
		if (G->Hurt>0) DrawRect(FLinearColor(.64f,.05f,.01f,G->Hurt*.47f),0,0,W,H);
		FString Prompt;
		bool bDanger=false;
		if (G->Active>=0 && I==G->Active)
		{
			bDanger=G->RingTime<0;
			int32 Left=0;
			for (int32 K=0;K<G->Integrity.Num();++K)
			{
				if (G->Integrity[K]<=0) continue;
				++Left;
				const FVector P=Project(G->Cores[K]->GetComponentLocation()+FVector(0,0,215));
				if (P.Z<=0 || P.X<20 || P.X>W-20 || P.Y<10 || P.Y>H-10) continue;
				for (int32 J=0;J<G->Integrity[K];++J)
					DrawRect(Gold,P.X+(J-G->Integrity[K]*.5f)*9*S,P.Y,7*S,4*S);
			}
			Prompt=FString::Printf(TEXT("浮印  %d    /    %s"),Left,bDanger ? TEXT("移出共鸣环") : TEXT("瞄准浮印  ·  按住左键"));
			if (bDanger)
			{
				const FVector Here=PlayerOwner->GetPawn()->GetActorLocation();
				if (FVector::Dist2D(Here,G->Impact)>375+17*Run.Pressure)
					Prompt=TEXT("已离开共鸣环   /   保持移动");
				else
					for (int32 J : {-1,1}) DrawRect(Gold,X+J*124*S,Y-26*S,3*S,52*S);
			}
		}
		else if (G->Active>=0) Prompt=FString::Printf(TEXT("折返 %s 完成试炼"),Floor.Rooms[G->Active].Name());
		else if (Room && Room->Encounter() && !Run.Done(I))
			Prompt=I==Floor.Exit ? TEXT("E   唤醒终门") : Room->Role==ERole::Seal ? TEXT("E   开始印记试炼") : TEXT("E   可选试炼   /   获取遗物");
		else if (Room && Room->Role==ERole::Rest && !Run.Done(I)) Prompt=TEXT("E   银树祝福   /   恢复全部生命");
		else if (G->NoticeTime>0) Prompt=G->Notice;
		else if (I==0) Prompt=TEXT("WASD   移动      Shift   疾跑      空格   跳跃");
		else if (I==1 || (Room && Room->Role==ERole::Merge))
			Prompt=Run.Seals ? TEXT("沿金色标记前往终门") : TEXT("完成任意一处印记试炼   /   Tab 查看路线");
		if (G->NearRelic(PlayerOwner->GetPawn())) Prompt=TEXT("E   取走藏室遗物");
		if (!Prompt.IsEmpty())
		{
			DrawRect(Panel,X-244*S,H-107*S,488*S,48*S);
			Text(Prompt,X,H-94*S,20,bDanger ? Gold : Chalk,true);
		}
		if (Room && G->Active<0)
		{
			for (auto E : Floor.Links)
			{
				if (E.X!=I && E.Y!=I) continue;
				const int32 J=I==E.X ? E.Y : E.X;
				const FRoom& Next=Floor.Rooms[J];
				const FVector D=(Next.Center()-Room->Center()).GetSafeNormal();
				const FVector P=Project(Room->Center()+D*(Room->Half-132)+FVector(0,0,615));
				if (P.Z<=0 || P.X<90*S || P.X>W-90*S || P.Y<42*S || P.Y>H-120*S) continue;
				const bool bGoal=J==Floor.Exit || (Next.Role==ERole::Seal && !Run.Done(J));
				const TCHAR* Name=J==Floor.Exit && !Run.Seals ? TEXT("终门 · 封闭") : bGoal && J!=Floor.Exit ? TEXT("印记试炼") : Next.Name();
				DrawRect(Panel,P.X-66*S,P.Y-4*S,132*S,29*S);
				Text(Name,P.X,P.Y,16,bGoal ? Gold : Chalk,true);
			}
		}
	}
	else if (bPlaying)
	{
		DrawRect(Panel,X-455*S,Y-345*S,910*S,690*S);
		Text(FString::Printf(TEXT("楼层   /   %d"),Floor.Seed),X,Y-318*S,24,Chalk,true);
		FBox Bounds(ForceInit);
		for (const FRoom& R : Floor.Rooms) Bounds+=R.Center();
		auto MapPosition=[&](FVector P)
		{
			const FVector Delta=(P-Bounds.GetCenter())/Pitch;
			return FVector2D(X+Delta.Y*165*S,Y-Delta.X*122*S);
		};
		for (auto E : Floor.Links)
		{
			auto A=MapPosition(Floor.Rooms[E.X].Center()), B=MapPosition(Floor.Rooms[E.Y].Center());
			DrawLine(A.X,A.Y,B.X,B.Y,Ash,2*S);
		}
		for (int32 J=0;J<Floor.Rooms.Num();++J)
		{
			const auto& R=Floor.Rooms[J];
			auto P=MapPosition(R.Center());
			const FLinearColor Color=I==J ? Mint : Run.Done(J) ? Ash : (R.Role==ERole::Seal || J==Floor.Exit ? Gold : Chalk);
			DrawRect(Color,P.X-62*S,P.Y-25*S,124*S,50*S);
			DrawRect(FLinearColor(.023f,.032f,.035f),P.X-61*S,P.Y-24*S,122*S,48*S);
			Text(R.Name(),P.X,P.Y-21*S,17,Color,true);
			const TCHAR* Kind=J==G->Active ? TEXT("进行中") : Run.Done(J) ? TEXT("已完成") :
				R.Role==ERole::Seal ? TEXT("印记") : J==Floor.Exit ? (Run.Seals ? TEXT("开启") : TEXT("封闭")) :
				R.Role==ERole::Trial ? TEXT("遗物") : R.Role==ERole::Rest ? TEXT("恢复") :
				Run.Visited&(1u<<J) ? TEXT("已探索") : TEXT("未探索");
			Text(Kind,P.X,P.Y+3*S,14,Color,true);
		}
		const auto Pos=MapPosition(PlayerOwner->GetPawn()->GetActorLocation());
		const FVector Facing=PlayerOwner->GetControlRotation().Vector().GetSafeNormal2D();
		Diamond(Pos.X,Pos.Y,6*S,Mint);
		DrawLine(Pos.X,Pos.Y,Pos.X+Facing.Y*23*S,Pos.Y-Facing.X*23*S,Mint,3*S);
		Text(TEXT("浅绿标记为当前位置     /     金色标记为印记与终门"),X,Y+290*S,17,Ash,true);
	}
	else
	{
		DrawRect(FLinearColor(.007f,.011f,.013f,.91f),0,0,W,H);
		if (Run.bReward)
		{
			Text(TEXT("回响留存   /   选择一件遗物"),X,Y-142*S,34,Chalk,true);
			const TCHAR* Names[]={TEXT("棱镜"),TEXT("急拍"),TEXT("白枝")};
			const TCHAR* Effects[]={TEXT("每次消解强度 +1"),TEXT("消解频率 +32% 基础值"),TEXT("生命上限 +30，恢复 55")};
			for (int32 K=0;K<3;++K)
			{
				const float U=X+(K-1)*318*S;
				DrawRect(FLinearColor(.037f,.05f,.054f),U-147*S,Y-54*S,294*S,161*S);
				DrawRect(Gold,U-147*S,Y-54*S,294*S,2*S);
				Text(FString::Printf(TEXT("[ %d ]   %s"),K+1,Names[K]),U,Y-19*S,25,Chalk,true);
				Text(Effects[K],U,Y+34*S,18,Ash,true);
			}
		}
		else
		{
			Text(Run.bWon ? TEXT("终门已开") : TEXT("回响消散"),X,Y-86*S,53,Chalk,true);
			Text(FString::Printf(TEXT("种子  %d      印记  %d / 2      共鸣  %d"),Floor.Seed,Run.Seals,Run.Pressure),X,Y+5*S,21,Gold,true);
			Text(TEXT("R   重试本层          N   新的一层"),X,Y+86*S,21,Ash,true);
		}
	}
}
