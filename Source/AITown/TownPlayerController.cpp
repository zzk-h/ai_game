#include "TownPlayerController.h"
#include "Tests/TownEntryTest.h"
#include "Tests/TownProductionTest.h"
#include "Tests/TownShopTest.h"
#include "Tests/TownMeadowTest.h"
#include "TownMeadowLayer.h"
#include "TownTileRework.h"
#include "TownTileInspectDirector.h"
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
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TimerManager.h"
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
	bTileInspect = FParse::Param(FCommandLine::Get(), TEXT("TownTileInspect"));
	bTileSurvey = FParse::Param(FCommandLine::Get(), TEXT("TownTileSurvey"));
	bShowMouseCursor = true;
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	// The clean review modes must never put the lobby/entry form over the map. Normal play keeps the original flow.
	if (!GetPawn() && !bTileInspect && !bTileSurvey) ShowEntry();
	if (GetNetMode() != NM_DedicatedServer)
	{
		EconomyVisuals = GetWorld()->SpawnActor<ATownEconomyVisuals>();
		MeadowLayer = GetWorld()->SpawnActor<ATownMeadowLayer>(); // P12 client-local decoration; -TownMeadowOff leaves it empty
		TileReworkLayer = GetWorld()->SpawnActor<ATownTileReworkLayer>(); // client-local tile appearance slice; default on, -TownTileReworkOff = originals
		if (bTileInspect || bTileSurvey)
		{
			InspectDirector = GetWorld()->SpawnActor<ATownTileInspectDirector>();
		}
		if (bTileInspect)
		{
			// Local-only acceptance mode: use the normal ServerEntry RPC path with a normal test account. No server/gameplay
			// rules change. First attempt registers, later attempts log in (and retry if the name already exists).
			GetWorldTimerManager().SetTimer(InspectLoginTimer, FTimerDelegate::CreateUObject(this, &ATownPlayerController::TryInspectAutoLogin), 0.55f, true, 0.55f);
			UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=MODE_START mode=INSPECT clientOnly=1 autoLogin=1 hudSuppressed=1 director=%s"), *GetNameSafe(InspectDirector.Get()));
		}
		else if (bTileSurvey)
		{
			UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=MODE_START mode=SURVEY clientOnly=1 autoLogin=0 director=%s"), *GetNameSafe(InspectDirector.Get()));
		}
	}
#if WITH_DEV_AUTOMATION_TESTS
	FTownEntryTest::Start(*this);
	FTownProductionTest::Start(*this);
	FTownShopTest::Start(*this);
	FTownMeadowTest::Start(*this);
#endif
}

void ATownPlayerController::TryInspectAutoLogin()
{
	if (!bTileInspect || !IsLocalController())
	{
		GetWorldTimerManager().ClearTimer(InspectLoginTimer);
		return;
	}
	if (bInTown && GetPawn())
	{
		GetWorldTimerManager().ClearTimer(InspectLoginTimer);
		bool bHasHudPanel = Panel.IsValid();
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=INSPECT_READY autoLogin=done interactive=1 staysOpen=1 hudPanel=%d hudClass=%s director=%s pawn=%s location=%s camera=%s"),
			bHasHudPanel ? 1 : 0, *GetNameSafe(GetHUD()), *GetNameSafe(InspectDirector.Get()), *GetNameSafe(GetPawn()),
			GetPawn() ? *GetPawn()->GetActorLocation().ToString() : TEXT("none"),
			PlayerCameraManager ? *PlayerCameraManager->GetCameraLocation().ToString() : TEXT("none"));
		return;
	}
	if (bPending) return;
	++InspectLoginAttempt;
	const bool bRegister = (InspectLoginAttempt == 1);
	UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=AUTOLOGIN attempt=%d action=%s account=TileWatch pc=%s mono=%.3f"),
		InspectLoginAttempt, bRegister ? TEXT("REGISTER") : TEXT("LOGIN"), *GetName(), FPlatformTime::Seconds());
	ServerEntry(TEXT("TileWatch"), TEXT("2468"), bRegister);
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
	InputComponent->BindKey(EKeys::X, IE_Pressed, this, &ATownPlayerController::CancelWork);
	InputComponent->BindKey(EKeys::F8, IE_Pressed, this, &ATownPlayerController::ToggleMeadowStudio);
}

void ATownPlayerController::ToggleMeadowStudio()
{
	if (MeadowLayer) MeadowLayer->ToggleStudioPanel();
}

