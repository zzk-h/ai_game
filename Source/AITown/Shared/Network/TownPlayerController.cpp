#include "Shared/Network/TownPlayerController.h"
#include "Client/Environment/TownBreeze.h"
#include "Client/Environment/TownDaylight.h"
#include "Engine/NetConnection.h"
#include "Tests/Integration/TownWeatherTest.h"
#include "Tests/Integration/TownEntryTest.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/World/TownWalkMap.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Widgets/SWidget.h"

void ATownPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController() || !GetWorld()->GetGameViewport()) return;
	bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	if (!GetPawn()) ShowEntry();
	if (GetWorld()->GetMapName().Contains(TEXT("Breeze_Paved_Avenue")))
	{
		Breeze = MakeShared<FTownBreeze>();
		Breeze->Initialize(*GetWorld());
		Daylight = MakeShared<FTownDaylight>(*GetWorld());
	}
#if WITH_DEV_AUTOMATION_TESTS
	if (FParse::Param(FCommandLine::Get(),TEXT("TownTestWeather")) &&
		GetNetMode()==NM_Client && GetWorld()->URL.Host == TEXT("127.0.0.1"))
		WeatherTest = MakeShared<FTownWeatherTest>();
	FTownEntryTest::Start(*this);
#endif
}

void ATownPlayerController::RemovePanel()
{
	if (Panel && GetWorld() && GetWorld()->GetGameViewport())
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Panel.ToSharedRef());
	Panel.Reset();
	Nick.Reset();
	Pin.Reset();
}

void ATownPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (TownOverview.IsValid()) TownOverview->Destroy();
	RemovePanel();
	Super::EndPlay(Reason);
}

void ATownPlayerController::ClientEntryReply_Implementation(const FString& Message, bool bRegistered)
{
	bPending = false;
	Notice = Message;
	if (bRegistered) bRegistration = false;
}

void ATownPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ATownPlayerController, ResidentId, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, GmProduction, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, GmAgent, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, GmRoute, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, GmNpcIds, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, GmNpcNames, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, Profile, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, ShopPrices, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, MealRules, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, bGMAllowed, COND_OwnerOnly);
}

void ATownPlayerController::OnRep_Profile(const FTownProfile& Previous)
{
	if (Profile.Dead())
	{
		bConfirmRob=false;
		CloseBarter();
		RobReceipt.Reset();
		CloseTownMap();
		ClearRoute(); bBagOpen=false; bShopOpen=false; FarmIndex=INDEX_NONE;
	}
	else if (Previous.IsValid() && Profile.Meals.Missed>Previous.Meals.Missed)
	{
		FarmText=FString::Printf(TEXT("已连续漏 %d 餐  ·  进食可解除饥饿"),Profile.Meals.Missed);
		FarmNoticeUntil=FPlatformTime::Seconds()+3;
	}
	if (BagItem && !Profile.CountItem(BagItem)) BagItem=0;
	if (AwaitBalance==Profile.Coins)
	{
		PendingTrade=0;
		AwaitBalance=INDEX_NONE;
	}
	if (Previous.IsValid() && Previous.Stamina < Profile.Stamina && Profile.Stamina == FTownProfile::MaxStamina)
		RefillNoticeUntil = FPlatformTime::Seconds() + 2.4;
}

void ATownPlayerController::PublishProfile(const FTownProfile& Value)
{
	check(HasAuthority() && Value.IsValid());
	const FTownProfile Old = Profile;
	Profile = Value;
	if (IsLocalController()) OnRep_Profile(Old);
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
	UNetConnection* Connection = GetNetConnection();
	bGMAllowed = HasAuthority() && FParse::Param(FCommandLine::Get(), TEXT("TownGM")) &&
		(IsLocalController() || (Connection && Connection->LowLevelGetRemoteAddress(false) == TEXT("127.0.0.1")));
#endif
	ForceNetUpdate();
}

void ATownPlayerController::ToggleGM()
{
	if (!bInTown || !bGMAllowed || bShopOpen || TradePending() || RobLocked()) return;
	bGMOpen = !bGMOpen;
	if (bGMOpen) { CloseBag(); CloseTownMap(); }
}

