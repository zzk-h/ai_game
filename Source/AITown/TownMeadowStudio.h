#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class ATownMeadowLayer;

/**
 * P12 Art Studio - client-local PCG style art-tuning debug panel for the meadow sample.
 *
 * Opt-in only: ATownMeadowLayer creates this widget when the client was started with `-TownArtStudio`.
 * It is a debugging overlay for the project owner/art tuning, not player UI, not replicated, and it never writes
 * gameplay/economy state. Sliders call the owning ATownMeadowLayer setters, which update CVars/MIDs or debounce a
 * deterministic HISM rebuild. F8 collapses / expands the whole overlay (handled by ATownPlayerController).
 */
class STownMeadowStudioPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STownMeadowStudioPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ATownMeadowLayer>, Layer)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeSliderRow(const FString& Label, TFunction<float()> Get, TFunction<void(float)> Set, float Min, float Max, TFunction<FString()> Format);
	TSharedRef<SWidget> MakeSection(const FString& Title);
	TSharedRef<SWidget> MakeButton(const FString& Label, TFunction<void()> OnClick, TFunction<FLinearColor()> Tint = nullptr);
	TSharedRef<SWidget> MakeButtonRow(const TArray<FString>& Labels, const TArray<TFunction<void()>>& OnClicks, TFunction<int32()> ActiveIndex = nullptr);

	TWeakObjectPtr<ATownMeadowLayer> Layer;
};
