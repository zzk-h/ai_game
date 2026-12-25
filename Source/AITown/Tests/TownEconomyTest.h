#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownEconomyRules.h"
#include "TownWalkMap.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"

/**
 * Optional local end-to-end player-economy exercise. It uses the SAME public
 * controller methods as the HUD buttons (and the same ServerEconomyAction RPC
 * for one controlled retry), then waits for ordinary replicated views.
 * It is not shipped gameplay logic and only runs with -TownEconomyPlay.
 */
struct FTownEconomyTest
{
	struct FState
	{
		TWeakObjectPtr<ATownPlayerController> PC;
		int32 Step = 0;
		double Since = 0.0;
		FGuid Request;
		FGuid Retry;
		int32 CoinsBefore = 0;
		int32 FishCaught = 0;
		bool bMidShot = false;
		bool bMatureShot = false;
		bool bSent = false;
		int32 SellItem = INDEX_NONE;
	};

	static void Start(ATownPlayerController& PC)
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("TownEconomyPlay"))) return;
		if (PC.GetNetMode() != NM_Client || PC.GetWorld()->URL.Host != TEXT("127.0.0.1")) return;
		TSharedPtr<FState> S = MakeShared<FState>();
		S->PC = &PC;
		S->Since = FPlatformTime::Seconds();
		PC.ServerEntry(TEXT("经济测试"), TEXT("2468"), true);
		S->Step = 1;
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=HARNESS_START step=register"));
		Arm(S);
	}

	static void Arm(TSharedPtr<FState> S)
	{
		if (!S.IsValid() || !S->PC.IsValid()) return;
		FTimerHandle Handle;
		S->PC->GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([S]() { Update(S); }), 0.05f, false);
	}

	static bool Timeout(TSharedPtr<FState> S, double Seconds, const TCHAR* Where)
	{
		if (FPlatformTime::Seconds() - S->Since <= Seconds) return false;
		UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL step=%d timeoutSec=%.2f where=%s"), S->Step, Seconds, Where);
		FPlatformMisc::RequestExit(false);
		return true;
	}

	static void LogView(TSharedPtr<FState> S, const TCHAR* Tag)
	{
		ATownPlayerController* PC = S->PC.Get();
		if (!PC) return;
		const FTownPlayerEconomyView& V = PC->GetEconomyView();
		auto Item = [&V](int32 I) { return V.Items.IsValidIndex(I) ? V.Items[I] : -1; };
		const auto* GS = Cast<ATownGameState>(PC->GetWorld()->GetGameState());
		const FVector Pos = PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=%s step=%d coins=%d seeds=[%d,%d] produce=[%d,%d] fish=[%d,%d,%d] phase=%s rev=%d tick=%lld pos=X=%.1f Y=%.1f Z=%.1f nearestPlot=%d nearestFishing=%d nearShop=%d notice=%s"),
			Tag, S->Step, V.Coins, Item(0), Item(1), Item(2), Item(3), Item(4), Item(5), Item(6),
			*UEnum::GetValueAsString(V.FishingPhase), V.Revision, GS ? GS->GetEstimatedServerTick() : -1,
			Pos.X, Pos.Y, Pos.Z, PC->GetNearestPlot(), PC->GetNearestFishingSpot(), PC->IsNearShop() ? 1 : 0, *PC->GetEconomyNotice());
	}

	static void SetStep(TSharedPtr<FState> S, int32 Next)
	{
		S->Step = Next;
		S->Since = FPlatformTime::Seconds();
		S->bSent = false;
	}

	static void Shot(const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FString(Name), true, true);
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=SCREENSHOT_REQUEST name=%s"), Name);
	}

	static bool RouteTo(ATownPlayerController* PC, const FVector& Goal)
	{
		TArray<FVector> Points;
		UTownWalkMap* Map = PC->GetWorld()->GetSubsystem<UTownWalkMap>();
		if (!Map || !PC->GetPawn() || !Map->FindRoute(PC->GetPawn()->GetActorLocation(), Goal, Points))
		{
			UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_ROUTE goal=X=%.1f Y=%.1f"), Goal.X, Goal.Y);
			return false;
		}
		PC->Route = MoveTemp(Points);
		PC->Stalled = 0;
		PC->LastPoint = PC->GetPawn()->GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=ROUTE_START goal=X=%.1f Y=%.1f waypoints=%d"), Goal.X, Goal.Y, PC->Route.Num());
		return true;
	}

	static float PlotProgress(const ATownGameState* GS, int32 Index)
	{
		if (!GS || !GS->GetEconomyWorldView().Plots.IsValidIndex(Index)) return 0.0f;
		const FTownPlotSnapshot& P = GS->GetEconomyWorldView().Plots[Index];
		if (P.Crop == ETownCropType::None) return 0;
		return FMath::Clamp((GS->GetEstimatedServerTick() - P.StartedTick) / float(FMath::Max(1, P.MatureTick - P.StartedTick)), 0.0f, 1.0f);
	}

	static void Update(TSharedPtr<FState> S)
	{
		ATownPlayerController* PC = S->PC.Get();
		if (!PC) return;
		if (S->Step == 1)
		{
			if (FPlatformTime::Seconds() - S->Since >= 0.55)
			{
				PC->ServerEntry(TEXT("经济测试"), TEXT("2468"), false);
				SetStep(S, 2);
			}
			Arm(S);
			return;
		}
		if (!PC->bInTown || !PC->GetPawn())
		{
			if (!Timeout(S, 15.0, TEXT("login/inTown"))) Arm(S);
			return;
		}
		const double Now = FPlatformTime::Seconds();
		auto* GS = Cast<ATownGameState>(PC->GetWorld()->GetGameState());
		const FTownPlayerEconomyView& V = PC->GetEconomyView();
		if (!GS || V.Items.Num() != TownEconomyRules::NumItems)
		{
			if (!Timeout(S, 12.0, TEXT("initial replicated view"))) Arm(S);
			return;
		}
		auto Item = [&V](ETownItem I) { const int32 Index = TownEconomyRules::Index(I); return V.Items.IsValidIndex(Index) ? V.Items[Index] : -1; };
		const FTownPlotSnapshot& P0 = GS->GetEconomyWorldView().Plots.IsValidIndex(0) ? GS->GetEconomyWorldView().Plots[0] : FTownPlotSnapshot();
		const FTownPlotSnapshot& P1 = GS->GetEconomyWorldView().Plots.IsValidIndex(1) ? GS->GetEconomyWorldView().Plots[1] : FTownPlotSnapshot();
		const float DistShop = static_cast<float>(FVector::Dist2D(PC->GetPawn()->GetActorLocation(), TownEconomyRules::GShopPoint));

		switch (S->Step)
		{
		case 2:
			if (GS->GetEconomyWorldView().Plots.Num() != TownEconomyRules::NumPlots)
			{
				if (Timeout(S, 12.0, TEXT("login + replication"))) return;
				break;
			}
			if (V.Coins != 120 || Item(ETownItem::WheatSeed) != 0) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_INITIAL_VIEW")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("INITIAL_OK"));
			PC->ToggleShop();
			if (!PC->IsShopOpen()) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_SHOP_NOT_NEAR")); FPlatformMisc::RequestExit(false); return; }
			Shot(TEXT("Economy-Shop-Open"));
			S->Retry = FGuid::NewGuid();
			PC->ServerEconomyAction(ETownEconomyAction::BuyWheatSeed, INDEX_NONE, S->Retry);
			SetStep(S, 3);
			break;
		case 3:
			if (V.Coins == 117 && Item(ETownItem::WheatSeed) == 1)
			{
				LogView(S, TEXT("BUY_WHEAT_OK")); S->CoinsBefore = V.Coins; S->Request = FGuid(); SetStep(S, 4); break;
			}
			if (Timeout(S, 3.0, TEXT("buy wheat seed"))) return;
			break;
		case 4:
			if (Now - S->Since < 0.20) break;
			// Deliberately resend the identical RequestId: it must return the cached ack and not charge again.
			PC->ServerEconomyAction(ETownEconomyAction::BuyWheatSeed, INDEX_NONE, S->Retry);
			S->CoinsBefore = V.Coins;
			SetStep(S, 5);
			break;
		case 5:
			if (Now - S->Since < 0.40) break;
			if (V.Coins != 117 || Item(ETownItem::WheatSeed) != 1) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_REPLAY_CHANGED_STATE")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("REPLAY_NO_DOUBLE_CHARGE"));
			PC->BeginEconomyAction(ETownEconomyAction::SellWheat);
			SetStep(S, 6);
			break;
		case 6:
			if (Now - S->Since < 0.35) break;
			if (V.Coins != 117 || Item(ETownItem::Wheat) != 0) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_NOITEM_CHANGED_STATE")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("REJECT_NOITEM_STATE_UNCHANGED"));
			PC->BeginEconomyAction(ETownEconomyAction::PlantWheat, 0);
			SetStep(S, 7);
			break;
		case 7:
			if (Now - S->Since < 0.35) break;
			if (V.Coins != 117 || Item(ETownItem::WheatSeed) != 1 || P0.Crop != ETownCropType::None) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_TOOFAR_PLANT_CHANGED_STATE")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("REJECT_PLANT_TOOFAR_STATE_UNCHANGED"));
			if (!RouteTo(PC, TownEconomyRules::GPlotLocations[0])) { FPlatformMisc::RequestExit(false); return; }
			SetStep(S, 8);
			break;
		case 8:
			if (!PC->Route.IsEmpty() || FVector::Dist2D(PC->GetPawn()->GetActorLocation(), TownEconomyRules::GPlotLocations[0]) > 25.0f)
			{
				if (Timeout(S, 18.0, TEXT("walk to plot0"))) return;
				break;
			}
			LogView(S, TEXT("AT_PLOT0"));
			PC->SelectSeed(0);
			PC->PrimaryEconomyInteract();
			SetStep(S, 9);
			break;
		case 9:
			if (Item(ETownItem::WheatSeed) == 0 && P0.Crop == ETownCropType::Wheat)
			{
				LogView(S, TEXT("PLANT_WHEAT_OK"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=PLOT0_TIMING crop=Wheat startTick=%d matureTick=%d durationTicks=%d"), P0.StartedTick, P0.MatureTick, P0.MatureTick - P0.StartedTick);
				Shot(TEXT("Economy-Wheat-Planted"));
				SetStep(S, 10);
				break;
			}
			if (Timeout(S, 3.0, TEXT("plant wheat"))) return;
			break;
		case 10:
			if (Now - S->Since < 0.9) break;
			PC->PrimaryEconomyInteract(); // Mature? No: must warn locally or be rejected if sent directly.
			PC->BeginEconomyAction(ETownEconomyAction::Harvest, 0);
			SetStep(S, 11);
			break;
		case 11:
			if (Now - S->Since < 0.35) break;
			if (Item(ETownItem::Wheat) != 0 || P0.Crop != ETownCropType::Wheat) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_EARLY_HARVEST_CHANGED_STATE")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("REJECT_NOT_MATURE_STATE_UNCHANGED"));
			SetStep(S, 12);
			break;
		case 12:
		{
			const float Progress = PlotProgress(GS, 0);
			if (!S->bMidShot && Progress >= 0.45f)
			{
				S->bMidShot = true;
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=WHEAT_GROWING progress=%.2f startTick=%d matureTick=%d"), Progress, P0.StartedTick, P0.MatureTick);
				LogView(S, TEXT("WHEAT_GROWING"));
				Shot(TEXT("Economy-Wheat-Growing"));
			}
			if (GS->GetEstimatedServerTick() >= P0.MatureTick && S->bMidShot)
			{
				LogView(S, TEXT("WHEAT_MATURE"));
				Shot(TEXT("Economy-Wheat-Mature"));
				SetStep(S, 13);
				break;
			}
			if (Timeout(S, 75.0, TEXT("wheat maturity 60s"))) return;
			break;
		}
		case 13:
			if (Now - S->Since < 0.35) break;
			PC->PrimaryEconomyInteract();
			SetStep(S, 14);
			break;
		case 14:
			if (Item(ETownItem::Wheat) == 2 && P0.Crop == ETownCropType::None)
			{
				LogView(S, TEXT("HARVEST_WHEAT_OK_YIELD2"));
				Shot(TEXT("Economy-Wheat-Harvested"));
				PC->BeginEconomyAction(ETownEconomyAction::SellWheat);
				SetStep(S, 15);
				break;
			}
			if (Timeout(S, 3.0, TEXT("harvest wheat"))) return;
			break;
		case 15:
			if (Now - S->Since < 0.35) break;
			if (V.Coins != 117 || Item(ETownItem::Wheat) != 2) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_FAR_SELL_CHANGED_STATE")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("REJECT_SELL_TOOFAR_STATE_UNCHANGED"));
			if (PC->IsBagOpen()) PC->ToggleBag();
			PC->ToggleBag();
			Shot(TEXT("Economy-Bag-AfterHarvest"));
			PC->ToggleBag();
			if (!RouteTo(PC, TownEconomyRules::GShopPoint)) { FPlatformMisc::RequestExit(false); return; }
			SetStep(S, 16);
			break;
		case 16:
			if (!PC->Route.IsEmpty() || DistShop > 25.0f)
			{
				if (Timeout(S, 20.0, TEXT("return to shop"))) return;
				break;
			}
			LogView(S, TEXT("BACK_AT_SHOP"));
			PC->BeginEconomyAction(ETownEconomyAction::BuyCarrotSeed);
			SetStep(S, 17);
			break;
		case 17:
			if (V.Coins == 112 && Item(ETownItem::CarrotSeed) == 1)
			{
				LogView(S, TEXT("BUY_CARROT_OK"));
				if (!PC->IsShopOpen()) PC->ToggleShop();
				Shot(TEXT("Economy-Shop-BuySeeds"));
				PC->BeginEconomyAction(ETownEconomyAction::SellWheat);
				SetStep(S, 18);
				break;
			}
			if (Timeout(S, 3.0, TEXT("buy carrot seed"))) return;
			break;
		case 18:
			if (V.Coins == 118 && Item(ETownItem::Wheat) == 1)
			{
				LogView(S, TEXT("SELL_WHEAT_FIRST_OK"));
				PC->BeginEconomyAction(ETownEconomyAction::SellWheat);
				SetStep(S, 19);
				break;
			}
			if (Timeout(S, 3.0, TEXT("sell first wheat"))) return;
			break;
		case 19:
			if (V.Coins == 124 && Item(ETownItem::Wheat) == 0)
			{
				LogView(S, TEXT("SELL_WHEAT_SECOND_OK_PROFIT9"));
				Shot(TEXT("Economy-Shop-SoldWheat"));
				if (PC->IsShopOpen()) PC->ToggleShop();
				if (!PC->IsBagOpen()) PC->ToggleBag();
				Shot(TEXT("Economy-Bag-CarrotSeedAndCoins"));
				// Keep the view uncluttered for the following field/growth captures.
				if (PC->IsBagOpen()) PC->ToggleBag();
				PC->SelectSeed(1);
				if (!RouteTo(PC, TownEconomyRules::GPlotLocations[1])) { FPlatformMisc::RequestExit(false); return; }
				SetStep(S, 20);
				break;
			}
			if (Timeout(S, 3.0, TEXT("sell second wheat"))) return;
			break;
		case 20:
			if (!PC->Route.IsEmpty() || FVector::Dist2D(PC->GetPawn()->GetActorLocation(), TownEconomyRules::GPlotLocations[1]) > 25.0f)
			{
				if (Timeout(S, 20.0, TEXT("walk to plot1"))) return;
				break;
			}
			LogView(S, TEXT("AT_PLOT1_CARROT_SELECTED"));
			PC->PrimaryEconomyInteract();
			SetStep(S, 21);
			break;
		case 21:
			if (Item(ETownItem::CarrotSeed) == 0 && P1.Crop == ETownCropType::Carrot)
			{
				LogView(S, TEXT("PLANT_CARROT_OK"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=PLOT1_TIMING crop=Carrot startTick=%d matureTick=%d durationTicks=%d"), P1.StartedTick, P1.MatureTick, P1.MatureTick - P1.StartedTick);
				Shot(TEXT("Economy-Carrot-Planted"));
				PC->BeginEconomyAction(ETownEconomyAction::PlantCarrot, 1);
				SetStep(S, 22);
				break;
			}
			if (Timeout(S, 3.0, TEXT("plant carrot"))) return;
			break;
		case 22:
			if (Now - S->Since < 0.35) break;
			if (P1.Crop != ETownCropType::Carrot || V.Coins != 124) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_OCCUPIED_PLOT_CHANGED")); FPlatformMisc::RequestExit(false); return; }
			LogView(S, TEXT("REJECT_PLOT_OCCUPIED_STATE_UNCHANGED"));
			SetStep(S, 23);
			break;
		case 23:
		{
			const float Progress = PlotProgress(GS, 1);
			if (!S->bMidShot && Progress >= 0.45f)
			{
				S->bMidShot = true;
				LogView(S, TEXT("CARROT_GROWING"));
				Shot(TEXT("Economy-Carrot-Growing"));
			}
			if (GS->GetEstimatedServerTick() >= P1.MatureTick && S->bMidShot)
			{
				LogView(S, TEXT("CARROT_MATURE"));
				Shot(TEXT("Economy-Carrot-Mature"));
				SetStep(S, 24);
				break;
			}
			if (Timeout(S, 110.0, TEXT("carrot maturity 90s"))) return;
			break;
		}
		case 24:
			if (Now - S->Since < 0.35) break;
			PC->PrimaryEconomyInteract();
			SetStep(S, 25);
			break;
		case 25:
			if (Item(ETownItem::Carrot) == 3 && P1.Crop == ETownCropType::None)
			{
				LogView(S, TEXT("HARVEST_CARROT_OK_YIELD3"));
				Shot(TEXT("Economy-Carrot-Harvested"));
				if (PC->IsBagOpen()) PC->ToggleBag();
				if (!RouteTo(PC, TownEconomyRules::GFishingStands[0])) { FPlatformMisc::RequestExit(false); return; }
				SetStep(S, 26);
				break;
			}
			if (Timeout(S, 3.0, TEXT("harvest carrot"))) return;
			break;
		case 26:
			if (!PC->Route.IsEmpty() || FVector::Dist2D(PC->GetPawn()->GetActorLocation(), TownEconomyRules::GFishingStands[0]) > 25.0f)
			{
				if (Timeout(S, 22.0, TEXT("walk to fishing spot0"))) return;
				break;
			}
			LogView(S, TEXT("AT_WEST_BRIDGE_FISHING_SPOT"));
			PC->PrimaryEconomyInteract();
			SetStep(S, 27);
			break;
		case 27:
			if (V.FishingPhase == ETownFishingPhase::Biting)
			{
				LogView(S, TEXT("FISH_BITE_REPLICATED"));
				Shot(TEXT("Economy-Fishing-Biting"));
				SetStep(S, 271);
				break;
			}
			if (V.FishingPhase != ETownFishingPhase::Waiting) { if (Timeout(S, 1.0, TEXT("waiting cast state"))) return; break; }
			if (Timeout(S, 6.0, TEXT("fish bite"))) return;
			break;
		case 271:
			if (Now - S->Since < 0.12) break;
			PC->PrimaryEconomyInteract();
			SetStep(S, 28);
			break;
		case 28:
		{
			const int32 Fish = Item(ETownItem::Crucian) + Item(ETownItem::Carp) + Item(ETownItem::GoldenFish);
			if (Fish == 1)
			{
				S->FishCaught = Fish;
				LogView(S, TEXT("FISH_CAUGHT_ROLL1"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=CATCH_RESULT catch=%d item=%d crucian=%d carp=%d golden=%d"), Fish, V.LastCatchItem, Item(ETownItem::Crucian), Item(ETownItem::Carp), Item(ETownItem::GoldenFish));
				Shot(TEXT("Economy-Fishing-Caught1"));
				SetStep(S, 29);
				break;
			}
			if (Timeout(S, 3.0, TEXT("catch first fish"))) return;
			break;
		}
		case 29:
			if (V.FishingPhase == ETownFishingPhase::Idle)
			{
				LogView(S, TEXT("COOLDOWN_DONE_FOR_SECOND_CAST"));
				PC->PrimaryEconomyInteract();
				SetStep(S, 30);
				break;
			}
			if (Timeout(S, 3.0, TEXT("first cooldown to idle"))) return;
			break;
		case 30:
			if (V.FishingPhase == ETownFishingPhase::Biting)
			{
				LogView(S, TEXT("SECOND_BITE_DELIBERATELY_MISS"));
				SetStep(S, 31);
				break;
			}
			if (Timeout(S, 6.0, TEXT("second bite"))) return;
			break;
		case 31:
			if (V.FishingPhase == ETownFishingPhase::Cooldown)
			{
				const int32 Fish = Item(ETownItem::Crucian) + Item(ETownItem::Carp) + Item(ETownItem::GoldenFish);
				if (Fish != S->FishCaught) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_ESCAPED_ADDED_ITEM")); FPlatformMisc::RequestExit(false); return; }
				LogView(S, TEXT("FISH_ESCAPED_NO_ITEM"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=ESCAPED_NOTICE message=%s"), *PC->GetEconomyNotice());
				SetStep(S, 32);
				break;
			}
			if (Timeout(S, 3.0, TEXT("hook window expire"))) return;
			break;
		case 32:
			if (V.FishingPhase == ETownFishingPhase::Idle)
			{
				LogView(S, TEXT("COOLDOWN_DONE_FOR_THIRD_CAST"));
				PC->PrimaryEconomyInteract();
				SetStep(S, 33);
				break;
			}
			if (Timeout(S, 3.0, TEXT("second cooldown"))) return;
			break;
		case 33:
			if (V.FishingPhase == ETownFishingPhase::Biting)
			{
				LogView(S, TEXT("THIRD_BITE_REPLICATED"));
				SetStep(S, 331);
				break;
			}
			if (Timeout(S, 6.0, TEXT("third bite"))) return;
			break;
		case 331:
			if (Now - S->Since < 0.10) break;
			PC->PrimaryEconomyInteract();
			SetStep(S, 34);
			break;
		case 34:
		{
			const int32 Fish = Item(ETownItem::Crucian) + Item(ETownItem::Carp) + Item(ETownItem::GoldenFish);
			if (Fish == 2 && V.FishingPhase == ETownFishingPhase::Cooldown)
			{
				S->FishCaught = Fish;
				LogView(S, TEXT("FISH_CAUGHT_ROLL2"));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=CATCH_RESULT catch=%d item=%d crucian=%d carp=%d golden=%d"), Fish, V.LastCatchItem, Item(ETownItem::Crucian), Item(ETownItem::Carp), Item(ETownItem::GoldenFish));
				Shot(TEXT("Economy-Fishing-Caught2"));
				if (!RouteTo(PC, TownEconomyRules::GShopPoint)) { FPlatformMisc::RequestExit(false); return; }
				SetStep(S, 35);
				break;
			}
			if (Timeout(S, 3.0, TEXT("third reel outcome"))) return;
			break;
		}
		case 35:
			if (!PC->Route.IsEmpty() || DistShop > 25.0f)
			{
				if (Timeout(S, 20.0, TEXT("walk from lake to shop"))) return;
				break;
			}
			if (PC->IsBagOpen()) PC->ToggleBag();
			{
				ETownEconomyAction Action = ETownEconomyAction::SellWheat;
				S->SellItem = INDEX_NONE;
				if (Item(ETownItem::Carrot) > 0) { Action = ETownEconomyAction::SellCarrot; S->SellItem = 3; }
				else if (Item(ETownItem::Crucian) > 0) { Action = ETownEconomyAction::SellCrucian; S->SellItem = 4; }
				else if (Item(ETownItem::Carp) > 0) { Action = ETownEconomyAction::SellCarp; S->SellItem = 5; }
				else if (Item(ETownItem::GoldenFish) > 0) { Action = ETownEconomyAction::SellGoldenFish; S->SellItem = 6; }
				if (S->SellItem == INDEX_NONE)
				{
					LogView(S, TEXT("ALL_GOODS_SOLD_FINAL"));
					UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=HARNESS_COMPLETE finalCoins=%d finalItems=%d expectedNetProfit=%d"), V.Coins, V.Items.Num(), V.Coins - 120);
					if (!PC->IsBagOpen()) PC->ToggleBag();
					Shot(TEXT("Economy-Bag-Final"));
					SetStep(S, 99);
					break;
				}
				S->CoinsBefore = V.Coins;
				S->Request = FGuid::NewGuid();
				PC->BeginEconomyAction(Action);
				SetStep(S, 36);
			}
			break;
		case 36:
			if (V.Coins != S->CoinsBefore)
			{
				const int32 ExpectedGain = S->SellItem == 3 ? 6 : (S->SellItem == 4 ? 5 : (S->SellItem == 5 ? 8 : 20));
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=SELL_GOOD_OK soldItemIndex=%d gain=%d coins=%d expectedGain=%d"), S->SellItem, V.Coins - S->CoinsBefore, V.Coins, ExpectedGain);
				if (V.Coins - S->CoinsBefore != ExpectedGain) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Economy] event=FAIL_WRONG_SALE_PRICE")); FPlatformMisc::RequestExit(false); return; }
				SetStep(S, 35);
				break;
			}
			if (Timeout(S, 3.0, TEXT("sell one crop/fish"))) return;
			break;
		case 99:
			if (Now - S->Since < 3.0) break;
			UE_LOG(LogTemp, Display, TEXT("[TownTest][Economy] event=HARNESS_EXIT_OK"));
			FPlatformMisc::RequestExit(false);
			return;
		default:
			break;
		}
		if (S->PC.IsValid()) Arm(S);
	}
};
#endif
