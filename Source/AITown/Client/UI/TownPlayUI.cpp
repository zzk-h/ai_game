#include "Shared/Network/TownPlayerController.h"
#include "Algo/AllOf.h"
#include "Shared/Character/TownNpcPawn.h"
#include "EngineUtils.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/World/TownWalkMap.h"
#include "Camera/PlayerCameraManager.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateImageBrush.h"
#include "Misc/Paths.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Shared/Network/TownGameState.h"
#include "GameFramework/PlayerState.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UnrealClient.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SOverlay.h"

namespace TownPlay
{
	const FLinearColor Pine(FColor::FromHex(TEXT("103D30")));
	const FLinearColor Ivory(FColor::FromHex(TEXT("FFF0C9")));
	const FLinearColor Gold(FColor::FromHex(TEXT("E4A340")));
	const FLinearColor Toast(FColor::FromHex(TEXT("B57835")));
	const FSlateRoundedBoxBrush Plate(Ivory, 18.f, Gold, 2.f);
	const FSlateRoundedBoxBrush Hint(Pine, 24.f, Gold, 2.f);
	const FButtonStyle HintButton=FButtonStyle().SetNormal(Hint).SetHovered(Hint).SetPressed(Hint);
	const FSlateRoundedBoxBrush FarmKey(Pine, 5.f);
	const FSlateRoundedBoxBrush FarmClock(Pine, 16.f, Gold, 2.f);
	const FSlateRoundedBoxBrush Track(FLinearColor(FColor::FromHex(TEXT("EBD5AC"))), 8.f, Toast, 1.f);
	const FSlateRoundedBoxBrush SkillFill(FLinearColor(FColor::FromHex(TEXT("0AA992"))), 7.f);
	const FSlateRoundedBoxBrush PowerFill(FLinearColor(FColor::FromHex(TEXT("F17A21"))), 7.f);
	const FSlateRoundedBoxBrush Cell(FLinearColor(FColor::FromHex(TEXT("FFBD19"))), 5.f,
		FLinearColor(FColor::FromHex(TEXT("C77C15"))), 1.f);
	const FSlateRoundedBoxBrush EmptyCell(FLinearColor(FColor::FromHex(TEXT("EBD5AC"))), 5.f, Toast, 1.f);
	const FSlateRoundedBoxBrush Shine(FLinearColor(FColor::FromHex(TEXT("FFF29A"))), 2.f);
	const FSlateRoundedBoxBrush Rule(FLinearColor(FColor::FromHex(TEXT("EDCE8B"))), 0.f);
	const FButtonStyle Action = FButtonStyle().SetNormal(Plate)
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("FFF9E7"))), 18.f, Gold, 3.f))
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("F1D49D"))), 18.f, Toast, 2.f));
	FSlateFontInfo Font(int32 Size) { return FCoreStyle::GetDefaultFontStyle("Bold", Size); }
	TSharedRef<SWidget> Text(const TCHAR* S, int32 Size, FLinearColor Color = Pine)
	{
		return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size)).ColorAndOpacity(Color);
	}

	enum EIcon { Portrait, Heart, Sword, Arm, Home, Sun, Coin, Bag, Count };

	class STownPlayUI : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STownPlayUI) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, ATownPlayerController* Owner, UTexture2D* Texture, UTexture2D* GoodsTexture)
		{
			Player = Owner;
#if WITH_DEV_AUTOMATION_TESTS
			if(FParse::Param(FCommandLine::Get(),TEXT("TownBarterQA"))) GMPage=3;
			if(FParse::Param(FCommandLine::Get(),TEXT("TownRaidQA"))) { GMTarget=1; RaidTarget=2; ResidentTab=5; }
			if(FParse::Param(FCommandLine::Get(),TEXT("TownTradeQA"))) { GMTarget=1; Partner=2; ResidentTab=4; TradePage=1; TradeCount=3; }
			if(FParse::Param(FCommandLine::Get(),TEXT("TownFoodQA"))) { GMTarget=1; ResidentTab=3; }
			if(FParse::Param(FCommandLine::Get(),TEXT("TownResidentQA"))) GMTarget=1;
			if(FParse::Param(FCommandLine::Get(),TEXT("TownProductionQA"))) { GMTarget=1; ResidentTab=2; }
			if(FParse::Param(FCommandLine::Get(),TEXT("TownMovementQA"))) { GMTarget=1; ResidentTab=1; }
#endif
			for (int32 I=0; I<UE_ARRAY_COUNT(TownShop::Goods); ++I)
			{
				const FVector2D Start((I%2)*.5,(I/2)*.5);
				auto& Brush=Goods[TownShop::Goods[I]];
				Brush.SetResourceObject(GoodsTexture);
				Brush.DrawAs=ESlateBrushDrawType::Image;
				Brush.SetUVRegion(FBox2d(Start,Start+FVector2D(.5,.5)));
			}
			for (int I=0; I<Count; ++I)
			{
				const FVector2D Center((I%4 + 0.5)/4.0, (I/4 + 0.5)/2.0);
				const FVector2D Half(0.106,0.212);
				Art[I].SetResourceObject(Texture);
				Art[I].DrawAs = ESlateBrushDrawType::Image;
				Art[I].SetUVRegion(FBox2d(Center-Half,Center+Half));
			}
			ChildSlot
			[
				SNew(SDPIScaler).DPIScale_Lambda([this] {
					int32 W = 0, H = 0;
					if (Player.IsValid()) Player->GetViewportSize(W,H);
					// The viewport already wraps Slate in the project's DPI curve.
					const float Scale = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(W,H));
					return FMath::Clamp(FMath::Min(W/1152.f,H/648.f),0.5f,2.5f) / FMath::Max(Scale,0.1f);
				})
				[
					SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
					+SOverlay::Slot()
					[SNew(SOverlay).Visibility_Lambda([this] {
						return Player.IsValid() && !Player->IsMapOpen()?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;
					})
					+SOverlay::Slot()[FarmOverlay()]
					+SOverlay::Slot()[SAssignNew(FoodCanvas,SConstraintCanvas).Visibility(EVisibility::HitTestInvisible)]
					+SOverlay::Slot()[EncounterPanel()]
					+SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(15,11)
					[Profile()]
					+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(19,16)
					[SNew(SVerticalBox)
						+SVerticalBox::Slot().AutoHeight()[WorldInfo()]
						+SVerticalBox::Slot().AutoHeight().Padding(4,2)[MealHint()]]
					+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[DeathPanel()]
					+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,16)
					[
						SNew(SBorder).BorderImage(&Hint).Padding(22,10).Visibility_Lambda([this] {
							return Player.IsValid() && !Player->IsGMOpen() && !Player->ShopOpen() && !Player->Dead() && !Player->RobLocked() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
						})
						[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ivory).Text_Lambda([this] {
							return FText::FromString(Player.IsValid() && Player->ShowFarmNotice() ?
								Player->FarmNotice() : FString(TEXT("左键点击地面移动")));
						})]
					]
					+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(20,16)
					[SNew(SBox).Visibility_Lambda([this]{return Player.IsValid() && !Player->Dead()?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;})[Inventory()]]
					+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,12)
					[GMPanel()]
					]
					+SOverlay::Slot()[TownMapPanel()]
					+SOverlay::Slot()[ShopPanel()]
					+SOverlay::Slot()[BarterPanel()]
					+SOverlay::Slot()[DialoguePanel()]
				]
			];
		}

	private:
		TWeakObjectPtr<ATownPlayerController> Player;
		FSlateBrush Art[Count];
		FSlateBrush Goods[5];
		TSharedRef<SWidget> TownMapPanel();
		TSharedRef<SWidget> EncounterPanel();
