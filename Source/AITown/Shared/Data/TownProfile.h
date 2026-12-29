#pragma once

#include "CoreMinimal.h"
#include "Shared/Rules/TownMeals.h"
#include "TownProfile.generated.h"

USTRUCT()
struct FTownStack
{
	GENERATED_BODY()

	UPROPERTY() uint8 Item = 0;
	UPROPERTY() int32 Count = 0;
};

// No account keys or authentication fields are part of this owner-only snapshot.
USTRUCT()
struct FTownProfile
{
	GENERATED_BODY()

	static constexpr int32 MaxAttribute = 20;
	static constexpr int32 MaxHearts = 3;
	static constexpr int32 MaxStamina = 5;
	static constexpr int32 Capacity = 8;
	static constexpr int32 StackLimit = 99;
	static constexpr int32 ProfessionCount = 5;

	UPROPERTY() uint8 Profession = 255;
	UPROPERTY() int32 Skill = 0;
	UPROPERTY() int32 Power = 0;
	UPROPERTY() int32 Hearts = 0;
	UPROPERTY() int32 Stamina = MaxStamina;
	UPROPERTY() int32 Coins = 0;
	UPROPERTY() bool bArrested=false;
	UPROPERTY() int32 Crimes=0;
	bool Dead() const { return bArrested || Meals.Dead(); }
	UPROPERTY() TArray<FTownStack> Bag;
	UPROPERTY() FTownMeals Meals;

	static FTownProfile Create();
	bool IsValid() const;
	const TCHAR* ProfessionName() const;
	static const TCHAR* ItemName(uint8 Item);
	int32 CountItem(uint8 Item) const;
	int32 RoomFor(uint8 Item) const;
	bool ChangeItem(uint8 Item, int32 Delta);
	bool ChangeCoins(int32 Delta);
	bool SpendStamina(int32 Cost);
};

struct FTownResident
{
	FString Nickname;
	int64 Revision = 0;
	FTownProfile Profile;
	int64 Id = 0;
	int64 SafeUntil = 0;
	FVector Position = FVector::ZeroVector;
	double Yaw = 0;
	bool bNPC = false;
};
