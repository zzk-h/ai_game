#if WITH_DEV_AUTOMATION_TESTS
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/World/TownWalkMap.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownAgentQA
{
	class FMealCycle final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		const double Deadline=FPlatformTime::Seconds()+110.;
		double Until=0;
		int32 Stage=0, BeforeRequests=0;
		int64 Revision=0, Meal=0, Observer=0;
		FTownResident Original;
		FDelegateHandle Handle;
		TArray<ETownWork> Receipts;
		bool Walked=false;
		TFuture<FTownResident> Read;

	public:
		FMealCycle(FAutomationTestBase& T,FTownServerRuntime& S) : Test(T),Weak(S.Weak()) {}
		~FMealCycle()
		{
			if (auto S=Weak.Pin()) S->Actions.OnFinished.Remove(Handle);
		}

		bool Update() override
		{
			auto S=Weak.Pin();
			const double Now=FPlatformTime::Seconds();
			if (!S || Now>Deadline)
			{
				Test.AddError(FString::Printf(TEXT("AgentQA timeout or world lost at stage %d"),Stage));
				return true;
			}
			if (S->NPCs.Ids.Num()!=5 || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
			const FString Key=TEXT("resident_002");
			auto* NPC=S->NPCs.FindBySpawnKey(Key);
			if (!NPC || !S->Agents.Find(NPC->Id())) {Test.AddError(TEXT("Missing resident or agent"));return true;}
			auto& A=*NPC;
			const int64 Id=A.Id();
			auto& Agent=*S->Agents.Find(Id);
			const auto& P=A.Stats();
			auto& Manager=S->Agents;
			switch (Stage)
			{
			case 0:
			{
				TSet<const FTownNpcAgent*> Unique;
				for (int64 OtherId : S->NPCs.Ids)
				{
					auto* Other=Manager.Find(OtherId);
					if (!Other || Other->Enabled()) {Test.AddError(TEXT("Expected five idle agents"));return true;}
					Unique.Add(Other);
					if (OtherId!=Id && Other->IsAlive()) Observer=OtherId;
				}
				if (!Test.TestTrue(TEXT("five independent instances"),Unique.Num()==5 && Observer!=0)) return true;
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				Meal=S->Survival.MealRules.At(S->Calendar.Clock.Now().TotalMinutes).Id;
				if (!Test.TestTrue(TEXT("active meal"),Meal!=0)) return true;
				Original=A.Snapshot();
				auto Seed=Original;
				Seed.Profile.bArrested=false;
				Seed.Profile.Meals={};
				Seed.Profile.Coins=3;
				Seed.Profile.Bag.Reset();
				Seed.Profile.ChangeItem(TownFarm::Wheat,1);
				S->Writes.Save(A,MoveTemp(Seed),[](FTownServerRuntime&,ATownCharacter*,bool){});
				break;
			}
			case 1:
				if (!Test.TestTrue(TEXT("fixture committed"),A.Version()==Original.Revision+1 && P.Coins==3 && P.CountItem(1)==1)) return true;
				Revision=A.Version();
				Manager.Command(Observer,TEXT("preview"));
				Manager.Command(Id,TEXT("once"));
				break;
			case 2:
				if (!Agent.Thinking()) return false;
				S->NPCs.Reload(Id,0); // Reuses the actor, must discard the old planning request.
				Until=Now+.65;
				break;
			case 3:
			{
				if (Now<Until || Manager.Find(Observer)->Enabled()) return false;
				Test.TestTrue(TEXT("reload fenced late reply"),!Agent.Enabled() && !Agent.Thinking() && !S->Actions.Active(Id) && A.Version()==Revision);
				Test.TestTrue(TEXT("observer only previewed"),Manager.Find(Observer)->RequestCount()==1 &&
					Manager.Find(Observer)->GetMemory().History.IsEmpty());
				auto Home=S->NPCs.Homes.FindChecked(Key);
				if (!S->NPCs.ChooseSpot(Home,Id) || !A.TeleportTo(Home,A.GetActorRotation()) ||
					S->World()->GetSubsystem<UTownWalkMap>()->AtShop(A.GetActorLocation()))
				{
					Test.AddError(TEXT("No reachable QA starting position away from shop"));
					Stage=9;
					return false;
				}
				Manager.Command(Id,TEXT("once"));
				break;
			}
			case 4:
				if (!Agent.Executing()) return false;
				Test.TestTrue(TEXT("walking to sell before takeover"),S->Movement.IsMoving(Id) && P.Coins==3);
				Manager.TakeOver(Id);
				Test.TestTrue(TEXT("manual control cancels owned movement"),!S->Actions.Active(Id) && !Agent.Enabled());
				break;
			case 5:
			{
				Test.TestTrue(TEXT("no premature settlement"),A.Version()==Revision && P.Coins==3 && P.CountItem(1)==1);
				BeforeRequests=Agent.RequestCount();
				Handle=S->Actions.OnFinished.AddLambda([this,Id](const FTownWorkReceipt& Receipt)
				{
					if (Receipt.Id!=Id) return;
					auto Runtime=Weak.Pin();
					if (!Runtime) return;
					const auto* Actor=Runtime->NPCs.Find(Id);
					if (!Actor) return;
					Receipts.Add(Receipt.Action);
					const auto& Stats=Actor->Stats();
					Test.TestTrue(TEXT("work ends after commit"),Receipt.Result==ETownWorkResult::Completed &&
						!Runtime->Writes.Busy(Id) && Actor->Version()==Revision+Receipts.Num());
					if (Receipts.Num()==1) Test.TestTrue(TEXT("sold"),Stats.Coins==8 && !Stats.CountItem(1) && !Stats.CountItem(3));
					if (Receipts.Num()==2) Test.TestTrue(TEXT("purchased"),Stats.Coins==3 && Stats.CountItem(3)==1);
					if (Receipts.Num()==3) Test.TestTrue(TEXT("fed"),Stats.Meals.Fed==Meal && !Stats.CountItem(3));
				});
				Manager.Command(Id,TEXT("once"));
				break;
			}
			case 6:
			{
				Walked|=S->Movement.IsMoving(Id);
				if (Agent.Enabled() || S->Actions.Active(Id)) return false;
				S->Actions.OnFinished.Remove(Handle);
				Test.TestTrue(TEXT("one plan, actual walk and three ordered receipts"),Walked && Agent.RequestCount()==BeforeRequests+1 &&
					Receipts==TArray<ETownWork>{ETownWork::Sell,ETownWork::BuyFood,ETownWork::Eat});
				Test.TestTrue(TEXT("isolated history"),Agent.GetMemory().History.Num()==3 &&
					Manager.Find(Observer)->GetMemory().History.IsEmpty());
				Read=Async(EAsyncExecution::ThreadPool,[Store=S->Writes.Store,Key] {
					FTownResident Row;
					if (!Store.LoadNPC(Key,Row,nullptr,false)) return FTownResident{};
					return Row;
				});
				break;
			}
			case 7:
			{
				if (!Read.IsReady()) return false;
				const auto Row=Read.Get();
				const auto& Stored=Row.Profile;
				Test.TestTrue(TEXT("QA MySQL readback"),Row.Id==Id && Row.Revision==Revision+3 && Row.Revision==A.Version()
					&& Stored.Coins==3 && Stored.Bag.IsEmpty() && Stored.Meals.Fed==Meal);
				UE_LOG(LogTemp,Display,TEXT("[AgentQA] requests=%d walk=%d receipts=%d history=%d dbCoins=%d bag=%d fed=%lld revisionDelta=%lld"),
					Agent.RequestCount()-BeforeRequests,Walked,Receipts.Num(),Agent.GetMemory().History.Num(),
					Stored.Coins,Stored.Bag.Num(),Stored.Meals.Fed,Row.Revision-Revision);
				Manager.Command(Id,TEXT("on"));
				break;
			}
			case 8:
				if (!Agent.Thinking()) return false;
				// Exercise the same hook as a lethal survival settlement while a request is outstanding.
				S->Survival.OnDeath(A);
				Test.TestTrue(TEXT("death hook invalidates plan"),!Agent.Enabled() && !Agent.Thinking());
				Until=Now+.5;
				break;
			case 9:
			{
				if (Now<Until) return false;
				Test.TestFalse(TEXT("no action after stale response"),S->Actions.Active(Id));
				Manager.TakeOver(Id);
				auto Restore=A.Snapshot();
				Restore.Profile=Original.Profile;
				Restore.SafeUntil=Original.SafeUntil;
				S->Writes.Save(A,MoveTemp(Restore),[](FTownServerRuntime&,ATownCharacter*,bool){});
				break;
			}
			case 10:
				Test.TestTrue(TEXT("fixture profile restored"),P.Coins==Original.Profile.Coins &&
					P.Meals.Encode()==Original.Profile.Meals.Encode() && P.Bag.Num()==Original.Profile.Bag.Num());
				Test.TestTrue(TEXT("restore position"),A.TeleportTo(Original.Position,FRotator(0,Original.Yaw,0)));
				S->Writes.SavePosition(A,[](FTownServerRuntime&,ATownCharacter*,bool){});
				break;
			case 11:
				Read=Async(EAsyncExecution::ThreadPool,[Store=S->Writes.Store,Key] {
					FTownResident Row;
					if (!Store.LoadNPC(Key,Row,nullptr,false)) return FTownResident{};
					return Row;
				});
				break;
			default:
			{
				if (!Read.IsReady()) return false;
				const auto Row=Read.Get();
				const auto& Restored=Row.Profile;
				const auto& Before=Original.Profile;
				const bool Clean=Row.Id==Id && Row.Revision==A.Version() && Row.SafeUntil==Original.SafeUntil &&
					Restored.Coins==Before.Coins && Restored.bArrested==Before.bArrested &&
					Restored.Meals.Encode()==Before.Meals.Encode() && Restored.Bag.Num()==Before.Bag.Num() &&
					Restored.CountItem(1)==Before.CountItem(1) && Restored.CountItem(2)==Before.CountItem(2) &&
					Restored.CountItem(3)==Before.CountItem(3) && Restored.CountItem(4)==Before.CountItem(4) &&
					Row.Position.Equals(Original.Position,1.);
				Test.TestTrue(TEXT("QA cleanup confirmed by database"),Clean);
				UE_LOG(LogTemp,Display,TEXT("[AgentQA] restored=%d"),Clean);
				return true;
			}
			}
			++Stage;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentIntegrationTest,"AITown.Integration.AgentMeal",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentIntegrationTest::RunTest(const FString&)
{
	for (const TCHAR* Flag : {TEXT("TownAgentQA"),TEXT("TownMarketTestDB"),TEXT("TownTestClock")})
		if (!FParse::Param(FCommandLine::Get(),Flag))
		{
			AddWarning(TEXT("Skipped AgentMeal: requires dedicated QA flags"));
			return true;
		}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer && C.World()->URL.Port==17893)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownAgentQA::FMealCycle(*this,*S));
				return true;
			}
	AddError(TEXT("AgentMeal requires the isolated dedicated world on 17893"));
	return false;
}
#endif
