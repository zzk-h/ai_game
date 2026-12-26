#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownEconomyRules.h"
#include "TownWalkMap.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "UnrealClient.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"

/**
 * Local acceptance for P11 player-shop trade only (-TownShopTradePlay).
 * It clicks the actual building bounding box through the controller's screen-hit entry,
 * purchases all six foods through real RPCs, then produces and sells rice/fish for coins.
 * Server tick overrides may shorten production in this focused trade run; no price/balance is faked.
 */
struct FTownShopTest
{
	struct FState
	{
		TWeakObjectPtr<ATownPlayerController> PC;
		int32 Step = 0;
		double Since = 0.0;
		FGuid Request;
		int32 OpenSerial = 0;
	};
	static void Arm(TSharedPtr<FState> S)
	{
		FTimerHandle H;
		if (S.IsValid() && S->PC.IsValid()) S->PC->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([S]() { Update(S); }), 0.05f, false);
	}
	static void Start(ATownPlayerController& PC)
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("TownShopTradePlay")) || PC.GetNetMode() != NM_Client || PC.GetWorld()->URL.Host != TEXT("127.0.0.1")) return;
		TSharedPtr<FState> S = MakeShared<FState>(); S->PC = &PC; S->Since = FPlatformTime::Seconds(); S->Step = 1;
		PC.ServerEntry(TEXT("商店验收"), TEXT("2468"), true);
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Shop] event=HARNESS_START"));
		Arm(S);
	}
	static void Set(TSharedPtr<FState> S, int32 N) { S->Step = N; S->Since = FPlatformTime::Seconds(); }
	static bool Timeout(TSharedPtr<FState> S, double Sec, const TCHAR* Where)
	{
		if (FPlatformTime::Seconds() - S->Since <= Sec) return false;
		UE_LOG(LogTemp, Error, TEXT("[TownTest][Shop] event=FAIL step=%d timeout=%.1f where=%s"), S->Step, Sec, Where);
		FPlatformMisc::RequestExit(false); return true;
	}
	static void Fail(const TCHAR* What) { UE_LOG(LogTemp, Error, TEXT("[TownTest][Shop] event=FAIL_CHECK %s"), What); FPlatformMisc::RequestExit(false); }
	static void Shot(const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FString(Name), true, true); UE_LOG(LogTemp, Display, TEXT("[TownTest][Shop] event=SHOT name=%s"), Name); }
	static void Log(TSharedPtr<FState> S, const TCHAR* Event)
	{
		ATownPlayerController* PC = S->PC.Get(); if (!PC) return; const auto& V = PC->GetEconomyView(); auto I = [&V](int i) { return V.Items.IsValidIndex(i) ? V.Items[i] : -1; };
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Shop] event=%s step=%d coins=%d rice=%d fish=%d foods=[%d,%d,%d|%d,%d,%d] page=%d shopOpen=%d serial=%d rev=%d notice=%s"),
			Event, S->Step, V.Coins, I(0), I(1), I(2), I(3), I(4), I(5), I(6), I(7), PC->GetShopPage(), PC->IsShopOpen() ? 1 : 0, PC->GetShopOpenSerial(), V.Revision, *PC->GetEconomyNotice());
	}
	static bool Route(ATownPlayerController* PC, const FVector& Goal)
	{
		TArray<FVector> Points; auto* Map = PC->GetWorld()->GetSubsystem<UTownWalkMap>();
		if (!Map || !PC->GetPawn() || !Map->FindRoute(PC->GetPawn()->GetActorLocation(), Goal, Points)) { Fail(TEXT("Route")); return false; }
		PC->Route = MoveTemp(Points); PC->Stalled = 0; PC->LastPoint = PC->GetPawn()->GetActorLocation(); return true;
	}
	static bool ClickShopBuilding(TSharedPtr<FState> S)
	{
		ATownPlayerController* PC = S->PC.Get(); FBox Box(EForceInit::ForceInit);
		for (TActorIterator<AStaticMeshActor> It(PC->GetWorld()); It; ++It)
		{
			const UStaticMeshComponent* MC = It->GetStaticMeshComponent(); const UStaticMesh* Mesh = MC ? MC->GetStaticMesh() : nullptr;
			if (Mesh && Mesh->GetName().Equals(TEXT("building_tavern_red"), ESearchCase::IgnoreCase)) Box += It->GetComponentsBoundingBox(true);
		}
		if (!Box.IsValid) { Fail(TEXT("NoActualShopMeshInWorld")); return false; }
		FVector Center, Extent; Box.GetCenterAndExtents(Center, Extent);
		// The AABB centre is near the roof and can project just above the viewport at spawn.
		// Click a lower interior point of the same real mesh bounds so the mouse-pixel proof is on-screen.
		const FVector Probe = Center - FVector(0.0, 0.0, Extent.Z * 0.48);
		FVector2D Screen; int32 ViewX = 0, ViewY = 0; PC->GetViewportSize(ViewX, ViewY);
		if (!PC->ProjectWorldLocationToScreen(Probe, Screen) || Screen.X < 1 || Screen.Y < 1 || Screen.X >= ViewX - 1 || Screen.Y >= ViewY - 1) { Fail(TEXT("ProjectBuildingClickablePointOnScreen")); return false; }
		const bool bConsumed = PC->TryInteractShopAtScreen(static_cast<float>(Screen.X), static_cast<float>(Screen.Y));
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Shop] event=BUILDING_CLICK_ACTUAL_MESH mesh=building_tavern_red clickWorld=%s visiblePixel=(%.1f,%.1f) viewport=(%d,%d) consumed=%d near=%d open=%d page=%d serial=%d"),
			*Probe.ToString(), Screen.X, Screen.Y, ViewX, ViewY, bConsumed ? 1 : 0, PC->IsNearShop() ? 1 : 0, PC->IsShopOpen() ? 1 : 0, PC->GetShopPage(), PC->GetShopOpenSerial());
		return bConsumed;
	}
	static void Update(TSharedPtr<FState> S)
	{
		ATownPlayerController* PC = S->PC.Get(); if (!PC) return;
		if (S->Step == 1) { if (FPlatformTime::Seconds() - S->Since >= .55) { PC->ServerEntry(TEXT("商店验收"), TEXT("2468"), false); Set(S, 2); } Arm(S); return; }
		if (!PC->bInTown || !PC->GetPawn()) { if (!Timeout(S, 12, TEXT("login"))) Arm(S); return; }
		const double Now = FPlatformTime::Seconds(); auto* GS = Cast<ATownGameState>(PC->GetWorld()->GetGameState()); const auto& V = PC->GetEconomyView();
		if (!GS || V.Items.Num() != 8 || GS->GetEconomyWorldView().Plots.Num() != 6) { if (!Timeout(S, 12, TEXT("initial view"))) Arm(S); return; }
		const auto I = [&V](int i) { return V.Items.IsValidIndex(i) ? V.Items[i] : -1; };
		const auto& PV = GS->GetEconomyWorldView(); const int64 NowTick = GS->GetEstimatedServerTick();
		const FVector Loc = PC->GetPawn()->GetActorLocation();
		const float DPlot0 = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GPlotLocations[0]));
		const float DBank = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GFishingStands[0]));
		const float DShop = static_cast<float>(FVector::Dist2D(Loc, TownEconomyRules::GShopPoint));
		const FString ShopPrompt = PC->GetEconomyNotice();
		switch (S->Step)
		{
		case 2:
			if (V.Coins == 120 && V.Revision == 0 && PC->GetShopOpenSerial() == 0)
			{
				if (Now - S->Since < .45) break; // let follow camera settle so actual projected building centre is on-screen.
				Log(S, TEXT("INITIAL_120_COINS_8_SLOTS")); if (!ClickShopBuilding(S)) return;
				if (!PC->IsShopOpen() || PC->GetShopPage() != 0 || PC->GetShopOpenSerial() != 1) { Fail(TEXT("FirstBuildingClickShouldOpenOrdinaryPurchase")); return; }
				Log(S, TEXT("BUILDING_CLICK_OPEN_OK_DEFAULT_BUY_ORDINARY")); Set(S, 3);
			} else if (Timeout(S, 4, TEXT("initial state"))) return; break;
		case 3:
			if (Now - S->Since < .35) break;
			Shot(TEXT("P11-Shop-Buy-Ordinary")); S->Request = FGuid::NewGuid(); PC->ServerEconomyAction(ETownEconomyAction::BuyRiceBall, INDEX_NONE, S->Request); Set(S, 4); break;
		case 4:
			if (V.Coins == 114 && I(2) == 1 && I(3) + I(4) + I(5) + I(6) + I(7) == 0)
			{
				Log(S, TEXT("BUY_RICE_BALL_OK_6G")); PC->ServerEconomyAction(ETownEconomyAction::BuyRiceBall, INDEX_NONE, S->Request); Set(S, 5);
			} else if (Timeout(S, 3, TEXT("buy rice ball"))) return; break;
		case 5:
			if (Now - S->Since < .35) break;
			if (V.Coins != 114 || I(2) != 1) { Fail(TEXT("BuyReplayMustNotChargeOrGrantAgain")); return; }
			Log(S, TEXT("BUY_REPLAY_NO_DOUBLE_CHARGE_ITEM")); PC->BeginEconomyAction(ETownEconomyAction::BuyBread); Set(S, 6); break;
		case 6:
			if (V.Coins == 106 && I(3) == 1) { Log(S, TEXT("BUY_BREAD_OK_8G")); PC->BeginEconomyAction(ETownEconomyAction::BuyCornSoup); Set(S, 7); } else if (Timeout(S, 3, TEXT("buy bread"))) return; break;
		case 7:
			if (V.Coins == 96 && I(4) == 1) { Log(S, TEXT("BUY_CORN_SOUP_OK_10G_THREE_ORDINARY_HELD")); PC->SetShopPage(1); Set(S, 8); } else if (Timeout(S, 3, TEXT("buy corn soup"))) return; break;
		case 8:
			if (Now - S->Since < 3.45) break;
			Log(S, TEXT("SWITCH_TO_PREMIUM_PAGE")); Shot(TEXT("P11-Shop-Buy-Premium")); PC->BeginEconomyAction(ETownEconomyAction::BuyCreamCake); Set(S, 9); break;
		case 9:
			if (V.Coins == 72 && I(5) == 1) { Log(S, TEXT("BUY_CREAM_CAKE_OK_24G")); PC->BeginEconomyAction(ETownEconomyAction::BuyHoneyRoastMeat); Set(S, 10); } else if (Timeout(S, 3, TEXT("buy cake"))) return; break;
		case 10:
			if (V.Coins == 40 && I(6) == 1) { Log(S, TEXT("BUY_HONEY_ROAST_MEAT_OK_32G")); PC->BeginEconomyAction(ETownEconomyAction::BuyPanSearedFishSteak); Set(S, 11); } else if (Timeout(S, 3, TEXT("buy roast"))) return; break;
		case 11:
			if (V.Coins == 0 && I(7) == 1 && I(2) == 1 && I(3) == 1 && I(4) == 1 && I(5) == 1 && I(6) == 1)
			{
				Log(S, TEXT("ALL_SIX_FOOD_TYPES_BOUGHT_SPENT_120")); PC->BeginEconomyAction(ETownEconomyAction::BuyRiceBall); Set(S, 12);
			} else if (Timeout(S, 3, TEXT("buy steak"))) return; break;
		case 12:
			if (Now - S->Since < .4) break;
			if (V.Coins != 0 || I(2) != 1) { Fail(TEXT("InsufficientCoinsMustNotChangeWalletOrInventory")); return; }
			Log(S, TEXT("INSUFFICIENT_COINS_REJECT_ZERO_CHANGE")); if (!ShopPrompt.Contains(TEXT("金币不足"))) { Fail(TEXT("MissingInsufficientCoinsFeedback")); return; }
			PC->SetShopPage(2); Set(S, 13); break;
		case 13:
			if (Now - S->Since < 3.45) break;
			if (!PC->IsShopOpen() || PC->GetShopPage() != 2) { Fail(TEXT("SellTabShouldRemainOpen")); return; }
			Log(S, TEXT("SWITCH_TO_SELL_PAGE_EMPTY_PRODUCE_HOLDING_FOOD")); Shot(TEXT("P11-Shop-Sell-EmptyProduce")); Set(S, 14); break;
		case 14:
			if (Now - S->Since < .35) break;
			if (PC->IsShopOpen()) PC->ToggleShop();
			if (!Route(PC, TownEconomyRules::GPlotLocations[0])) return; Set(S, 15); break;
		case 15:
			if (!PC->Route.IsEmpty() || DPlot0 > 25) { if (Timeout(S, 22, TEXT("walk plot0"))) return; break; }
			Log(S, TEXT("AT_PLOT0_TO_EARN_RICE")); PC->PrimaryEconomyInteract(); Set(S, 16); break;
		case 16:
			if (PV.Plots[0].Crop == ETownProductType::Rice && PV.Plots[0].OwnerAccount == V.AccountKey && V.WorkState == ETownPlayerWorkState::Idle)
			{
				Log(S, TEXT("RICE_PLANTED_FOR_SHOP_TRADE")); if (!Route(PC, TownEconomyRules::GFishingStands[0])) return; Set(S, 17);
			} else if (Timeout(S, 4, TEXT("fast planting completion"))) return; break;
		case 17:
			if (!PC->Route.IsEmpty() || DBank > 25) { if (Timeout(S, 18, TEXT("walk bank"))) return; break; }
			Log(S, TEXT("AT_BANK_TO_EARN_FISH")); PC->PrimaryEconomyInteract(); Set(S, 18); break;
		case 18:
			if (PV.FishingSpots[0].CompletedTick > 0 && V.WorkState == ETownPlayerWorkState::Idle)
			{
				Log(S, TEXT("FISH_PRODUCT_READY_TO_WAIT")); Set(S, 19);
			} else if (Timeout(S, 4, TEXT("fast fishing completion"))) return; break;
		case 19:
			if (NowTick >= FMath::Max(PV.Plots[0].ReadyTick, PV.FishingSpots[0].ReadyTick))
			{
				Log(S, TEXT("BOTH_PRODUCE_READY_IN_SHORT_TRADE_RUN")); PC->PrimaryEconomyInteract(); Set(S, 20);
			} else if (Timeout(S, 15, TEXT("short wait for produce"))) return; break;
		case 20:
			if (I(1) == 1 && PV.FishingSpots[0].OwnerAccount.IsEmpty()) { Log(S, TEXT("FISH_COLLECT_OK_FOR_SALE")); if (!Route(PC, TownEconomyRules::GPlotLocations[0])) return; Set(S, 21); } else if (Timeout(S, 3, TEXT("collect fish"))) return; break;
		case 21:
			if (!PC->Route.IsEmpty() || DPlot0 > 25) { if (Timeout(S, 20, TEXT("bank to rice"))) return; break; }
			Log(S, TEXT("AT_OWN_MATURE_RICE_FOR_SALE")); PC->PrimaryEconomyInteract(); Set(S, 22); break;
		case 22:
			if (I(0) == 1 && PV.Plots[0].Crop == ETownProductType::None) { Log(S, TEXT("RICE_HARVEST_OK_FOR_SALE")); if (!Route(PC, TownEconomyRules::GShopPoint)) return; Set(S, 23); } else if (Timeout(S, 3, TEXT("harvest rice"))) return; break;
		case 23:
			if (!PC->Route.IsEmpty() || DShop > 25) { if (Timeout(S, 22, TEXT("return to shop"))) return; break; }
			Log(S, TEXT("BACK_AT_SHOP_WITH_RICE_AND_FISH")); if (!ClickShopBuilding(S)) return;
			if (!PC->IsShopOpen() || PC->GetShopPage() != 0 || PC->GetShopOpenSerial() != 2) { Fail(TEXT("ReopenByBuildingShouldResetToBuyOrdinary")); return; }
			Log(S, TEXT("BUILDING_CLICK_REOPEN_OK_DEFAULT_RESET")); PC->SetShopPage(2); Set(S, 24); break;
		case 24:
			if (Now - S->Since < .4) break;
			if (I(0) != 1 || I(1) != 1 || I(2) != 1 || I(7) != 1) { Fail(TEXT("HoldingsBeforeSaleMismatch")); return; }
			Shot(TEXT("P11-Shop-Sell-RiceAndFish")); PC->BeginEconomyAction(ETownEconomyAction::SellPlainFish); Set(S, 25); break;
		case 25:
			if (V.Coins == 5 && I(1) == 0 && I(0) == 1) { Log(S, TEXT("SELL_FISH_OK_COINS_PLUS5")); PC->BeginEconomyAction(ETownEconomyAction::SellRice); Set(S, 26); } else if (Timeout(S, 3, TEXT("sell fish"))) return; break;
		case 26:
			if (V.Coins == 11 && I(0) == 0 && I(1) == 0)
			{
				Log(S, TEXT("SELL_RICE_OK_COINS_PLUS6_TOTAL_11")); if (I(2) != 1 || I(3) != 1 || I(4) != 1 || I(5) != 1 || I(6) != 1 || I(7) != 1) { Fail(TEXT("FoodsMustNotBeSoldOrLost")); return; }
				PC->SetShopPage(1); PC->BeginEconomyAction(ETownEconomyAction::BuyPanSearedFishSteak); Set(S, 27);
			} else if (Timeout(S, 3, TEXT("sell rice"))) return; break;
		case 27:
			if (Now - S->Since < .4) break;
			if (V.Coins != 11 || I(7) != 1) { Fail(TEXT("InsufficientCoinsAfterSalesMustBeAtomic")); return; }
			Log(S, TEXT("PREMIUM40_REJECTED_WITH_11_COINS_UNCHANGED")); UE_LOG(LogTemp, Display, TEXT("[TownTest][Shop] event=HARNESS_COMPLETE finalCoins=11 foodsHeld=[1,1,1,1,1,1] rice=0 fish=0 startCoins=120 grossSpent=120 grossEarned=11")); Set(S, 99); break;
		case 99:
			if (Now - S->Since >= 2.0) { UE_LOG(LogTemp, Display, TEXT("[TownTest][Shop] event=HARNESS_EXIT_OK")); FPlatformMisc::RequestExit(false); return; } break;
		default: break;
		}
		if (S->PC.IsValid()) Arm(S);
	}
};
#endif
