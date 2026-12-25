#include "TownPlayerController.h"
#include "Tests/TownEntryTest.h"
#include "Tests/TownEconomyTest.h"
#include "TownGameModeBase.h"
#include "TownWalkMap.h"
#include "TownEconomy.h"
#include "TownEconomyRules.h"
#include "TownEconomyVisuals.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"

namespace TownUI
{
	const FLinearColor Pine(FColor::FromHex(TEXT("14493A")));
	const FLinearColor Paper(FColor::FromHex(TEXT("FFF1CE")));
	const FLinearColor Gold(FColor::FromHex(TEXT("DAA045")));
	const FLinearColor Ink(FColor::FromHex(TEXT("403624")));
	const FSlateRoundedBoxBrush Card(Paper, 27.f, Gold, 2.f);
	const FSlateRoundedBoxBrush Field(FLinearColor(FColor::FromHex(TEXT("F9E6C2"))), 10.f,
		FLinearColor(FColor::FromHex(TEXT("BD9860"))), 1.5f);
	const FButtonStyle Enter = FButtonStyle()
		.SetNormal(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("116445"))), 14.f, Gold, 2.f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("1B7957"))), 14.f, Gold, 2.f))
		.SetPressed(FSlateRoundedBoxBrush(Pine, 14.f, Gold, 2.f));

	FSlateFontInfo Font(int Size)
	{
		return FCoreStyle::GetDefaultFontStyle("Bold", Size);
	}

	TSharedRef<STextBlock> Label(const TCHAR* Text, int Size, FLinearColor Color)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(Font(Size)).ColorAndOpacity(Color);
	}

	TSharedRef<SWidget> FieldRow(TSharedPtr<SEditableText>& Input, bool bCode)
	{
		return SNew(SBox).HeightOverride(44)
		[
			SNew(SBorder).BorderImage(&Field).Padding(FMargin(13,0)).VAlign(VAlign_Center)
			[
				SAssignNew(Input, SEditableText).Font(Font(14)).ColorAndOpacity(Ink).IsPassword(bCode)
				.HintText(FText::FromString(bCode ? TEXT("4 位数字") : TEXT("输入昵称")))
			]
		];
	}
}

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
	if (GetNetMode() != NM_DedicatedServer)
	{
		EconomyVisuals = GetWorld()->SpawnActor<ATownEconomyVisuals>();
	}
#if WITH_DEV_AUTOMATION_TESTS
	FTownEntryTest::Start(*this);
	FTownEconomyTest::Start(*this);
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
	RemovePanel();
	Super::EndPlay(Reason);
}

void ATownPlayerController::ShowEntry()
{
	using namespace TownUI;
	const FRotator Rotation(-38,-126,0);
	ACameraActor* View = GetWorld()->SpawnActor<ACameraActor>(FVector(-240,155,0)-Rotation.Vector()*2550, Rotation);
	View->GetCameraComponent()->SetFieldOfView(56);
	LobbyCamera = View;
	SetViewTarget(View);
	Logo = LoadObject<UTexture2D>(nullptr, TEXT("/Game/AITown/UI/TownLogo.TownLogo"));
	LogoBrush = MakeShared<FSlateBrush>();
	LogoBrush->SetResourceObject(Logo);
	LogoBrush->DrawAs = ESlateBrushDrawType::Image;
	LogoBrush->ImageSize = FVector2f(350,197);

	TSharedRef<SVerticalBox> Form = SNew(SVerticalBox);
	Form->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,16)
	[
		SNew(STextBlock).Font(Font(24)).ColorAndOpacity(Pine).Text_Lambda([this] {
			return FText::FromString(bRegistration ? TEXT("居民注册") : TEXT("居民登录")); })
	];
	Form->AddSlot().AutoHeight().Padding(0,0,0,5)[Label(TEXT("居民昵称"),14,Pine)];
	Form->AddSlot().AutoHeight()[FieldRow(Nick,false)];
	Form->AddSlot().AutoHeight().Padding(0,12,0,5)[Label(TEXT("测试码"),14,Pine)];
	Form->AddSlot().AutoHeight()[FieldRow(Pin,true)];
	Form->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0,7)
	[
		SNew(SBox).HeightOverride(21)
		[
			SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("9A441C"))))
			.Text_Lambda([this] { return FText::FromString(Notice); })
		]
	];
	Form->AddSlot().AutoHeight()
	[
		SNew(SBox).HeightOverride(55)
		[
			SNew(SButton).ButtonStyle(&Enter).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([this] { Submit(); return FReply::Handled(); })
			[
				SNew(STextBlock).Font(Font(19)).ColorAndOpacity(Paper)
				.Text_Lambda([this] { return FText::FromString(bPending ? TEXT("请稍候…") :
					(bRegistration ? TEXT("注册居民") : TEXT("进入小镇  →"))); })
			]
		]
	];
	Form->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0,11,0,15)
	[
		SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.OnClicked_Lambda([this] {
			if (!bPending) { bRegistration = !bRegistration; Notice.Reset(); }
			return FReply::Handled(); })
		[
			SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine)
			.Text_Lambda([this] { return FText::FromString(bRegistration ?
				TEXT("已有账号？ 返回登录") : TEXT("首次到访？ 注册居民")); })
		]
	];
	Form->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(TEXT("本地测试 · 服务端重启后账号清空"),10,Ink)];

	Panel = SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
	[
		SNew(SBox).WidthOverride(1152).HeightOverride(648)
		[
			SNew(SOverlay)
			+SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(28,20)
			[
				SNew(SBox).WidthOverride(350).HeightOverride(204)
				[
					SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
					[SNew(SImage).Image(LogoBrush.Get())]
				]
			]
			+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0,0,54,0)
			[
				SNew(SBox).WidthOverride(346)
				[SNew(SBorder).BorderImage(&Card).Padding(32,27)[Form]]
			]
		]
	];
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(Panel.ToSharedRef(), 10);
}

