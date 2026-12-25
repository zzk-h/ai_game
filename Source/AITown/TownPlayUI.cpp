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
			const int32 PlotIndex = Player->GetNearestPlot();
			if (PlotIndex != INDEX_NONE && GS && GS->GetEconomyWorldView().Plots.IsValidIndex(PlotIndex))
			{
				const FTownPlotSnapshot& Plot = GS->GetEconomyWorldView().Plots[PlotIndex];
				if (Plot.Crop == ETownCropType::None)
				{
					return FString::Printf(TEXT("%d号田空着 · 按 E 播种当前种子（1 小麦 / 2 胡萝卜）"), PlotIndex + 1);
				}
				const bool bWheat = Plot.Crop == ETownCropType::Wheat;
				const int64 NowTick = GS->GetEstimatedServerTick();
				if (NowTick >= Plot.MatureTick)
				{
					return FString::Printf(TEXT("%d号田的%s成熟了！按 E 收获"), PlotIndex + 1, bWheat ? TEXT("小麦") : TEXT("胡萝卜"));
				}
				const float Progress = FMath::Clamp((NowTick - Plot.StartedTick) / float(FMath::Max(1, Plot.MatureTick - Plot.StartedTick)), 0.0f, 1.0f);
				return FString::Printf(TEXT("%d号田 · %s生长中 %d%% · 按 E 查看"), PlotIndex + 1, bWheat ? TEXT("小麦") : TEXT("胡萝卜"), FMath::RoundToInt(Progress * 100.0f));
			}
			const int32 Spot = Player->GetNearestFishingSpot();
			if (Spot != INDEX_NONE)
			{
				switch (Player->GetEconomyView().FishingPhase)
				{
				case ETownFishingPhase::Idle: return FString::Printf(TEXT("%s · 按 E 或按钮抛竿"), Spot == 0 ? TEXT("西桥钓点") : TEXT("南岸钓点"));
				case ETownFishingPhase::Waiting: return FString(TEXT("浮漂安静漂着…鱼咬钩时按钮会亮起"));
				case ETownFishingPhase::Biting: return FString(TEXT("鱼咬钩了！快按 E 或点“收竿”"));
				default: return FString(TEXT("鱼竿休息中…稍等片刻又能抛竿"));
				}
			}
			if (Player->IsNearShop())
			{
				return FString(TEXT("中心商店 · 按 F 或点“商店”买卖"));
			}
			return FString(TEXT("左键点击地面移动 · 去找农田、湖岸或中心商店"));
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
			// Slate builds this widget once. Every button is therefore persistent and
			// decides visibility/caption dynamically from replicated/local context;
			// callbacks re-read the current nearest plot/spot when clicked.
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
			auto PlotState = [this]() -> const FTownPlotSnapshot*
			{
				if (!Player.IsValid()) return nullptr;
				const int32 Index = Player->GetNearestPlot();
				const auto* GS = Cast<ATownGameState>(Player->GetWorld()->GetGameState());
				return GS && GS->GetEconomyWorldView().Plots.IsValidIndex(Index) ? &GS->GetEconomyWorldView().Plots[Index] : nullptr;
			};
			auto EmptyPlot = [PlotState]() { const FTownPlotSnapshot* P = PlotState(); return P && P->Crop == ETownCropType::None; };
			auto MaturePlot = [this, PlotState]() { const FTownPlotSnapshot* P = PlotState(); const auto* GS = Player.IsValid() ? Cast<ATownGameState>(Player->GetWorld()->GetGameState()) : nullptr; return P && GS && P->Crop != ETownCropType::None && GS->GetEstimatedServerTick() >= P->MatureTick; };
			auto Fishing = [this](ETownFishingPhase Phase) { return Player.IsValid() && Player->GetNearestFishingSpot() != INDEX_NONE && Player->GetEconomyView().FishingPhase == Phase; };
			return SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([EmptyPlot] { return EmptyPlot() ? EVisibility::Visible : EVisibility::Collapsed; },
						[this] { return FString::Printf(TEXT("播种小麦 ×1 · 库存%d"), ItemCount(ETownItem::WheatSeed)); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::PlantWheat, Player->GetNearestPlot()); })
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([EmptyPlot] { return EmptyPlot() ? EVisibility::Visible : EVisibility::Collapsed; },
						[this] { return FString::Printf(TEXT("播种胡萝卜 ×1 · 库存%d"), ItemCount(ETownItem::CarrotSeed)); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::PlantCarrot, Player->GetNearestPlot()); })
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([MaturePlot] { return MaturePlot() ? EVisibility::Visible : EVisibility::Collapsed; },
						[PlotState]() { const FTownPlotSnapshot* P = PlotState(); const bool bWheat = P && P->Crop == ETownCropType::Wheat; return FString::Printf(TEXT("收获%s +%d · E"), bWheat ? TEXT("小麦") : TEXT("胡萝卜"), bWheat ? TownEconomyRules::WheatYield : TownEconomyRules::CarrotYield); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::Harvest, Player->GetNearestPlot()); }, 14)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([Fishing] { return Fishing(ETownFishingPhase::Idle) ? EVisibility::Visible : EVisibility::Collapsed; },
						[] { return FString(TEXT("抛竿 · E")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::CastLine, Player->GetNearestFishingSpot()); }, 14)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([Fishing] { return Fishing(ETownFishingPhase::Biting) ? EVisibility::Visible : EVisibility::Collapsed; },
						[] { return FString(TEXT("收竿！· E")); },
						[this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::Reel); }, 16)
				]
				+SHorizontalBox::Slot().AutoWidth().Padding(4,0)
				[
					Dyn([this] { return Player.IsValid() && Player->IsNearShop() ? EVisibility::Visible : EVisibility::Collapsed; },
						[this] { return Player.IsValid() && Player->IsShopOpen() ? FString(TEXT("收起商店 · F")) : FString(TEXT("打开商店 · F")); },
						[this] { if (Player.IsValid()) Player->ToggleShop(); })
				];
		}

		TSharedRef<SWidget> BagPanel()
		{
			TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
			for (int32 i = 0; i < TownEconomyRules::NumItems; ++i)
			{
				const ETownItem Item = static_cast<ETownItem>(i);
				Rows->AddSlot().AutoHeight().Padding(0,2)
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
				SNew(SBox).WidthOverride(292)
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().Padding(4,0,3,8)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("我的背包"),15)]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda([this] { if (Player.IsValid()) Player->ToggleBag(); return FReply::Handled(); }).ContentPadding(FMargin(8,2))[Text(TEXT("×"),14)]]
					]
					+SVerticalBox::Slot().AutoHeight()[Rows]
					+SVerticalBox::Slot().AutoHeight().Padding(0,9,0,0)[Text(TEXT("种子可播到农田；收成与渔获可在商店出售"),11)]
				]
			];
		}

		TSharedRef<SWidget> SellRow(ETownItem Item, ETownEconomyAction SellAction)
		{
			return SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this, Item] {
						return FText::FromString(FString::Printf(TEXT("%s ×%d"), TownEconomyRules::Def(Item).Name, ItemCount(Item)));
					})
				]
				+SHorizontalBox::Slot().AutoWidth()
				[
					ActionButton(FString::Printf(TEXT("卖1 +%d金"), TownEconomyRules::Def(Item).SellPrice), [this, SellAction] { if (Player.IsValid()) Player->BeginEconomyAction(SellAction); }, 12)
				];
		}

		TSharedRef<SWidget> ShopPanel()
		{
			return SNew(SBorder).BorderImage(&Plate).Padding(15)
			.Visibility_Lambda([this] { return Player.IsValid() && Player->IsShopOpen() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
			[
				SNew(SBox).WidthOverride(300)
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().Padding(4,0,3,6)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("中心商店 · 丰饶铺"),15)]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda([this] { if (Player.IsValid()) Player->ToggleShop(); return FReply::Handled(); }).ContentPadding(FMargin(8,2))[Text(TEXT("×"),14)]]
					]
					+SVerticalBox::Slot().AutoHeight().Padding(0,2)[Text(TEXT("买种子 · 无限供应"),12,Toast)]
					+SVerticalBox::Slot().AutoHeight().Padding(0,3)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)
						[ActionButton(TEXT("小麦种子 3金"), [this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::BuyWheatSeed); }, 12)]
						+SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)
						[ActionButton(TEXT("胡萝卜种子 5金"), [this] { if (Player.IsValid()) Player->BeginEconomyAction(ETownEconomyAction::BuyCarrotSeed); }, 12)]
					]
					+SVerticalBox::Slot().AutoHeight().Padding(0,7,0,2)[Text(TEXT("卖农渔获 · 每次1份"),12,Toast)]
					+SVerticalBox::Slot().AutoHeight()[SellRow(ETownItem::Wheat, ETownEconomyAction::SellWheat)]
					+SVerticalBox::Slot().AutoHeight()[SellRow(ETownItem::Carrot, ETownEconomyAction::SellCarrot)]
					+SVerticalBox::Slot().AutoHeight()[SellRow(ETownItem::Crucian, ETownEconomyAction::SellCrucian)]
					+SVerticalBox::Slot().AutoHeight()[SellRow(ETownItem::Carp, ETownEconomyAction::SellCarp)]
					+SVerticalBox::Slot().AutoHeight()[SellRow(ETownItem::GoldenFish, ETownEconomyAction::SellGoldenFish)]
					+SVerticalBox::Slot().AutoHeight().Padding(0,7,0,0)[Text(TEXT("小麦/胡萝卜 6金 · 鲫鱼5 · 鲤鱼8 · 金鳞鱼20"),11)]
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
					.ToolTipText(FText::FromString(TEXT("中心商店：按 F 打开或关闭")))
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
	IconSheet = LoadObject<UTexture2D>(nullptr, TEXT("/Game/AITown/UI/TownIcons.TownIcons"));
	Panel = SNew(TownPlay::STownPlayUI, this, IconSheet.Get());
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(Panel.ToSharedRef(), 10);
}
