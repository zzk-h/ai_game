#pragma once
#include "Server/Core/TownModule.h"

class ATownNpcPawn;
class ATownPlayerController;
struct FTownResident;
struct FTownMarket;

struct FTownNpcManager : FTownModule
{
	using FTownModule::FTownModule;
	bool Loading = false;
	double NextTurn = 0;
	int64 AfuId = 0;
	TArray<int64> Ids;
	TMap<FString,int64> ByKey;
	TMap<FString,FVector> Homes;
	ATownNpcPawn* Afu() const;
	ATownNpcPawn* Find(int64 Id) const;
	ATownNpcPawn* FindBySpawnKey(const FString& Key) const;
	void PublishRoster(ATownPlayerController& PC) const;
	bool Walkable(FVector Point) const;
	bool ChooseSpot(FVector& Point, int64 Ignore = 0) const;
	void InitializeNPCs();
	void SpawnNPC(const FString& Key, FTownResident Data, const FTownMarket& Market);
	void Reload(int64 Id, int64 Requester);
	void UpdateFacing(double Now);
	void Despawn();
};
