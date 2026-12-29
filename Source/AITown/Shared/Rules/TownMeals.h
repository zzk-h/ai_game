#pragma once
#include "CoreMinimal.h"
#include "TownMeals.generated.h"

struct FTownProfile;

// Meal IDs increase across midnight. Zero means that the kitchen is closed.
struct FTownMealWindow
{
	int64 Now=0, Id=0, Closed=0, End=0, Next=0;
	int32 Index=-1;
	const TCHAR* Name() const;
	FString EndText() const;
	FString NextText() const;
};

USTRUCT()
struct FTownMealRules
{
	GENERATED_BODY()
	UPROPERTY() int32 Breakfast=360;
	UPROPERTY() int32 Lunch=660;
	UPROPERTY() int32 Dinner=1020;
	UPROPERTY() int32 WarningMinutes=30;
	UPROPERTY() int32 NewcomerMinutes=60;
	UPROPERTY() int32 PenaltyPerMiss=2;
	UPROPERTY() int32 BriocheBonus=2;
	void Load();
	FTownMealWindow At(int64 Minutes) const;
};

USTRUCT()
struct FTownMeals
{
	GENERATED_BODY()
	UPROPERTY() int64 Through=-1;
	UPROPERTY() int64 Fed=0;
	UPROPERTY() int64 Grace=0;
	UPROPERTY() int32 Missed=0;
	UPROPERTY() uint8 Bonus=0; // 1 = power, 2 = skill
	UPROPERTY() int64 Until=0;

	bool Dead() const { return Missed>=3; }
	bool Valid() const;
	bool Join(const FTownMealWindow& W, const FTownMealRules& Rules);
	bool Settle(const FTownMealWindow& W);
	bool Due(const FTownMealWindow& W) const { return Through<W.Closed || (Bonus && W.Now>=Until); }
	int32 Effective(int32 Base, uint8 Attribute, const FTownMealRules& Rules, int64 Now) const;
	FString Encode() const;
	bool Decode(const FString& Data);
};

namespace TownMeals
{
	constexpr uint8 Bread=3, Brioche=4;
	FString Check(const FTownProfile& P, const FTownMealWindow& W, uint8 Item, uint8 Choice, int64 Expected);
	FString Eat(FTownProfile& P, const FTownMealWindow& W, uint8 Item, uint8 Choice, int64 Expected);
	FString Time(int64 Minutes);
}
