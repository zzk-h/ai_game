#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownEconomyRules.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Camera/CameraActor.h"
#include "Engine/Texture2D.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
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
	const FSlateRoundedBoxBrush ToastPlate(FLinearColor(FColor::FromHex(TEXT("5B3A20"))), 14.f, Gold, 2.f);
	const FSlateRoundedBoxBrush Track(FLinearColor(FColor::FromHex(TEXT("EBD5AC"))), 8.f, Toast, 1.f);
	const FSlateRoundedBoxBrush SkillFill(FLinearColor(FColor::FromHex(TEXT("0AA992"))), 7.f);
	const FSlateRoundedBoxBrush PowerFill(FLinearColor(FColor::FromHex(TEXT("F17A21"))), 7.f);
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

		void Construct(const FArguments&, ATownPlayerController* Owner, UTexture2D* Texture)
		{
			Player = Owner;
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
					+SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(15,11)
					[Profile()]
					+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(19,16)
					[WorldInfo()]
					+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,16)
					[
						SNew(SVerticalBox)
						+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,7)
						[
							SNew(SBorder).BorderImage(&ToastPlate).Padding(18,7)
							.Visibility_Lambda([this] { return Player.IsValid() && !Player->GetEconomyNotice().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
							[
								SNew(STextBlock).Font(Font(13)).ColorAndOpacity(FLinearColor::White).Text_Lambda([this] {
									return Player.IsValid() ? FText::FromString(Player->GetEconomyNotice()) : FText::GetEmpty();
								})
							]
						]
						+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,7)
						[ContextActions()]
						+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(SBorder).BorderImage(&Hint).Padding(22,10).Visibility(EVisibility::HitTestInvisible)
							[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ivory).Text_Lambda([this] {
								return FText::FromString(Player.IsValid() ? ContextHint() : FString());
							})]
						]
					]
					+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(20,16)
					[Inventory()]
				]
			];
		}

	private:
		TWeakObjectPtr<ATownPlayerController> Player;
		FSlateBrush Art[Count];

		TSharedRef<SWidget> Icon(EIcon Index, float Size)
		{
			return SNew(SBox).WidthOverride(Size).HeightOverride(Size)[SNew(SImage).Image(&Art[Index])];
		}

		TSharedRef<SWidget> Meter(bool bSkill)
		{
			return SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(bSkill ? Sword : Arm,26)]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(7,0,11,0)[Text(bSkill ? TEXT("技") : TEXT("力"),14)]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(156).HeightOverride(15)
				[
					SNew(SBorder).BorderImage(&Track).Padding(1).HAlign(HAlign_Left)
					[
						SNew(SBox).WidthOverride_Lambda([this,bSkill]() -> FOptionalSize {
							if (!Player.IsValid()) return 0.f;
							const auto& V = Player->GetVitals();
							return 154.f * FMath::Clamp((bSkill ? V.Skill : V.Power)/float(FMath::Max(1,V.MaxAttribute)),0.f,1.f);
						})
						[SNew(SBorder).BorderImage(bSkill ? &SkillFill : &PowerFill)]
					]
				]
			]
			+SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this,bSkill] {
					if (!Player.IsValid()) return FText::GetEmpty();
					const auto& V = Player->GetVitals();
					return FText::FromString(FString::Printf(TEXT("%d/%d"),bSkill ? V.Skill : V.Power,V.MaxAttribute));
				})
			];
		}

		TSharedRef<SWidget> Profile()
		{
			auto Hearts = SNew(SHorizontalBox);
			for (int I=0; I<3; ++I)
			{
				Hearts->AddSlot().AutoWidth()
				[
					SNew(SBox).WidthOverride(29).HeightOverride(29)
					[
						SNew(SImage).Image(&Art[Heart]).ColorAndOpacity_Lambda([this,I] {
							return Player.IsValid() && Player->GetVitals().Hearts > I ?
								FLinearColor::White : FLinearColor(0.4f,0.35f,0.3f,0.28f);
						})
					]
				];
			}
			return SNew(SBox).WidthOverride(316).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()
				[
					SNew(SOverlay)
					+SOverlay::Slot().VAlign(VAlign_Center).Padding(40,0,0,0)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1)
						[
							SNew(SBorder).BorderImage(&Plate).Padding(50,6,10,6)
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
								[Text(Player->GetNetMode() == NM_Client ? TEXT("● 已连接") : TEXT("● 单机测试"),10,FLinearColor(FColor::FromHex(TEXT("147445"))))]
							]
						]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4,0,0,0)
						[SNew(SBorder).BorderImage(&Plate).Padding(8,6)[Hearts]]
					]
					+SOverlay::Slot().HAlign(HAlign_Left)[Icon(Portrait,88)]
				]
				+SVerticalBox::Slot().AutoHeight().Padding(5,-3,0,0)
				[
					SNew(SBorder).BorderImage(&Plate).Padding(12,7)
					[
						SNew(SVerticalBox)
						+SVerticalBox::Slot().AutoHeight()[Meter(true)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2,0,0)[Meter(false)]
					]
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
					+SHorizontalBox::Slot().AutoWidth()[Icon(Sun,34)]
					+SHorizontalBox::Slot().AutoWidth().Padding(7,0).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this] {
							// Presentation only: the server publishes an authoritative
							// clock snapshot; the GameState adds bounded local smoothing.
							const auto* TownGS = Player.IsValid() ? Cast<ATownGameState>(Player->GetWorld()->GetGameState()) : nullptr;
							if (!TownGS || !TownGS->HasClockSnapshot()) return FText::FromString(TEXT("同步中"));
							const double Estimated = TownGS->GetEstimatedGameSeconds();
							if (Estimated < 0.0) return FText::FromString(TEXT("同步中"));
							const int32 Whole = static_cast<int32>(FMath::Clamp<double>(FMath::FloorToDouble(Estimated), 0.0, 2000000000.0));
							const int32 Day = Whole / 86400 + 1;
							const int32 SecondOfDay = Whole % 86400;
							return FText::FromString(FString::Printf(TEXT("第 %d 天   %02d:%02d"), Day, SecondOfDay / 3600, (SecondOfDay % 3600) / 60));
						})
					]
				]
			];
		}

		int32 ItemCount(ETownItem Item) const
		{
			if (!Player.IsValid()) return 0;
			const auto& View = Player->GetEconomyView();
			const int32 Index = TownEconomyRules::Index(Item);
			return View.Items.IsValidIndex(Index) ? View.Items[Index] : 0;
		}

		FString ContextHint() const
		{
			const auto* GS = Cast<ATownGameState>(Player->GetWorld()->GetGameState());
			if (!GS) return FString();
			const int64 NowTick = GS->GetEstimatedServerTick();
			const auto& View = Player->GetEconomyView();
			if (View.WorkState != ETownPlayerWorkState::Idle)
			{
				const float Remaining = FMath::Max(0.0f, (View.WorkEndTick - static_cast<float>(NowTick)) / 20.0f);
				return FString::Printf(TEXT("%s中…还剩 %.1f 秒 · 移动或按 X 会取消且无产出"), View.WorkState == ETownPlayerWorkState::Planting ? TEXT("种植水稻") : TEXT("捕鱼"), Remaining);
			}
			const int32 PlotIndex = Player->GetNearestPlot();
			if (PlotIndex != INDEX_NONE && GS->GetEconomyWorldView().Plots.IsValidIndex(PlotIndex))
			{
				const FTownPlotSnapshot& Plot = GS->GetEconomyWorldView().Plots[PlotIndex];
				const bool bMine = Plot.OwnerAccount == View.AccountKey;
				if (Plot.Crop == ETownProductType::None)
				{
					return Plot.OwnerAccount.IsEmpty() ? FString::Printf(TEXT("%d号田空着 · 按 E 开始种植水稻（3秒，无需种子）"), PlotIndex + 1) : FString::Printf(TEXT("%d号田 · %s正在种植…"), PlotIndex + 1, *Plot.OwnerDisplayName);
				}
				if (!bMine) return FString::Printf(TEXT("%d号田 · 这是%s种的水稻，只有种植者本人能收获"), PlotIndex + 1, *Plot.OwnerDisplayName);
				if (NowTick < Plot.ReadyTick) return FString::Printf(TEXT("你种的水稻尚未成熟 · 约剩 %.1f 秒，成熟后才能收获"), (Plot.ReadyTick - static_cast<float>(NowTick)) / 20.0f);
				return FString::Printf(TEXT("你种的%d号田水稻成熟了！按 E 即时收获"), PlotIndex + 1);
			}
			const int32 Spot = Player->GetNearestFishingSpot();
			if (Spot != INDEX_NONE && GS->GetEconomyWorldView().FishingSpots.IsValidIndex(Spot))
			{
				const FTownFishingSpotSnapshot& F = GS->GetEconomyWorldView().FishingSpots[Spot];
				const TCHAR* Name = Spot == 0 ? TEXT("西桥钓点") : TEXT("南岸钓点");
				if (F.OwnerAccount.IsEmpty()) return FString::Printf(TEXT("%s空闲 · 按 E 开始捕鱼（3秒）"), Name);
				if (F.OwnerAccount != View.AccountKey) return FString::Printf(TEXT("%s · 这是%s的%s，只有本人能收取"), Name, *F.OwnerDisplayName, F.CompletedTick > 0 ? TEXT("鱼获") : TEXT("钓位"));
				if (F.CompletedTick <= 0) return FString::Printf(TEXT("%s · %s正在捕鱼…"), Name, *F.OwnerDisplayName);
				if (NowTick < F.ReadyTick) return FString::Printf(TEXT("你的普通鱼浮在水面，尚未可收 · 约剩 %.1f 秒"), (F.ReadyTick - static_cast<float>(NowTick)) / 20.0f);
				return FString::Printf(TEXT("你钓到的普通鱼可以收取了！到%s按 E 即时收取"), Name);
			}
			if (Player->IsNearShop()) return FString(TEXT("中心商店 · 点击中间商店建筑，或按 E / F 打开购买与出售"));
			return FString(TEXT("左键点击地面移动 · 去水稻田、湖岸或中心商店"));
		}

		TSharedRef<SWidget> ActionButton(const FString& Caption, TFunction<void()> Clicked, int32 FontSize = 13)
		{
			return SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(16, 8))
				.OnClicked_Lambda([Clicked = MoveTemp(Clicked)] { Clicked(); return FReply::Handled(); })
				[
					SNew(STextBlock).Font(Font(FontSize)).ColorAndOpacity(Pine).Text(FText::FromString(Caption))
				];
		}

		TSharedRef<SWidget> ContextActions()
		{
			auto Dyn = [this](TFunction<EVisibility()> Visible, TFunction<FString()> Caption, TFunction<void()> Clicked, int32 Size = 13) -> TSharedRef<SWidget>
			{
				return SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(16, 8))
					.Visibility_Lambda([Visible = MoveTemp(Visible)]() { return Visible(); })
					.OnClicked_Lambda([Clicked = MoveTemp(Clicked)]() { Clicked(); return FReply::Handled(); })
					[
						SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(Pine)
						.Text_Lambda([Caption = MoveTemp(Caption)]() { return FText::FromString(Caption()); })
					];
			};
			auto TickNow = [this]() -> int64 { const auto* GS = Player.IsValid() ? Cast<ATownGameState>(Player->GetWorld()->GetGameState()) : nullptr; return GS ? GS->GetEstimatedServerTick() : -1; };
			auto WorkActive = [this] { return Player.IsValid() && Player->GetEconomyView().WorkState != ETownPlayerWorkState::Idle; };
			auto PlotState = [this]() -> const FTownPlotSnapshot*
			{
				if (!Player.IsValid()) return nullptr;
				const auto* GS = Cast<ATownGameState>(Player->GetWorld()->GetGameState());
				const int32 Index = Player->GetNearestPlot();
				return GS && GS->GetEconomyWorldView().Plots.IsValidIndex(Index) ? &GS->GetEconomyWorldView().Plots[Index] : nullptr;
			};
			auto SpotState = [this]() -> const FTownFishingSpotSnapshot*
			{
				if (!Player.IsValid()) return nullptr;
				const auto* GS = Cast<ATownGameState>(Player->GetWorld()->GetGameState());
				const int32 Index = Player->GetNearestFishingSpot();
				return GS && GS->GetEconomyWorldView().FishingSpots.IsValidIndex(Index) ? &GS->GetEconomyWorldView().FishingSpots[Index] : nullptr;
			};
			auto EmptyPlot = [this, PlotState, WorkActive] { const auto* P = PlotState(); return P && P->Crop == ETownProductType::None && P->OwnerAccount.IsEmpty() && !WorkActive(); };
			auto OwnReadyRice = [this, PlotState, TickNow, WorkActive] { const auto* P = PlotState(); return P && !WorkActive() && P->Crop == ETownProductType::Rice && P->OwnerAccount == Player->GetEconomyView().AccountKey && TickNow() >= P->ReadyTick; };
			auto EmptySpot = [this, SpotState, WorkActive] { const auto* F = SpotState(); return F && F->OwnerAccount.IsEmpty() && !WorkActive(); };
			auto OwnReadyFish = [this, SpotState, TickNow, WorkActive] { const auto* F = SpotState(); return F && !WorkActive() && F->CompletedTick > 0 && F->OwnerAccount == Player->GetEconomyView().AccountKey && TickNow() >= F->ReadyTick; };
			TSharedRef<SWidget> WorkMeter = SNew(SBorder).BorderImage(&ToastPlate).Padding(13,6)
				.Visibility_Lambda([WorkActive] { return WorkActive() ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(FLinearColor::White).Text_Lambda([this] {
						const auto& V = Player->GetEconomyView();
						const int64 Now = Player.IsValid() && Player->GetWorld()->GetGameState() ? static_cast<int64>(Cast<ATownGameState>(Player->GetWorld()->GetGameState())->GetEstimatedServerTick()) : V.WorkEndTick;
						return FText::FromString(FString::Printf(TEXT("%s  还剩 %.1f 秒"), V.WorkState == ETownPlayerWorkState::Planting ? TEXT("种植水稻中") : TEXT("捕鱼中"), FMath::Max(0.0f, (V.WorkEndTick - Now) / 20.0f)));
					})]
					+SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
					[SNew(SBox).WidthOverride(238).HeightOverride(11)
						[SNew(SBorder).BorderImage(&Track).Padding(1).HAlign(HAlign_Left)
							[SNew(SBox).WidthOverride_Lambda([this, TickNow]() -> FOptionalSize {
								const auto& V = Player->GetEconomyView();
								const int64 Now = TickNow();
								const double Ratio = FMath::Clamp((static_cast<double>(Now) - V.WorkStartTick) / FMath::Max(1, V.WorkEndTick - V.WorkStartTick), 0.0, 1.0);
								return 236.0f * Ratio;
							})[SNew(SBorder).BorderImage(&PowerFill)]]
						]
					]
				];
			return SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)[WorkMeter]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([EmptyPlot] { return EmptyPlot() ? EVisibility::Visible : EVisibility::Collapsed; }, [] { return FString(TEXT("开始种植水稻 · E（3秒）")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::BeginPlantRice, Player->GetNearestPlot()); }, 14)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([OwnReadyRice] { return OwnReadyRice() ? EVisibility::Visible : EVisibility::Collapsed; }, [] { return FString(TEXT("收获水稻 ×1 · E")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::HarvestRice, Player->GetNearestPlot()); }, 14)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([EmptySpot] { return EmptySpot() ? EVisibility::Visible : EVisibility::Collapsed; }, [] { return FString(TEXT("开始捕鱼 · E（3秒）")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::BeginFishing, Player->GetNearestFishingSpot()); }, 14)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([OwnReadyFish] { return OwnReadyFish() ? EVisibility::Visible : EVisibility::Collapsed; }, [] { return FString(TEXT("收取普通鱼 ×1 · E")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::CollectFish, Player->GetNearestFishingSpot()); }, 14)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([WorkActive] { return WorkActive() ? EVisibility::Visible : EVisibility::Collapsed; }, [] { return FString(TEXT("取消工作 · X")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::CancelWork); }, 13)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([this, WorkActive] { return Player.IsValid() && Player->IsNearShop() && !WorkActive() ? EVisibility::Visible : EVisibility::Collapsed; },
						[this] { return Player.IsValid() && Player->IsShopOpen() ? FString(TEXT("收起商店 · F")) : FString(TEXT("打开商店 · 点击建筑 / E / F")); },
						[this] { if (Player.IsValid()) Player->ToggleShop(); })
				];
		}

		TSharedRef<SWidget> BagPanel()
		{
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			for (int32 i = 0; i < TownEconomyRules::NumItems; ++i)
			{
				const ETownItem Item = static_cast<ETownItem>(i);
				Rows->AddSlot().AutoHeight().Padding(0,1)
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TownEconomyRules::Def(Item).Name,13)]
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this, Item] { return FText::FromString(FString::Printf(TEXT("× %d"), ItemCount(Item))); })
					]
				];
			}
			return SNew(SBorder).BorderImage(&Plate).Padding(15)
			.Visibility_Lambda([this] { return Player.IsValid() && Player->IsBagOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(308)
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().Padding(4,0,3,8)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("我的背包 · 农渔获与食品"),15)]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda([this] { if (Player.IsValid()) Player->ToggleBag(); return FReply::Handled(); }).ContentPadding(FMargin(8,2))[Text(TEXT("×"),14)]]
					]
					+SVerticalBox::Slot().AutoHeight()[Rows]
					+SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[Text(TEXT("水稻、普通鱼可在商店出售；食品仅可购买持有，暂不可食用"),11)]
				]
			];
		}

		TSharedRef<SWidget> ShopTabButton(const FString& Caption, int32 Page)
		{
			return SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(14,6))
				.OnClicked_Lambda([this, Page] { if (Player.IsValid()) Player->SetShopPage(Page); return FReply::Handled(); })
				[
					SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this, Caption, Page] {
						if (!Player.IsValid()) return FText::FromString(Caption);
						return FText::FromString((Player->GetShopPage() == Page ? FString(TEXT("● ")) : FString()) + Caption);
					})
				];
		}

		TSharedRef<SWidget> BuyRow(ETownItem Item, ETownEconomyAction BuyAction)
		{
			return SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this, Item] {
						return FText::FromString(FString::Printf(TEXT("%s  %d金  ·  持有 ×%d"), TownEconomyRules::Def(Item).Name, TownEconomyRules::Def(Item).BuyPrice, ItemCount(Item)));
					})
				]
				+SHorizontalBox::Slot().AutoWidth()
				[
					ActionButton(FString::Printf(TEXT("买1 · %d金"), TownEconomyRules::Def(Item).BuyPrice), [this, BuyAction] { if (Player.IsValid()) Player->BeginEconomyAction(BuyAction); }, 12)
				];
		}

		TSharedRef<SWidget> SellRow(ETownItem Item, ETownEconomyAction SellAction)
		{
			return SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this, Item] {
						return FText::FromString(FString::Printf(TEXT("%s  ×%d  ·  收购价 %d金"), TownEconomyRules::Def(Item).Name, ItemCount(Item), TownEconomyRules::Def(Item).SellPrice));
					})
				]
				+SHorizontalBox::Slot().AutoWidth()
				[
					ActionButton(FString::Printf(TEXT("卖1 · +%d金"), TownEconomyRules::Def(Item).SellPrice), [this, SellAction] { if (Player.IsValid()) Player->BeginEconomyAction(SellAction); }, 12)
				];
		}

		TSharedRef<SWidget> ShopPanel()
		{
			const FLinearColor SubInk = FColor::FromHex(TEXT("8A5B20"));
			auto PageVisible = [this](int32 Page) { return Player.IsValid() && Player->IsShopOpen() && Player->GetShopPage() == Page ? EVisibility::Visible : EVisibility::Collapsed; };
			return SNew(SBorder).BorderImage(&Plate).Padding(16)
			.Visibility_Lambda([this] { return Player.IsValid() && Player->IsShopOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(425)
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().Padding(4,0,3,4)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("中心商店 · 丰饶铺"),17)]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,10,0)
						[
							SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("金币 %d"), Player.IsValid() ? Player->GetEconomyView().Coins : 0)); })
						]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda([this] { if (Player.IsValid()) Player->ToggleShop(); return FReply::Handled(); }).ContentPadding(FMargin(8,2))[Text(TEXT("×"),14)]]
					]
					// Top-level page switch: purchase (ordinary + premium) versus selling produce.
					+SVerticalBox::Slot().AutoHeight().Padding(0,2,0,3)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)
						[
							SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(16,7))
							.OnClicked_Lambda([this] { if (Player.IsValid() && Player->GetShopPage() == 2) Player->SetShopPage(0); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Pine).Text_Lambda([this] {
									return FText::FromString(Player.IsValid() && Player->GetShopPage() != 2 ? FString(TEXT("● 购买")) : FString(TEXT("购买")));
								})
							]
						]
						+SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)
						[
							SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(16,7))
							.OnClicked_Lambda([this] { if (Player.IsValid()) Player->SetShopPage(2); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Pine).Text_Lambda([this] {
									return FText::FromString(Player.IsValid() && Player->GetShopPage() == 2 ? FString(TEXT("● 出售")) : FString(TEXT("出售")));
								})
							]
						]
					]
					+SVerticalBox::Slot().AutoHeight().Padding(0,1,0,3)
					[
						SNew(SHorizontalBox)
						.Visibility_Lambda([this] { return Player.IsValid() && Player->GetShopPage() < 2 ? EVisibility::Visible : EVisibility::Collapsed; })
						+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[ShopTabButton(TEXT("普通食品"), 0)]
						+SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[ShopTabButton(TEXT("高级食品"), 1)]
					]
					// Purchase page: ordinary foods.
					+SVerticalBox::Slot().AutoHeight()
					[
						SNew(SVerticalBox).Visibility_Lambda([this, PageVisible] { return PageVisible(0); })
						+SVerticalBox::Slot().AutoHeight().Padding(2,4,0,2)[Text(TEXT("普通食品 · 每次购买1份 · 无限供应"),12,SubInk)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[BuyRow(ETownItem::RiceBall, ETownEconomyAction::BuyRiceBall)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[BuyRow(ETownItem::Bread, ETownEconomyAction::BuyBread)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[BuyRow(ETownItem::CornSoup, ETownEconomyAction::BuyCornSoup)]
						+SVerticalBox::Slot().AutoHeight().Padding(2,6,0,0)[Text(TEXT("饭团6金 · 面包8金 · 玉米浓汤10金　｜　仅持有，暂不可食用"),11)]
					]
					// Purchase page: premium foods.
					+SVerticalBox::Slot().AutoHeight()
					[
						SNew(SVerticalBox).Visibility_Lambda([this, PageVisible] { return PageVisible(1); })
						+SVerticalBox::Slot().AutoHeight().Padding(2,4,0,2)[Text(TEXT("高级食品 · 每次购买1份 · 无限供应"),12,SubInk)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[BuyRow(ETownItem::CreamCake, ETownEconomyAction::BuyCreamCake)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[BuyRow(ETownItem::HoneyRoastMeat, ETownEconomyAction::BuyHoneyRoastMeat)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[BuyRow(ETownItem::PanSearedFishSteak, ETownEconomyAction::BuyPanSearedFishSteak)]
						+SVerticalBox::Slot().AutoHeight().Padding(2,6,0,0)[Text(TEXT("奶油蛋糕24 · 蜂蜜烤肉32 · 香煎鱼排40金　｜　仅持有，不可食用"),11)]
					]
					// Selling page: only the two player-produced goods convert to coins.
					+SVerticalBox::Slot().AutoHeight()
					[
						SNew(SVerticalBox).Visibility_Lambda([this, PageVisible] { return PageVisible(2); })
						+SVerticalBox::Slot().AutoHeight().Padding(2,4,0,2)[Text(TEXT("出售农渔获 · 每次出售1份 · 不限收购量"),12,SubInk)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[SellRow(ETownItem::Rice, ETownEconomyAction::SellRice)]
						+SVerticalBox::Slot().AutoHeight().Padding(0,2)[SellRow(ETownItem::PlainFish, ETownEconomyAction::SellPlainFish)]
						+SVerticalBox::Slot().AutoHeight().Padding(2,6,0,0)[Text(TEXT("水稻6金/份 · 普通鱼5金/条　｜　食品不回收；出售即时到账"),11)]
					]
				]
			];
		}

		TSharedRef<SWidget> Inventory()
		{
			auto Toggle = [this] {
				if (Player.IsValid()) Player->ToggleBag();
				return FReply::Handled();
			};
			return SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0,0,0,10)
			[
				ShopPanel()
			]
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0,0,0,10)
			[
				BagPanel()
			]
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,4).VAlign(VAlign_Bottom)
				[
					SNew(SBorder).BorderImage(&Plate).Padding(11,4).Visibility(EVisibility::HitTestInvisible)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().AutoWidth()[Icon(Coin,37)]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(7,0)
						[SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Pine).Text_Lambda([this] {
							return FText::AsNumber(Player.IsValid() ? Player->GetEconomyView().Coins : 0);
						})]
					]
				]
				+SHorizontalBox::Slot().AutoWidth()
				.Padding(0,0,8,0)
				[
					SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(14,7)).OnClicked_Lambda([this] { if (Player.IsValid()) Player->ToggleShop(); return FReply::Handled(); })
					.Visibility_Lambda([this] { return Player.IsValid() && Player->IsNearShop() ? EVisibility::Visible : EVisibility::Collapsed; })
					.ToolTipText(FText::FromString(TEXT("中心商店：走近后点击建筑，或按 E/F 打开；分页购买食品或出售农渔获")))
					[
						SNew(SVerticalBox)
						+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,8,0,4)[Text(TEXT("商"),26,Toast)]
						+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("商店"),14)]
					]
				]
				+SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(14,7)).OnClicked_Lambda(Toggle)
					.ToolTipText(FText::FromString(TEXT("打开或关闭背包 (B)")))
					[
						SNew(SVerticalBox)
						+SVerticalBox::Slot().AutoHeight()[Icon(Bag,59)]
						+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[Text(TEXT("背包"),14)]
					]
				]
			];
		}
	};
}

void ATownPlayerController::ShowGame()
{
	bInTown = true;
	RemovePanel();
	if (LobbyCamera.IsValid()) LobbyCamera->Destroy();
	SetViewTarget(GetPawn());
	// P13 local clean review: keep the normal follow camera/pawn, but never build the regular HUD/Shop Slate widgets.
	// Gameplay state, input bindings and server RPCs are untouched. Without these flags the original UI path below is used.
	if (bTileInspect || bTileSurvey)
	{
		IconSheet = nullptr;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=HUD_SUPPRESSED mode=%s panelCreated=0"), bTileInspect ? TEXT("INSPECT") : TEXT("SURVEY"));
		return;
	}
	IconSheet = LoadObject<UTexture2D>(nullptr, TEXT("/Game/AITown/UI/TownIcons.TownIcons"));
	Panel = SNew(TownPlay::STownPlayUI, this, IconSheet.Get());
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(Panel.ToSharedRef(), 10);
}
