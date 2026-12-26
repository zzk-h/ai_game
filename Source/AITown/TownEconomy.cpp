#include "TownEconomy.h"
#include "TownEconomyRules.h"
#include "TownGameState.h"
#include "TownPlayerController.h"
#include "TownPlayerPawn.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* ActionName(ETownEconomyAction Action)
	{
		switch (Action)
		{
		case ETownEconomyAction::BeginPlantRice: return TEXT("BeginPlantRice");
		case ETownEconomyAction::BeginFishing: return TEXT("BeginFishing");
		case ETownEconomyAction::CancelWork: return TEXT("CancelWork");
		case ETownEconomyAction::HarvestRice: return TEXT("HarvestRice");
		case ETownEconomyAction::CollectFish: return TEXT("CollectFish");
		case ETownEconomyAction::SellRice: return TEXT("SellRice");
		case ETownEconomyAction::SellPlainFish: return TEXT("SellPlainFish");
		case ETownEconomyAction::BuyRiceBall: return TEXT("BuyRiceBall");
		case ETownEconomyAction::BuyBread: return TEXT("BuyBread");
		case ETownEconomyAction::BuyCornSoup: return TEXT("BuyCornSoup");
		case ETownEconomyAction::BuyCreamCake: return TEXT("BuyCreamCake");
		case ETownEconomyAction::BuyHoneyRoastMeat: return TEXT("BuyHoneyRoastMeat");
		case ETownEconomyAction::BuyPanSearedFishSteak: return TEXT("BuyPanSearedFishSteak");
		default: return TEXT("Unknown");
		}
	}
	const TCHAR* WorkName(ETownPlayerWorkState State)
	{
		switch (State) { case ETownPlayerWorkState::Planting: return TEXT("Planting"); case ETownPlayerWorkState::Fishing: return TEXT("Fishing"); default: return TEXT("Idle"); }
	}
	float Distance2DTo(const ATownPlayerController* PC, const FVector& Point)
	{
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		return Pawn ? static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), Point)) : BIG_NUMBER;
	}
	void SetPawnWork(ATownPlayerController* PC, ETownPlayerWorkState State)
	{
		if (ATownPlayerPawn* Pawn = PC ? Cast<ATownPlayerPawn>(PC->GetPawn()) : nullptr)
		{
			Pawn->AuthoritySetWorkState(State);
		}
	}
}

void UTownEconomy::Initialize(UWorld* InWorld, int64 StartGameSeconds)
{
	if (bInitialized) return;
	World = InWorld;
	WorldView = FTownEconomyWorldView();
	WorldView.Plots.SetNum(TownEconomyRules::NumPlots);
	WorldView.FishingSpots.SetNum(TownEconomyRules::NumFishingSpots);
	int32 Override = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("TownPlantingTicks="), Override) && Override > 0) PlantingTicks = Override;
	if (FParse::Value(FCommandLine::Get(), TEXT("TownFishingTicks="), Override) && Override > 0) FishingTicks = Override;
	if (FParse::Value(FCommandLine::Get(), TEXT("TownProductWaitTicks="), Override) && Override > 0) ProductWaitTicks = Override;
	bInitialized = true;
	PublishWorld();
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=Init plots=%d fishingSpots=%d items=%d startCoins=%d tickHz=20 plantingTicks=%d fishingTicks=%d productWaitTicks=%d seedlessRice=1"),
		TownEconomyRules::NumPlots, TownEconomyRules::NumFishingSpots, TownEconomyRules::NumItems, TownEconomyRules::StartingCoins,
		PlantingTicks, FishingTicks, ProductWaitTicks);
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
	if (World)
	{
		if (ATownGameState* GS = World->GetGameState<ATownGameState>()) GS->ServerPublishEconomySnapshot(WorldView);
	}
}

