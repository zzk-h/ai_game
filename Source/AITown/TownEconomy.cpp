#include "TownEconomy.h"
#include "TownEconomyRules.h"
#include "TownGameState.h"
#include "TownPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* ActionName(ETownEconomyAction Action)
	{
		switch (Action)
		{
		case ETownEconomyAction::BuyWheatSeed: return TEXT("BuyWheatSeed");
		case ETownEconomyAction::BuyCarrotSeed: return TEXT("BuyCarrotSeed");
		case ETownEconomyAction::SellWheat: return TEXT("SellWheat");
		case ETownEconomyAction::SellCarrot: return TEXT("SellCarrot");
		case ETownEconomyAction::SellCrucian: return TEXT("SellCrucian");
		case ETownEconomyAction::SellCarp: return TEXT("SellCarp");
		case ETownEconomyAction::SellGoldenFish: return TEXT("SellGoldenFish");
		case ETownEconomyAction::PlantWheat: return TEXT("PlantWheat");
		case ETownEconomyAction::PlantCarrot: return TEXT("PlantCarrot");
		case ETownEconomyAction::Harvest: return TEXT("Harvest");
		case ETownEconomyAction::CastLine: return TEXT("CastLine");
		case ETownEconomyAction::Reel: return TEXT("Reel");
		default: return TEXT("Unknown");
		}
	}

	float Distance2DTo(const ATownPlayerController* PC, const FVector& Point)
	{
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		return Pawn ? static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), Point)) : BIG_NUMBER;
	}
}

void UTownEconomy::Initialize(UWorld* InWorld, int64 StartGameSeconds)
{
	if (bInitialized) return;
	World = InWorld;
	WorldView = FTownEconomyWorldView();
	WorldView.Plots.SetNum(TownEconomyRules::NumPlots);
	for (int32 i = 0; i < WorldView.Plots.Num(); ++i)
	{
		WorldView.Plots[i] = FTownPlotSnapshot();
		WorldView.Plots[i].Crop = ETownCropType::None;
	}
	int32 SeedOverride = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("TownEconomySeed="), SeedOverride))
	{
		Random.Initialize(SeedOverride);
	}
	else
	{
		Random.Initialize(static_cast<int32>((FPlatformTime::Cycles64() ^ static_cast<uint64>(StartGameSeconds)) & 0x7fffffff));
	}
	bInitialized = true;
	PublishWorld();
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=Init plots=%d items=%d startCoins=%d tickHz=20 wheatGrowTicks=%d carrotGrowTicks=%d biteWaitTicks=[%d,%d] hookWindowTicks=%d seed=%d"),
		TownEconomyRules::NumPlots, TownEconomyRules::NumItems, TownEconomyRules::StartingCoins,
		TownEconomyRules::WheatGrowTicks, TownEconomyRules::CarrotGrowTicks,
		TownEconomyRules::BiteWaitMinTicks, TownEconomyRules::BiteWaitMaxTicks, TownEconomyRules::HookWindowTicks, Random.GetCurrentSeed());
}

void UTownEconomy::Shutdown()
{
	Players.Reset();
	PlayerIndexByKey.Reset();
	World = nullptr;
	bInitialized = false;
}

void UTownEconomy::PublishWorld()
{
	if (!World) return;
	if (ATownGameState* GS = World->GetGameState<ATownGameState>())
	{
		GS->ServerPublishEconomySnapshot(WorldView);
	}
}

UTownEconomy::FPlayerRecord* UTownEconomy::FindByOwner(const ATownPlayerController* PC)
{
	return const_cast<FPlayerRecord*>(static_cast<const UTownEconomy*>(this)->FindByOwner(PC));
}

const UTownEconomy::FPlayerRecord* UTownEconomy::FindByOwner(const ATownPlayerController* PC) const
{
	for (const FPlayerRecord& Record : Players)
	{
		if (Record.Owner.IsValid() && Record.Owner.Get() == PC) return &Record;
	}
	return nullptr;
}