void ATownPlayerController::GroundClick()
{
	// P12 Art Studio: while an art brush is selected, left mouse paints grass instead of walking.
	if (MeadowLayer && MeadowLayer->IsStudioBrushActive()) return;
	if (IsWorkActive())
	{
		BeginEconomyAction(ETownEconomyAction::CancelWork);
		EconomyNotice = TEXT("移动打断了工作，本次没有产出");
		bEconomyNoticeSuccess = false;
		EconomyNoticeUntil = FPlatformTime::Seconds() + 2.2;
		return;
	}
	float X, Y;
	if (GetMousePosition(X,Y) && !TryInteractShopAtScreen(X, Y)) RouteFromScreen(X,Y);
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
	if (bTileInspect && bInspectMoveTracking)
	{
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=MOVE_REPLACED serial=%d elapsedSec=%.3f pawn=%s"), InspectMoveSerial, FPlatformTime::Seconds() - InspectMoveStartMono, *GetPawn()->GetActorLocation().ToString());
	}
	Route = MoveTemp(Points);
	Stalled = 0;
	LastPoint = GetPawn()->GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("[Town] Click goal=%s waypoints=%d"), *Goal.ToString(), Route.Num());
	if (bTileInspect)
	{
		// Evidence only: record the input accepted by the real controller and sample actual CharacterMovement output.
		// Nothing is teleported or force-moved here; PlayerTick below still issues the one normal AddMovementInput per tick.
		bInspectMoveTracking = true;
		++InspectMoveSerial;
		InspectMoveWaypoints = Route.Num();
		InspectMoveStart = GetPawn()->GetActorLocation();
		InspectMoveLastPos = InspectMoveStart;
		InspectMoveCameraStart = PlayerCameraManager ? PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		InspectMoveStartMono = FPlatformTime::Seconds();
		InspectMoveLastLogMono = InspectMoveStartMono;
		InspectMoveIntegrated2D = 0.0;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=MOVE_INPUT_ACCEPTED serial=%d input=LeftMouseButton inputPath=ATownPlayerController.GroundClick->RouteFromScreen->PlayerTick.AddMovementInput screen=(%.1f,%.1f) goal=%s pawnBefore=%s cameraBefore=%s waypoints=%d mono=%.3f"),
			InspectMoveSerial, X, Y, *Goal.ToString(), *InspectMoveStart.ToString(), *InspectMoveCameraStart.ToString(), InspectMoveWaypoints, InspectMoveStartMono);
	}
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
	if (bTileInspect && bInspectMoveTracking)
	{
		// Observe only. Coordinates below are the real pawn/camera after CharacterMovement + SpringArm evaluated.
		const double NowMono = FPlatformTime::Seconds();
		const FVector Current = GetPawn()->GetActorLocation();
		const FVector CameraNow = PlayerCameraManager ? PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		InspectMoveIntegrated2D += FVector::Dist2D(Current, InspectMoveLastPos);
		InspectMoveLastPos = Current;
		const bool bStopped = IsWorkActive() || Route.IsEmpty();
		if (bStopped)
		{
			bInspectMoveTracking = false;
			UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=MOVE_FINISHED serial=%d input=LeftMouseButton inputPath=ControllerInput elapsedSec=%.3f pawnStart=%s pawnEnd=%s displacement2Dcm=%.2f displacement3Dcm=%.2f integratedPath2Dcm=%.2f cameraStart=%s cameraEnd=%s cameraDeltaCm=%.2f cameraMoved=%.2f waypoints=%d viewTarget=%s endReason=%s mono=%.3f"),
				InspectMoveSerial, NowMono - InspectMoveStartMono, *InspectMoveStart.ToString(), *Current.ToString(),
				FVector::Dist2D(Current, InspectMoveStart), FVector::Dist(Current, InspectMoveStart), InspectMoveIntegrated2D,
				*InspectMoveCameraStart.ToString(), *CameraNow.ToString(), FVector::Dist(CameraNow, InspectMoveCameraStart), FVector::Dist(CameraNow, InspectMoveCameraStart),
				InspectMoveWaypoints, *GetNameSafe(GetViewTarget()), IsWorkActive() ? TEXT("WORK_INTERRUPTED") : TEXT("ROUTE_EXHAUSTED_OR_COLLISION_STOP"), NowMono);
		}
		else if (NowMono - InspectMoveLastLogMono >= 0.25)
		{
			InspectMoveLastLogMono = NowMono;
			UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=MOVE_SAMPLE serial=%d elapsedSec=%.3f pawn=%s target=%s remainingWaypoints=%d integrated2Dcm=%.2f camera=%s cameraDeltaCm=%.2f pawnVisible=%d"),
				InspectMoveSerial, NowMono - InspectMoveStartMono, *Current.ToString(), *Route[0].ToString(), Route.Num(), InspectMoveIntegrated2D,
				*CameraNow.ToString(), FVector::Dist(CameraNow, InspectMoveCameraStart), GetPawn()->IsHidden() ? 0 : 1);
		}
	}
	if (IsWorkActive())
	{
		Route.Reset();
		return;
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
	bEconomyActionPending = false;
	if (IsWorkActive()) Route.Reset();
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=VIEW_SYNC coins=%d rice=%d fish=%d work=%s target=%d startTick=%d endTick=%d revision=%d"),
		EconomyView.Coins, EconomyView.Items.IsValidIndex(0) ? EconomyView.Items[0] : -1, EconomyView.Items.IsValidIndex(1) ? EconomyView.Items[1] : -1,
		*UEnum::GetValueAsString(EconomyView.WorkState), EconomyView.WorkTarget, EconomyView.WorkStartTick, EconomyView.WorkEndTick, EconomyView.Revision);
}

