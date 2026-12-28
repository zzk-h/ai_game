#pragma once
#include "TownClock.h"
#include "TownStore.h"
#include "TownPlayerPawn.h"
#include "TownPlayerController.h"
#include "TownGameState.h"

class ATownGameModeBase;
struct FTownServerRuntime;

struct FTownModule
{
	explicit FTownModule(FTownServerRuntime& Owner) : R(Owner) {}
	FTownServerRuntime& R;
};

struct FTownCharacterManager
{
	static FString PlayerId(const FString& Nick) { return TEXT("player:") + Nick.ToLower(); }
	static FString MerchantId() { return TEXT("npc:1"); }
	bool Register(ATownCharacter& Actor, const FString& Id, const FTownResident& Data);
	void Unregister(ATownCharacter& Actor);
	ATownCharacter* Find(const FString& Id, int64 Instance = 0) const;
	ATownCharacter* FindPublic(int64 Instance) const;
	TArray<ATownCharacter*> OnlinePlayers() const;

  private:
	int64 Sequence = 0;
	TMap<FString, TWeakObjectPtr<ATownCharacter>> ById;
	TMap<int64, TWeakObjectPtr<ATownCharacter>> ByPublic;
};

struct FTownSessions : FTownModule
{
	using FTownModule::FTownModule;
	struct FBinding
	{
		uint64 Epoch = 0;
		FString Id;
		bool Pending = false;
	};
	TMap<ATownPlayerController*, FBinding> Connections;
	uint64 Epoch = 0;
	void Attach(ATownPlayerController* PC);
	void Detach(ATownPlayerController* PC);
	void EnterTown(ATownPlayerController* PC, FString Name, const FString& Code, bool bRegister);
	void FinishEntry(ATownPlayerController* PC, FTownResident Record);
	int32 PendingCount = 0;
	bool Bound(ATownPlayerController* PC) const;
	ATownCharacter* Resolve(ATownPlayerController* PC) const;
	ATownPlayerController* Receiver(const ATownCharacter& A) const;
};

struct FTownWriteFence
{
	TMap<FString, uint64> Pending;
	uint64 Sequence = 0;
	uint64 Reserve(const FString& Id, bool bMerchant);
	bool Owns(uint64 Token, const FString& Id, bool bMerchant) const;
	void Release(uint64 Token, const FString& Id, bool bMerchant);
};

struct FTownCommitter : FTownModule
{
	using FTownModule::FTownModule;
	FTownStore Store;
	FTownWriteFence Fence;
	bool Busy(const FString& Id) const { return Fence.Pending.Contains(Id); }
	bool MerchantBusy() const { return Busy(FTownCharacterManager::MerchantId()); }
	using FDone = TFunction<void(FTownServerRuntime&, ATownCharacter*, bool)>;
	struct FJob
	{
		FTownWrite Write;
		FString Id;
		int64 Instance = 0, MerchantInstance = 0;
		uint64 Token = 0;
		FDone Done;
	};
	void Submit(ATownCharacter* Actor, FTownWrite Write, FDone Done, uint64 Reservation = 0);
	void Save(ATownCharacter& Actor, FTownResident Next, FDone Done);
	void Execute(FJob Job, bool bReadOnly);
	void Complete(FJob Job, bool Applied, bool Reloaded);
	void Tick(double Now);
	double RetryAt = 0;
	TArray<FJob> Unresolved;
};

struct FTownPublisher : FTownModule
{
	using FTownModule::FTownModule;
	void Owner(ATownCharacter& A);
	void Merchant();
	void Farm(ATownCharacter& A, const FString& Text);
	void Sale(ATownCharacter& A, int64 Request, const FString& Text, int32 Balance);
	void Bid(ATownCharacter& A, int64 Request, const FTownBid& State, const FString& Text);
	void Meal(ATownCharacter& A, const FString& Text, uint8 Item);
	void Rob(ATownCharacter& A, bool Won, const FString& Text);
	void GM(ATownCharacter& A, const FString& Text);
};