#include "Client/UI/TownDialoguePanel.inl"
		TSharedPtr<SConstraintCanvas> Fights;
		int32 DisplayedFights=0;
		void AddFight(int32 Index);
		TSharedRef<SWidget> BarterPanel();

		TSharedRef<SWidget> ShopPanel();
		TSharedRef<SWidget> ShopProduct(int32 Row);
		TSharedRef<SWidget> ShopTab(bool bBuy,bool bBulk=false);
		TSharedRef<SWidget> ShopStep(int32 Delta);
		TSharedRef<SWidget> MealHint();
		TSharedRef<SWidget> MealDetail();
		TSharedRef<SWidget> MealStatus();
		TSharedRef<SWidget> MealChoice(uint8 Attribute);
		TSharedRef<SWidget> DeathPanel();
		TSharedRef<SWidget> FoodEffect();
		TSharedPtr<SEditableText> Command;

		const ATownGameState* Town() const
		{
			return Player.IsValid() ? Player->GetWorld()->GetGameState<ATownGameState>() : nullptr;
		}

		FMargin AtWorld(FVector Point, float Width, float Height) const
		{
			FVector2D Pixel;
			if (!Player.IsValid() || !Player->ProjectWorldLocationToScreen(Point,Pixel))
				return FMargin(-1000,-1000,Width,Height);
			int32 W=0,H=0;
			Player->GetViewportSize(W,H);
			Pixel /= FMath::Clamp(FMath::Min(W/1152.f,H/648.f),.5f,2.5f);
			return FMargin(Pixel.X-Width*.5f,Pixel.Y-Height,Width,Height);
		}

		const FTownPlot* Nearby() const
		{
			const auto* GS = Town();
			if (!GS || !Player->GetPawn() || !GS->GetPlots().IsValidIndex(Player->NearbyBed())) return nullptr;
			return &GS->GetPlots()[Player->NearbyBed()];
		}

		const ATownCharacter* Worker(int32 Index) const
		{
			const auto* GS = Town();
			return GS ? GS->Worker(Index) : nullptr;
		}

		TSharedRef<SWidget> WorkingMeter(int32 Index)
		{
			static const FSlateVectorImageBrush Wheat(FPaths::ProjectContentDir()/TEXT("Slate/TownWheat.svg"), FVector2f(24,24));
			static const FSlateRoundedBoxBrush Shell(Ivory,16.f,Gold,2.f);
			static const FSlateRoundedBoxBrush Trough(FLinearColor(FColor::FromHex(TEXT("EBD5AC"))),7.f,Toast,1.f);
			static const FSlateVectorImageBrush Fish(FPaths::ProjectContentDir()/TEXT("Slate/TownFish.svg"), FVector2f(24,24));
			const auto& Site = Town()->GetBeds()[Index];
			const double Duration = Site.Duration();
			auto Remaining = [this,Index,Duration] {
				const auto* Pawn = Worker(Index);
				return Pawn ? FMath::Clamp(Pawn->GetWorkEnd()-Town()->GetServerWorldTimeSeconds(),0.,Duration) : 0.;
			};
			return SNew(SBorder).BorderImage(&Shell).Padding(8,3,9,3)
			.Visibility_Lambda([this,Index] { return Worker(Index) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SImage).Image(Site.bFishing ? &Fish : &Wheat)]
				+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5,0)
				[
					SNew(SBox).WidthOverride(82).HeightOverride(14)
					[
						SNew(SBorder).BorderImage(&Trough).Padding(1).HAlign(HAlign_Left)
						[
							SNew(SBox).WidthOverride_Lambda([Remaining,Duration]() -> FOptionalSize {
								return float(80. * (1. - Remaining()/Duration));
							})
							[
								SNew(SBorder).BorderImage(&Cell).Padding(4,2,4,0).VAlign(VAlign_Top)
								[SNew(SBox).HeightOverride(2)[SNew(SImage).Image(&Shine)]]
							]
						]
					]
				]
				+SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([Remaining] {
					return FText::FromString(FString::Printf(TEXT("%ds"),FMath::CeilToInt32(Remaining())));
				})]
			];
		}

		TSharedRef<SWidget> FarmOverlay()
		{
			auto Canvas = SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
			Canvas->AddSlot().Alignment(FVector2D(0,0)).Offset_Lambda([this]{
				if (!Player.IsValid() || !Player->GetPawn() || Player->FoodFlash()<=0) return FMargin(-1000,-1000,0,0);
				return AtWorld(Player->GetPawn()->GetActorLocation()+FVector(0,0,64+15*(1.6-Player->FoodFlash())),110,37);
			})[FoodEffect()];
			static const FSlateVectorImageBrush ClockFace(FPaths::ProjectContentDir()/TEXT("Slate/TownClock.svg"),FVector2f(19,19));
			Canvas->AddSlot().Alignment(FVector2D(0,0)).Offset_Lambda([this]{
				if (!Player.IsValid() || !Player->CanUseGM() || Player->IsMapOpen()) return FMargin(-1000,-1000,0,0);
				const auto* A=Player->GmRoute.Subject.Get();
				return A && Town() && !Town()->Duel().Find(A) && (Player->GmProduction.Site>=0 || Player->GmProduction.bFoodJob) && A->GetWorkEnd()<=0 ?
					AtWorld(A->GetActorLocation()+FVector(0,0,60),180,28) : FMargin(-1000,-1000,0,0);
			})[SNew(SBorder).BorderImage(&Hint).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Ivory).Text_Lambda([this]{
					return Player.IsValid() ? FText::FromString(Player->GmProduction.Summary) : FText::GetEmpty();
				})]];
			const int32 CountBeds = Town() ? Town()->GetBeds().Num() : 0;
			for (int32 I=0; I<CountBeds; ++I)
			{
				Canvas->AddSlot().Alignment(FVector2D(0,0)).Offset_Lambda([this,I] {
					const auto* Pawn = Worker(I);
					return Pawn ? AtWorld(Pawn->GetActorLocation()+FVector(0,0,55),164,34) : FMargin(-1000,-1000,0,0);
				})[WorkingMeter(I)];
				Canvas->AddSlot().Alignment(FVector2D(0,0)).Offset_Lambda([this,I] {
					const auto* GS = Town();
					if (!GS || !GS->GetPlots().IsValidIndex(I) || !GS->GetBeds().IsValidIndex(I) ||
						GS->GetPlots()[I].Stage!=ETownSiteStage::Waiting) return FMargin(-1000,-1000,0,0);
					return AtWorld(GS->GetBeds()[I].Center + FVector(0,0,86),104,32);
				})
				[
					SNew(SBorder).BorderImage(&FarmClock).Padding(9,3).Visibility(EVisibility::HitTestInvisible)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SImage).Image(&ClockFace)]
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Center)
						[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ivory).Text_Lambda([this,I] {
							const auto* GS = Town();
							if (!GS || !GS->GetPlots().IsValidIndex(I) || GS->GetPlots()[I].Stage!=ETownSiteStage::Waiting)
								return FText::GetEmpty();
							const int64 Left = FMath::Max<int64>(0,GS->GetPlots()[I].ReadyMinute-GS->GetTownTime().TotalMinutes);
							return FText::FromString(FString::Printf(TEXT("%lld 分钟"),Left));
						})]
					]
				];
			}
			Canvas->AddSlot().Alignment(FVector2D(0,0)).Offset_Lambda([this] {
				if ((!Player.IsValid() || !Player->ShopPrompt()) && !Nearby()) return FMargin(-1000,-1000,0,0);
				return AtWorld(Player->GetPawn()->GetActorLocation()+FVector(0,0,52),104,36);
			})
			[
				SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(6,2)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.Visibility_Lambda([this] {
					if (Player.IsValid() && Player->ShopPrompt()) return EVisibility::Visible;
					const auto* P=Nearby();
					return P && (P->Stage==ETownSiteStage::Empty || (P->Stage==ETownSiteStage::Ready && Player->OwnsSite(P->OwnerId))) ?
						EVisibility::Visible : EVisibility::Collapsed;
				})
				.OnClicked_Lambda([this] { if (Player.IsValid()) Player->Interact(); return FReply::Handled(); })
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(SBorder).BorderImage(&FarmKey).Padding(6,2)[Text(TEXT("E"),12,Ivory)]]
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0,0,0)
					[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Pine).Text_Lambda([this] {
						if (Player.IsValid() && Player->ShopPrompt()) return FText::FromString(TEXT("交易"));
						const auto* P = Nearby();
						const bool bFish = P && Town()->GetBeds()[Player->NearbyBed()].bFishing;
						return FText::FromString(P && P->Stage==ETownSiteStage::Ready ? TEXT("收获") : bFish ? TEXT("捕鱼") : TEXT("种植"));
					})]
				]
			];
			return Canvas;
		}

		TSharedPtr<SConstraintCanvas> FoodCanvas;
		TArray<TWeakObjectPtr<ATownNpcPawn>> FoodActors;
		TMap<TWeakObjectPtr<ATownNpcPawn>,FMargin> BadgePositions;
		TArray<FMargin> FightPositions;

		void LayoutFoodBadges()
		{
			BadgePositions.Reset();
			FightPositions.Reset();
			const auto* GS=Town();
			if (!GS || !Player->GetPawn()) return;
			TArray<FMargin,TInlineAllocator<10>> Reserved;
			if (Player->ShopPrompt() || Nearby())
				Reserved.Add(AtWorld(Player->GetPawn()->GetActorLocation()+FVector(0,0,52),104,36));
			auto Stack=[&Reserved](FMargin& Box){
				// Canvas offsets use Right and Bottom for width and height. Stack above occupied rows.
				for (int I=0; I<Reserved.Num(); ++I)
				{
					const auto& Other=Reserved[I];
					if (Box.Left>=Other.Left+Other.Right+4 || Box.Left+Box.Right+4<=Other.Left ||
						Box.Top>=Other.Top+Other.Bottom+4 || Box.Top+Box.Bottom+4<=Other.Top) continue;
					Box.Top=Other.Top-Box.Bottom-5;
					I=-1;
				}
				Reserved.Add(Box);
			};
			if (!Player->RobLocked())
			{
				if (const auto* N=Player->Nearby.Get())
				{
					const auto Label=AtWorld(N->GetActorLocation()+FVector(0,0,38),110,26);
					Reserved.Add(FMargin(Label.Left-68,Label.Top-44,246,105));
				}
				else if (const auto* Merchant=GS->Duel().Merchant.Get(); Merchant && !GS->Duel().Find(Merchant))
				{
					auto Label=AtWorld(Merchant->GetActorLocation()+FVector(0,0,38),110,26);
					Label.Top-=3;
					Reserved.Add(Label);
				}
			}
			for (const auto& B:GS->Duel().Battles)
			{
				const auto* Side=B.Attacker?B.Attacker.Get():B.Defender.Get();
				if (!Side) { FightPositions.Add(FMargin(-1000,-1000,0,0)); continue; }
				const auto P=B.Attacker && B.Defender?(B.Attacker->GetActorLocation()+B.Defender->GetActorLocation())*.5:Side->GetActorLocation();
				auto Box=AtWorld(P+FVector(0,0,70),202,39);
				Stack(Box);
				FightPositions.Add(Box);
			}
			for (auto Weak:FoodActors)
			{
				const auto* A=Weak.Get();
				if (!A || GS->Duel().Find(A)) continue;
				const bool Trading=A->TradingUntil>GS->GetServerWorldTimeSeconds() && A->HungerLevel()<3;
				if (!Trading && !A->HungerLevel() && A->FoodUntil<=GS->GetServerWorldTimeSeconds()) continue;
				auto Box=AtWorld(A->GetActorLocation()+FVector(0,0,62),Trading ? 126 : 102,28);
				if (A->GetWorkEnd()>0 || (Player->GmRoute.Subject.Get()==A &&
					(Player->GmProduction.Site>=0 || Player->GmProduction.bFoodJob))) Box.Top-=37;
				Stack(Box);
				BadgePositions.Add(Weak,Box);
			}
		}

		double ScanAt=0;
		virtual void Tick(const FGeometry& Geometry, const double Now, const float Delta) override
		{
			SCompoundWidget::Tick(Geometry,Now,Delta);
			if (!FoodCanvas || !Player.IsValid() || !Player->GetWorld()) return;
			SyncAgent();
			SyncDialogue();
			if (Fights && Town() && DisplayedFights!=Town()->Duel().Battles.Num())
			{
				Fights->ClearChildren();
				DisplayedFights=Town()->Duel().Battles.Num();
				for (int32 I=0;I<DisplayedFights;++I) AddFight(I);
			}
			#if WITH_DEV_AUTOMATION_TESTS
			if (FParse::Param(FCommandLine::Get(),TEXT("TownAgentPanelQA")) && Player->GetWorld()->URL.Port==17893)
				TickAgentQA(Now);
			if (FParse::Param(FCommandLine::Get(),TEXT("TownDialogueQA")) && Player->GetWorld()->URL.Port==17893)
				TickDialogueQA(Now);
			if (FParse::Param(FCommandLine::Get(),TEXT("TownTradeQA")) && Player->GetWorld()->URL.Port==17893)
			{
				const double Elapsed=Player->GetWorld()->GetTimeSeconds();
				if (Elapsed>=28) { TradePage=2; GMTarget=2; }
				else if (Elapsed>=23) TradePage=0;
			}
#endif
			LayoutFoodBadges();
			if (Now<ScanAt) return;
			ScanAt=Now+.5;
			TArray<TWeakObjectPtr<ATownNpcPawn>> Found;
			for (TActorIterator<ATownNpcPawn> It(Player->GetWorld()); It; ++It) Found.Add(*It);
			if (FoodActors==Found) return;
			FoodActors=MoveTemp(Found);
			FoodCanvas->ClearChildren();
			for (auto Weak:FoodActors)
			{
				auto Trading=[this,Weak]{return Weak.IsValid() && Weak->HungerLevel()<3 && Town() && Weak->TradingUntil>Town()->GetServerWorldTimeSeconds();};
				auto Flash=[this,Weak] { return Weak.IsValid() && Weak->HungerLevel()<3 && Town() && Weak->FoodUntil>Town()->GetServerWorldTimeSeconds(); };
				static const FSlateRoundedBoxBrush Orange(Toast,14.f,Gold,1.5f);
				static const FSlateRoundedBoxBrush Red(FLinearColor(FColor::FromHex(TEXT("932C19"))),14.f,Gold,1.5f);
				FoodCanvas->AddSlot().Alignment(FVector2D(0,0)).Offset_Lambda([this,Weak]{
					if (const auto* Pos=BadgePositions.Find(Weak)) return *Pos;
					return FMargin(-1000,-1000,0,0);
				})[SNew(SBorder).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(2,0)
					.BorderImage_Lambda([Weak,Flash,Trading]() -> const FSlateBrush* {
						return !Weak.IsValid() || Flash() || Trading() ? &Hint : Weak->HungerLevel()==1 ? &Orange : &Red;
					}).BorderBackgroundColor_Lambda([Weak,Flash]{
						return FSlateColor(FLinearColor(1.f,1.f,1.f,Weak.IsValid() && Weak->HungerLevel()==2 && !Flash() ?
							.84f+.16f*FMath::Sin(float(FPlatformTime::Seconds()*4.)) : 1.f));
					})
					[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(SBox).WidthOverride(22).HeightOverride(22).Visibility_Lambda([Trading]{return Trading()?EVisibility::Collapsed:EVisibility::Visible;})
						[SNew(SImage).Image_Lambda([this,Weak,Flash]{
							return Flash() && Weak->FoodIcon==TownMeals::Brioche ? &Goods[TownMeals::Brioche] : &Goods[TownMeals::Bread];
						})]]
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3,0)
					[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Ivory).Text_Lambda([Weak,Flash,Trading]{
						if (Trading()) return FText::FromString(Weak->TradingLine);
						if (!Weak.IsValid()) return FText::GetEmpty();
						return FText::FromString(Flash() ? (Weak->bPurchased ? TEXT("已购入") : TEXT("已进食")) :
							Weak->HungerLevel()==3 ? TEXT("已死亡") : Weak->HungerLevel()==2 ? TEXT("极度饥饿") : TEXT("饥饿"));
					})]]];
			}
		}