void ATownPlayerController::SendGM(const FString& Command)
{
	if (bGMAllowed && bInTown && Command.Len() <= 80)
	{
		if (Command.StartsWith(TEXT("npc goto "))) ClearRoute();
		ServerGM(Command);
	}
	else GMReply = TEXT("指令不可用或过长");
}

void ATownPlayerController::ClientGMReply_Implementation(const FString& Message)
{
	GMReply = Message;
	UE_LOG(LogTemp, Verbose, TEXT("[TownGM] Reply %s"), *Message);
}

void ATownPlayerController::ToggleBag()
{
	if (!bInTown || bGMOpen || bShopOpen || Dead() || RobLocked()) return;
	CloseTownMap();
	bBagOpen=!bBagOpen;
	BagItem=0;
}

void ATownPlayerController::CloseBag() { bBagOpen=false; BagItem=0; }

bool ATownPlayerController::OwnsSite(int64 OwnerId) const
{
	return OwnerId && ResidentId == OwnerId;
}

bool ATownPlayerController::ShopPrompt() const
{
	const auto* Resident=Cast<ATownPlayerPawn>(GetPawn());
	return bInTown && !Dead() && !bShopOpen && !bMapOpen && !bGMOpen && !LakeView && Resident && Resident->GetWorkEnd()<=0 &&
		GetWorld()->GetSubsystem<UTownWalkMap>()->AtShop(Resident->GetActorLocation());
}

void ATownPlayerController::Interact()
{
	if (RobLocked()) return;
	if (bMapOpen) return;
	if (bShopOpen) return;
	if (!ShopPrompt()) { InteractFarm(); return; }
	ClearRoute();
	bBagOpen=false;
	bShopOpen=true;
	ChooseTab(true);
}

void ATownPlayerController::CloseShop()
{
	if (bTalkOpen) { CloseDialogue(); return; }
	CloseBarter();
	DismissRobbery();
	CloseTownMap();
	if (bBagOpen) CloseBag();
	bShopOpen=false;
}

void ATownPlayerController::ChooseTab(bool bBuy,bool bOrder)
{
	bBuying=bBuy;
	bBulk=bOrder && !bBuy;
	SelectGoods(0);
	if (!TradeLimit() && ShopPrices.Limit(Profile,bBuy,TownShop::Item(bBuy,1),bBulk)) SelectGoods(1);
}

void ATownPlayerController::SelectGoods(int32 Row)
{
	ShopRow=FMath::Clamp(Row,0,1);
	ShopCount=TradeMin();
}

void ATownPlayerController::AdjustQuantity(int32 Delta)
{
	ShopCount=FMath::Clamp(Quantity()+Delta,TradeMin(),FMath::Max(TradeMin(),TradeLimit()));
}

FString ATownPlayerController::TradeProblem() const
{
	if (TradePending()) return TEXT("交易中…");
	return ShopPrices.Check(Profile,bBuying,ShopItem(),Quantity(),ShopPrice(ShopItem()),bBulk);
}

void ATownPlayerController::ConfirmTrade()
{
	if (!bShopOpen || !TradeProblem().IsEmpty() || FPlatformTime::Seconds()<SubmitAfter) return;
	SubmitAfter=FPlatformTime::Seconds()+.35;
	PendingTrade=++TradeSequence;
	ServerTrade(PendingTrade,bBuying,ShopItem(),Quantity(),ShopPrice(ShopItem()),bBulk);
}

void ATownPlayerController::ClientTradeResult_Implementation(int64 Request,const FString& Message,int32 Balance)
{
	if (Request!=PendingTrade) return;
	// Reliable replies can arrive before the owner-only inventory snapshot.
	AwaitBalance=Balance;
	if (Balance==INDEX_NONE || Profile.Coins==Balance) { PendingTrade=0; AwaitBalance=INDEX_NONE; }
	if (Balance!=INDEX_NONE) ShopCount=TradeMin();
	FarmText=Message;
	FarmNoticeUntil=FPlatformTime::Seconds()+2.4;
	UE_LOG(LogTemp,Display,TEXT("[Shop] reply=%lld %s"),Request,*Message);
}

