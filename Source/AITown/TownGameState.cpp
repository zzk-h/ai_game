#include "TownGameState.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"

namespace
{
	struct FTownAtmosphereKey
	{
		float Hour;
		float SunIntensity;
		float SkyIntensity;
		uint8 R;
		uint8 G;
		uint8 B;
		float PitchOffset;
		float YawOffset;
	};

	// A stylized tabletop day. Hour 08:00 is exactly the approved warm
	// afternoon baseline; night is cool moonlight, not pitch black.
	const FTownAtmosphereKey GAtmosphereKeys[] = {
		{0.0f, 1.20f, 1.85f, 188, 206, 250, -8.0f, 10.0f},
		{5.0f, 1.40f, 1.70f, 190, 200, 245, 18.0f, -20.0f},
		{6.5f, 2.75f, 2.30f, 255, 218, 190, 18.0f, -18.0f},
		{8.0f, 4.10f, 2.85f, 255, 231, 197, 0.0f, 0.0f},
		{12.5f, 4.55f, 3.05f, 255, 246, 224, -20.0f, 18.0f},
		{16.5f, 4.30f, 2.90f, 255, 230, 195, -6.0f, 30.0f},
		{18.5f, 3.25f, 2.60f, 255, 215, 170, 9.0f, 45.0f},
		{20.5f, 1.90f, 1.85f, 255, 190, 170, 22.0f, 55.0f},
		{22.0f, 1.20f, 1.85f, 188, 206, 250, -8.0f, 10.0f},
		{24.0f, 1.20f, 1.85f, 188, 206, 250, -8.0f, 10.0f},
	};
}

ATownGameState::ATownGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = false;
	SetNetUpdateFrequency(20.0f);
	SetMinNetUpdateFrequency(10.0f);
}

void ATownGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownGameState, ClockSnapshot);
	DOREPLIFETIME(ATownGameState, EconomyWorldView);
}

void ATownGameState::ServerPublishClockSnapshot(const FTownClockSnapshot& InSnapshot)
{
	if (!HasAuthority())
	{
		return;
	}
	ClockSnapshot = InSnapshot;
	bHasClockSnapshot = true;
}

void ATownGameState::ServerPublishEconomySnapshot(const FTownEconomyWorldView& InView)
{
	if (!HasAuthority())
	{
		return;
	}
	EconomyWorldView = InView;
}

void ATownGameState::OnRep_EconomyWorldView()
{
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=WORLD_SYNC revision=%d plots=%d"), EconomyWorldView.Revision, EconomyWorldView.Plots.Num());
}

void ATownGameState::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority() && GetNetMode() != NM_DedicatedServer)
	{
		InitializeClientAtmosphere();
		SetActorTickEnabled(true);
	}
}

void ATownGameState::InitializeClientAtmosphere()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* Component = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			SunLight = Component;
			BaseSunRotation = It->GetActorRotation();
			break;
		}
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* Component = It->GetLightComponent())
		{
			SkyLight = Component;
			break;
		}
	}
	if (SunLight.IsValid() && SkyLight.IsValid())
	{
		bAtmosphereReady = true;
		FParse::Value(FCommandLine::Get(), TEXT("TownAtmosphereHour="), PreviewAtmosphereHour);
		UE_LOG(LogTemp, Display, TEXT("[Town][Atmosphere][Client] event=Init sun=%s sky=%s baseRot=%s previewHour=%.2f"),
			*SunLight->GetName(), *SkyLight->GetName(), *BaseSunRotation.ToString(), PreviewAtmosphereHour);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Atmosphere][Client] event=InitFailed sun=%d sky=%d"),
			SunLight.IsValid() ? 1 : 0, SkyLight.IsValid() ? 1 : 0);
	}
}