void ATownPlayerController::ClientEconomyFeedback_Implementation(const FString& Message, bool bSuccess, const FString& Code)
{
	bEconomyActionPending = false;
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
	const double Now = FPlatformTime::Seconds();
	if (bEconomyActionPending && Now < EconomyActionPendingUntil)
	{
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=INPUT_GUARD action=%s reason=PendingPreviousAction"), *UEnum::GetValueAsString(Action));
		return;
	}
	bEconomyActionPending = true;
	EconomyActionPendingUntil = Now + TownEconomyRules::ActionPendingTimeoutSeconds;
	ServerEconomyAction(Action, TargetIndex, FGuid::NewGuid());
}

bool ATownPlayerController::IsEconomyActionPending() const
{
	return bEconomyActionPending && FPlatformTime::Seconds() < EconomyActionPendingUntil;
}

void ATownPlayerController::CancelWork()
{
	if (IsWorkActive()) BeginEconomyAction(ETownEconomyAction::CancelWork);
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

void ATownPlayerController::OpenShop()
{
	if (!bInTown || !IsNearShop()) return;
	if (!bShopOpen)
	{
		bShopOpen = true;
		bBagOpen = false;
		ShopPage = 0; // Building/E/F always opens on the ordinary-food purchase page.
		++ShopOpenSerial;
		UE_LOG(LogTemp, Display, TEXT("[Town][Shop][Client] event=OPEN_FROM_BUILDING_OR_INPUT serial=%d page=BuyOrdinary coins=%d"), ShopOpenSerial, EconomyView.Coins);
	}
}

void ATownPlayerController::ToggleShop()
{
	if (!bInTown || !IsNearShop()) return;
	if (bShopOpen) { bShopOpen = false; return; }
	OpenShop();
}

bool ATownPlayerController::TryInteractShopAtScreen(float ScreenX, float ScreenY)
{
	if (!bInTown || !GetWorld()) return false;
	FVector Origin, Direction;
	if (!DeprojectScreenPositionToWorld(ScreenX, ScreenY, Origin, Direction)) return false;
	FBox BuildingBox(EForceInit::ForceInit);
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* MeshComp = It->GetStaticMeshComponent();
		const UStaticMesh* Mesh = MeshComp ? MeshComp->GetStaticMesh() : nullptr;
		if (Mesh && Mesh->GetName().Equals(TEXT("building_tavern_red"), ESearchCase::IgnoreCase))
		{
			BuildingBox += It->GetComponentsBoundingBox(true);
		}
	}
	if (!BuildingBox.IsValid) return false;
	BuildingBox = BuildingBox.ExpandBy(FVector(8.0, 8.0, 8.0));
	double TMin = 0.0, TMax = 1000000.0;
	bool bHit = true;
	for (int32 Axis = 0; Axis < 3 && bHit; ++Axis)
	{
		if (FMath::Abs(Direction[Axis]) < KINDA_SMALL_NUMBER)
		{
			bHit = Origin[Axis] >= BuildingBox.Min[Axis] && Origin[Axis] <= BuildingBox.Max[Axis];
			continue;
		}
		double T1 = (BuildingBox.Min[Axis] - Origin[Axis]) / Direction[Axis];
		double T2 = (BuildingBox.Max[Axis] - Origin[Axis]) / Direction[Axis];
		if (T1 > T2) Swap(T1, T2);
		TMin = FMath::Max(TMin, T1);
		TMax = FMath::Min(TMax, T2);
		bHit = TMin <= TMax;
	}
	if (!bHit || TMax < 0.0) return false;
	if (!IsNearShop())
	{
		EconomyNotice = TEXT("先走近中间商店建筑，再点击交互购买");
		bEconomyNoticeSuccess = false;
		EconomyNoticeUntil = FPlatformTime::Seconds() + 2.6;
		UE_LOG(LogTemp, Display, TEXT("[Town][Shop][Client] event=BUILDING_CLICK_REJECTED reason=TooFar"));
		return true; // Consume the click on the building: do not walk or open remotely.
	}
	OpenShop();
	return true;
}

