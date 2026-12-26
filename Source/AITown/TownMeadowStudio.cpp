#include "TownMeadowStudio.h"
#include "TownMeadowLayer.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor GStudioInk(0.965f, 0.94f, 0.83f, 1.0f);
	const FLinearColor GStudioAccent(0.77f, 0.90f, 0.50f, 1.0f);
	const FLinearColor GStudioMuted(0.64f, 0.69f, 0.58f, 1.0f);
	const FLinearColor GStudioButton(0.80f, 0.80f, 0.76f, 1.0f);
	const FLinearColor GStudioButtonActive(0.72f, 0.86f, 0.45f, 1.0f);
	const FLinearColor GStudioTextDark(0.045f, 0.07f, 0.045f, 1.0f);

	FSlateFontInfo StudioFont(int Size, const TCHAR* Weight = TEXT("Regular"))
	{
		return FCoreStyle::GetDefaultFontStyle(Weight, Size);
	}

	const FSlateRoundedBoxBrush& PanelBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(0.030f, 0.048f, 0.036f, 0.945f), 10.0f, FLinearColor(0.43f, 0.55f, 0.30f, 0.95f), 1.2f);
		return Brush;
	}

	const FSlateRoundedBoxBrush& PillBrush()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(0.11f, 0.15f, 0.10f, 0.95f), 5.0f, FLinearColor(0.30f, 0.38f, 0.24f, 0.9f), 1.0f);
		return Brush;
	}

	const FButtonStyle& StudioButtonStyle()
	{
		static const FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.84f, 0.86f, 0.78f, 1.0f), 4.0f, FLinearColor(0.48f, 0.56f, 0.36f, 1.0f), 1.0f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.95f, 0.96f, 0.86f, 1.0f), 4.0f, FLinearColor(0.62f, 0.72f, 0.42f, 1.0f), 1.0f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.66f, 0.76f, 0.46f, 1.0f), 4.0f, FLinearColor(0.40f, 0.48f, 0.30f, 1.0f), 1.0f))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.46f, 0.48f, 0.44f, 1.0f), 4.0f, FLinearColor(0.32f, 0.34f, 0.30f, 1.0f), 1.0f))
			.SetNormalPadding(FMargin(2.0f, 1.0f));
		return Style;
	}

	template <typename FnType>
	float StudioSafe(ATownMeadowLayer* L, FnType FnOp)
	{
		return L ? FnOp(L) : 0.0f;
	}
}

TSharedRef<SWidget> STownMeadowStudioPanel::MakeSliderRow(const FString& Label, TFunction<float()> Get, TFunction<void(float)> Set, float Min, float Max, TFunction<FString()> Format)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(102.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(StudioFont(9))
				.ColorAndOpacity(FSlateColor(GStudioInk))
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(FMargin(4.0f, 0.0f))
		[
			SNew(SSlider)
			.Value(TAttribute<float>::CreateLambda([Get]() { return Get(); }))
			.MinValue(Min)
			.MaxValue(Max)
			.SliderBarColor(FSlateColor(FLinearColor(0.16f, 0.22f, 0.15f, 1.0f)))
			.SliderHandleColor(FSlateColor(FLinearColor(0.80f, 0.91f, 0.52f, 1.0f)))
			.OnValueChanged_Lambda([Set](float NewValue) { Set(NewValue); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(64.0f).HAlign(HAlign_Right)
			[
				SNew(STextBlock)
				.Text(TAttribute<FText>::CreateLambda([Format]() { return FText::FromString(Format()); }))
				.Font(StudioFont(9))
				.ColorAndOpacity(FSlateColor(GStudioAccent))
			]
		];
}

TSharedRef<SWidget> STownMeadowStudioPanel::MakeSection(const FString& Title)
{
	return SNew(SBorder)
		.BorderImage(&PillBrush())
		.Padding(FMargin(7.0f, 3.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(Title))
			.Font(StudioFont(10, TEXT("Bold")))
			.ColorAndOpacity(FSlateColor(GStudioAccent))
		];
}

TSharedRef<SWidget> STownMeadowStudioPanel::MakeButton(const FString& Label, TFunction<void()> OnClick, TFunction<FLinearColor()> Tint)
{
	return SNew(SButton)
		.ButtonStyle(&StudioButtonStyle())
		.ButtonColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([Tint]() { return FSlateColor(Tint ? Tint() : FLinearColor::White); }))
		.ContentPadding(FMargin(6.0f, 3.0f))
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.Font(StudioFont(9, TEXT("Bold")))
			.ColorAndOpacity(FSlateColor(GStudioTextDark))
		];
}

