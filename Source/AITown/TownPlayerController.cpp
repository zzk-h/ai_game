#include "TownPlayerController.h"
#include "TownBreeze.h"
#include "TownDaylight.h"
#include "Engine/NetConnection.h"
#include "Tests/TownWeatherTest.h"
#include "Tests/TownEntryTest.h"
#include "TownServer.h"
#include "TownGameState.h"
#include "TownPlayerPawn.h"
#include "TownWalkMap.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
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
	Form->AddSlot().AutoHeight().HAlign(HAlign_Center)[Label(TEXT("本地测试 · 角色资料自动保存"),10,Ink)];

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
	if (auto* GM = FTownServerRuntime::From(GetWorld())) GM->Sessions.EnterTown(this, Name, Code, bRegister);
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
		Route.Reset(); bBagOpen=false; bShopOpen=false; FarmIndex=INDEX_NONE;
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
	if (bGMAllowed && bInTown && Command.Len() <= 32) ServerGM(Command);
	else GMReply = TEXT("指令不可用或过长");
}

void ATownPlayerController::ServerGM_Implementation(const FString& Command)
{
	if (!bGMAllowed || Command.Len() > 32) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextGMRequest) { ClientGMReply(TEXT("操作太快，请稍后重试")); return; }
	NextGMRequest = Now + 0.15;
	if (auto* Mode = FTownServerRuntime::From(GetWorld()))
		Mode->Debug.RunGM(this, Command);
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

void ATownPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ATownPlayerController::GroundClick);
	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ATownPlayerController::ToggleBag);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ATownPlayerController::ToggleTownMap);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ATownPlayerController::Interact);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ATownPlayerController::CloseShop);
	InputComponent->BindKey(EKeys::F2, IE_Pressed, this, &ATownPlayerController::ToggleGM);
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ATownPlayerController::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ATownPlayerController::ZoomOut);
#if WITH_DEV_AUTOMATION_TESTS
	InputComponent->BindKey(EKeys::F6, IE_Pressed, this, &ATownPlayerController::CycleLakeView);
#endif
}

void ATownPlayerController::CycleLakeView()
{
	if (!Breeze || !bInTown || !GetPawn() || bBagOpen || bMapOpen || bShopOpen) return;
	LakeView=(LakeView+1)%4;
	if (!LakeView) { SetViewTarget(GetPawn()); return; }
	if (!LakeCamera.IsValid()) LakeCamera=GetWorld()->SpawnActor<ACameraActor>();
	if (!LakeCamera.IsValid()) return;
	const FVector Target[] = {FVector(-220,820,-20)*2.65,FVector(-310,1920,-10),FVector(-490,-2180,12)};
	const FVector Eye[] = {FVector(1150,2300,1650)*2.65,FVector(345,2730,886),FVector(205,-1070,995)};
	const int32 Index=LakeView-1;
	LakeCamera->SetActorLocationAndRotation(Eye[Index],(Target[Index]-Eye[Index]).Rotation());
	LakeCamera->GetCameraComponent()->SetFieldOfView(Index==0?38:36);
	SetViewTarget(LakeCamera.Get());
}

void ATownPlayerController::ZoomIn() { SetStreetView(StreetArm - 150.f); }
void ATownPlayerController::ZoomOut() { SetStreetView(StreetArm + 150.f); }

void ATownPlayerController::SetStreetView(float ArmLength)
{
	if (!GetPawn() || bBagOpen || bMapOpen || bGMOpen || bShopOpen || GetWorld()->GetSubsystem<UTownWalkMap>()->LayoutScale() <= 1.0) return;
	if (auto* Boom = GetPawn()->FindComponentByClass<USpringArmComponent>())
	{
		StreetArm = FMath::Clamp(ArmLength,1120.f,2320.f);
		Boom->TargetArmLength = StreetArm;
		Boom->TargetOffset.Z = 1.f + (StreetArm - 1120.f) * .125f;
	}
}

bool ATownPlayerController::OwnsSite(const FString& OwnerName) const
{
	const auto* PS = GetPlayerState<APlayerState>();
	return PS && PS->GetPlayerName()==OwnerName;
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
	Route.Reset();
	bBagOpen=false;
	bShopOpen=true;
	ChooseTab(true);
}