void ATownPlayerController::PrimaryEconomyInteract()
{
	if (!bInTown || !GetPawn()) return;
	const ATownGameState* GS = GetWorld()->GetGameState<ATownGameState>();
	if (!GS) return;
	const double Now = FPlatformTime::Seconds();
	const int32 ServerTick = static_cast<int32>(GS->GetEstimatedServerTick());
	auto Say = [this, Now](const FString& Message, bool bOk = true, double Seconds = 2.2)
	{
		EconomyNotice = Message; bEconomyNoticeSuccess = bOk; EconomyNoticeUntil = Now + Seconds;
	};
	if (EconomyView.WorkState != ETownPlayerWorkState::Idle)
	{
		Say(EconomyView.WorkState == ETownPlayerWorkState::Planting ? TEXT("正在种植水稻，按 X 或点地可取消") : TEXT("正在捕鱼，按 X 或点地可取消"));
		return;
	}
	const int32 PlotIndex = GetNearestPlot();
	if (PlotIndex != INDEX_NONE && GS->GetEconomyWorldView().Plots.IsValidIndex(PlotIndex))
	{
		const FTownPlotSnapshot& Plot = GS->GetEconomyWorldView().Plots[PlotIndex];
		const bool bMine = Plot.OwnerAccount == EconomyView.AccountKey;
		if (Plot.Crop == ETownProductType::None)
		{
			if (Plot.OwnerAccount.IsEmpty()) BeginEconomyAction(ETownEconomyAction::BeginPlantRice, PlotIndex);
			else Say(FString::Printf(TEXT("%s正在这块田种植，请等候完成"), *Plot.OwnerDisplayName), false);
		}
		else if (!bMine) Say(FString::Printf(TEXT("这是%s种的水稻，只有种植者本人能收获"), *Plot.OwnerDisplayName), false);
		else if (ServerTick < Plot.ReadyTick) Say(FString::Printf(TEXT("你种的水稻尚未成熟，大约还需%d秒"), FMath::CeilToInt((Plot.ReadyTick - ServerTick) / 20.0f)));
		else BeginEconomyAction(ETownEconomyAction::HarvestRice, PlotIndex);
		return;
	}
	const int32 SpotIndex = GetNearestFishingSpot();
	if (SpotIndex != INDEX_NONE && GS->GetEconomyWorldView().FishingSpots.IsValidIndex(SpotIndex))
	{
		const FTownFishingSpotSnapshot& Spot = GS->GetEconomyWorldView().FishingSpots[SpotIndex];
		if (Spot.OwnerAccount.IsEmpty())
		{
			BeginEconomyAction(ETownEconomyAction::BeginFishing, SpotIndex);
		}
		else if (Spot.OwnerAccount != EconomyView.AccountKey) Say(FString::Printf(TEXT("这是%s的%s，只有本人能收取"), *Spot.OwnerDisplayName, Spot.CompletedTick > 0 ? TEXT("鱼获") : TEXT("钓位")), false);
		else if (Spot.CompletedTick <= 0) Say(TEXT("你正在这里捕鱼"));
		else if (ServerTick < Spot.ReadyTick) Say(FString::Printf(TEXT("你的普通鱼尚未到可收取时间，大约还需%d秒"), FMath::CeilToInt((Spot.ReadyTick - ServerTick) / 20.0f)));
		else BeginEconomyAction(ETownEconomyAction::CollectFish, SpotIndex);
		return;
	}
	if (IsNearShop())
	{
		ToggleShop();
		return;
	}
	Say(TEXT("靠近水稻田、湖岸或中心商店再互动"), false);
}

void ATownHUD::DrawHUD()
{
	Super::DrawHUD();
	auto* PC = Cast<ATownPlayerController>(PlayerOwner);
	// P13 inspect/survey: suppress the canvas route-dot overlay too, so clicking never reveals old HUD visuals.
	if (!PC || PC->IsTileInspectMode() || PC->IsTileSurveyMode()) return;
	if (!PC->GetPawn() || PC->GetRoute().IsEmpty()) return;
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