TSharedRef<SWidget> STownMeadowStudioPanel::MakeButtonRow(const TArray<FString>& Labels, const TArray<TFunction<void()>>& OnClicks, TFunction<int32()> ActiveIndex)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 i = 0; i < Labels.Num(); ++i)
	{
		const TFunction<void()> Click = OnClicks.IsValidIndex(i) ? OnClicks[i] : TFunction<void()>();
		auto Tint = [ActiveIndex, i]() -> FLinearColor
		{
			if (ActiveIndex && ActiveIndex() == i) return FLinearColor(0.74f, 0.93f, 0.48f, 1.0f);
			return FLinearColor::White;
		};
		Row->AddSlot().FillWidth(1.0f).Padding(FMargin(i == 0 ? 0.0f : 3.0f, 0.0f, 0.0f, 0.0f))
		[
			MakeButton(Labels[i], Click, Tint)
		];
	}
	return Row;
}

void STownMeadowStudioPanel::Construct(const FArguments& InArgs)
{
	Layer = InArgs._Layer;

	auto GetLayer = [Weak = Layer]() -> ATownMeadowLayer* { return Weak.Get(); };

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	auto Add = [&Body](TSharedRef<SWidget> W, float Top = 3.0f)
	{
		Body->AddSlot().AutoHeight().Padding(FMargin(0.0f, Top, 0.0f, 0.0f))[W];
	};
	auto AddSection = [&](const FString& Title)
	{
		Body->AddSlot().AutoHeight().Padding(FMargin(0.0f, 7.0f, 0.0f, 2.0f))[MakeSection(Title)];
	};

	// ---- ① density & shape -------------------------------------------------------------
	AddSection(TEXT("① 生成 · 密度与尺度"));
	Add(MakeSliderRow(TEXT("草簇间距"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetSpacingCm(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetSpacingCm(V); }, 9.0f, 36.0f, [GetLayer]() { return FString::Printf(TEXT("%.1f cm"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetSpacingCm(); })); }));
	Add(MakeSliderRow(TEXT("高度抖动"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetHeightJitter(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetHeightJitter(V); }, 0.0f, 0.55f, [GetLayer]() { return FString::Printf(TEXT("±%.0f%%"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetHeightJitter(); }) * 100.0f); }));
	Add(MakeSliderRow(TEXT("宽度抖动"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetWidthJitter(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetWidthJitter(V); }, 0.0f, 0.40f, [GetLayer]() { return FString::Printf(TEXT("±%.0f%%"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetWidthJitter(); }) * 100.0f); }));
	Add(MakeSliderRow(TEXT("野花频率"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetFlowerFrequency(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetFlowerFrequency(V); }, 0.0f, 0.30f, [GetLayer]() { return FString::Printf(TEXT("%.1f%%"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetFlowerFrequency(); }) * 100.0f); }));
	Add(MakeSliderRow(TEXT("路缘退让"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetSetbackCm(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetSetbackCm(V); }, 0.0f, 60.0f, [GetLayer]() { return FString::Printf(TEXT("%.0f cm"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetSetbackCm(); })); }));

	// ---- ② palette mix -----------------------------------------------------------------
	AddSection(TEXT("② 色区占比 · 相对权重"));
	Add(MakeSliderRow(TEXT("亮绿 meadow"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetPaletteMix(TEXT("meadow")); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetPaletteMix(TEXT("meadow"), V); }, 0.0f, 1.4f, [GetLayer]() { return FString::Printf(TEXT("%.2f"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetPaletteMix(TEXT("meadow")); })); }));
	Add(MakeSliderRow(TEXT("深绿 shade"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetPaletteMix(TEXT("shade")); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetPaletteMix(TEXT("shade"), V); }, 0.0f, 1.0f, [GetLayer]() { return FString::Printf(TEXT("%.2f"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetPaletteMix(TEXT("shade")); })); }));
	Add(MakeSliderRow(TEXT("干草 dry"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetPaletteMix(TEXT("dry")); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetPaletteMix(TEXT("dry"), V); }, 0.0f, 1.0f, [GetLayer]() { return FString::Printf(TEXT("%.2f"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetPaletteMix(TEXT("dry")); })); }));

	// ---- ③ tier + colour preset --------------------------------------------------------
	AddSection(TEXT("③ 密度档位 / 配色预设"));
	{
		TArray<FString> Labels = {TEXT("低 low"), TEXT("中 medium"), TEXT("高 high")};
		TArray<TFunction<void()>> Clicks;
		for (const TCHAR* Tier : {TEXT("low"), TEXT("medium"), TEXT("high")})
		{
			const FString TierName(Tier);
			Clicks.Add([GetLayer, TierName]() { if (ATownMeadowLayer* L = GetLayer()) L->SetDensityTier(TierName); });
		}
		Add(MakeButtonRow(Labels, Clicks, [GetLayer]() -> int32
		{
			ATownMeadowLayer* L = GetLayer();
			if (!L) return -1;
			if (L->GetDensityTier() == TEXT("low")) return 0;
			if (L->GetDensityTier() == TEXT("medium")) return 1;
			if (L->GetDensityTier() == TEXT("high")) return 2;
			return -1;
		}));
	}
	{
		TArray<FString> Labels = {TEXT("default 亮绿"), TEXT("golden 暖金"), TEXT("lush 冷绿")};
		TArray<FString> PresetNames = {TEXT("default"), TEXT("golden"), TEXT("lush")};
		TArray<TFunction<void()>> Clicks;
		for (const FString& Name : PresetNames)
		{
			Clicks.Add([GetLayer, Name]() { if (ATownMeadowLayer* L = GetLayer()) L->SetPalettePreset(Name); });
		}
		Add(MakeButtonRow(Labels, Clicks, [GetLayer]() -> int32
		{
			ATownMeadowLayer* L = GetLayer();
			if (!L) return -1;
			if (L->GetPalettePreset() == TEXT("default")) return 0;
			if (L->GetPalettePreset() == TEXT("golden")) return 1;
			if (L->GetPalettePreset() == TEXT("lush")) return 2;
			return -1;
		}), 5.0f);
	}

	// ---- ④ species groups inside selected palette --------------------------------------
	AddSection(TEXT("④ 草种群落 · 选色区后调三组占比"));
	{
		TArray<FString> Labels = {TEXT("亮绿区"), TEXT("深绿区"), TEXT("干草区")};
		TArray<TFunction<void()>> Clicks;
		for (int32 i = 0; i < 3; ++i) Clicks.Add([GetLayer, i]() { if (ATownMeadowLayer* L = GetLayer()) L->StudioSelectPalette(i); });
		Add(MakeButtonRow(Labels, Clicks, [GetLayer]() -> int32 { ATownMeadowLayer* L = GetLayer(); return L ? L->StudioGetSelectedPalette() : -1; }));
	}
	auto GroupRow = [&](const FString& Label, int32 Group)
	{
		const auto Getter = [GetLayer, Group]() { ATownMeadowLayer* L = GetLayer(); return L ? L->StudioGetGroupWeight(L->StudioGetSelectedPalette(), Group) : 0.0f; };
		const auto Setter = [GetLayer, Group](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetGroupWeight(L->StudioGetSelectedPalette(), Group, V); };
		Add(MakeSliderRow(Label, Getter, Setter, 0.0f, 1.5f, [Getter]() { return FString::Printf(TEXT("%.2f"), Getter()); }));
	};
	GroupRow(TEXT("矮草 Short*"), 0);
	GroupRow(TEXT("丰茂 Lush*"), 1);
	GroupRow(TEXT("干草 Dry*"), 2);

	// ---- ⑤ wind & brightness ------------------------------------------------------------
	AddSection(TEXT("⑤ 风与亮度"));
	Add(MakeSliderRow(TEXT("风强"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetWindStrength(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->SetWindStrength(V); }, 0.0f, 4.0f, [GetLayer]() { return FString::Printf(TEXT("%.2f"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetWindStrength(); })); }));
	Add(MakeSliderRow(TEXT("风速"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetWindSpeed(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->SetWindSpeed(V); }, 0.0f, 3.0f, [GetLayer]() { return FString::Printf(TEXT("%.2f"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetWindSpeed(); })); }));
	Add(MakeSliderRow(TEXT("风向 °"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetWindDirectionDeg(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->SetWindDirectionDeg(V); }, 0.0f, 360.0f, [GetLayer]() { return FString::Printf(TEXT("%.0f°"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetWindDirectionDeg(); })); }));
	Add(MakeSliderRow(TEXT("亮度"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetBrightness(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->SetBrightness(V); }, 0.5f, 1.8f, [GetLayer]() { return FString::Printf(TEXT("%.2f"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->GetBrightness(); })); }));

	// ---- ⑥ brush ------------------------------------------------------------------------
	AddSection(TEXT("⑥ 笔刷 · 开启后在地面按住左键拖动"));
	{
		TArray<FString> Labels = {TEXT("关"), TEXT("加草"), TEXT("擦草")};
		TArray<TFunction<void()>> Clicks;
		for (int32 i = 0; i < 3; ++i) Clicks.Add([GetLayer, i]() { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetBrushMode(i); });
		Add(MakeButtonRow(Labels, Clicks, [GetLayer]() -> int32 { ATownMeadowLayer* L = GetLayer(); return L ? L->StudioGetBrushMode() : -1; }));
	}
	Add(MakeSliderRow(TEXT("笔刷半径"), [GetLayer]() { return StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetBrushRadius(); }); },
		[GetLayer](float V) { if (ATownMeadowLayer* L = GetLayer()) L->StudioSetBrushRadius(V); }, 15.0f, 70.0f, [GetLayer]() { return FString::Printf(TEXT("%.0f cm"), StudioSafe(GetLayer(), [](ATownMeadowLayer* L) { return L->StudioGetBrushRadius(); })); }));
	Add(MakeButtonRow({TEXT("清空全部笔触")}, {[GetLayer]() { if (ATownMeadowLayer* L = GetLayer()) L->StudioClearBrush(); }}, nullptr), 5.0f);

	// ---- ⑦ actions / status -------------------------------------------------------------
	AddSection(TEXT("⑦ 调参操作 · 只影响本客户端"));
	Add(MakeButtonRow({TEXT("还原 JSON 默认"), TEXT("导出当前调参")}, {
		[GetLayer]() { if (ATownMeadowLayer* L = GetLayer()) L->StudioResetDefaults(); },
		[GetLayer]() { if (ATownMeadowLayer* L = GetLayer()) L->StudioExportPreset(); } }));
	Add(SNew(SBorder)
		.BorderImage(&PanelBrush())
		.Padding(FMargin(7.0f, 5.0f))
		[
			SNew(STextBlock)
			.Text(TAttribute<FText>::CreateLambda([GetLayer]() { ATownMeadowLayer* L = GetLayer(); return FText::FromString(L ? L->GetStudioStatusText() : FString(TEXT("草甸层未就绪"))); }))
			.Font(StudioFont(8))
			.ColorAndOpacity(FSlateColor(GStudioMuted))
			.AutoWrapText(true)
		], 5.0f);

	// ---- root ---------------------------------------------------------------------------
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Fill).Padding(FMargin(8.0f, 8.0f, 0.0f, 10.0f))
		[
			SNew(SBox).WidthOverride(372.0f)
			[
				SNew(SBorder)
				.BorderImage(&PanelBrush())
				.Padding(FMargin(10.0f, 8.0f, 10.0f, 8.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("草甸 PCG 调试台")))
							.Font(StudioFont(13, TEXT("Bold")))
							.ColorAndOpacity(FSlateColor(GStudioInk))
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("Art Studio")))
							.Font(StudioFont(9, TEXT("Bold")))
							.ColorAndOpacity(FSlateColor(GStudioAccent))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 2.0f, 0.0f, 3.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("仅开发调试 · 不写地图/玩法 · F8 收起或展开")))
						.Font(StudioFont(8))
						.ColorAndOpacity(FSlateColor(GStudioMuted))
					]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							Body
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.0f, 4.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("间距↓更密 · 退让↑离路更远 · 改完自动重建 · 导出存 Saved/ArtStudio/")))
						.Font(StudioFont(8))
						.ColorAndOpacity(FSlateColor(GStudioMuted))
						.AutoWrapText(true)
					]
				]
			]
		]
	];
	// The overlay fills the viewport; let clicks outside the actual panel fall through to the game viewport (only the
	// panel's buttons / sliders are hit-testable). ToggleStudioPanel switches between this and Collapsed.
	SetVisibility(EVisibility::SelfHitTestInvisible);
}
