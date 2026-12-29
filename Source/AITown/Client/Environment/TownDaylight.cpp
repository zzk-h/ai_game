#include "Client/Environment/TownDaylight.h"
#include "Shared/Network/TownGameState.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace TownDaylight
{
	struct FKey
	{
		float Hour, Pitch, Yaw, Direct, Fill;
		FLinearColor SunColor, SkyColor;
	};

	// Same pose at 00 and 24. Keep the original meadow grade in the afternoon.
	const FKey Keys[] = {
		{ 0,   -44, -22, 1.92f, 2.70f, FLinearColor(FColor(148,195,255)), FLinearColor(FColor(145,178,255))},
		{ 5,   -35, -67, 1.75f, 2.70f, FLinearColor(FColor(161,191,255)), FLinearColor(FColor(151,174,255))},
		{ 6.5f,-25, -73, 3.65f, 3.25f, FLinearColor(FColor(255,190,142)), FLinearColor(FColor(220,218,255))},
		{ 8,   -33, -63, 4.35f, 3.40f, FLinearColor(FColor(255,221,174)), FLinearColor(FColor(245,244,255))},
		{12,   -64, -41, 4.70f, 3.55f, FLinearColor(FColor(255,248,224)), FLinearColor(FColor(240,248,255))},
		{15,   -43, -31, 4.45f, 3.45f, FLinearColor(FColor(255,227,187)), FLinearColor(FColor(255,247,234))},
		{18,   -25,   3, 4.20f, 3.35f, FLinearColor(FColor(255,188,123)), FLinearColor(FColor(236,223,253))},
		{19.5f,-29,  10, 2.40f, 2.90f, FLinearColor(FColor(212,181,226)), FLinearColor(FColor(156,172,255))},
		{21,   -41,   2, 2.00f, 2.70f, FLinearColor(FColor(155,192,255)), FLinearColor(FColor(140,171,255))},
		{24,   -44, -22, 1.92f, 2.70f, FLinearColor(FColor(148,195,255)), FLinearColor(FColor(145,178,255))}
	};

	FKey Sample(float Hour)
	{
		int32 Index = 1;
		while (Index < UE_ARRAY_COUNT(Keys)-1 && Hour > Keys[Index].Hour) ++Index;
		const auto& A = Keys[Index-1];
		const auto& B = Keys[Index];
		const float T = (Hour-A.Hour)/(B.Hour-A.Hour);
		return {Hour, FMath::Lerp(A.Pitch,B.Pitch,T), FMath::Lerp(A.Yaw,B.Yaw,T),
			FMath::Lerp(A.Direct,B.Direct,T), FMath::Lerp(A.Fill,B.Fill,T),
			FMath::Lerp(A.SunColor,B.SunColor,T), FMath::Lerp(A.SkyColor,B.SkyColor,T)};
	}
}

FTownDaylight::FTownDaylight(UWorld& World)
{
	for (TActorIterator<ADirectionalLight> It(&World); It; ++It)
	{
		Sun = It->FindComponentByClass<UDirectionalLightComponent>();
		break;
	}
	for (TActorIterator<ASkyLight> It(&World); It; ++It)
	{
		Sky = It->FindComponentByClass<USkyLightComponent>();
		break;
	}
	for (TActorIterator<APostProcessVolume> It(&World); It; ++It)
	{
		if (!It->bUnbound) continue;
		Grade = *It;
		break;
	}
	UE_LOG(LogTemp, Display, TEXT("[TownLight] Sun=%d sky=%d grade=%d"), Sun.IsValid(), Sky.IsValid(), Grade.IsValid());
}

void FTownDaylight::Tick(UWorld& World, float DeltaSeconds)
{
	if (!Sun.IsValid() || !Sky.IsValid()) return;
	const auto* State = World.GetGameState<ATownGameState>();
	if (!State) return;
	const FTownTime Time = State->GetTownTime();
	if (!Time.IsReady()) return;

	Elapsed += DeltaSeconds;
	if (Elapsed < 0.05f) return;
	const float Step = Elapsed;
	Elapsed = 0;
	if (LastMinute != Time.TotalMinutes)
	{
		Blend = LastMinute < 0 ? 1.f : 0.f;
		LastMinute = Time.TotalMinutes;
	}
	else if (Blend >= 1.f) return;

	// Blend actual light parameters, so a GM jump never sweeps through a whole day.
	const float Alpha = FMath::Min(1.f, Step / FMath::Max(0.001f, .7f * (1.f-Blend)));
	Blend = FMath::Min(1.f, Blend + Step / .7f);
	const auto Key = TownDaylight::Sample(Time.Hour() + Time.Minute()/60.f);
	Sun->SetWorldRotation(FMath::Lerp(Sun->GetComponentRotation(), FRotator(Key.Pitch,Key.Yaw,0), Alpha));
	Sun->SetIntensity(FMath::Lerp(Sun->Intensity, Key.Direct, Alpha));
	Sky->SetIntensity(FMath::Lerp(Sky->Intensity, Key.Fill, Alpha));
	Sun->SetLightColor(FMath::Lerp(Sun->GetLightColor(), Key.SunColor, Alpha));
	Sky->SetLightColor(FMath::Lerp(Sky->GetLightColor(), Key.SkyColor, Alpha));
	if (Grade.IsValid())
	{
		// Cool shadow lift keeps the pawn legible under trees without flattening daylight.
		const float Night = 1.f - FMath::SmoothStep(2.0f, 3.7f, Sun->Intensity);
		auto& Settings = Grade->Settings;
		Settings.bOverride_ColorOffset = Night > 0;
		Settings.ColorOffset = FVector4(.006 * Night, .015 * Night, .046 * Night, 0);
	}
}
