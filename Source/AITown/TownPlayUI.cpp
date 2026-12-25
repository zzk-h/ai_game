#include "TownPlayerController.h"
#include "TownGameState.h"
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
						SNew(SBorder).BorderImage(&Hint).Padding(22,10).Visibility(EVisibility::HitTestInvisible)
						[Text(TEXT("左键点击地面移动"),13,Ivory)]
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

		TSharedRef<SWidget> Inventory()
		{
			TSharedRef<SVerticalBox> Slots = SNew(SVerticalBox);
			for (int Y=0; Y<2; ++Y)
			{
				auto Row = SNew(SHorizontalBox);
				for (int X=0; X<4; ++X)
				{
					Row->AddSlot().AutoWidth().Padding(3)
					[SNew(SBox).WidthOverride(48).HeightOverride(48)[SNew(SBorder).BorderImage(&Track)]];
				}
				Slots->AddSlot().AutoHeight()[Row];
			}
			auto Toggle = [this] {
				if (Player.IsValid()) Player->ToggleBag();
				return FReply::Handled();
			};
			return SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0,0,0,10)
			[
				SNew(SBorder).BorderImage(&Plate).Padding(15)
				.Visibility_Lambda([this] { return Player.IsValid() && Player->IsBagOpen() ?
					EVisibility::Visible : EVisibility::Collapsed; })
				.OnMouseButtonDown_Lambda([](const FGeometry&,const FPointerEvent&) { return FReply::Handled(); })
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().Padding(4,0,3,8)
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("我的背包"),15)]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda(Toggle).ContentPadding(FMargin(8,2))[Text(TEXT("×"),14)]]
					]
					+SVerticalBox::Slot().AutoHeight()[Slots]
					+SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0).HAlign(HAlign_Center)[Text(TEXT("背包里还没有物品"),11)]
				]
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
							return FText::AsNumber(Player.IsValid() ? Player->GetVitals().Coins : 0);
						})]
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