void ATownPlayerController::CloseShop()
{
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

void ATownPlayerController::ServerTrade_Implementation(int64 Request, bool bBuy, uint8 Item, int32 Count, int32 Quote,bool bOrder)
{
	// Reliable ordered RPCs. Consume each sequence number only once in this session.
	if (Request<=LastTradeRequest) return;
	LastTradeRequest=Request;
	const double Now=GetWorld()->GetTimeSeconds();
	auto* Mode=FTownServerRuntime::From(GetWorld());
	if (!Mode || Now<NextTradeTime)
	{
		ClientTradeResult(Request,TEXT("请稍后重试"),INDEX_NONE);
		return;
	}
	NextTradeTime=Now+.2;
	if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Trade.Trade(*Actor,Request,bBuy,Item,Count,Quote,bOrder);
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
	const bool bHarvest = Plot.Stage==ETownSiteStage::Ready && OwnsSite(Plot.OwnerName);
	if (!bHarvest && Plot.Stage!=ETownSiteStage::Empty) return;
	Route.Reset();
	ServerFarm(FarmIndex,bHarvest);
}

void ATownPlayerController::ServerFarm_Implementation(int32 Index, bool bHarvest)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextFarmRequest) return;
	NextFarmRequest = Now + .25;
	if (auto* Mode=FTownServerRuntime::From(GetWorld())) if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Production.UsePlot(*Actor,Index,bHarvest);
}

void ATownPlayerController::ClientFarmMessage_Implementation(const FString& Message)
{
	FarmText=Message;
	FarmNoticeUntil = FPlatformTime::Seconds()+2;
	UE_LOG(LogTemp,Display,TEXT("[Farm] %s"), *Message);
}

void ATownPlayerController::GroundClick()
{
	if (bGMOpen || bShopOpen || bMapOpen || Dead() || RobLocked()) return;
	float X, Y;
	if (GetMousePosition(X,Y)) RouteFromScreen(X,Y);
}

void ATownPlayerController::RouteFromScreen(float X, float Y)
{
	if (!bInTown || !GetPawn()) return;
	FVector Origin, Direction;
	if (!DeprojectScreenPositionToWorld(X,Y,Origin,Direction) || Direction.Z >= -0.01) return;
	if (LakeView && Breeze)
	{
		Breeze->TouchWater(Origin - Direction * ((Origin.Z+20.) / Direction.Z));
		return;
	}
	const FVector Goal = Origin - Direction * (Origin.Z / Direction.Z);
	TArray<FVector> Points;
	auto* Map = GetWorld()->GetSubsystem<UTownWalkMap>();
	if (!Map || !Map->FindRoute(GetPawn()->GetActorLocation(), Goal, Points))
	{
		if (Breeze) Breeze->TouchWater(Origin - Direction * ((Origin.Z+20.) / Direction.Z));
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
	if (Breeze) Breeze->Tick(*this, DeltaTime);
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
	if (Dead()) { Route.Reset(); FarmIndex=INDEX_NONE; return; }
	if (bMapOpen) FitTownOverview();
	UpdateMealNotice();
	if (bConfirmRob && !NearMerchant()) bConfirmRob=false;
	if (bBarter && !NearMerchant() && !WaitingBid) CloseBarter();
	if (RobLocked()) { Route.Reset(); FarmIndex=INDEX_NONE; return; }
	const auto* GS = GetWorld()->GetGameState<ATownGameState>();
	if (bShopOpen && !GetWorld()->GetSubsystem<UTownWalkMap>()->AtShop(GetPawn()->GetActorLocation())) CloseShop();
	FarmIndex = GS && PlayerState && !bGMOpen && !bBagOpen && !bShopOpen && !bMapOpen && !LakeView ?
		GS->NearestBed(GetPawn()->GetActorLocation(),PlayerState->GetPlayerName()) : INDEX_NONE;
	if (auto* Resident = Cast<ATownPlayerPawn>(GetPawn()); Resident && Resident->GetWorkEnd()>0)
	{
		Route.Reset();
		FarmIndex = INDEX_NONE;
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

void ATownHUD::DrawHUD()
{
	Super::DrawHUD();
	auto* PC = Cast<ATownPlayerController>(PlayerOwner);
	if (!PC || PC->IsMapOpen() || !PC->GetPawn() || PC->GetRoute().IsEmpty()) return;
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
