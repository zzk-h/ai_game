#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownNpcBase.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerState.h"
#include "TimerManager.h"
#include "Widgets/Input/SEditableText.h"

// Optional two-client exercise. Use only on the local playtest map, without OS mouse input.
struct FTownEntryTest
{
	static void Start(ATownPlayerController& PC)
	{
		const bool bWalk = FParse::Param(FCommandLine::Get(), TEXT("TownTestWalk"));
		const bool bP1 = FParse::Param(FCommandLine::Get(), TEXT("TownP1Observe"));
		const bool bP2 = FParse::Param(FCommandLine::Get(), TEXT("TownP2Observe"));
		const bool bP3 = FParse::Param(FCommandLine::Get(), TEXT("TownP3Observe"));
		const bool bP6 = FParse::Param(FCommandLine::Get(), TEXT("TownP6Observe"));
		const bool bTrackH01 = bP2 || bP3 || bP6;
		const bool bObserve = bP1 || bP2 || bP3 || bP6;
		if (!bWalk && !bObserve && !FParse::Param(FCommandLine::Get(), TEXT("TownTestWatch"))) return;
		if (PC.GetNetMode() != NM_Client || PC.GetWorld()->URL.Host != TEXT("127.0.0.1")) return;

		auto Later = [&](float Delay, TFunction<void()> Step)
		{
			FTimerHandle Handle;
			PC.GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(&PC,
				[Step = MoveTemp(Step)]() { Step(); }), Delay, false);
		};
		if (bWalk)
		{
			Later(0.8f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Login"),true,true); });
			Later(3, [&PC] {
				const auto& V = PC.GetVitals();
				ensure(V.Skill == 12 && V.Power == 8 && V.Hearts == 3 && V.Coins == 120);
				PC.ToggleBag();
			});
			Later(3.45f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Bag"),true,true); });
			Later(3.8f, [&PC] { PC.ToggleBag(); });
			Later(6.8f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Walk"),true,true); });
			Later(10, [&PC] {
				FVector2D Pixel;
				if (PC.ProjectWorldLocationToScreen(FVector(170,246,0),Pixel))
					PC.RouteFromScreen(Pixel.X, Pixel.Y);
			});
			Later(10.45f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Return"),true,true); });
		}
		if (bObserve)
		{
			// P1/P2/P3 observer: stay across the NPC wave; P2/P3 additionally track
			// the replicated H01 state/position from the client's point of view.
			const int32 LastSample = (bP3 || bP6) ? 105 : (bP2 ? 72 : 52);
			for (int32 Sample = 0; Sample <= LastSample; ++Sample)
			{
				Later(4.0f + static_cast<float>(Sample), [&PC, Sample, bTrackH01, bP3, bP6] {
					const ATownGameState* GS = PC.GetWorld()->GetGameState<ATownGameState>();
					if (!GS || !GS->HasClockSnapshot())
					{
						UE_LOG(LogTemp, Display, TEXT("[TownTest][P1Clock] sample=%d state=NoSnapshot"), Sample);
						return;
					}
					int32 Views = 0;
					const ANpcBase* H01 = nullptr;
					const ANpcBase* H02 = nullptr;
					for (TActorIterator<ANpcBase> It(PC.GetWorld()); It; ++It)
					{
						if (!It->GetNpcId().IsNone())
						{
							++Views;
							if (It->GetNpcId() == FName(TEXT("H01"))) H01 = *It;
							if (It->GetNpcId() == FName(TEXT("H02"))) H02 = *It;
						}
					}
					const FTownClockSnapshot& S = GS->GetClockSnapshot();
					UE_LOG(LogTemp, Display,
						TEXT("[TownTest][P1Clock] sample=%d role=Client epoch=%lld snapshotTick=%lld estimatedTick=%lld snapshotGameSeconds=%lld estimatedGameSeconds=%.3f views=%d"),
						Sample, S.ClockEpoch, S.ServerTick, GS->GetEstimatedServerTick(), S.TotalGameSeconds,
						GS->GetEstimatedGameSeconds(), Views);
					if (bTrackH01)
					{
						if (H01)
						{
							const FTownNpcReplicatedState& N = H01->GetReplicatedState();
							UE_LOG(LogTemp, Display,
								TEXT("[TownTest]%s sample=%d snapshotTick=%lld estimatedTick=%lld id=H01 name=%s activity=%s pos=%s revision=%d"),
								(bP3 || bP6) ? TEXT("[P3H01]") : TEXT("[P2Farm]"),
								Sample, S.ServerTick, GS->GetEstimatedServerTick(), *N.DisplayName,
								*UEnum::GetValueAsString(N.Activity), *H01->GetActorLocation().ToString(), N.StateRevision);
						}
						else
						{
							UE_LOG(LogTemp, Display, TEXT("[TownTest]%s sample=%d snapshotTick=%lld estimatedTick=%lld id=H01 state=Absent"),
								bP3 ? TEXT("[P3H01]") : TEXT("[P2Farm]"), Sample, S.ServerTick, GS->GetEstimatedServerTick());
						}
						if (bP6)
						{
							if (H02)
							{
								const FTownNpcReplicatedState& N = H02->GetReplicatedState();
								UE_LOG(LogTemp, Display,
									TEXT("[TownTest][P6Meet] sample=%d snapshotTick=%lld estimatedTick=%lld id=H02 name=%s activity=%s pos=%s revision=%d"),
									Sample, S.ServerTick, GS->GetEstimatedServerTick(), *N.DisplayName,
									*UEnum::GetValueAsString(N.Activity), *H02->GetActorLocation().ToString(), N.StateRevision);
							}
							else
							{
								UE_LOG(LogTemp, Display, TEXT("[TownTest][P6Meet] sample=%d snapshotTick=%lld estimatedTick=%lld id=H02 state=Absent"),
									Sample, S.ServerTick, GS->GetEstimatedServerTick());
							}
						}
					}
				});
			}
			const TArray<float> ShotTimes = bP6
				? TArray<float>{8.0f, 9.3f, 9.8f, 10.2f, 10.6f, 11.0f, 11.4f, 11.8f, 12.2f, 12.6f, 13.0f, 13.5f, 14.0f, 16.0f, 20.0f, 42.0f, 55.0f, 84.0f}
				: (bP3
				? TArray<float>{8.0f, 13.5f, 20.0f, 42.0f, 47.0f, 55.0f, 84.0f}
				: (bP2
					? TArray<float>{4.5f, 8.0f, 12.0f, 16.0f, 20.0f, 25.0f, 36.0f, 55.0f}
					: TArray<float>{6.5f, 28.5f, 36.0f, 52.0f}));
			for (int32 Shot = 0; Shot < ShotTimes.Num(); ++Shot)
			{
				const float ShotTime = ShotTimes[Shot];
				Later(ShotTime, [ShotTime, bP3, bP2, bP6] {
					const FString FileName = FString::Printf(TEXT("%s%.1fs"),
						bP6 ? TEXT("P6-Meet-") : (bP3 ? TEXT("P3-Route-") : (bP2 ? TEXT("P2-Farm-") : TEXT("P1-Observer-"))), ShotTime);
					FScreenshotRequest::RequestScreenshot(FileName, true, true);
				});
			}
		}
		Later(1, [&PC,bWalk,bObserve,bP2,bP3,bP6] {
			if (!ensure(!PC.GetPawn() && PC.Nick && PC.Pin)) return;
			PC.Nick->SetText(FText::FromString(bP6 ? TEXT("P6Watch") : (bP3 ? TEXT("P3Watch") : (bP2 ? TEXT("P2Watch") : (bObserve ? TEXT("P1Watch") : (bWalk ? TEXT("WalkTest") : TEXT("WatchTest")))))));
			// Observer modes keep a fixed test code so a later observer can log
			// back in after the first disconnects from the same in-memory test server.
			PC.Pin->SetText(FText::FromString(bObserve ? FString(TEXT("2026")) : FString::FromInt(FMath::RandRange(1000,9999))));
			PC.bRegistration = true;
			PC.Submit();
		});
		Later(2, [&PC,bObserve] {
			// A repeated observer's first request is a duplicate registration;
			// the login-page convention is to switch back to login before retrying.
			if (bObserve) PC.bRegistration = false;
			if (!ensure(!PC.GetPawn() && !PC.bPending && !PC.bRegistration)) return;
			PC.Submit();
		});
		Later(4, [&PC,bWalk] {
			if (!ensure(PC.GetPawn() && PC.bInTown)) return;
			if (!bWalk) return;
			auto Click = [&PC](FVector Target) {
				FVector2D Pixel;
				if (ensure(PC.ProjectWorldLocationToScreen(Target,Pixel)))
					PC.RouteFromScreen(Pixel.X,Pixel.Y);
			};
			Click(FVector::ZeroVector);
			ensure(PC.Route.IsEmpty());
			Click(FVector(-175,-110,0));
			ensure(PC.Route.Num() > 1);
		});
		Later(9.8f, [&PC,bWalk] {
			const bool bOK = PC.GetPawn() && PC.Route.IsEmpty() && (!bWalk ||
				FVector::Dist2D(PC.GetPawn()->GetActorLocation(), FVector(-175,-110,0)) < 9);
			UE_LOG(LogTemp,Display,TEXT("[TownTest] walk=%d ok=%d"), bWalk,bOK);
		});
		Later(bWalk ? 16 : ((bP3 || bP6) ? 112 : (bP2 ? 80 : (bP1 ? 60 : 38))), [] { FPlatformMisc::RequestExit(false); });
	}
};
#endif
