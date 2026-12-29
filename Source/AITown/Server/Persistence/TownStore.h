#pragma once

#include "Shared/Data/TownProfile.h"
#include "Shared/Rules/TownRobbery.h"

// No actor references. One batch corresponds to one transaction.
struct FTownWrite
{
    TArray<FTownResident> Characters;
    TOptional<FTownMarket> Market;
    int64 MarketOwner = 0;
    void SetMerchant(const ATownCharacter& NPC, const FTownMerchant& Next);
    struct FLoot { FGuid Id; bool Won; int32 Coins, Wheat, Fish; };
    TOptional<FLoot> Raid;
};

enum class ETownCommit : uint8 { Applied, Rejected, Conflict, Unknown };

// Blocking operations. Run on the worker pool with value snapshots only.
class FTownStore
{
public:
	bool Initialize();
	FString Enter(const FString& Nickname, const FString& Code, bool bRegister, FTownResident& Out) const;
    bool RefillStamina() const;
	bool SavePosition(const FTownResident& Row) const;
    bool LoadNPC(const FString& Key, FTownResident& Data, FTownMarket* Market, bool Create) const;
    ETownCommit Commit(const FTownWrite& Write) const;
    bool Reconcile(FTownWrite& Write, bool& bApplied) const;

private:
	FString Password;
	FString Pepper;
};