UTownEconomy::FPlayerRecord* UTownEconomy::FindByOwner(const ATownPlayerController* PC)
{
	return const_cast<FPlayerRecord*>(static_cast<const UTownEconomy*>(this)->FindByOwner(PC));
}
const UTownEconomy::FPlayerRecord* UTownEconomy::FindByOwner(const ATownPlayerController* PC) const
{
	for (const FPlayerRecord& Record : Players) if (Record.Owner.IsValid() && Record.Owner.Get() == PC) return &Record;
	return nullptr;
}

void UTownEconomy::RegisterPlayer(ATownPlayerController* PC, const FString& AccountKey)
{
	if (!PC || AccountKey.IsEmpty()) return;
	FPlayerRecord* Existing = nullptr;
	if (const int32* Index = PlayerIndexByKey.Find(AccountKey)) if (Players.IsValidIndex(*Index)) Existing = &Players[*Index];
	if (!Existing)
	{
		const int32 NewIndex = Players.AddDefaulted();
		PlayerIndexByKey.Add(AccountKey, NewIndex);
		Existing = &Players[NewIndex];
		Existing->AccountKey = AccountKey;
		Existing->View.Coins = TownEconomyRules::StartingCoins;
		Existing->View.Items.Init(0, TownEconomyRules::NumItems);
		Existing->View.Revision = 0;
	}
	Existing->Owner = PC;
	Existing->View.AccountKey = AccountKey;
	Existing->DisplayName = AccountKey;
	if (const APlayerState* PS = PC->GetPlayerState<APlayerState>()) if (!PS->GetPlayerName().IsEmpty()) Existing->DisplayName = PS->GetPlayerName();
	Existing->View.WorkState = ETownPlayerWorkState::Idle;
	Existing->View.WorkTarget = INDEX_NONE;
	Existing->View.WorkStartTick = Existing->View.WorkEndTick = 0;
	PushPlayer(*Existing);
	SetPawnWork(PC, ETownPlayerWorkState::Idle);
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=PLAYER_ENTER key=%s displayName=%s coins=%d revision=%d"), *AccountKey, *Existing->DisplayName, Existing->View.Coins, Existing->View.Revision);
}

void UTownEconomy::UnregisterPlayer(ATownPlayerController* PC)
{
	FPlayerRecord* Record = FindByOwner(PC);
	if (!Record) return;
	if (Record->View.WorkState != ETownPlayerWorkState::Idle)
	{
		const bool bPlant = Record->View.WorkState == ETownPlayerWorkState::Planting;
		const int32 Target = Record->View.WorkTarget;
		if (bPlant && WorldView.Plots.IsValidIndex(Target) && WorldView.Plots[Target].OwnerAccount == Record->AccountKey) { WorldView.Plots[Target] = FTownPlotSnapshot(); ++WorldView.Revision; PublishWorld(); }
		if (!bPlant && WorldView.FishingSpots.IsValidIndex(Target) && WorldView.FishingSpots[Target].OwnerAccount == Record->AccountKey && WorldView.FishingSpots[Target].CompletedTick == 0) { WorldView.FishingSpots[Target] = FTownFishingSpotSnapshot(); ++WorldView.Revision; PublishWorld(); }
		++WorkCancelledCount;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_CANCELLED key=%s tick=%d action=%s target=%d reason=Disconnected"), *Record->AccountKey, LastServerTick, bPlant ? TEXT("PlantRice") : TEXT("CatchFish"), Target);
	}
	Record->Owner = nullptr;
	Record->View.WorkState = ETownPlayerWorkState::Idle;
	Record->View.WorkTarget = INDEX_NONE;
	Record->View.WorkStartTick = Record->View.WorkEndTick = 0;
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=PLAYER_LEAVE key=%s coins=%d revision=%d sessionRetained=1"), *Record->AccountKey, Record->View.Coins, Record->View.Revision);
}

