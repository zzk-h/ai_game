#pragma once

#include "TownProfile.h"
#include "TownRobbery.h"

// No actor references. One batch corresponds to one transaction.
struct FTownWrite
{
    TOptional<FTownResident> Player;
    TOptional<FTownMerchant> Merchant;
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
    bool LoadMerchant(FTownMerchant& Out) const;
    ETownCommit Commit(const FTownWrite& Write) const;
    bool Reconcile(FTownWrite& Write, bool& bApplied) const;

private:
	FString Password;
	FString Pepper;
};