void ATownPlayerController::InteractFarm()
{
	auto* GS = GetWorld()->GetGameState<ATownGameState>();
	if (!bInTown || bGMOpen || bMapOpen || bBagOpen || LakeView || !GS || !GS->GetPlots().IsValidIndex(FarmIndex)) return;
	const auto& Plot = GS->GetPlots()[FarmIndex];
	const bool bHarvest = Plot.Stage==ETownSiteStage::Ready && OwnsSite(Plot.OwnerId);
	if (!bHarvest && Plot.Stage!=ETownSiteStage::Empty) return;
	ClearRoute();
	ServerFarm(FarmIndex,bHarvest);
}

void ATownPlayerController::ClientFarmMessage_Implementation(const FString& Message)
{
	FarmText=Message;
	FarmNoticeUntil = FPlatformTime::Seconds()+2;
	UE_LOG(LogTemp,Display,TEXT("[Farm] %s"), *Message);
}

void ATownPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!IsLocalController() || !GetWorld()->GetGameViewport()) return;
	if (Breeze) Breeze->Tick(*this, DeltaTime);
	if (bTalkOpen && (Dead() || IsDueling() || RobModal() || !TalkTarget.IsValid())) CloseDialogue();
	if (Daylight) Daylight->Tick(*GetWorld(), DeltaTime);
#if WITH_DEV_AUTOMATION_TESTS
	if (WeatherTest) WeatherTest->Tick(*this);
#endif
	if (!GetPawn())
	{
		CloseShop();
		if (LobbyCamera.IsValid() && GetViewTarget() != LobbyCamera.Get()) SetViewTarget(LobbyCamera.Get());
		return;
	}
	if (!bInTown)
	{
		if (!Profile.IsValid()) return;
		SetStreetView(StreetArm);
		ShowGame();
	}
	if (Dead()) { ClearRoute(); FarmIndex=INDEX_NONE; return; }
	if (bMapOpen) FitTownOverview();
	UpdateMealNotice();
	RefreshTarget();
	if (bConfirmRob && !Nearby.IsValid()) bConfirmRob=false;
	if (bBarter && !NearMerchant() && !WaitingBid) CloseBarter();
	if (RobLocked()) { ClearRoute(); FarmIndex=INDEX_NONE; return; }
	const auto* GS = GetWorld()->GetGameState<ATownGameState>();
	if (bShopOpen && !GetWorld()->GetSubsystem<UTownWalkMap>()->AtShop(GetPawn()->GetActorLocation())) CloseShop();
	FarmIndex = GS && PlayerState && !bGMOpen && !bBagOpen && !bShopOpen && !bMapOpen && !LakeView ?
		GS->NearestBed(GetPawn()->GetActorLocation(),ResidentId) : INDEX_NONE;
	if (auto* Resident = Cast<ATownPlayerPawn>(GetPawn()); Resident && Resident->GetWorkEnd()>0)
	{
		ClearRoute();
		FarmIndex = INDEX_NONE;
		return;
	}
	if (auto* A=Cast<ATownPlayerPawn>(GetPawn()); A && !A->Path.Route.IsEmpty())
		if (A->Path.Advance(*A, DeltaTime)==ETownPathStep::Stalled)
			UE_LOG(LogTemp, Display, TEXT("[Town] Route stopped by collision"));
}

const TArray<FVector>& ATownPlayerController::GetRoute() const
{
	static const TArray<FVector> Empty;
	const auto* A = Cast<ATownPlayerPawn>(GetPawn());
	return A ? A->Path.Route : Empty;
}

void ATownPlayerController::ClearRoute()
{
	if (auto* A=Cast<ATownPlayerPawn>(GetPawn())) A->Path.Reset();
}