void UTownEconomy::RegisterPlayer(ATownPlayerController* PC, const FString& AccountKey)
{
	if (!PC || AccountKey.IsEmpty()) return;
	FPlayerRecord* Existing = nullptr;
	if (const int32* Index = PlayerIndexByKey.Find(AccountKey))
	{
		if (Players.IsValidIndex(*Index)) Existing = &Players[*Index];
	}
	if (!Existing)
	{
		const int32 NewIndex = Players.AddDefaulted();
		PlayerIndexByKey.Add(AccountKey, NewIndex);
		Existing = &Players[NewIndex];
		Existing->AccountKey = AccountKey;
		Existing->View.Coins = TownEconomyRules::StartingCoins;
		Existing->View.Items.Init(0, TownEconomyRules::NumItems);
		Existing->View.FishingPhase = ETownFishingPhase::Idle;
		Existing->View.FishingSpot = INDEX_NONE;
		Existing->View.LastCatchItem = INDEX_NONE;
		Existing->View.Revision = 0;
	}
	Existing->Owner = PC;
	// Fishing is an online live action; crops/wallet/inventory remain in the session.
	Existing->View.FishingPhase = ETownFishingPhase::Idle;
	Existing->View.FishingSpot = INDEX_NONE;
	Existing->View.LastCatchItem = INDEX_NONE;
	Existing->BiteTick = Existing->HookDeadlineTick = Existing->CooldownEndTick = 0;
	PushPlayer(*Existing);
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=PLAYER_ENTER key=%s pc=%s coins=%d revision=%d"),
		*AccountKey, *PC->GetName(), Existing->View.Coins, Existing->View.Revision);
}

void UTownEconomy::UnregisterPlayer(ATownPlayerController* PC)
{
	FPlayerRecord* Record = FindByOwner(PC);
	if (!Record) return;
	Record->Owner = nullptr;
	Record->View.FishingPhase = ETownFishingPhase::Idle;
	Record->View.FishingSpot = INDEX_NONE;
	Record->BiteTick = Record->HookDeadlineTick = Record->CooldownEndTick = 0;
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=PLAYER_LEAVE key=%s coins=%d revision=%d sessionRetained=1"),
		*Record->AccountKey, Record->View.Coins, Record->View.Revision);
}

void UTownEconomy::PushPlayer(FPlayerRecord& Record)
{
	if (!Record.Owner.IsValid()) return;
	Record.Owner->ServerApplyEconomyView(Record.View);
}

FTownEconomyAck UTownEconomy::Accept(FPlayerRecord& Record, const TCHAR* Code, const FString& Message)
{
	FTownEconomyAck Ack;
	Ack.bAccepted = true;
	Ack.Code = Code;
	Ack.Message = Message;
	Ack.Revision = Record.View.Revision;
	return Ack;
}

FTownEconomyAck UTownEconomy::Reject(const TCHAR* Code, const FString& Message, FPlayerRecord& Record)
{
	FTownEconomyAck Ack;
	Ack.bAccepted = false;
	Ack.Code = Code;
	Ack.Message = Message;
	Ack.Revision = Record.View.Revision;
	return Ack;
}

void UTownEconomy::LogAction(const TCHAR* Outcome, const FString& AccountKey, ETownEconomyAction Action, int32 Target, const FTownEconomyAck& Ack) const
{
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=%s key=%s action=%s target=%d accepted=%d code=%s revision=%d deltaCoins=%d itemDelta[%d]=%d message=%s"),
		Outcome, *AccountKey, ActionName(Action), Target, Ack.bAccepted ? 1 : 0, *Ack.Code, Ack.Revision, Ack.DeltaCoins, Ack.ItemIndex, Ack.DeltaItem, *Ack.Message);
}