void ATownPlayerController::Submit()
{
	if (bPending || !Nick || !Pin) return;
	const FString Name = Nick->GetText().ToString().TrimStartAndEnd();
	const FString Code = Pin->GetText().ToString();
	if (Name.Len() < 2 || Name.Len() > 12 || Code.Len() != 4)
	{
		Notice = TEXT("请输入 2–12 字昵称和 4 位数字测试码");
		return;
	}
	bPending = true;
	Notice.Reset();
	ServerEntry(Name, Code, bRegistration);
}

void ATownPlayerController::ServerEntry_Implementation(const FString& Name, const FString& Code, bool bRegister)
{
	if (GetWorld()->GetTimeSeconds() < NextRequest)
	{
		ClientEntryReply(TEXT("操作太快，请稍后再试"), false);
		return;
	}
	NextRequest = GetWorld()->GetTimeSeconds() + 0.35;
	if (auto* GM = GetWorld()->GetAuthGameMode<ATownGameModeBase>()) GM->EnterTown(this, Name, Code, bRegister);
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
	DOREPLIFETIME_CONDITION(ATownPlayerController, Vitals, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATownPlayerController, EconomyView, COND_OwnerOnly);
}

void ATownPlayerController::InitTestVitals()
{
	if (!HasAuthority()) return;
	// Layout samples only. No balance, hunger or economy rules yet.
	Vitals.Skill = 12;
	Vitals.Power = 8;
	Vitals.MaxAttribute = 20;
	Vitals.Hearts = 3;
	Vitals.Coins = 120;
}

void ATownPlayerController::ToggleBag()
{
	if (!bInTown) return;
	bBagOpen = !bBagOpen;
	if (bBagOpen) bShopOpen = false;
}

void ATownPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ATownPlayerController::GroundClick);
	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ATownPlayerController::ToggleBag);
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &ATownPlayerController::ToggleShop);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ATownPlayerController::PrimaryEconomyInteract);
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ATownPlayerController::SelectWheat);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ATownPlayerController::SelectCarrot);
}

void ATownPlayerController::GroundClick()
{
	float X, Y;
	if (GetMousePosition(X,Y)) RouteFromScreen(X,Y);
}

void ATownPlayerController::RouteFromScreen(float X, float Y)
{
	if (!bInTown || !GetPawn()) return;
	FVector Origin, Direction;
	if (!DeprojectScreenPositionToWorld(X,Y,Origin,Direction) || Direction.Z >= -0.01) return;
	const FVector Goal = Origin - Direction * (Origin.Z / Direction.Z);
	TArray<FVector> Points;
	auto* Map = GetWorld()->GetSubsystem<UTownWalkMap>();
	if (!Map || !Map->FindRoute(GetPawn()->GetActorLocation(), Goal, Points))
	{
		UE_LOG(LogTemp, Display, TEXT("[Town] Blocked goal=%s"), *Goal.ToString());
		return;
	}
	Route = MoveTemp(Points);
	Stalled = 0;
	LastPoint = GetPawn()->GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("[Town] Click goal=%s waypoints=%d"), *Goal.ToString(), Route.Num());
}

void ATownPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!IsLocalController() || !GetWorld()->GetGameViewport()) return;
	if (!GetPawn())
	{
		if (LobbyCamera.IsValid() && GetViewTarget() != LobbyCamera.Get()) SetViewTarget(LobbyCamera.Get());
		return;
	}
	if (!bInTown) ShowGame();
	if (bShopOpen && !IsNearShop())
	{
		bShopOpen = false;
	}
	if (Route.IsEmpty()) return;
	const FVector Location = GetPawn()->GetActorLocation();
	while (!Route.IsEmpty() && FVector::DistSquared2D(Location,Route[0]) < 36)
		Route.RemoveAt(0,1,EAllowShrinking::No);
	if (Route.IsEmpty()) return;
	if (FVector::DistSquared2D(Location,LastPoint) > 4) { LastPoint = Location; Stalled = 0; }
	else if ((Stalled += DeltaTime) > 0.8f)
	{
		UE_LOG(LogTemp, Display, TEXT("[Town] Route stopped by collision"));
		Route.Reset();
		return;
	}
	GetPawn()->AddMovementInput((Route[0]-Location).GetSafeNormal2D());
}

void ATownPlayerController::ServerApplyEconomyView(const FTownPlayerEconomyView& InView)
{
	if (!HasAuthority()) return;
	EconomyView = InView;
	Vitals.Coins = InView.Coins;
}

void ATownPlayerController::OnRep_EconomyView()
{
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=VIEW_SYNC coins=%d seeds=(%d,%d) goods=(%d,%d) fish=(%d,%d,%d) phase=%s revision=%d"),
		EconomyView.Coins,
		EconomyView.Items.IsValidIndex(0) ? EconomyView.Items[0] : -1,
		EconomyView.Items.IsValidIndex(1) ? EconomyView.Items[1] : -1,
		EconomyView.Items.IsValidIndex(2) ? EconomyView.Items[2] : -1,
		EconomyView.Items.IsValidIndex(3) ? EconomyView.Items[3] : -1,
		EconomyView.Items.IsValidIndex(4) ? EconomyView.Items[4] : -1,
		EconomyView.Items.IsValidIndex(5) ? EconomyView.Items[5] : -1,
		EconomyView.Items.IsValidIndex(6) ? EconomyView.Items[6] : -1,
		*UEnum::GetValueAsString(EconomyView.FishingPhase), EconomyView.Revision);
}

void ATownPlayerController::ClientEconomyFeedback_Implementation(const FString& Message, bool bSuccess, const FString& Code)
{
	EconomyNotice = Message;
	bEconomyNoticeSuccess = bSuccess;
	EconomyNoticeUntil = FPlatformTime::Seconds() + 3.2;
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=FEEDBACK ok=%d code=%s message=%s"), bSuccess ? 1 : 0, *Code, *Message);
}

void ATownPlayerController::ServerEconomyAction_Implementation(ETownEconomyAction Action, int32 TargetIndex, FGuid RequestId)
{
	if (ATownGameModeBase* GM = GetWorld()->GetAuthGameMode<ATownGameModeBase>())
	{
		if (UTownEconomy* Economy = GM->GetEconomy())
		{
			Economy->HandleAction(this, Action, TargetIndex, RequestId);
			return;
		}
	}
	ClientEconomyFeedback(TEXT("经济系统尚未就绪"), false, TEXT("EconomyUnavailable"));
}

void ATownPlayerController::BeginEconomyAction(ETownEconomyAction Action, int32 TargetIndex)
{
	if (!bInTown || !GetPawn()) return;
	ServerEconomyAction(Action, TargetIndex, FGuid::NewGuid());
}

void ATownPlayerController::SelectSeed(int32 SeedIndex)
{
	SelectedSeedIndex = FMath::Clamp(SeedIndex, 0, 1);
	EconomyNotice = SelectedSeedIndex == 0 ? TEXT("已选小麦种子：靠近空田按 E 播种") : TEXT("已选胡萝卜种子：靠近空田按 E 播种");
	bEconomyNoticeSuccess = true;
	EconomyNoticeUntil = FPlatformTime::Seconds() + 2.2;
}

FString ATownPlayerController::GetEconomyNotice() const
{
	return FPlatformTime::Seconds() <= EconomyNoticeUntil ? EconomyNotice : FString();
}

