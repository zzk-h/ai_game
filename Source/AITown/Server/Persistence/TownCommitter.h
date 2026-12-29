#pragma once

#include "Server/Core/TownModule.h"
#include "Server/Persistence/TownWriteFence.h"
#include "Server/Persistence/TownStore.h"
#include "Server/Manager/TownCharacterManager.h"

struct FTownCommitter : FTownModule
{
	using FTownModule::FTownModule;
	FTownStore Store;
	FTownWriteFence Fence;
	bool Busy(int64 Id) const { return Fence.Pending.Contains(Id); }
	bool MerchantBusy() const;
	using FDone = TFunction<void(FTownServerRuntime&, ATownCharacter*, bool)>;
	struct FJob
	{
		FTownWrite Write;
		TArray<int64> Ids;
		TMap<int64,int64> Instances;
		int64 Sender = 0;
		uint64 Token = 0;
		FDone Done;
	};
	void Submit(ATownCharacter* Actor, FTownWrite Write, FDone Done, uint64 Reservation = 0);
	void SavePosition(ATownCharacter& Actor, FDone Done);
	void Save(ATownCharacter& Actor, FTownResident Next, FDone Done);
	void Execute(FJob Job, bool bReadOnly);
	void Complete(FJob Job, bool Applied, bool Reloaded);
	void Tick(double Now);
	double RetryAt = 0;
	TArray<FJob> Unresolved;
};
