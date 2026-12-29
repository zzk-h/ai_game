#include "Server/Core/TownServer.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Character/TownCharacter.h"
#include "Server/Core/TownGameModeBase.h"
#include "Engine/World.h"

FTownServerRuntime* FTownServerRuntime::From(UWorld* World)
{
	auto* ModePtr = World ? World->GetAuthGameMode<ATownGameModeBase>() : nullptr;
	return ModePtr ? ModePtr->Server() : nullptr;
}
UWorld* FTownServerRuntime::World() const
{
	return Mode.GetWorld();
}
ATownGameState& FTownServerRuntime::State() const
{
	return *CastChecked<ATownGameState>(World()->GetGameState());
}

void FTownServerRuntime::Init()
{
	Trade.ShopPrices.Load();
	Trade.MarketRules.Load();
	Survival.MealRules.Load();
	if (!Writes.Store.Initialize())
		UE_LOG(LogTemp, Warning, TEXT("[TownStore] MySQL unavailable"));
}
void FTownServerRuntime::Start()
{
	Production.Start();
	Actions.Start();
	Agents.Start();
	if (World()->GetMapName().Contains(TEXT("Breeze_Paved_Avenue")))
		NPCs.InitializeNPCs();
}
void FTownServerRuntime::Tick()
{
	if (!Calendar.Clock.Now().IsReady())
		return;
	const double Now = World()->GetTimeSeconds();
	Writes.Tick(Now);
	Calendar.AdvanceClock(Now);
	Survival.SettleMeals();
	if (Survival.bRefillDue)
		Survival.TryDailyRefill(Now);
	Production.TickPlots(Now);
	Movement.Tick(Now,World()->GetDeltaSeconds());
	Trade.TickSessions(Now);
	Actions.Tick(Now);
	NPCs.UpdateFacing(Now);
	Combat.TickDuel(Now);
	Trade.TickMarket(Now);
	Agents.Tick();
}
void FTownServerRuntime::Stop()
{
	Agents.Stop();
	Calendar.SaveClock();
	Movement.Shutdown();
	NPCs.Despawn();
}
bool FTownServerRuntime::Blocked(const ATownCharacter& A) const
{
	return Combat.Busy(A.Id()) || !A.CanStartAction() || Survival.bRefillDue || Survival.NeedsSettlement(A) || Writes.Busy(A.Id());
}
