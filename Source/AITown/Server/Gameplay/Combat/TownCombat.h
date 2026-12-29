#pragma once
#include "Server/Core/TownModule.h"
#include "Shared/Rules/TownRobbery.h"

class ATownCharacter;

struct FTownBattle
{
	FTownRaid Plan;
	int64 AttackerInstance=0, DefenderInstance=0;
	uint64 Reservation=0;
	double Due=0;
	bool Submitting=false;
};

struct FTownCombat : FTownModule
{
	using FTownModule::FTownModule;
	TMap<FGuid,FTownBattle> Battles;
	TMap<int64,FGuid> CharacterBattles;
	TMap<int64,FString> Last;
	bool Busy(int64 Id) const { return CharacterBattles.Contains(Id); }
	FString Check(const ATownCharacter& A,const ATownCharacter& B,bool RequireRange) const;
	FString TryStart(ATownCharacter& A,ATownCharacter& B);
	void TickDuel(double Now);
	void Finish(FGuid Id,bool Saved);
	bool RobGM(ATownCharacter& Actor,const FString& Arg);
	void Rob(ATownCharacter& Actor,int64 Target,int32 Power,int32 Defense);
	void Force(ATownCharacter& A,int32 Mode);
	FString Describe(const ATownCharacter& A) const;
	FString Preview(const ATownCharacter& A,const ATownCharacter& B) const;
};
