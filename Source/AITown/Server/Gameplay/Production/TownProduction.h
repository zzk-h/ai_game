#pragma once

#include "Server/Core/TownModule.h"
#include "Shared/World/TownFarm.h"

class ATownCharacter;
struct FTownResident;

enum class ETownProductionResult : uint8
{
	Started, Completed, InvalidSite, OutOfRange, SiteOccupied, NotOwner,
	NotReady, NoStamina, InventoryFull, Busy, Interrupted, SaveFailed
};

struct FTownProduction : FTownModule
{
	using FTownModule::FTownModule;
	using FDone = TFunction<void(ETownProductionResult)>;
	struct FSite
	{
		FTownPlot State;
		int64 Owner = 0;
		int64 Worker = 0;
		double End = 0;
		bool Saving = false;
		FDone Done;
	};
	TArray<FSite> Sites;
	void Start();
	ETownProductionResult UsePlot(ATownCharacter& Actor, int32 Index, bool bHarvest, FDone Done = {});
	ETownProductionResult CheckSite(const ATownCharacter& Actor, int32 Index, bool Harvest) const;
	static const TCHAR* Message(ETownProductionResult Result, bool Fish);
	void TickPlots(double Now);
	void Cancel(const ATownCharacter& Actor);
	void FinishPlot(int32 Index, bool bSaved, ETownProductionResult Failure = ETownProductionResult::Interrupted);
	void CommitPlot(ATownCharacter& Actor, int32 Index, FTownResident Next);
};
