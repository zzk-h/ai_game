#pragma once

#include "Server/Core/TownModule.h"
#include "Shared/Rules/TownMeals.h"

class ATownCharacter;
class ATownNpcPawn;

struct FTownSurvival : FTownModule
{
	using FTownModule::FTownModule;
	FTownMealRules MealRules;
	TSet<int64> DirtyMeals;
	double RetryMealsAt = 0;
	double RetryRefillAt = 0;
	bool bRefillDue = false, bRefillRunning = false;
	void TryDailyRefill(double Now);
	void SettleMeals();
	bool NeedsSettlement(const ATownCharacter& A) const;
	using FResult = TFunction<void(bool,const FString&)>;
	void Eat(ATownCharacter& Actor, uint8 Item, uint8 Choice, int64 Expected, FResult Done = {});
	bool Enabled(const ATownCharacter& A) const;
	void SetEnabled(ATownNpcPawn& A, bool Enable, FResult Done);
	void OnDeath(ATownCharacter& A);
private:
	TSet<int64> EnabledInstances;
};
