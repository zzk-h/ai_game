#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownFoodTest
{
	class FCycle final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		double Deadline=FPlatformTime::Seconds()+110.;
		int32 Step=0, Site=INDEX_NONE;
	public:
		FCycle(FAutomationTestBase& T, FTownServerRuntime& S) : Test(T), Weak(S.Weak()) {}
		bool Update() override
		{
			auto S=Weak.Pin();
			if (!S || FPlatformTime::Seconds()>Deadline)
			{
				Test.AddError(FString::Printf(TEXT("food timeout step %d"),Step));
				return true;
			}
			if (S->NPCs.Ids.Num()!=5 || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
			auto& A=*S->NPCs.FindBySpawnKey(TEXT("resident_002"));
			auto& B=*S->NPCs.FindBySpawnKey(TEXT("resident_003"));
			auto& Jobs=S->Actions;
			auto& Life=S->Survival;
			const auto& P=A.Stats();
			const auto& M=P.Meals;
			auto Time=[&](const TCHAR* Command){
				S->Calendar.RunClockCommand(Command);
				S->Calendar.RunClockCommand(TEXT("speed 0"));
			};
			auto Switch=[&](bool Enable){
				Life.SetEnabled(A,Enable,[T=&Test](bool OK,const FString& Msg){ T->TestTrue(*Msg,OK); });
			};
			if (Life.NeedsSettlement(A) || Life.NeedsSettlement(B)) return false;
			if (Step!=14 && (Jobs.Active(A.Id()) || Jobs.Active(B.Id()))) return false;
			switch (Step)
			{
			case 0:
				Test.TestFalse(TEXT("default off"),Life.Enabled(A) || Life.Enabled(B));
				Time(TEXT("time 08:00"));
				break;
			case 1:
				for (auto* NPC : {&A,&B})
				{
					auto Next=NPC->Snapshot();
					Next.Profile.Meals={};
					Next.Profile.Coins=20;
					Next.Profile.Bag.Reset();
					S->Writes.Save(*NPC,MoveTemp(Next),[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				break;
			case 2:
				Switch(true);
				break;
			case 3:
				Test.TestTrue(TEXT("only A enabled, no backfill"),Life.Enabled(A) && !Life.Enabled(B) && !M.Missed);
				Test.TestFalse(TEXT("insufficient gold"),Jobs.BuyFood(A,3,5)>0);
				Test.TestTrue(TEXT("cancel before purchase"),Jobs.BuyFood(A,3,3)>0 && Jobs.Cancel(A) && P.Coins==20);
				Test.TestTrue(TEXT("parallel buyers"),Jobs.BuyFood(A,3,2)>0 && Jobs.BuyFood(B,4,1)>0);
				break;
			case 4:
				if (!Test.TestTrue(TEXT("separate payments"),P.Coins==10 && P.CountItem(3)==2 &&
					B.Stats().Coins==10 && B.Stats().CountItem(4)==1)) return true;
				Jobs.Eat(A,3,0);
				Jobs.Eat(B,4,2);
				break;
			case 5:
				Test.TestTrue(TEXT("both eat including disabled"),P.CountItem(3)==1 && M.Fed && B.Stats().Meals.Bonus==2);
				Jobs.Eat(A,3,0);
				break;
			case 6:
				Test.TestEqual(TEXT("duplicate ignored"),P.CountItem(3),1);
				Time(TEXT("meal next"));
				break;
			case 7:
				Test.TestTrue(TEXT("bonus expired on disabled B"),!B.Stats().Meals.Bonus && !M.Missed);
				Time(TEXT("meal next"));
				break;
			case 8:
				Test.TestTrue(TEXT("only A misses lunch"),M.Missed==1 && !B.Stats().Meals.Missed &&
					A.GetEffectivePower()==FMath::Max(P.Power-Life.MealRules.PenaltyPerMiss,1));
				Switch(false);
				break;
			case 9:
				Time(TEXT("time 12:00"));
				break;
			case 10:
				Test.TestEqual(TEXT("paused streak"),M.Missed,1);
				Switch(true);
				break;
			case 11:
				Test.TestEqual(TEXT("no retrospective hunger"),M.Missed,1);
				Jobs.Eat(A,3,0);
				break;
			case 12:
				Test.TestTrue(TEXT("hunger cleared"),M.Missed==0 && P.CountItem(3)==0);
				Time(TEXT("time 11:00"));
				break;
			case 13:
				if (!Test.TestEqual(TEXT("two skipped meals"),M.Missed,2)) return true;
				if (!Test.TestTrue(TEXT("plant while hungry"),Jobs.Request(A,ETownWork::Plant)>0)) return true;
				break;
			case 14:
				if (A.GetWorkEnd()<=0) return false;
				Site=Jobs.Target(A.Id());
				Time(TEXT("meal next"));
				break;
			case 15:
				Test.TestTrue(TEXT("death interrupts planting"),A.IsDead() && !A.CanMove() && !Jobs.Active(A.Id()) &&
					S->Production.Sites[Site].State.Stage==ETownSiteStage::Empty && P.Stamina==5);
				Test.TestFalse(TEXT("dead cannot buy"),Jobs.BuyFood(A,3,1)>0);
				{
					auto* Merchant=S->NPCs.Afu();
					auto Next=Merchant->Snapshot();
					Next.Profile.Meals={};
					Next.Profile.Meals.Missed=1;
					S->Writes.Save(*Merchant,MoveTemp(Next),[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				S->NPCs.Reload(A.Id(),0);
				break;
			default:
				Test.TestTrue(TEXT("death retained"),A.IsDead() && P.Coins==10 && !B.IsDead());
				auto* Merchant=S->NPCs.Afu();
				Test.TestEqual(TEXT("published merchant strength"),int32(S->State().Duel().Power),
					FMath::Max(1,Merchant->Stats().Power-Life.MealRules.PenaltyPerMiss));
				auto Next=Merchant->Snapshot();
				Next.Profile.Meals={};
				S->Writes.Save(*Merchant,MoveTemp(Next),[](FTownServerRuntime&,ATownCharacter*,bool){});
				Switch(false);
				return true;
			}
			UE_LOG(LogTemp,Display,TEXT("[FoodQA] step=%d coins=%d missed=%d"),Step,P.Coins,M.Missed);
			++Step;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownFoodTest,"AITown.Integration.FoodCycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownFoodTest::RunTest(const FString&)
{
	for (const TCHAR* Flag : {TEXT("TownMarketTestDB"),TEXT("TownFoodQA"),TEXT("TownTestClock")})
		if (!FParse::Param(FCommandLine::Get(),Flag))
		{
			AddWarning(TEXT("FoodCycle requires isolated database, clock and TownFoodQA"));
			return true;
		}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownFoodTest::FCycle(*this,*S));
				return true;
			}
	AddError(TEXT("No dedicated world"));
	return false;
}
#endif