#include "Client/UI/TownNpcTradePanel.inl"
#include "Client/UI/TownAgentPanel.inl"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Integration/TownAgentPanelTest.inl"
#include "Tests/Integration/TownDialogueTest.inl"
#endif
#include "Client/UI/TownGMPanel.inl"

		TSharedRef<SWidget> Icon(EIcon Index, float Size)
		{
			return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(&Art[Index])];
		}

		TSharedRef<SWidget> Meter(bool bSkill)
		{
			return SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(bSkill ? Sword : Arm,26)]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3,0,6,0)[Text(bSkill ? TEXT("技") : TEXT("力"),14)]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(62).HeightOverride(15)
				[
					SNew(SBorder).BorderImage(&Track).Padding(1).HAlign(HAlign_Left)
					[
						SNew(SBox).WidthOverride_Lambda([this,bSkill]() -> FOptionalSize {
							if (!Player.IsValid()) return 0.f;
							const auto& V = Player->GetProfile();
							return 60.f * FMath::Clamp(Player->Stat(bSkill?2:1)/float(FMath::Max(1,V.MaxAttribute)),0.f,1.f);
						})
						[SNew(SBorder).BorderImage(bSkill ? &SkillFill : &PowerFill)]
					]
				]
			]
			+SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(13)).ColorAndOpacity_Lambda([this,bSkill]{
					if (!Player.IsValid()) return FSlateColor(Pine);
					const auto& M=Player->GetProfile().Meals;
					return FSlateColor(M.Missed?FLinearColor(FColor::FromHex(TEXT("9C3519"))):
						M.Bonus==(bSkill?2:1)?FLinearColor(FColor::FromHex(TEXT("057C48"))):Pine);
				}).Text_Lambda([this,bSkill] {
					if (!Player.IsValid()) return FText::GetEmpty();
					const auto& V = Player->GetProfile();
					return FText::FromString(FString::Printf(TEXT("%d/%d"),Player->Stat(bSkill?2:1),V.MaxAttribute));
				})
			];
		}

		TSharedRef<SWidget> StaminaMeter()
		{
			static const FSlateVectorImageBrush Bolt(FPaths::ProjectContentDir() / TEXT("Slate/TownStamina.svg"), FVector2f(22,25));
			auto Cells = SNew(SHorizontalBox);
			for (int32 I=0; I<FTownProfile::MaxStamina; ++I)
			{
				auto Full = [this,I] { return Player.IsValid() && Player->GetProfile().Stamina > I; };
				Cells->AddSlot().FillWidth(1).Padding(I ? 4.f : 0.f,0,0,0)
				[
					SNew(SBorder).BorderImage_Lambda([Full] { return Full() ? &Cell : &EmptyCell; })
					.Padding(4,2,4,0).VAlign(VAlign_Top)
					[
						SNew(SBox).HeightOverride(2)
						[SNew(SImage).Image(&Shine).Visibility_Lambda([Full] {
							return Full() ? EVisibility::HitTestInvisible : EVisibility::Hidden;
						})]
					]
				];
			}
			return SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(26).HAlign(HAlign_Center)[SNew(SImage).Image(&Bolt)]]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(36).HAlign(HAlign_Center)[Text(TEXT("体力"),12)]]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(234).HeightOverride(15)[Cells]]
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Font(Font(13)).ColorAndOpacity_Lambda([this] {
					return FSlateColor(Player.IsValid() && !Player->GetProfile().Stamina ?
						FLinearColor(FColor::FromHex(TEXT("A43B21"))) : Pine);
				}).Text_Lambda([this] {
					if (!Player.IsValid()) return FText::GetEmpty();
					return FText::FromString(FString::Printf(TEXT("%d/%d"),Player->GetProfile().Stamina, FTownProfile::MaxStamina));
				})
			];
		}

		TSharedRef<SWidget> Profile()
		{
			auto Hearts = SNew(SHorizontalBox);
			for (int I=0; I<FTownProfile::MaxHearts; ++I)
			{
				Hearts->AddSlot().AutoWidth()
				[
					SNew(SBox).WidthOverride(27).HeightOverride(27)
					[
						SNew(SImage).Image(&Art[Heart]).ColorAndOpacity_Lambda([this,I] {
							return Player.IsValid() && !Player->GetProfile().bArrested && Player->GetProfile().Hearts > I &&
								I<FTownProfile::MaxHearts-Player->GetProfile().Meals.Missed ?
								FLinearColor::White : FLinearColor(0.4f,0.35f,0.3f,0.28f);
						})
					]
				];
			}
			static const FSlateRoundedBoxBrush Wallet(FLinearColor(FColor::FromHex(TEXT("FFE29C"))),18.f,Gold,1.5f);
			return SNew(SBox).WidthOverride(378).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()
				[
					SNew(SOverlay)
					+SOverlay::Slot().Padding(5,6,0,0)
					[
						SNew(SBorder).BorderImage(&Plate).Padding(13,4,13,9)
						[
							SNew(SVerticalBox)
							+SVerticalBox::Slot().AutoHeight().Padding(62,0,0,0)
							[SNew(SBox).HeightOverride(58)
							[
								SNew(SHorizontalBox)
								+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
								[
									SNew(SVerticalBox)
										+SVerticalBox::Slot().AutoHeight()
										[
											SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Pine)
											.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
											.Text_Lambda([this] {
												auto* PS = Player.IsValid() ? Player->GetPlayerState<APlayerState>() : nullptr;
												return FText::FromString(PS ? PS->GetPlayerName() : TEXT("居民"));
											})
										]
										+SVerticalBox::Slot().AutoHeight()
										[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("147445"))))
											.Text_Lambda([this] {
												if (!Player.IsValid()) return FText::GetEmpty();
												return FText::FromString(FString::Printf(TEXT("● %s · %s"), Player->GetProfile().ProfessionName(),
													Player->GetNetMode() == NM_Client ? TEXT("已连接") : TEXT("单机测试")));
											})]
								]
								+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(3,0,8,0)[Hearts]
								+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SBorder).BorderImage(&Wallet).Padding(7,3)
									[SNew(SHorizontalBox)
										+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(Coin,30)]
										+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0,2,0)
										[SNew(SBox).MinDesiredWidth(28).MaxDesiredWidth(62)
											[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
												[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("64390D"))))
													.Text_Lambda([this] { return Player.IsValid()?FText::AsNumber(Player->GetProfile().Coins):FText::GetEmpty(); })]]]]
								]
							]]
							+SVerticalBox::Slot().AutoHeight().Padding(1,5,1,5)
							[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&Rule)]]
							+SVerticalBox::Slot().AutoHeight()
							[SNew(SHorizontalBox)
								+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,8,0)[Meter(true)]
								+SHorizontalBox::Slot().FillWidth(1).Padding(8,0,0,0)[Meter(false)]]
							+SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[StaminaMeter()]
						]
					]
					+SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)[Icon(Portrait,77)]
				]
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(6,4,0,0)[MealStatus()]
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(6,5,0,0)
				[
					SNew(SBorder).BorderImage(&Hint).Padding(12,5).Visibility_Lambda([this] {
						return Player.IsValid() && (Player->JustRefilled() || Player->GetProfile().Stamina == 0)
							? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Ivory).Text_Lambda([this] {
						return FText::FromString(Player.IsValid() && !Player->GetProfile().Stamina ?
							TEXT("体力耗尽，次日 00:00 回满") : TEXT("00:00  ·  体力已回满"));
					})]
				]
			];
		}

		TSharedRef<SWidget> WorldInfo()
		{
			return SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
			+SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder).BorderImage(&Plate).Padding(17,3)
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth()[Icon(Home,41)]
					+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Center)
					[Text(TEXT("小镇居住区"),16)]
				]
			]
			+SVerticalBox::Slot().AutoHeight().Padding(4,4)
			[
				SNew(SBorder).BorderImage(&Plate).Padding(12,2)
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(34).HeightOverride(34).VAlign(VAlign_Center).HAlign(HAlign_Center)
						[
							SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this] {
								const auto* GS = Player.IsValid() ? Player->GetWorld()->GetGameState<ATownGameState>() : nullptr;
								if (!GS || !GS->GetTownTime().IsReady()) return FText::GetEmpty();
								const int32 H = GS->GetTownTime().Hour();
								return FText::FromString(H < 5 ? TEXT("深夜") : H < 7 ? TEXT("清晨") : H < 11 ? TEXT("上午") :
									H < 14 ? TEXT("中午") : H < 17 ? TEXT("下午") : H < 19 ? TEXT("傍晚") : TEXT("夜晚"));
							})
						]
					]
					+SHorizontalBox::Slot().AutoWidth().Padding(7,0).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this] {
							const auto* GS = Player.IsValid() ? Player->GetWorld()->GetGameState<ATownGameState>() : nullptr;
							const FTownTime Time = GS ? GS->GetTownTime() : FTownTime{};
							if (!Time.IsReady()) return FText::FromString(TEXT("同步中"));
							return FText::FromString(FString::Printf(TEXT("第 %lld 天   %02d:%02d"),Time.Day(),Time.Hour(),Time.Minute()));
						})
					]
				]
			];
		}

		TSharedRef<SWidget> DockButton(bool bMap)
		{
			static const FSlateVectorImageBrush Scroll(FPaths::ProjectContentDir()/TEXT("Slate/TownMap.svg"), FVector2f(56,56));
			return SNew(SBox).WidthOverride(84).HeightOverride(92)
			[
				SNew(SButton).ButtonStyle(&Action).ContentPadding(0).IsFocusable(false)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked_Lambda([this,bMap] {
					if (Player.IsValid()) { if (bMap) Player->ToggleTownMap(); else Player->ToggleBag(); }
					return FReply::Handled();
				}).ToolTipText(FText::FromString(bMap?TEXT("小镇地图 (M)"):TEXT("背包 (B)")))
				[SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[SNew(SBox).WidthOverride(56).HeightOverride(56)
						[SNew(SImage).Image(bMap ? static_cast<const FSlateBrush*>(&Scroll) : &Art[Bag])]]
					+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(bMap?TEXT("地图"):TEXT("背包"),14)]]
			];
		}

		TSharedRef<SWidget> Inventory()
		{
			TSharedRef<SVerticalBox> Slots = SNew(SVerticalBox);
			constexpr int32 Columns = 4;
			for (int Y=0; Y<FTownProfile::Capacity / Columns; ++Y)
			{
				auto Row = SNew(SHorizontalBox);
				for (int X=0; X<Columns; ++X)
				{
					const int32 Index = Y * Columns + X;
					Row->AddSlot().AutoWidth().Padding(3)
					[
						SNew(SBox).WidthOverride(68).HeightOverride(73)
						[
							SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).IsFocusable(false)
							.OnClicked_Lambda([this,Index]{
								if (Player.IsValid() && Player->GetProfile().Bag.IsValidIndex(Index))
									Player->SelectFood(Player->GetProfile().Bag[Index].Item);
								return FReply::Handled();
							})
							[SNew(SBorder).Padding(2).BorderImage_Lambda([this,Index]() -> const FSlateBrush* {
								static const FSlateRoundedBoxBrush Focus(FLinearColor(FColor::FromHex(TEXT("FFE196"))),8.f,Gold,3.f);
								return Player.IsValid() && Player->GetProfile().Bag.IsValidIndex(Index) &&
									Player->SelectedFood()==Player->GetProfile().Bag[Index].Item?&Focus:&Track;
							})
							[
								SNew(SOverlay).Visibility_Lambda([this,Index] {
									return Player.IsValid() && Player->GetProfile().Bag.IsValidIndex(Index) ?
										EVisibility::HitTestInvisible : EVisibility::Collapsed;
								})
								+SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Center)
								[SNew(SBox).WidthOverride(50).HeightOverride(50)
									[SNew(SImage).Image_Lambda([this,Index]() -> const FSlateBrush* {
										if (!Player.IsValid() || !Player->GetProfile().Bag.IsValidIndex(Index)) return nullptr;
										const uint8 Item=Player->GetProfile().Bag[Index].Item;
										return Item<UE_ARRAY_COUNT(Goods) ? &Goods[Item] : nullptr;
									})]]
								+SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Center).Padding(0,0,0,2)
								[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Pine)
								.Text_Lambda([this, Index] {
									if (!Player.IsValid() || !Player->GetProfile().Bag.IsValidIndex(Index)) return FText::GetEmpty();
									return FText::FromString(FTownProfile::ItemName(Player->GetProfile().Bag[Index].Item));
								})]
								+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0,30,1,0)
								[SNew(SBorder).BorderImage(&FarmKey).Padding(4,1)
									[SNew(STextBlock).Font(Font(9)).ColorAndOpacity(Ivory).Text_Lambda([this,Index] {
										if (!Player.IsValid() || !Player->GetProfile().Bag.IsValidIndex(Index)) return FText::GetEmpty();
										return FText::FromString(FString::Printf(TEXT("×%d"),Player->GetProfile().Bag[Index].Count));
									})]]
							]]
						]
					];
				}
				Slots->AddSlot().AutoHeight()[Row];
			}
			auto Toggle = [this] {
				if (Player.IsValid()) Player->ToggleBag();
				return FReply::Handled();
			};
			return SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0,0,0,7)
			[
				SNew(SBorder).BorderImage(&Plate).Padding(15,10)
				.Visibility_Lambda([this] { return Player.IsValid() && Player->IsBagOpen() ?
					EVisibility::Visible : EVisibility::Collapsed; })
				.OnMouseButtonDown_Lambda([](const FGeometry&,const FPointerEvent&) { return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().Padding(4,0,3,8)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("我的背包"),15)]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)
						[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Pine).Text_Lambda([this] {
							return Player.IsValid()?FText::FromString(FString::Printf(TEXT("%d / %d 格"),
								Player->GetProfile().Bag.Num(),FTownProfile::Capacity)):FText::GetEmpty();
						})]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda(Toggle).ContentPadding(FMargin(8,2))[Text(TEXT("×"),14)]]
					]
					+SVerticalBox::Slot().AutoHeight()[Slots]
					+SVerticalBox::Slot().AutoHeight()[MealDetail()]
				]
			]
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().Padding(0,0,10,0)[DockButton(true)]
				+SHorizontalBox::Slot().AutoWidth()[DockButton(false)]
			];
		}
	};
}

