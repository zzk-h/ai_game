#pragma once
#include "Shared/Data/TownProfile.h"
#include "Shared/Rules/TownMarket.h"
#include "TownRobbery.generated.h"

class ATownCharacter;

USTRUCT()
struct FTownRobRules
{
	GENERATED_BODY()
	UPROPERTY() float Duration=4;
	UPROPERTY() float Radius=115;
	UPROPERTY() int32 StaminaCost=1;
	UPROPERTY() int32 Minimum=10;
	UPROPERTY() int32 Maximum=90;
	UPROPERTY() int32 BanditBonus=10;
	int32 LootPercent=50;
	int32 ProtectionSeconds=60;
	void Load();
	int32 Odds(int32 Attack,int32 Defense,uint8 Role) const;
};

// Public action timeline. Contents of the merchant's purse stay on the server.
USTRUCT()
struct FTownPublicBattle
{
	GENERATED_BODY()
	UPROPERTY() FGuid Id;
	UPROPERTY() TObjectPtr<ATownCharacter> Attacker = nullptr;
	UPROPERTY() TObjectPtr<ATownCharacter> Defender = nullptr;
	UPROPERTY() FString RaiderName;
	UPROPERTY() FString TargetName;
	UPROPERTY() double Start = 0;
	UPROPERTY() double FallAt = 0;
	UPROPERTY() bool bFailed = false;
	UPROPERTY() bool bWon = false;

	bool Includes(const ATownCharacter* A) const { return A && (Attacker.Get()==A || Defender.Get()==A); }
	bool Fallen(const ATownCharacter* A) const { return A && !bFailed && FallAt>0 && (bWon?Defender.Get():Attacker.Get())==A; }
};

USTRUCT()
struct FTownDuel
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<ATownCharacter> Merchant=nullptr;
	UPROPERTY() FTownRobRules Rules;
	UPROPERTY() int32 Power=8;
	UPROPERTY() double SafeUntil=0;
	UPROPERTY() bool bBusy=false;
	UPROPERTY() TArray<FTownPublicBattle> Battles;
	const FTownPublicBattle* Find(const ATownCharacter* A) const
	{
		return Battles.FindByPredicate([A](const FTownPublicBattle& B){return B.Includes(A);});
	}
};

struct FTownMerchant
{
	FTownProfile Data;
	int64 Revision=1;
	int64 SafeUntil=0;
	FTownMarket Market;
	static FTownMerchant Initial();
};

struct FTownRaid
{
	FTownResident Attacker;
	FTownResident Defender;
	FGuid Id;
	bool bWon=false;
	int32 Coins=0, Wheat=0, Fish=0;
	// Plan on copies. The live profiles change only after a successful transaction.
	FString Prepare(const FTownRobRules& Rules, bool Win);
};
