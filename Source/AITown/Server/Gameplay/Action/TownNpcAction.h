#pragma once

#include "Server/Core/TownModule.h"
#include "Server/Gameplay/Movement/TownMovement.h"
#include "Server/Gameplay/Production/TownProduction.h"

class ATownNpcPawn;

enum class ETownWork : uint8 { Plant, Fish, Harvest, HarvestWheat, HarvestFish, BuyFood, Eat, Sell, Deliver, Inquire, Rob,
	WaitUntilReady, CounterOffer, Accept, Decline };

enum class ETownWorkResult : uint8 { Completed, Rejected, Interrupted, Unreachable, Timeout, Failed };

struct FTownWorkReceipt
{
	int64 Id, Instance, Serial;
	ETownWork Action;
	ETownWorkResult Result;
	FString Message;
	int32 Site=INDEX_NONE;
};

struct FTownNpcAction : FTownModule
{
	using FTownModule::FTownModule;
	void Start();
	void Tick(double Now);
	int64 Request(ATownNpcPawn& NPC, ETownWork Type, int32 Site = INDEX_NONE);
	int64 BuyFood(ATownNpcPawn& NPC, uint8 Item, int32 Quantity);
	int64 Eat(ATownNpcPawn& NPC, uint8 Item, uint8 Choice);
	int64 Sell(ATownNpcPawn& NPC,uint8 Item,int32 Quantity,bool Bulk);
	int64 Inquire(ATownNpcPawn& NPC,ATownNpcPawn& Buyer,uint8 Item);
	int64 WaitForSite(ATownNpcPawn& NPC,int32 Site,int64 ReadyMinute,bool Fishing);
	int64 ReplyToBid(ATownNpcPawn& NPC,int64 Buyer,int64 Token,int32 Count,int32 Ask);
	bool Cancel(ATownNpcPawn& NPC);
	FString Pursue(ATownNpcPawn& A, class ATownCharacter& B);
	void FinishRaid(class ATownCharacter& A,const FString& Reason,bool Won);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnFinished, const FTownWorkReceipt&);
	FOnFinished OnFinished;
	bool Owns(int64 Id,int64 Serial) const { const auto* J=Jobs.Find(Id); return J && J->Serial==Serial; }
	bool Active(int64 Id) const { return Jobs.Contains(Id); }
	FString Describe(int64 Id) const;
	int32 Target(int64 Id) const;

private:
	enum class EStage : uint8 { Moving, Arrived, Executing, Waiting };
	struct FOrderData
	{
		uint8 Item = 0, Choice = 0;
		int32 Quantity = 1, Quote = 0;
		int64 Meal = 0, TargetInstance = 0, Day = 0, Token = 0;
	};
	struct FJob
	{
		int64 Serial, Instance;
		ETownWork Type;
		int32 Requested;
		int32 Site = INDEX_NONE;
		int64 MoveId = 0;
		EStage Stage = EStage::Moving;
		double Deadline = 0;
		int64 ReadyMinute = 0;
		TArray<int32> Failed;
		FOrderData Order;
		bool IsProduction() const { return Type<=ETownWork::HarvestFish; }
		bool Harvest() const { return Type!=ETownWork::Plant && Type!=ETownWork::Fish; }
	};
	int64 Sequence = 0;
	TMap<int64,FJob> Jobs;
	TMap<int64,FString> Last;
	int32 SelectSite(const ATownNpcPawn& NPC, const FJob& Job) const;
	int64 StartOrder(ATownNpcPawn& NPC, ETownWork Type, FOrderData Food);
	void ExecuteOrder(ATownNpcPawn& NPC, FJob& Job);
	void Travel(ATownNpcPawn& NPC, FJob& Job);
	void Retry(int64 Id, const FString& Reason);
	void End(int64 Id, const FString& Reason, ETownWorkResult Result=ETownWorkResult::Rejected);
	void Moved(int64 Id, int64 MoveId, ETownMoveResult Result);
	void Execute(ATownNpcPawn& NPC, FJob& Job, double Now);
};