void UTownEconomy::PushPlayer(FPlayerRecord& Record)
{
	if (Record.Owner.IsValid()) Record.Owner->ServerApplyEconomyView(Record.View);
}
FTownEconomyAck UTownEconomy::Accept(FPlayerRecord& Record, const TCHAR* Code, const FString& Message)
{
	FTownEconomyAck Ack; Ack.bAccepted = true; Ack.Code = Code; Ack.Message = Message; Ack.Revision = Record.View.Revision; return Ack;
}
FTownEconomyAck UTownEconomy::Reject(const TCHAR* Code, const FString& Message, FPlayerRecord& Record)
{
	FTownEconomyAck Ack; Ack.bAccepted = false; Ack.Code = Code; Ack.Message = Message; Ack.Revision = Record.View.Revision; return Ack;
}
void UTownEconomy::LogAction(const TCHAR* Outcome, const FString& AccountKey, ETownEconomyAction Action, int32 Target, const FTownEconomyAck& Ack) const
{
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=%s key=%s action=%s target=%d accepted=%d code=%s revision=%d deltaCoins=%d itemIndex=%d itemDelta=%d message=%s"),
		Outcome, *AccountKey, ActionName(Action), Target, Ack.bAccepted ? 1 : 0, *Ack.Code, Ack.Revision, Ack.DeltaCoins, Ack.ItemIndex, Ack.DeltaItem, *Ack.Message);
}