int32 ATownPlayerController::GetNearestPlot() const
{
	const APawn* TownPawn = GetPawn();
	if (!TownPawn) return INDEX_NONE;
	int32 Best = INDEX_NONE;
	float BestDistance = TownEconomyRules::PlotUseRadiusCm;
	const FVector Location = TownPawn->GetActorLocation();
	for (int32 i = 0; i < TownEconomyRules::NumPlots; ++i)
	{
		const float Distance = static_cast<float>(FVector::Dist2D(Location, TownEconomyRules::GPlotLocations[i]));
		if (Distance <= BestDistance)
		{
			BestDistance = Distance;
			Best = i;
		}
	}
	return Best;
}

int32 ATownPlayerController::GetNearestFishingSpot() const
{
	const APawn* TownPawn = GetPawn();
	if (!TownPawn) return INDEX_NONE;
	int32 Best = INDEX_NONE;
	float BestDistance = TownEconomyRules::FishingUseRadiusCm;
	const FVector Location = TownPawn->GetActorLocation();
	for (int32 i = 0; i < TownEconomyRules::NumFishingSpots; ++i)
	{
		const float Distance = static_cast<float>(FVector::Dist2D(Location, TownEconomyRules::GFishingStands[i]));
		if (Distance <= BestDistance)
		{
			BestDistance = Distance;
			Best = i;
		}
	}
	return Best;
}

bool ATownPlayerController::IsNearShop() const
{
	const APawn* TownPawn = GetPawn();
	return TownPawn && FVector::Dist2D(TownPawn->GetActorLocation(), TownEconomyRules::GShopPoint) <= TownEconomyRules::ShopUseRadiusCm;
}

void ATownPlayerController::ToggleShop()
{
	if (!bInTown || !IsNearShop()) return;
	bShopOpen = !bShopOpen;
	if (bShopOpen) bBagOpen = false;
}

void ATownPlayerController::PrimaryEconomyInteract()
{
	if (!bInTown || !GetPawn()) return;
	const ATownGameState* GS = GetWorld()->GetGameState<ATownGameState>();
	const int32 PlotIndex = GetNearestPlot();
	if (PlotIndex != INDEX_NONE && GS && GS->GetEconomyWorldView().Plots.IsValidIndex(PlotIndex))
	{
		const FTownPlotSnapshot& Plot = GS->GetEconomyWorldView().Plots[PlotIndex];
		if (Plot.Crop == ETownCropType::None)
		{
			BeginEconomyAction(SelectedSeedIndex == 0 ? ETownEconomyAction::PlantWheat : ETownEconomyAction::PlantCarrot, PlotIndex);
		}
		else if (GS->GetEstimatedServerTick() >= Plot.MatureTick)
		{
			BeginEconomyAction(ETownEconomyAction::Harvest, PlotIndex);
		}
		else
		{
			EconomyNotice = TEXT("作物还在生长，留意田里的变化");
			bEconomyNoticeSuccess = true;
			EconomyNoticeUntil = FPlatformTime::Seconds() + 2.0;
		}
		return;
	}
	const int32 SpotIndex = GetNearestFishingSpot();
	if (SpotIndex != INDEX_NONE)
	{
		switch (EconomyView.FishingPhase)
		{
		case ETownFishingPhase::Idle:
			BeginEconomyAction(ETownEconomyAction::CastLine, SpotIndex);
			break;
		case ETownFishingPhase::Biting:
			BeginEconomyAction(ETownEconomyAction::Reel);
			break;
		case ETownFishingPhase::Waiting:
			EconomyNotice = TEXT("浮漂安静着…等鱼咬钩");
			bEconomyNoticeSuccess = true;
			EconomyNoticeUntil = FPlatformTime::Seconds() + 1.5;
			break;
		default:
			EconomyNotice = TEXT("鱼竿还在休息，稍等片刻");
			bEconomyNoticeSuccess = true;
			EconomyNoticeUntil = FPlatformTime::Seconds() + 1.5;
			break;
		}
		return;
	}
	if (IsNearShop())
	{
		ToggleShop();
		return;
	}
	EconomyNotice = TEXT("靠近农田、湖岸或中心商店再互动");
	bEconomyNoticeSuccess = false;
	EconomyNoticeUntil = FPlatformTime::Seconds() + 2.0;
}

void ATownHUD::DrawHUD()
{
	Super::DrawHUD();
	auto* PC = Cast<ATownPlayerController>(PlayerOwner);
	if (!PC || !PC->GetPawn() || PC->GetRoute().IsEmpty()) return;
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
