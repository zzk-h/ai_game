#include "Shared/Network/TownPlayerController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"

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
