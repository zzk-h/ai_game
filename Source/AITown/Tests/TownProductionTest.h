#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "TownPlayerPawn.h"
#include "TownGameState.h"
#include "TownEconomyRules.h"
#include "TownWalkMap.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"

/** Local acceptance for the confirmed timed-production flow (-TownProductionPlay). Uses real client HUD/RPC entry points. */
struct FTownProductionTest
{
	struct FState
	{
		TWeakObjectPtr<ATownPlayerController> PC;
		int32 Step = 0;
		double Since = 0.0;
		bool bSent = false;
		FGuid Request;
		int32 PlantingEnd = 0;
	};
	static void Arm(TSharedPtr<FState> S)
	{
		FTimerHandle H;
		if (S.IsValid() && S->PC.IsValid()) S->PC->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([S]() { Update(S); }), 0.05f, false);
	}
	static void Start(ATownPlayerController& PC)
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("TownProductionPlay")) || PC.GetNetMode() != NM_Client || PC.GetWorld()->URL.Host != TEXT("127.0.0.1")) return;
		TSharedPtr<FState> S = MakeShared<FState>(); S->PC = &PC; S->Since = FPlatformTime::Seconds(); S->Step = 1;
		PC.ServerEntry(TEXT("生产验收"), TEXT("2468"), true);
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=HARNESS_START confirmation=no_seed_timed_production"));
		Arm(S);
	}
	static void Set(TSharedPtr<FState> S, int32 N) { S->Step = N; S->Since = FPlatformTime::Seconds(); S->bSent = false; }
	static bool Timeout(TSharedPtr<FState> S, double Sec, const TCHAR* Where)
	{
		if (FPlatformTime::Seconds() - S->Since <= Sec) return false;
		UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL step=%d timeout=%.1f where=%s"), S->Step, Sec, Where);
		FPlatformMisc::RequestExit(false); return true;
	}
	static void Shot(const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FString(Name), true, true); UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=SHOT name=%s"), Name); }
	static void Log(TSharedPtr<FState> S, const TCHAR* Event)
	{
		ATownPlayerController* PC = S->PC.Get(); if (!PC) return;
		const auto& V = PC->GetEconomyView();
		const auto* GS = Cast<ATownGameState>(PC->GetWorld()->GetGameState());
		const auto* P = Cast<ATownPlayerPawn>(PC->GetPawn());
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=%s step=%d coins=%d rice=%d fish=%d work=%s workerPawn=%s target=%d start=%d end=%d rev=%d estTick=%lld notice=%s"),
			Event, S->Step, V.Coins, V.Items.IsValidIndex(0) ? V.Items[0] : -1, V.Items.IsValidIndex(1) ? V.Items[1] : -1,
			*UEnum::GetValueAsString(V.WorkState), *UEnum::GetValueAsString(P ? P->GetWorkState() : ETownPlayerWorkState::Idle), V.WorkTarget, V.WorkStartTick, V.WorkEndTick, V.Revision,
			GS ? GS->GetEstimatedServerTick() : -1, *PC->GetEconomyNotice());
	}
	static bool Route(ATownPlayerController* PC, const FVector& Goal)
	{
		TArray<FVector> Points; auto* Map = PC->GetWorld()->GetSubsystem<UTownWalkMap>();
		if (!Map || !PC->GetPawn() || !Map->FindRoute(PC->GetPawn()->GetActorLocation(), Goal, Points)) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_ROUTE")); FPlatformMisc::RequestExit(false); return false; }
		PC->Route = MoveTemp(Points); PC->Stalled = 0; PC->LastPoint = PC->GetPawn()->GetActorLocation(); return true;
	}
	static void Update(TSharedPtr<FState> S)
	{
		ATownPlayerController* PC = S->PC.Get(); if (!PC) return;
		if (S->Step == 1) { if (FPlatformTime::Seconds() - S->Since >= .55) { PC->ServerEntry(TEXT("生产验收"), TEXT("2468"), false); Set(S, 2); } Arm(S); return; }
		if (!PC->bInTown || !PC->GetPawn()) { if (!Timeout(S, 12, TEXT("login"))) Arm(S); return; }
		const double Now = FPlatformTime::Seconds();
		auto* GS = Cast<ATownGameState>(PC->GetWorld()->GetGameState()); const auto& V = PC->GetEconomyView();
		if (!GS || V.Items.Num() != 2 || GS->GetEconomyWorldView().Plots.Num() != 6 || GS->GetEconomyWorldView().FishingSpots.Num() != 2) { if (!Timeout(S, 12, TEXT("initial replication"))) Arm(S); return; }
		const auto& PV = GS->GetEconomyWorldView(); const FTownPlotSnapshot& P0 = PV.Plots[0]; const FTownPlotSnapshot& P2 = PV.Plots[2];
		const FTownFishingSpotSnapshot& F0 = PV.FishingSpots[0];
		const int64 Est = GS->GetEstimatedServerTick(); const int64 Whole = static_cast<int64>(Est);
		const FVector Loc = PC->GetPawn()->GetActorLocation();
		const float DPlot0 = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GPlotLocations[0]));
		const float DPlot2 = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GPlotLocations[2]));
		const float DBank = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GFishingStands[0]));
		const float DShop = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GShopPoint));
		const auto Rice = [&V] { return V.Items.IsValidIndex(0) ? V.Items[0] : -1; }; const auto Fish = [&V] { return V.Items.IsValidIndex(1) ? V.Items[1] : -1; };
		switch (S->Step)
		{
		case 2:
			if (V.Coins == 120 && Rice() == 0 && Fish() == 0 && PC->GetEconomyView().AccountKey.Len() > 0)
			{
				Log(S, TEXT("INITIAL_OK_NO_SEEDS_NO_ITEMS")); if (!Route(PC, TownEconomyRules::GPlotLocations[0])) return; Set(S, 3);
			} else if (Timeout(S, 3, TEXT("initial view"))) return; break;
		case 3:
			if (!PC->Route.IsEmpty() || DPlot0 > 25) { if (Timeout(S, 20, TEXT("walk plot0"))) return; break; }
			Log(S, TEXT("AT_PLOT0_EMPTY")); PC->PrimaryEconomyInteract(); Set(S, 4); break;
		case 4:
			if (V.WorkState == ETownPlayerWorkState::Planting && Cast<ATownPlayerPawn>(PC->GetPawn())->GetWorkState() == ETownPlayerWorkState::Planting)
			{
				S->PlantingEnd = V.WorkEndTick; Log(S, TEXT("PLANT_WORKING_REPLICATED")); UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=PLANT_DURATION ticks=%d expected=60 start=%d end=%d"), V.WorkEndTick - V.WorkStartTick, V.WorkStartTick, V.WorkEndTick);
				if (V.WorkEndTick - V.WorkStartTick != TownEconomyRules::PlantingDurationTicks) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_PLANT_DURATION")); FPlatformMisc::RequestExit(false); return; }
				Set(S, 5);
			} else if (Timeout(S, 3, TEXT("planting working"))) return; break;
		case 5:
			if (Now - S->Since >= .48 && !S->bSent) { S->bSent = true; Shot(TEXT("P9-Plant-Working")); Log(S, TEXT("PLANT_ANIMATION_WINDOW")); }
			if (V.WorkState == ETownPlayerWorkState::Idle && P0.Crop == ETownProductType::Rice && P0.OwnerAccount == V.AccountKey && P0.CompletedTick > 0 && P0.ReadyTick > P0.CompletedTick)
			{
				Log(S, TEXT("PLANT_COMPLETE_UNRIPE_RICE"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=RICE_PRODUCT product=CropRice ownerName=%s completedTick=%d readyTick=%d waitTicks=%d expectedWait=%d noSeedDeducted=1"), *P0.OwnerDisplayName, P0.CompletedTick, P0.ReadyTick, P0.ReadyTick - P0.CompletedTick, TownEconomyRules::ProductWaitTicks);
				if (P0.ReadyTick - P0.CompletedTick != TownEconomyRules::ProductWaitTicks) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_RICE_WAIT")); FPlatformMisc::RequestExit(false); return; }
				Shot(TEXT("P9-Rice-Unripe")); if (!Route(PC, TownEconomyRules::GPlotLocations[2])) return; Set(S, 6);
			} else if (Timeout(S, 8, TEXT("plant completion"))) return; break;
		case 6:
			if (!PC->Route.IsEmpty() || DPlot2 > 25) { if (Timeout(S, 15, TEXT("walk plot2"))) return; break; }
			Log(S, TEXT("AT_PLOT2_EMPTY")); PC->PrimaryEconomyInteract(); Set(S, 7); break;
		case 7:
			if (V.WorkState == ETownPlayerWorkState::Planting)
			{
				if (Now - S->Since >= .45 && !S->bSent) { S->bSent = true; Log(S, TEXT("PLANT2_WORKING_BEFORE_CANCEL")); PC->BeginEconomyAction(ETownEconomyAction::CancelWork); Set(S, 8); }
			} else if (Timeout(S, 3, TEXT("second planting working"))) return;
			break;
		case 8:
			if (V.WorkState == ETownPlayerWorkState::Idle && P2.Crop == ETownProductType::None && P2.OwnerAccount.IsEmpty() && Rice() == 0 && Fish() == 0)
			{
				Log(S, TEXT("PLANT_CANCEL_OK_NO_RICE_NO_COST")); if (!Route(PC, TownEconomyRules::GFishingStands[0])) return; Set(S, 9);
			} else if (Timeout(S, 3, TEXT("plant cancel result"))) return; break;
		case 9:
			if (!PC->Route.IsEmpty() || DBank > 25) { if (Timeout(S, 24, TEXT("walk bank"))) return; break; }
			Log(S, TEXT("AT_BANK")); PC->PrimaryEconomyInteract(); Set(S, 10); break;
		case 10:
			if (V.WorkState == ETownPlayerWorkState::Fishing && Cast<ATownPlayerPawn>(PC->GetPawn())->GetWorkState() == ETownPlayerWorkState::Fishing)
			{
				Log(S, TEXT("FISH_WORKING_REPLICATED")); UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=FISH_DURATION ticks=%d expected=60 start=%d end=%d"), V.WorkEndTick - V.WorkStartTick, V.WorkStartTick, V.WorkEndTick);
				if (V.WorkEndTick - V.WorkStartTick != TownEconomyRules::FishingDurationTicks) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_FISH_DURATION")); FPlatformMisc::RequestExit(false); return; }
				Set(S, 11);
			} else if (Timeout(S, 3, TEXT("fishing working"))) return; break;
		case 11:
			if (Now - S->Since >= .48 && !S->bSent) { S->bSent = true; Shot(TEXT("P9-Fishing-Working")); Log(S, TEXT("FISH_ANIMATION_WINDOW")); PC->BeginEconomyAction(ETownEconomyAction::CancelWork); Set(S, 12); }
			break;
		case 12:
			if (V.WorkState == ETownPlayerWorkState::Idle && F0.OwnerAccount.IsEmpty() && Fish() == 0)
			{
				Log(S, TEXT("FISH_CANCEL_OK_NO_FISH_NO_COST")); PC->PrimaryEconomyInteract(); Set(S, 13);
			} else if (Timeout(S, 3, TEXT("fish cancel result"))) return; break;
		case 13:
			if (V.WorkState == ETownPlayerWorkState::Fishing && PC->GetNearestFishingSpot() != INDEX_NONE)
			{
				if (Now - S->Since >= .3 && !S->bSent)
				{
					// Same handler bound to LeftMouseButton: a ground-click/move intent cancels the work.
					S->bSent = true; Log(S, TEXT("FISH2_MOVE_CLICK_TO_INTERRUPT"));
					PC->GroundClick();
				}
				if (Now - S->Since > 2.5) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_MOVE_DID_NOT_CANCEL")); FPlatformMisc::RequestExit(false); return; }
			} else if (V.WorkState == ETownPlayerWorkState::Idle && F0.OwnerAccount.IsEmpty() && Fish() == 0)
			{
				Log(S, TEXT("FISH_MOVE_INTERRUPT_OK_NO_FISH"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=MOVE_CANCEL_NOTICE message=%s nearestSpot=%d"), *PC->GetEconomyNotice(), PC->GetNearestFishingSpot());
				if (PC->GetNearestFishingSpot() == INDEX_NONE) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_MOVE_CANCEL_SPOT")); FPlatformMisc::RequestExit(false); return; }
				Set(S, 14); PC->PrimaryEconomyInteract();
			} else if (V.WorkState == ETownPlayerWorkState::Idle && Timeout(S, 3, TEXT("move cancel idle"))) return; break;
		case 14:
			if (V.WorkState == ETownPlayerWorkState::Fishing)
			{
				Log(S, TEXT("FISH3_WORKING_TO_COMPLETION")); Set(S, 15);
			} else if (Timeout(S, 3, TEXT("start third fishing"))) return; break;
		case 15:
			if (V.WorkState == ETownPlayerWorkState::Idle && F0.CompletedTick > 0 && F0.OwnerAccount == V.AccountKey)
			{
				Log(S, TEXT("FISH_COMPLETE_UNRIPE_FISH_FLOATING"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=FISH_PRODUCT product=PlainFish ownerName=%s completedTick=%d readyTick=%d waitTicks=%d expectedWait=%d"), *F0.OwnerDisplayName, F0.CompletedTick, F0.ReadyTick, F0.ReadyTick - F0.CompletedTick, TownEconomyRules::ProductWaitTicks);
				if (F0.ReadyTick - F0.CompletedTick != TownEconomyRules::ProductWaitTicks) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_FISH_WAIT")); FPlatformMisc::RequestExit(false); return; }
				Shot(TEXT("P9-Fish-Unripe"));
				// Bypass local precheck and force an early server request.
				PC->BeginEconomyAction(ETownEconomyAction::CollectFish, 0); Set(S, 16);
			} else if (Timeout(S, 8, TEXT("fishing completion"))) return; break;
		case 16:
			if (Now - S->Since < .4) break;
			if (Fish() == 0 && F0.CompletedTick > 0) Log(S, TEXT("EARLY_COLLECT_REJECTED_NO_CHANGE")); else { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_EARLY_COLLECT")); FPlatformMisc::RequestExit(false); return; }
			Set(S, 17); break;
		case 17:
		{
			const int64 Latest = FMath::Max(static_cast<int64>(P0.ReadyTick), static_cast<int64>(F0.ReadyTick));
			if (Est < Latest - 100 && !S->bSent && Now - S->Since > 5)
			{
				S->bSent = true; Log(S, TEXT("PRODUCTS_WAITING_FOR_TUNED_TICK"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=WAIT_TIMER riceRemainingTicks=%d fishRemainingTicks=%d configuredWaitTicks=%d"), P0.ReadyTick - static_cast<int>(Est), F0.ReadyTick - static_cast<int>(Est), TownEconomyRules::ProductWaitTicks);
			}
			if (Est >= F0.ReadyTick)
			{
				Log(S, TEXT("BOTH_PRODUCTS_READY_AT_TICK")); Shot(TEXT("P9-Fish-Ready"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=READY_TIMER elapsedFromFishCompletedTicks=%d expected=%d"), F0.ReadyTick - F0.CompletedTick, TownEconomyRules::ProductWaitTicks);
				Set(S, 18);
			} else if (Timeout(S, 135, TEXT("wait fish ready")) ) return; break;
		}
		case 18:
			if (Now - S->Since >= .30) { PC->PrimaryEconomyInteract(); Set(S, 19); }
			break;
		case 19:
			if (Fish() == 1 && Rice() == 0 && F0.OwnerAccount.IsEmpty() && F0.CompletedTick == 0 && V.WorkState == ETownPlayerWorkState::Idle)
			{
				Log(S, TEXT("FISH_COLLECT_OK_INVENTORY1_SPOT_FREED")); if (!Route(PC, TownEconomyRules::GShopPoint)) return; Set(S, 20);
			} else if (Timeout(S, 3, TEXT("collect fish result"))) return; break;
		case 20:
			if (!PC->Route.IsEmpty() || DShop > 25) { if (Timeout(S, 24, TEXT("fish to shop"))) return; break; }
			if (!PC->IsShopOpen()) PC->ToggleShop(); Log(S, TEXT("AT_SHOP_WITH_FISH1")); Set(S, 21); break;
		case 21:
			if (Now - S->Since >= .25) { if (PC->IsShopOpen()) Shot(TEXT("P9-Shop-WithFish")); PC->BeginEconomyAction(ETownEconomyAction::SellPlainFish); Set(S, 22); }
			break;
		case 22:
			if (V.Coins == 125 && Fish() == 0 && Rice() == 0) { Log(S, TEXT("SELL_FISH_OK_PRICE5")); PC->ToggleShop(); if (!Route(PC, TownEconomyRules::GPlotLocations[0])) return; Set(S, 23); } else if (Timeout(S, 3, TEXT("sell fish"))) return; break;
		case 23:
			if (!PC->Route.IsEmpty() || DPlot0 > 25) { if (Timeout(S, 24, TEXT("shop to rice"))) return; break; }
			Log(S, TEXT("AT_OWN_RIPE_RICE")); Set(S, 24); break;
		case 24:
			if (Now - S->Since >= .28 && !S->bSent) { S->bSent = true; Shot(TEXT("P9-Rice-Ready")); PC->PrimaryEconomyInteract(); Set(S, 25); }
			break;
		case 25:
			if (Rice() == 1 && Fish() == 0 && P0.Crop == ETownProductType::None && P0.OwnerAccount.IsEmpty() && V.WorkState == ETownPlayerWorkState::Idle)
			{
				Log(S, TEXT("RICE_HARVEST_OK_INVENTORY1_PLOT_FREED")); Shot(TEXT("P9-Rice-Harvested")); if (!Route(PC, TownEconomyRules::GShopPoint)) return; Set(S, 26);
			} else if (Timeout(S, 3, TEXT("harvest rice result"))) return; break;
		case 26:
			if (!PC->Route.IsEmpty() || DShop > 25) { if (Timeout(S, 24, TEXT("rice to shop"))) return; break; }
			if (!PC->IsShopOpen()) PC->ToggleShop(); Log(S, TEXT("AT_SHOP_WITH_RICE1")); Set(S, 27); break;
		case 27:
			if (Now - S->Since >= .25 && !S->bSent) { S->bSent = true; Shot(TEXT("P9-Shop-WithRice")); S->Request = FGuid::NewGuid(); PC->ServerEconomyAction(ETownEconomyAction::SellRice, INDEX_NONE, S->Request); Set(S, 28); }
			break;
		case 28:
			if (V.Coins == 131 && Rice() == 0 && Fish() == 0)
			{
				Log(S, TEXT("SELL_RICE_OK_PRICE6")); PC->ServerEconomyAction(ETownEconomyAction::SellRice, INDEX_NONE, S->Request); Set(S, 29);
			} else if (Timeout(S, 3, TEXT("sell rice"))) return; break;
		case 29:
			if (Now - S->Since < .35) break;
			if (V.Coins != 131 || Rice() != 0) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Production] event=FAIL_REPLAY_MUTATED")); FPlatformMisc::RequestExit(false); return; }
			Log(S, TEXT("SELL_RICE_REPLAY_NO_DOUBLE_CREDIT")); UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=HARNESS_COMPLETE finalCoins=%d expected=131 netProfit=11 riceSold=1 fishSold=1 seedsUsed=0"), V.Coins); Set(S, 99); break;
		case 99:
			if (Now - S->Since >= 2) { UE_LOG(LogTemp, Display, TEXT("[TownTest][Production] event=HARNESS_EXIT_OK")); FPlatformMisc::RequestExit(false); return; } break;
		default: break;
		}
		if (S->PC.IsValid()) Arm(S);
	}
};
#endif