struct FTownNpcManager : FTownModule
{
	using FTownModule::FTownModule;
	double NextTurn = 0;
	ATownNpcPawn* Afu() const;
	void SpawnMerchant();
	void UpdateFacing(double Now);
	void Despawn();
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTownMinuteEvent, FTownTime);
struct FTownCalendar : FTownModule
{
	using FTownModule::FTownModule;
	FTownClock Clock;
	FTownMinuteEvent OnTownMinute;
	FString ClockFile;
	int64 Checkpoint = -1;
	void Start();
	void SaveClock();
	void AdvanceClock(double WorldSeconds);
	FString RunClockCommand(const FString& Command);
};

struct FTownSurvival : FTownModule
{
	using FTownModule::FTownModule;
	FTownMealRules MealRules;
	TSet<FString> DirtyMeals;
	double RetryMealsAt = 0;
	double RetryRefillAt = 0;
	bool bRefillDue = false, bRefillRunning = false;
	void TryDailyRefill(double Now);
	void SettleMeals();
	bool NeedsSettlement(const ATownCharacter& A) const;
	void Eat(ATownCharacter& Actor, uint8 Item, uint8 Choice, int64 Expected);
};

struct FTownProduction : FTownModule
{
	using FTownModule::FTownModule;
	struct FSite
	{
		FTownPlot State;
		FString Owner;
		int64 Worker = 0;
		double End = 0;
		bool Saving = false;
	};
	TArray<FSite> Sites;
	void Start();
	void UsePlot(ATownCharacter& Actor, int32 Index, bool bHarvest);
	void TickPlots(double Now);
	void Cancel(const ATownCharacter& Actor);
	void FinishPlot(int32 Index, bool bSaved);
	void CommitPlot(ATownCharacter& Actor, int32 Index, FTownResident Next);
};

struct FTownTrade : FTownModule
{
	using FTownModule::FTownModule;
	FTownShopPrices ShopPrices;
	FTownMarketRules MarketRules;
	FTownMarket Market;
	TMap<FString, FTownTalk> Talks;
	int64 NewToken = 0;
	double MarketRetry = 0;
	FTownMerchant Snapshot() const;
	void ApplyMarket(const FTownMarket& Data);
	void TickMarket(double Now);
	bool MarketGM(ATownCharacter& Actor, const FString& Arg);
	void WriteMarket(FTownMerchant Next, ATownCharacter* Sender = nullptr);
	void CommitSale(ATownCharacter& Actor, FTownResident Seller, FTownMerchant Next, int64 Request, FString Receipt,
	                bool bToNPC);
	void Bargain(ATownCharacter& Actor, int64 Request, uint8 Item, int32 Count, int32 Ask, int64 Token);
	void Trade(ATownCharacter& Actor, int64 Request, bool bBuy, uint8 Item, int32 Quantity, int32 Quote, bool bBulk);
};

struct FTownCombat : FTownModule
{
	using FTownModule::FTownModule;
	TOptional<FTownRaid> Battle;
	uint64 Reservation = 0;
	int64 Raider = 0;
	bool Submitting = false;
	void TickDuel(double Now);
	bool RobGM(ATownCharacter& Actor, const FString& Arg);
	void Rob(ATownCharacter& Actor, int32 Power, int32 Defense);
};

struct FTownDebug : FTownModule
{
	using FTownModule::FTownModule;
	void RunGM(ATownPlayerController* PC, const FString& Command);
	void Save(ATownCharacter& Actor, FTownResident Next, FString Receipt = {});
};

// Exactly one instance per authority world. Background jobs only pin it on GameThread.
struct FTownServerRuntime : TSharedFromThis<FTownServerRuntime, ESPMode::ThreadSafe>
{
	explicit FTownServerRuntime(ATownGameModeBase& InMode) : Mode(InMode) {}
	ATownGameModeBase& Mode;
	FTownCharacterManager Characters;
	FTownSessions Sessions{*this};
	FTownNpcManager NPCs{*this};
	FTownCommitter Writes{*this};
	FTownPublisher Publish{*this};
	FTownCalendar Calendar{*this};
	FTownSurvival Survival{*this};
	FTownProduction Production{*this};
	FTownCombat Combat{*this};
	FTownTrade Trade{*this};
	FTownDebug Debug{*this};
	UWorld* World() const;
	ATownGameState& State() const;
	void Init();
	void Start();
	void Tick();
	void Stop();
	bool Blocked(const ATownCharacter& Actor) const;
	TWeakPtr<FTownServerRuntime, ESPMode::ThreadSafe> Weak() { return AsShared(); }
	static FTownServerRuntime* From(UWorld* World);
};