FTownEconomyAck UTownEconomy::HandleAction(ATownPlayerController* PC, ETownEconomyAction Action, int32 TargetIndex, const FGuid& RequestId)
{
	FPlayerRecord* Record = FindByOwner(PC);
	if (!Record) { FTownEconomyAck Ack; Ack.Code = TEXT("NotInTown"); Ack.Message = TEXT("尚未进入小镇"); ++RejectedCount; return Ack; }
	if (!RequestId.IsValid()) { FTownEconomyAck Ack = Reject(TEXT("InvalidRequest"), TEXT("请求编号无效"), *Record); LogAction(TEXT("ECON_REJECT"), Record->AccountKey, Action, TargetIndex, Ack); return Ack; }
	if (const FTownEconomyAck* Previous = Record->Acks.Find(RequestId))
	{
		++ReplayCount;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=ECON_REPLAY key=%s action=%s originalAccepted=%d code=%s revision=%d noMutation=1"), *Record->AccountKey, ActionName(Action), Previous->bAccepted ? 1 : 0, *Previous->Code, Previous->Revision);
		return *Previous;
	}
	FTownEconomyAck Ack;
	bool bWorldChanged = false;
	auto Finish = [&](FTownEconomyAck Result)
	{
		if (Result.bAccepted) { PushPlayer(*Record); if (bWorldChanged) PublishWorld(); ++AcceptedCount; }
		else ++RejectedCount;
		Record->Acks.Add(RequestId, Result);
		if (Record->Owner.IsValid()) Record->Owner->ClientEconomyFeedback(Result.Message, Result.bAccepted, Result.Code);
		LogAction(Result.bAccepted ? TEXT("ECON_ACCEPT") : TEXT("ECON_REJECT"), Record->AccountKey, Action, TargetIndex, Result);
		return Result;
	};
	ATownPlayerPawn* TownPawn = Cast<ATownPlayerPawn>(PC->GetPawn());
	if (!TownPawn) return Finish(Reject(TEXT("NoPawn"), TEXT("角色尚未准备好"), *Record));

	if (Action != ETownEconomyAction::CancelWork && Record->View.WorkState != ETownPlayerWorkState::Idle)
		return Finish(Reject(TEXT("BusyWorking"), Record->View.WorkState == ETownPlayerWorkState::Planting ? TEXT("正在种植水稻，请先完成或取消") : TEXT("正在捕鱼，请先完成或取消"), *Record));

	switch (Action)
	{
	case ETownEconomyAction::BeginPlantRice:
	{
		if (Record->View.WorkState != ETownPlayerWorkState::Idle) return Finish(Reject(TEXT("BusyWorking"), TEXT("双手正忙"), *Record));
		if (!WorldView.Plots.IsValidIndex(TargetIndex)) return Finish(Reject(TEXT("InvalidTarget"), TEXT("没有这块田"), *Record));
		if (Distance2DTo(PC, TownEconomyRules::GPlotLocations[TargetIndex]) > TownEconomyRules::PlotUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离这块田太远了"), *Record));
		FTownPlotSnapshot& Plot = WorldView.Plots[TargetIndex];
		if (Plot.Crop != ETownProductType::None) return Finish(Reject(TEXT("PlotOccupied"), TEXT("这块田已经种着水稻"), *Record));
		if (!Plot.OwnerAccount.IsEmpty()) return Finish(Reject(TEXT("PlotReserved"), FString::Printf(TEXT("%s正在这块田种植"), *Plot.OwnerDisplayName), *Record));
		Plot = FTownPlotSnapshot();
		Plot.OwnerAccount = Record->AccountKey; Plot.OwnerDisplayName = Record->DisplayName;
		++WorldView.Revision; Plot.Revision = WorldView.Revision;
		Record->View.WorkState = ETownPlayerWorkState::Planting; Record->View.WorkTarget = TargetIndex;
		Record->View.WorkStartTick = LastServerTick; Record->View.WorkEndTick = LastServerTick + PlantingTicks;
		Record->WorkOrigin = TownPawn->GetActorLocation(); ++Record->View.Revision;
		TownPawn->GetCharacterMovement()->StopMovementImmediately(); SetPawnWork(PC, ETownPlayerWorkState::Planting);
		bWorldChanged = true;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_STARTED key=%s tick=%d action=PlantRice target=%d endTick=%d durationTicks=%d noSeedCost=1"), *Record->AccountKey, LastServerTick, TargetIndex, Record->View.WorkEndTick, PlantingTicks);
		return Finish(Accept(*Record, TEXT("WorkStarted"), FString::Printf(TEXT("开始种植水稻（%.1f秒），完成后生成未熟稻苗"), PlantingTicks / 20.0f)));
	}
	case ETownEconomyAction::BeginFishing:
	{
		if (!WorldView.FishingSpots.IsValidIndex(TargetIndex)) return Finish(Reject(TEXT("InvalidTarget"), TEXT("没有这个钓点"), *Record));
		if (Distance2DTo(PC, TownEconomyRules::GFishingStands[TargetIndex]) > TownEconomyRules::FishingUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离这个钓点太远了"), *Record));
		FTownFishingSpotSnapshot& Spot = WorldView.FishingSpots[TargetIndex];
		if (!Spot.OwnerAccount.IsEmpty() && Spot.CompletedTick > 0) return Finish(Reject(TEXT("FishAlreadyThere"), FString::Printf(TEXT("水面有%s的鱼获，钓点正被占用"), *Spot.OwnerDisplayName), *Record));
		if (!Spot.OwnerAccount.IsEmpty()) return Finish(Reject(TEXT("SpotBusy"), FString::Printf(TEXT("%s正在这里捕鱼"), *Spot.OwnerDisplayName), *Record));
		Spot = FTownFishingSpotSnapshot(); Spot.OwnerAccount = Record->AccountKey; Spot.OwnerDisplayName = Record->DisplayName;
		++WorldView.Revision; Spot.Revision = WorldView.Revision;
		Record->View.WorkState = ETownPlayerWorkState::Fishing; Record->View.WorkTarget = TargetIndex;
		Record->View.WorkStartTick = LastServerTick; Record->View.WorkEndTick = LastServerTick + FishingTicks;
		Record->WorkOrigin = TownPawn->GetActorLocation(); ++Record->View.Revision;
		TownPawn->GetCharacterMovement()->StopMovementImmediately(); SetPawnWork(PC, ETownPlayerWorkState::Fishing);
		bWorldChanged = true;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_STARTED key=%s tick=%d action=CatchFish target=%d endTick=%d durationTicks=%d baitCost=none"), *Record->AccountKey, LastServerTick, TargetIndex, Record->View.WorkEndTick, FishingTicks);
		return Finish(Accept(*Record, TEXT("WorkStarted"), FString::Printf(TEXT("开始捕鱼（%.1f秒），完成后水面出现未熟鱼获"), FishingTicks / 20.0f)));
	}
	case ETownEconomyAction::CancelWork:
	{
		const ETownPlayerWorkState Previous = Record->View.WorkState;
		if (Previous == ETownPlayerWorkState::Idle) return Finish(Reject(TEXT("NothingToCancel"), TEXT("现在没有正在进行的工作"), *Record));
		const int32 Target = Record->View.WorkTarget;
		if (Previous == ETownPlayerWorkState::Planting)
		{
			if (WorldView.Plots.IsValidIndex(Target) && WorldView.Plots[Target].OwnerAccount == Record->AccountKey)
			{
				WorldView.Plots[Target] = FTownPlotSnapshot(); ++WorldView.Revision; WorldView.Plots[Target].Revision = WorldView.Revision; bWorldChanged = true;
			}
		}
		else if (WorldView.FishingSpots.IsValidIndex(Target) && WorldView.FishingSpots[Target].OwnerAccount == Record->AccountKey && WorldView.FishingSpots[Target].CompletedTick == 0)
		{
			WorldView.FishingSpots[Target] = FTownFishingSpotSnapshot(); ++WorldView.Revision; WorldView.FishingSpots[Target].Revision = WorldView.Revision; bWorldChanged = true;
		}
		Record->View.WorkState = ETownPlayerWorkState::Idle; Record->View.WorkTarget = INDEX_NONE; Record->View.WorkStartTick = Record->View.WorkEndTick = 0; ++Record->View.Revision;
		SetPawnWork(PC, ETownPlayerWorkState::Idle); ++WorkCancelledCount;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_CANCELLED key=%s tick=%d action=%s target=%d reason=ClientCancel producedNothing=1"), *Record->AccountKey, LastServerTick, Previous == ETownPlayerWorkState::Planting ? TEXT("PlantRice") : TEXT("CatchFish"), Target);
		return Finish(Accept(*Record, TEXT("Cancelled"), Previous == ETownPlayerWorkState::Planting ? TEXT("已取消种植，本次没有水稻产出") : TEXT("已取消捕鱼，本次没有鱼获")));
	}
	case ETownEconomyAction::HarvestRice:
	{
		if (!WorldView.Plots.IsValidIndex(TargetIndex)) return Finish(Reject(TEXT("InvalidTarget"), TEXT("没有这块田"), *Record));
		FTownPlotSnapshot& Plot = WorldView.Plots[TargetIndex];
		if (Plot.Crop != ETownProductType::Rice || Plot.OwnerAccount.IsEmpty()) return Finish(Reject(TEXT("NothingToHarvest"), TEXT("这里没有可收获的水稻"), *Record));
		if (Plot.OwnerAccount != Record->AccountKey) return Finish(Reject(TEXT("NotOwner"), FString::Printf(TEXT("这是%s种的水稻，只有种植者本人能收获"), *Plot.OwnerDisplayName), *Record));
		if (LastServerTick < Plot.ReadyTick) return Finish(Reject(TEXT("NotReady"), FString::Printf(TEXT("水稻尚未成熟，还需%.1f秒"), (Plot.ReadyTick - LastServerTick) / 20.0f), *Record));
		if (Distance2DTo(PC, TownEconomyRules::GPlotLocations[TargetIndex]) > TownEconomyRules::PlotUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离自己种的水稻太远了"), *Record));
		Plot = FTownPlotSnapshot(); ++WorldView.Revision; WorldView.Plots[TargetIndex].Revision = WorldView.Revision;
		Record->View.Items[TownEconomyRules::Index(ETownItem::Rice)] += 1; ++Record->View.Revision; bWorldChanged = true;
		Ack = Accept(*Record, TEXT("Harvested"), TEXT("收获水稻 ×1，已放入背包")); Ack.ItemIndex = 0; Ack.DeltaItem = 1;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=RICE_HARVESTED key=%s tick=%d plot=%d ownerVerified=1 yield=1"), *Record->AccountKey, LastServerTick, TargetIndex);
		return Finish(Ack);
	}
	case ETownEconomyAction::CollectFish:
	{
		if (!WorldView.FishingSpots.IsValidIndex(TargetIndex)) return Finish(Reject(TEXT("InvalidTarget"), TEXT("没有这个钓点"), *Record));
		FTownFishingSpotSnapshot& Spot = WorldView.FishingSpots[TargetIndex];
		if (Spot.OwnerAccount.IsEmpty()) return Finish(Reject(TEXT("NothingToCollect"), TEXT("水面没有鱼获"), *Record));
		if (Spot.CompletedTick <= 0) return Finish(Reject(TEXT("NotReady"), TEXT("还在捕鱼，尚未产生鱼获"), *Record));
		if (Spot.OwnerAccount != Record->AccountKey) return Finish(Reject(TEXT("NotOwner"), FString::Printf(TEXT("这是%s钓到的鱼，只有本人能收取"), *Spot.OwnerDisplayName), *Record));
		if (LastServerTick < Spot.ReadyTick) return Finish(Reject(TEXT("NotReady"), FString::Printf(TEXT("普通鱼还没到可收取时间，还需%.1f秒"), (Spot.ReadyTick - LastServerTick) / 20.0f), *Record));
		if (Distance2DTo(PC, TownEconomyRules::GFishingStands[TargetIndex]) > TownEconomyRules::FishingUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("离自己的鱼获太远了"), *Record));
		Spot = FTownFishingSpotSnapshot(); ++WorldView.Revision; WorldView.FishingSpots[TargetIndex].Revision = WorldView.Revision;
		Record->View.Items[TownEconomyRules::Index(ETownItem::PlainFish)] += 1; ++Record->View.Revision; bWorldChanged = true;
		Ack = Accept(*Record, TEXT("Collected"), TEXT("收取普通鱼 ×1，已放入背包")); Ack.ItemIndex = 1; Ack.DeltaItem = 1;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=FISH_COLLECTED key=%s tick=%d spot=%d ownerVerified=1 yield=1"), *Record->AccountKey, LastServerTick, TargetIndex);
		return Finish(Ack);
	}
	case ETownEconomyAction::SellRice:
	case ETownEconomyAction::SellPlainFish:
	{
		if (Distance2DTo(PC, TownEconomyRules::GShopPoint) > TownEconomyRules::ShopUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("请到镇中心商店柜台前再出售"), *Record));
		const ETownItem Item = Action == ETownEconomyAction::SellRice ? ETownItem::Rice : ETownItem::PlainFish;
		const int32 ItemIndex = TownEconomyRules::Index(Item);
		if (Record->View.Items[ItemIndex] <= 0) return Finish(Reject(TEXT("NoItem"), FString::Printf(TEXT("背包里没有%s可卖"), TownEconomyRules::Def(Item).Name), *Record));
		const int32 Price = TownEconomyRules::Def(Item).SellPrice;
		Record->View.Items[ItemIndex]--; Record->View.Coins += Price; ++Record->View.Revision;
		Ack = Accept(*Record, TEXT("Sold"), FString::Printf(TEXT("卖出%s ×1，获得%d金币"), TownEconomyRules::Def(Item).Name, Price));
		Ack.DeltaCoins = Price; Ack.ItemIndex = ItemIndex; Ack.DeltaItem = -1;
		return Finish(Ack);
	}
	case ETownEconomyAction::BuyRiceBall:
	case ETownEconomyAction::BuyBread:
	case ETownEconomyAction::BuyCornSoup:
	case ETownEconomyAction::BuyCreamCake:
	case ETownEconomyAction::BuyHoneyRoastMeat:
	case ETownEconomyAction::BuyPanSearedFishSteak:
	{
		if (Distance2DTo(PC, TownEconomyRules::GShopPoint) > TownEconomyRules::ShopUseRadiusCm) return Finish(Reject(TEXT("TooFar"), TEXT("请走近中间商店建筑再购买食品"), *Record));
		ETownItem Item = ETownItem::RiceBall;
		switch (Action)
		{
		case ETownEconomyAction::BuyRiceBall: Item = ETownItem::RiceBall; break;
		case ETownEconomyAction::BuyBread: Item = ETownItem::Bread; break;
		case ETownEconomyAction::BuyCornSoup: Item = ETownItem::CornSoup; break;
		case ETownEconomyAction::BuyCreamCake: Item = ETownItem::CreamCake; break;
		case ETownEconomyAction::BuyHoneyRoastMeat: Item = ETownItem::HoneyRoastMeat; break;
		default: Item = ETownItem::PanSearedFishSteak; break;
		}
		const TownEconomyRules::FItemDef& ItemDef = TownEconomyRules::Def(Item);
		if (ItemDef.Category == ETownItemCategory::Produce || ItemDef.BuyPrice <= 0) return Finish(Reject(TEXT("NotForSale"), TEXT("这件商品暂不出售"), *Record));
		const int32 ItemIndex = TownEconomyRules::Index(Item);
		if (!Record->View.Items.IsValidIndex(ItemIndex)) return Finish(Reject(TEXT("InvalidInventory"), TEXT("背包数据异常"), *Record));
		if (Record->View.Coins < ItemDef.BuyPrice) return Finish(Reject(TEXT("InsufficientCoins"), FString::Printf(TEXT("金币不足：%s需要%d金币，当前只有%d金币"), ItemDef.Name, ItemDef.BuyPrice, Record->View.Coins), *Record));
		Record->View.Coins -= ItemDef.BuyPrice;
		Record->View.Items[ItemIndex]++;
		++Record->View.Revision;
		Ack = Accept(*Record, TEXT("Purchased"), FString::Printf(TEXT("买入%s ×1，花费%d金币"), ItemDef.Name, ItemDef.BuyPrice));
		Ack.DeltaCoins = -ItemDef.BuyPrice; Ack.ItemIndex = ItemIndex; Ack.DeltaItem = 1;
		UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=FOOD_PURCHASED key=%s tick=%d category=%s item=%s price=%d heldAfter=%d unlimitedStock=1"),
			*Record->AccountKey, LastServerTick, ItemDef.Category == ETownItemCategory::OrdinaryFood ? TEXT("OrdinaryFood") : TEXT("PremiumFood"), ItemDef.Name, ItemDef.BuyPrice, Record->View.Items[ItemIndex]);
		return Finish(Ack);
	}
	default: return Finish(Reject(TEXT("UnknownAction"), TEXT("未知操作"), *Record));
	}
}