FString ATownPlayerController::RouteSummary() const
{
	if (!GmRoute.Subject) return {};
	FVector Prev=GmRoute.Subject->GetActorLocation();
	double Dist=0;
	for (const auto& P : GmRoute.Points) { Dist+=FVector::Dist2D(P,Prev); Prev=P; }
	if (GmRoute.Points.IsEmpty()) return GmRoute.Status;
	return FString::Printf(TEXT("%s    剩余 %.1f 米  ·  %d 路点"),*GmRoute.Status,Dist/100.,GmRoute.Points.Num());
}

void ATownHUD::DrawHUD()
{
	Super::DrawHUD();
	auto* PC = Cast<ATownPlayerController>(PlayerOwner);
	if (!PC || PC->IsMapOpen() || !PC->GetPawn()) return;
	const auto& View=PC->GmRoute;
	if (PC->CanUseGM() && IsValid(View.Subject.Get()))
	{
		const FLinearColor Mint(.09f,1.f,.78f), Ink(.01f,.09f,.09f), Amber(1.f,.64f,.12f);
		FVector Prev=View.Subject->GetActorLocation();
		Prev.Z=3;
		auto Segment=[&](FVector A,FVector B,FLinearColor Color) {
			const auto P=Project(A), Q=Project(B);
			if (P.Z<=0 || Q.Z<=0) return;
			DrawLine(P.X,P.Y,Q.X,Q.Y,Ink,5);
			DrawLine(P.X,P.Y,Q.X,Q.Y,Color,2.6f);
		};
		auto Ring=[&](FVector Center,double Radius,FLinearColor Color) {
			FVector Edges[25];
			for (int I=0; I<=24; ++I)
			{
				const double Angle=I*UE_DOUBLE_PI/12;
				Edges[I]=Project(Center+Radius*FVector(FMath::Cos(Angle),FMath::Sin(Angle),0));
				if (Edges[I].Z<=0) return;
			}
			for (int Pass=0; Pass<2; ++Pass)
				for (int I=1; I<=24; ++I)
					DrawLine(Edges[I-1].X,Edges[I-1].Y,Edges[I].X,Edges[I].Y,Pass ? Color : Ink,Pass ? 2.6f : 5.f);
		};
		Ring(Prev,19.,Mint);
		for (FVector End : View.Points)
		{
			End.Z=3;
			const auto D=End-Prev;
			const double Length=D.Size();
			for (double At=0; At<Length; At+=21.)
				Segment(Prev+D*(At/Length),Prev+D*(FMath::Min(Length,At+13.)/Length),Mint);
			Prev=End;
		}
		if (!View.Points.IsEmpty()) Ring(Prev,15.,Amber);
	}
	if (PC->GetRoute().IsEmpty()) return;
	FVector Start = PC->GetPawn()->GetActorLocation();
	Start.Z = 1;
	const FLinearColor Light(1,0.94f,0.65f);
	for (FVector End : PC->GetRoute())
	{
		End.Z = 1;
		const double Length = (End-Start).Size();
		for (double D = 19; D < Length - 14; D += 14)
		{
			const FVector Dot = Project(Start + (End - Start) * (D / Length));
			DrawRect(Light, Dot.X-1.5, Dot.Y-1.5, 3, 3);
		}
		Start = End;
	}
	const float Pulse = FMath::Sin(GetWorld()->GetTimeSeconds()*6);
	for (float Radius : {13.f, 19.f + 2.f*Pulse})
	{
		FVector Prev = Project(Start + FVector(Radius,0,0));
		for (int I = 1; I <= 32; ++I)
		{
			const double A = I * UE_DOUBLE_PI / 16;
			const FVector P = Project(Start + FVector(Radius*FMath::Cos(A),Radius*FMath::Sin(A),0));
			DrawLine(Prev.X,Prev.Y,P.X,P.Y,Light,2);
			Prev = P;
		}
	}
	const FVector Tip = Project(Start + FVector(0,0,14+3*Pulse));
	for (int I = 0; I < 12; ++I)
		DrawLine(Tip.X-I*0.6,Tip.Y-I,Tip.X+I*0.6,Tip.Y-I,FLinearColor(1,0.59f,0.06f),2);
}