void ATownGameState::ApplyClientAtmosphere()
{
	if (!bAtmosphereReady || !SunLight.IsValid() || !SkyLight.IsValid())
	{
		return;
	}
	const double Estimated = GetEstimatedGameSeconds();
	if (Estimated < 0.0)
	{
		return;
	}
	const float Hour = PreviewAtmosphereHour >= 0.0f
		? FMath::Fmod(PreviewAtmosphereHour, 24.0f)
		: static_cast<float>(FMath::Fmod(Estimated, 86400.0) / 3600.0);
	const int32 KeyCount = UE_ARRAY_COUNT(GAtmosphereKeys);
	int32 Upper = 1;
	while (Upper < KeyCount - 1 && Hour > GAtmosphereKeys[Upper].Hour)
	{
		++Upper;
	}
	const FTownAtmosphereKey& A = GAtmosphereKeys[Upper - 1];
	const FTownAtmosphereKey& B = GAtmosphereKeys[Upper];
	const float LinearT = FMath::Clamp((Hour - A.Hour) / FMath::Max(KINDA_SMALL_NUMBER, B.Hour - A.Hour), 0.0f, 1.0f);
	const float T = LinearT * LinearT * (3.0f - 2.0f * LinearT);
	const float SunIntensity = FMath::Lerp(A.SunIntensity, B.SunIntensity, T);
	const float SkyIntensity = FMath::Lerp(A.SkyIntensity, B.SkyIntensity, T);
	const float R = FMath::Lerp(static_cast<float>(A.R), static_cast<float>(B.R), T);
	const float G = FMath::Lerp(static_cast<float>(A.G), static_cast<float>(B.G), T);
	const float Blue = FMath::Lerp(static_cast<float>(A.B), static_cast<float>(B.B), T);
	const float PitchOffset = FMath::Lerp(A.PitchOffset, B.PitchOffset, T);
	const float YawOffset = FMath::Lerp(A.YawOffset, B.YawOffset, T);

	// Gentle cloud-breathing available within a short demo. It is keyed from
	// the authoritative elapsed game time, with a zero-phase original look at
	// the configured start. Preview hour freezes this term for deterministic
	// palette screenshots.
	const double ElapsedGame = FMath::Max(0.0, Estimated - static_cast<double>(ClockSnapshot.StartGameSeconds));
	const float Phase = PreviewAtmosphereHour >= 0.0f
		? 0.0f
		: static_cast<float>(2.0 * UE_DOUBLE_PI * ElapsedGame / 1920.0);
	const float Wave = FMath::Sin(Phase);
	const float Harmonics = FMath::Sin(Phase * 2.3f);
	const float SunMod = 1.0f + 0.085f * Wave + 0.035f * Harmonics;
	const float SkyMod = 1.0f - 0.045f * Wave;
	FLinearColor SunColor = FLinearColor::FromSRGBColor(FColor(FMath::RoundToInt32(R), FMath::RoundToInt32(G), FMath::RoundToInt32(Blue)));
	SunColor.R *= 1.0f + 0.035f * Wave;
	SunColor.G *= 1.0f + 0.012f * Wave;
	SunColor.B *= 1.0f - 0.040f * Wave;
	SunColor.A = 1.0f;
	SunLight->SetIntensity(SunIntensity * SunMod);
	SunLight->SetLightColor(SunColor, false);
	if (AActor* SunActor = SunLight->GetOwner())
	{
		SunActor->SetActorRotation(BaseSunRotation + FRotator(PitchOffset + 0.8f * Wave, YawOffset, 0.0f));
	}
	SkyLight->SetIntensity(SkyIntensity * SkyMod);
	if (!bAtmosphereInitLogged)
	{
		bAtmosphereInitLogged = true;
		UE_LOG(LogTemp, Display,
			TEXT("[Town][Atmosphere][Client] event=FirstApply hour=%.2f sunIntensity=%.3f skyIntensity=%.3f sunColorLinear=(%.3f,%.3f,%.3f) sunRot=%s cloudWave=%.3f"),
			Hour, SunIntensity * SunMod, SkyIntensity * SkyMod, SunColor.R, SunColor.G, SunColor.B,
			*SunLight->GetOwner()->GetActorRotation().ToString(), Wave);
	}
}

void ATownGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() && GetNetMode() != NM_DedicatedServer)
	{
		ApplyClientAtmosphere();
	}
}

void ATownGameState::OnRep_ClockSnapshot()
{
	bHasClockSnapshot = true;
	LocalAnchorPlatformSeconds = FPlatformTime::Seconds();

	if (!HasAuthority())
	{
		const bool bNewEpoch = LastAnchorLogEpoch != ClockSnapshot.ClockEpoch;
		const bool bNewOrRewind = LastAnchorLogTick < 0 || ClockSnapshot.ServerTick < LastAnchorLogTick;
		const bool bPeriodic = ClockSnapshot.ServerTick - LastAnchorLogTick >= 100;
		if (bNewEpoch || bNewOrRewind || bPeriodic)
		{
			UE_LOG(LogTemp, Display,
				TEXT("[Town][Clock][Anchor] role=Client epoch=%lld tick=%lld gameSeconds=%lld hz=%d gameSecPerTick=%d recvMono=%.6f"),
				ClockSnapshot.ClockEpoch, ClockSnapshot.ServerTick, ClockSnapshot.TotalGameSeconds,
				ClockSnapshot.SimulationHz, ClockSnapshot.GameSecondsPerTick, LocalAnchorPlatformSeconds);
		}
		LastAnchorLogEpoch = ClockSnapshot.ClockEpoch;
		LastAnchorLogTick = ClockSnapshot.ServerTick;
	}
}

double ATownGameState::GetGameSecondsPerRealSecond() const
{
	return static_cast<double>(ClockSnapshot.SimulationHz) * static_cast<double>(ClockSnapshot.GameSecondsPerTick);
}

double ATownGameState::GetEstimatedGameSeconds() const
{
	if (!bHasClockSnapshot || ClockSnapshot.SimulationHz <= 0)
	{
		return -1.0;
	}
	if (HasAuthority())
	{
		return static_cast<double>(ClockSnapshot.TotalGameSeconds);
	}

	// Presentation only: bounded extrapolation from the last authoritative anchor.
	const double Elapsed = FMath::Clamp(
		FPlatformTime::Seconds() - LocalAnchorPlatformSeconds, 0.0, MaxExtrapolationSeconds);
	return static_cast<double>(ClockSnapshot.TotalGameSeconds) + Elapsed * GetGameSecondsPerRealSecond();
}

int64 ATownGameState::GetEstimatedServerTick() const
{
	if (!bHasClockSnapshot || ClockSnapshot.SimulationHz <= 0)
	{
		return -1;
	}
	if (HasAuthority())
	{
		return ClockSnapshot.ServerTick;
	}
	const double Elapsed = FMath::Clamp(
		FPlatformTime::Seconds() - LocalAnchorPlatformSeconds, 0.0, MaxExtrapolationSeconds);
	return ClockSnapshot.ServerTick + static_cast<int64>(FMath::FloorToDouble(Elapsed * ClockSnapshot.SimulationHz));
}
