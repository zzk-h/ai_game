#pragma once

#include "Server/Core/TownModule.h"

class ATownPlayerController;
class ATownNpcPawn;
class ATownCharacter;
struct FTownResident;

struct FTownDebug : FTownModule
{
	using FTownModule::FTownModule;
	bool TradeCommand(ATownCharacter& User, ATownNpcPawn& NPC,const TArray<FString>& Args);
	bool FoodCommand(ATownCharacter& User,ATownNpcPawn& NPC,const TArray<FString>& Args);
	bool ProductionCommand(ATownCharacter& User,const TArray<FString>& Args);
	bool MoveCommand(ATownCharacter& User, const TArray<FString>& Args);
	void Resident(ATownCharacter& User,const FString& Arg);
	void RunGM(ATownPlayerController* PC, const FString& Command);
	void Save(ATownCharacter& Actor, FTownResident Next, FString Receipt = {});
};