#include "Client/UI/TownMapPanel.inl"
#include "Client/UI/TownShopPanel.inl"
#include "Client/UI/TownMealPanel.inl"
#include "Client/UI/TownEncounterPanel.inl"
#include "Client/UI/TownBarterPanel.inl"

void ATownPlayerController::ShowGame()
{
	bInTown = true;
	RemovePanel();
	if (LobbyCamera.IsValid()) LobbyCamera->Destroy();
	SetViewTarget(GetPawn());
	IconSheet = LoadObject<UTexture2D>(nullptr, TEXT("/Game/AITown/UI/TownIcons.TownIcons"));
	// Slate samples transient textures without mips. Filter the atlas once at HUD scale.
	FImage Pixels;
	if (FImageUtils::LoadImage(*(FPaths::ProjectContentDir()/TEXT("Slate/TownGoods.png")),Pixels))
	{
		FImageCore::ResizeImageInPlace(Pixels,224,224,ERawImageFormat::BGRA8,EGammaSpace::sRGB);
		GoodsSheet=UTexture2D::CreateTransientFromImage(&Pixels);
		if (GoodsSheet)
		{
			GoodsSheet->Filter=TF_Bilinear;
			GoodsSheet->UpdateResource();
		}
	}
	Panel = SNew(TownPlay::STownPlayUI, this, IconSheet.Get(), GoodsSheet.Get());
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(Panel.ToSharedRef(), 10);
}