FTownEconomyAck UTownEconomy::HandleAction(ATownPlayerController* PC, ETownEconomyAction Action, int32 TargetIndex, const FGuid& RequestId)
{
	FPlayerRecord* Record = FindByOwner(PC);
	if (!Record)
	{
		FTownEconomyAck Ack;
		Ack.bAccepted = false; Ack.Code = TEXT("NotInTown"); Ack.Message = TEXT("尚未进入小镇");
		++RejectedCount;
		return Ack;
	}
	if (!RequestId.IsValid())
	{
		FTownEconomyAck Ack = Reject(TEXT("InvalidRequest"), TEXT("请求编号无效"), *Record);
		LogAction(TEXT("ECON_REJECT"), Record->AccountKey, Action, TargetIndex, Ack);
		return Ack;
	}
	if (const FTownEconomyAck* Previous = Record->Acks.Find(RequestId))
	{
		++ReplayCount;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=ECON_REPLAY key=%s action=%s request=%s originalAccepted=%d code=%s revision=%d noMutation=1"),
			*Record->AccountKey, ActionName(Action), *RequestId.ToString(EGuidFormats::DigitsWithHyphens), Previous->bAccepted ? 1 : 0, *Previous->Code, Previous->Revision);
		return *Previous;
	}

	FTownEconomyAck Ack;
	bool bStateChanged = false;
	bool bWorldChanged = false;
	auto Finish = [&](FTownEconomyAck Result)
	{
		if (Result.bAccepted)
		{
			// Publish after validation and all atomic mutations are complete.
			PushPlayer(*Record);
			if (bWorldChanged) PublishWorld();
			++Record->AcceptedCount;
			++AcceptedCount;
		}
		else
		{
			++Record->RejectedCount;
			++RejectedCount;
		}
		Record->Acks.Add(RequestId, Result);
		if (Record->Owner.IsValid())
		{
			Record->Owner->ClientEconomyFeedback(Result.Message, Result.bAccepted, Result.Code);
		}
		LogAction(Result.bAccepted ? TEXT("ECON_ACCEPT") : TEXT("ECON_REJECT"), Record->AccountKey, Action, TargetIndex, Result);
		return Result;
	};

	switch (Action)
	{
	case ETownEconomyAction::BuyWheatSeed:
	case ETownEconomyAction::BuyCarrotSeed:
	{
		if (Distance2DTo(PC, TownEconomyRules::GShopPoint) > TownEconomyRules::ShopUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("请到镇中心商店柜台前再买卖"), *Record));
		const ETownItem Item = Action == ETownEconomyAction::BuyWheatSeed ? ETownItem::WheatSeed : ETownItem::CarrotSeed;
		const int32 Index = TownEconomyRules::Index(Item);
		const int32 Price = TownEconomyRules::Def(Item).BuyPrice;
		if (Record->View.Coins < Price) return Finish(Reject(TEXT("InsufficientCoins"), TEXT("金币不足"), *Record));
		Record->View.Coins -= Price;
		Record->View.Items[Index]++;
		++Record->View.Revision;
		Ack = Accept(*Record, TEXT("Purchased"), FString::Printf(TEXT("买入%s ×1，花费%d金币"), TownEconomyRules::Def(Item).Name, Price));
		Ack.DeltaCoins = -Price; Ack.ItemIndex = Index; Ack.DeltaItem = 1;
		return Finish(Ack);
	}
	case ETownEconomyAction::SellWheat:
	case ETownEconomyAction::SellCarrot:
	case ETownEconomyAction::SellCrucian:
	case ETownEconomyAction::SellCarp:
	case ETownEconomyAction::SellGoldenFish:
	{
		if (Distance2DTo(PC, TownEconomyRules::GShopPoint) > TownEconomyRules::ShopUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("请到镇中心商店柜台前再买卖"), *Record));
		ETownItem Item = ETownItem::Wheat;
		switch (Action)
		{
		case ETownEconomyAction::SellWheat: Item = ETownItem::Wheat; break;
		case ETownEconomyAction::SellCarrot: Item = ETownItem::Carrot; break;
		case ETownEconomyAction::SellCrucian: Item = ETownItem::Crucian; break;
		case ETownEconomyAction::SellCarp: Item = ETownItem::Carp; break;
		default: Item = ETownItem::GoldenFish; break;
		}
		const int32 Index = TownEconomyRules::Index(Item);
		const int32 Price = TownEconomyRules::Def(Item).SellPrice;
		if (Record->View.Items[Index] <= 0) return Finish(Reject(TEXT("NoItem"), FString::Printf(TEXT("背包里没有%s可卖"), TownEconomyRules::Def(Item).Name), *Record));
		Record->View.Items[Index]--;
		Record->View.Coins += Price;
		++Record->View.Revision;
		Ack = Accept(*Record, TEXT("Sold"), FString::Printf(TEXT("卖出%s ×1，获得%d金币"), TownEconomyRules::Def(Item).Name, Price));
		Ack.DeltaCoins = Price; Ack.ItemIndex = Index; Ack.DeltaItem = -1;
		return Finish(Ack);
	}
	case ETownEconomyAction::PlantWheat:
	case ETownEconomyAction::PlantCarrot:
	{
		if (!WorldView.Plots.IsValidIndex(TargetIndex)) return Finish(Reject(TEXT("InvalidTarget"), TEXT("没有这块田"), *Record));
		const FVector PlotPosition = TownEconomyRules::GPlotLocations[TargetIndex];
		if (Distance2DTo(PC, PlotPosition) > TownEconomyRules::PlotUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离这块田太远了"), *Record));
		FTownPlotSnapshot& Plot = WorldView.Plots[TargetIndex];
		if (Plot.Crop != ETownCropType::None) return Finish(Reject(TEXT("PlotOccupied"), TEXT("这块田已经种着作物"), *Record));
		const ETownItem Seed = Action == ETownEconomyAction::PlantWheat ? ETownItem::WheatSeed : ETownItem::CarrotSeed;
		const int32 SeedIndex = TownEconomyRules::Index(Seed);
		if (Record->View.Items[SeedIndex] <= 0) return Finish(Reject(TEXT("NoSeed"), FString::Printf(TEXT("没有%s，请先到商店购买"), TownEconomyRules::Def(Seed).Name), *Record));
		const bool bWheat = Action == ETownEconomyAction::PlantWheat;
		Record->View.Items[SeedIndex]--;
		Plot.Crop = bWheat ? ETownCropType::Wheat : ETownCropType::Carrot;
		// StartedTick/MatureTick are assigned from the global fixed tick passed to TickEconomy cached in LastServerTick.
		Plot.StartedTick = LastServerTick;
		Plot.MatureTick = LastServerTick + (bWheat ? TownEconomyRules::WheatGrowTicks : TownEconomyRules::CarrotGrowTicks);
		++WorldView.Revision;
		Plot.Revision = WorldView.Revision;
		++Record->View.Revision;
		bWorldChanged = true;
		Ack = Accept(*Record, TEXT("Planted"), FString::Printf(TEXT("在%d号田播下%s种子"), TargetIndex + 1, bWheat ? TEXT("小麦") : TEXT("胡萝卜")));
		Ack.ItemIndex = SeedIndex; Ack.DeltaItem = -1;
		return Finish(Ack);
	}
	case ETownEconomyAction::Harvest:
	{
		if (!WorldView.Plots.IsValidIndex(TargetIndex)) return Finish(Reject(TEXT("InvalidTarget"), TEXT("没有这块田"), *Record));
		const FVector PlotPosition = TownEconomyRules::GPlotLocations[TargetIndex];
		if (Distance2DTo(PC, PlotPosition) > TownEconomyRules::PlotUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离这块田太远了"), *Record));
		FTownPlotSnapshot& Plot = WorldView.Plots[TargetIndex];
		if (Plot.Crop == ETownCropType::None) return Finish(Reject(TEXT("NothingToHarvest"), TEXT("这块田还没有作物"), *Record));
		if (LastServerTick < Plot.MatureTick) return Finish(Reject(TEXT("NotMature"), FString::Printf(TEXT("作物还没成熟，还需%.1f秒"), (Plot.MatureTick - LastServerTick) / 20.0f), *Record));
		const bool bWheat = Plot.Crop == ETownCropType::Wheat;
		const ETownItem Produce = bWheat ? ETownItem::Wheat : ETownItem::Carrot;
		const int32 Yield = bWheat ? TownEconomyRules::WheatYield : TownEconomyRules::CarrotYield;
		const int32 ItemIndex = TownEconomyRules::Index(Produce);
		Record->View.Items[ItemIndex] += Yield;
		Plot.Crop = ETownCropType::None;
		Plot.StartedTick = 0; Plot.MatureTick = 0;
		++WorldView.Revision;
		Plot.Revision = WorldView.Revision;
		++Record->View.Revision;
		bWorldChanged = true;
		Ack = Accept(*Record, TEXT("Harvested"), FString::Printf(TEXT("收获%s ×%d，已放入背包"), TownEconomyRules::Def(Produce).Name, Yield));
		Ack.ItemIndex = ItemIndex; Ack.DeltaItem = Yield;
		return Finish(Ack);
	}
	case ETownEconomyAction::CastLine:
	{
		if (!TownEconomyRules::GFishingStands || TargetIndex < 0 || TargetIndex >= TownEconomyRules::NumFishingSpots) return Finish(Reject(TEXT("InvalidTarget"), TEXT("那里不能钓鱼"), *Record));
		if (Distance2DTo(PC, TownEconomyRules::GFishingStands[TargetIndex]) > TownEconomyRules::FishingUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离这个钓点太远了"), *Record));
		if (Record->View.FishingPhase != ETownFishingPhase::Idle) return Finish(Reject(TEXT("BusyFishing"), TEXT("已经抛竿了，先专注眼前这条鱼"), *Record));
		Record->View.FishingPhase = ETownFishingPhase::Waiting;
		Record->View.FishingSpot = TargetIndex;
		Record->View.LastCatchItem = INDEX_NONE;
		Record->BiteTick = LastServerTick + TownEconomyRules::BiteWaitMinTicks + Random.RandHelper(TownEconomyRules::BiteWaitMaxTicks - TownEconomyRules::BiteWaitMinTicks + 1);
		Record->HookDeadlineTick = 0;
		++Record->View.Revision;
		Ack = Accept(*Record, TEXT("Cast"), TEXT("抛竿成功，等待鱼儿咬钩…"));
		Ack.ItemIndex = INDEX_NONE;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=FISH_CAST key=%s tick=%d spot=%d scheduledBiteTick=%d waitTicks=%d"),
			*Record->AccountKey, LastServerTick, TargetIndex, Record->BiteTick, Record->BiteTick - LastServerTick);
		return Finish(Ack);
	}
	case ETownEconomyAction::Reel:
	{
		if (Record->View.FishingPhase == ETownFishingPhase::Waiting) return Finish(Reject(TEXT("NotBiting"), TEXT("还没咬钩，别急着收竿"), *Record));
		if (Record->View.FishingPhase != ETownFishingPhase::Biting) return Finish(Reject(TEXT("NotFishing"), TEXT("现在没有鱼咬钩"), *Record));
		if (LastServerTick > Record->HookDeadlineTick) return Finish(Reject(TEXT("TooLate"), TEXT("收竿晚了，鱼跑了"), *Record));
		const int32 Roll = Random.RandRange(1, 100);
		const ETownItem Catch = Roll <= 70 ? ETownItem::Crucian : (Roll <= 95 ? ETownItem::Carp : ETownItem::GoldenFish);
		const int32 CatchIndex = TownEconomyRules::Index(Catch);
		Record->View.Items[CatchIndex]++;
		Record->View.FishingPhase = ETownFishingPhase::Cooldown;
		Record->View.FishingSpot = INDEX_NONE;
		Record->View.LastCatchItem = CatchIndex;
		Record->CooldownEndTick = LastServerTick + TownEconomyRules::ReelCooldownTicks;
		++Record->View.Revision;
		Ack = Accept(*Record, TEXT("Caught"), FString::Printf(TEXT("钓到%s！已放入背包，商店收购价%d金币"), TownEconomyRules::Def(Catch).Name, TownEconomyRules::Def(Catch).SellPrice));
		Ack.ItemIndex = CatchIndex; Ack.DeltaItem = 1;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=FISH_CAUGHT key=%s tick=%d hookWindowTicks=%d roll=%d item=%s price=%d cooldownEndTick=%d"),
			*Record->AccountKey, LastServerTick, Record->HookDeadlineTick - Record->BiteTick, Roll, TownEconomyRules::Def(Catch).Name, TownEconomyRules::Def(Catch).SellPrice, Record->CooldownEndTick);
		return Finish(Ack);
	}
	default:
		return Finish(Reject(TEXT("UnknownAction"), TEXT("未知操作"), *Record));
	}
}