void UTownEconomy::TickEconomy(int64 ServerTick)
{
	LastServerTick = static_cast<int32>(ServerTick);
	if (!bInitialized) return;
	for (FPlayerRecord& Record : Players)
	{
		if (Record.View.WorkState == ETownPlayerWorkState::Idle || !Record.Owner.IsValid()) continue;
		ATownPlayerController* PC = Record.Owner.Get();
		const ATownPlayerPawn* Pawn = Cast<ATownPlayerPawn>(PC->GetPawn());
		const bool bPlant = Record.View.WorkState == ETownPlayerWorkState::Planting;
		const int32 Target = Record.View.WorkTarget;
		const float DriftCm = Pawn ? static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), Record.WorkOrigin)) : BIG_NUMBER;
		if (!Pawn || DriftCm > TownEconomyRules::WorkMoveCancelCm)
		{
			if (bPlant && WorldView.Plots.IsValidIndex(Target) && WorldView.Plots[Target].OwnerAccount == Record.AccountKey) { WorldView.Plots[Target] = FTownPlotSnapshot(); ++WorldView.Revision; WorldView.Plots[Target].Revision = WorldView.Revision; }
			if (!bPlant && WorldView.FishingSpots.IsValidIndex(Target) && WorldView.FishingSpots[Target].OwnerAccount == Record.AccountKey && WorldView.FishingSpots[Target].CompletedTick == 0) { WorldView.FishingSpots[Target] = FTownFishingSpotSnapshot(); ++WorldView.Revision; WorldView.FishingSpots[Target].Revision = WorldView.Revision; }
			const ETownPlayerWorkState Previous = Record.View.WorkState;
			Record.View.WorkState = ETownPlayerWorkState::Idle; Record.View.WorkTarget = INDEX_NONE; Record.View.WorkStartTick = Record.View.WorkEndTick = 0; ++Record.View.Revision;
			SetPawnWork(PC, ETownPlayerWorkState::Idle); ++WorkCancelledCount;
			PC->ClientEconomyFeedback(TEXT("移动打断了工作，本次没有产出"), false, TEXT("MovedCancelled"));
			PushPlayer(Record); PublishWorld();
			UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_CANCELLED key=%s tick=%d action=%s target=%d reason=Moved driftCm=%.2f producedNothing=1"), *Record.AccountKey, LastServerTick, Previous == ETownPlayerWorkState::Planting ? TEXT("PlantRice") : TEXT("CatchFish"), Target, DriftCm);
			continue;
		}
		if (LastServerTick < Record.View.WorkEndTick) continue;
		if (bPlant)
		{
			if (!WorldView.Plots.IsValidIndex(Target) || WorldView.Plots[Target].OwnerAccount != Record.AccountKey || WorldView.Plots[Target].Crop != ETownProductType::None)
			{
				// Defensive: reservation vanished unexpectedly. Never create an unowned product.
				Record.View.WorkState = ETownPlayerWorkState::Idle; Record.View.WorkTarget = INDEX_NONE; Record.View.WorkStartTick = Record.View.WorkEndTick = 0; ++Record.View.Revision; SetPawnWork(PC, ETownPlayerWorkState::Idle); PushPlayer(Record);
				continue;
			}
			FTownPlotSnapshot& Plot = WorldView.Plots[Target];
			Plot.Crop = ETownProductType::Rice; Plot.CompletedTick = LastServerTick; Plot.ReadyTick = LastServerTick + ProductWaitTicks;
			++WorldView.Revision; Plot.Revision = WorldView.Revision;
			UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_COMPLETED key=%s tick=%d action=PlantRice target=%d product=UnripeRice owner=%s readyTick=%d waitTicks=%d seedDeducted=0"), *Record.AccountKey, LastServerTick, Target, *Record.DisplayName, Plot.ReadyTick, ProductWaitTicks);
		}
		else
		{
			if (!WorldView.FishingSpots.IsValidIndex(Target) || WorldView.FishingSpots[Target].OwnerAccount != Record.AccountKey || WorldView.FishingSpots[Target].CompletedTick != 0)
			{
				Record.View.WorkState = ETownPlayerWorkState::Idle; Record.View.WorkTarget = INDEX_NONE; Record.View.WorkStartTick = Record.View.WorkEndTick = 0; ++Record.View.Revision; SetPawnWork(PC, ETownPlayerWorkState::Idle); PushPlayer(Record);
				continue;
			}
			FTownFishingSpotSnapshot& Spot = WorldView.FishingSpots[Target];
			Spot.CompletedTick = LastServerTick; Spot.ReadyTick = LastServerTick + ProductWaitTicks;
			++WorldView.Revision; Spot.Revision = WorldView.Revision;
			UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Server] event=WORK_COMPLETED key=%s tick=%d action=CatchFish target=%d product=UnripePlainFish owner=%s readyTick=%d waitTicks=%d"), *Record.AccountKey, LastServerTick, Target, *Record.DisplayName, Spot.ReadyTick, ProductWaitTicks);
		}
		Record.View.WorkState = ETownPlayerWorkState::Idle; Record.View.WorkTarget = INDEX_NONE; Record.View.WorkStartTick = Record.View.WorkEndTick = 0; ++Record.View.Revision;
		SetPawnWork(PC, ETownPlayerWorkState::Idle); ++WorkCompletedCount;
		PushPlayer(Record); PublishWorld();
	}
}

bool UTownEconomy::GetPlayerViewCopy(const FString& AccountKey, FTownPlayerEconomyView& OutView) const
{
	if (const int32* Index = PlayerIndexByKey.Find(AccountKey)) if (Players.IsValidIndex(*Index)) { OutView = Players[*Index].View; return true; }
	return false;
}
