#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "Engine/World.h"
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
		if (!bWalk && !FParse::Param(FCommandLine::Get(), TEXT("TownTestWatch"))) return;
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
		Later(1, [&PC,bWalk] {
			if (!ensure(!PC.GetPawn() && PC.Nick && PC.Pin)) return;
			PC.Nick->SetText(FText::FromString(bWalk ? TEXT("WalkTest") : TEXT("WatchTest")));
			PC.Pin->SetText(FText::FromString(FString::FromInt(FMath::RandRange(1000,9999))));
			PC.bRegistration = true;
			PC.Submit();
		});
		Later(2, [&PC] {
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
		Later(bWalk ? 16 : 38, [] { FPlatformMisc::RequestExit(false); });
	}
};
#endif