void UTownEconomy::TickEconomy(int64 ServerTick)
{
	LastServerTick = static_cast<int32>(ServerTick);
	if (!bInitialized) return;
	for (FPlayerRecord& Record : Players)
	{
		if (Record.View.FishingPhase == ETownFishingPhase::Waiting && LastServerTick >= Record.BiteTick)
		{
			Record.View.FishingPhase = ETownFishingPhase::Biting;
			Record.HookDeadlineTick = Record.BiteTick + TownEconomyRules::HookWindowTicks;
			++Record.View.Revision;
			if (Record.Owner.IsValid())
			{
				Record.Owner->ClientEconomyFeedback(TEXT("鱼咬钩了！快收竿！"), true, TEXT("Bite"));
			}
			PushPlayer(Record);
			UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=FISH_BITE key=%s tick=%d deadlineTick=%d hookWindowTicks=%d"),
				*Record.AccountKey, LastServerTick, Record.HookDeadlineTick, TownEconomyRules::HookWindowTicks);
		}
		else if (Record.View.FishingPhase == ETownFishingPhase::Biting && LastServerTick > Record.HookDeadlineTick)
		{
			Record.View.FishingPhase = ETownFishingPhase::Cooldown;
			Record.View.FishingSpot = INDEX_NONE;
			Record.View.LastCatchItem = INDEX_NONE;
			Record.CooldownEndTick = LastServerTick + TownEconomyRules::ReelCooldownTicks;
			++Record.View.Revision;
			if (Record.Owner.IsValid())
			{
				Record.Owner->ClientEconomyFeedback(TEXT("收竿晚了，鱼跑了…"), false, TEXT("Escaped"));
			}
			PushPlayer(Record);
			UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=FISH_ESCAPED key=%s tick=%d deadlineTick=%d cooldownEndTick=%d reason=MissedHookWindow"),
				*Record.AccountKey, LastServerTick, Record.HookDeadlineTick, Record.CooldownEndTick);
		}
		else if (Record.View.FishingPhase == ETownFishingPhase::Cooldown && LastServerTick >= Record.CooldownEndTick)
		{
			Record.View.FishingPhase = ETownFishingPhase::Idle;
			Record.View.LastCatchItem = INDEX_NONE;
			++Record.View.Revision;
			PushPlayer(Record);
		}
	}
}

bool UTownEconomy::GetPlayerViewCopy(const FString& AccountKey, FTownPlayerEconomyView& OutView) const
{
	if (const int32* Index = PlayerIndexByKey.Find(AccountKey))
	{
		if (Players.IsValidIndex(*Index))
		{
			OutView = Players[*Index].View;
			return true;
		}
	}
	return false;
}
