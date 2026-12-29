#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownProductionTest
{
	// Drives the real movement component, real work timers and the isolated MySQL tables.
	class FCycle final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		double Deadline=FPlatformTime::Seconds()+140.;
		int32 Step=0;
		TArray<int32> Sites, Counts;
	public:
		FCycle(FAutomationTestBase& T, FTownServerRuntime& S) : Test(T), Weak(S.Weak()) {}
		bool Update() override
		{
			auto S=Weak.Pin();
			if (!S || FPlatformTime::Seconds()>Deadline)
			{
				Test.AddError(FString::Printf(TEXT("production timeout step %d"),Step));
				return true;
			}
			if (S->NPCs.Ids.Num()!=5 || S->Survival.bRefillDue) return false;
			auto N=[&](int32 I){ return S->NPCs.Find(S->NPCs.Ids[I]); };
			auto& Work=S->Actions;
			auto& Farm=S->Production;
			auto& Cal=S->Calendar;
			auto Fish=[](int32 I){return I==0 || I==2 || I==4;};
			auto Item=[&](int32 I){return Fish(I) ? TownFarm::Fish : TownFarm::Wheat;};
			if (Step==0)
			{
				Cal.RunClockCommand(TEXT("time 08:00"));
				Cal.RunClockCommand(TEXT("speed 0"));
				++Step;
				return false;
			}
			if (!S->Writes.Fence.Pending.IsEmpty()) return false;
			if (Step==1)
			{
				if (!Test.TestTrue(TEXT("start cancellable job"),Work.Request(*N(1),ETownWork::Plant)>0)) return true;
				++Step;
				return false;
			}
			if (Step==2)
			{
				if (N(1)->GetWorkEnd()<=0) return false;
				const int32 I=Work.Target(N(1)->Id());
				Test.TestFalse(TEXT("cannot replace active work"),Work.Request(*N(1),ETownWork::Fish)!=0);
				Test.TestTrue(TEXT("cancel releases plot"),Work.Cancel(*N(1)) && Farm.Sites[I].State.Stage==ETownSiteStage::Empty);
				Test.TestEqual(TEXT("no debit on cancel"),N(1)->Stats().Stamina,5);
				for (int K=0; K<5; ++K)
				{
					auto* A=N(K);
					Counts.Add(A->Stats().CountItem(Item(K)));
					if (!Test.TestTrue(TEXT("dispatch"),Work.Request(*A,Fish(K)?ETownWork::Fish:ETownWork::Plant)>0)) return true;
					Sites.Add(Work.Target(A->Id()));
				}
				++Step;
				return false;
			}
			for (int I=0; I<5; ++I) if (Work.Active(N(I)->Id())) return false;
			if (Step==3)
			{
				for (int I=0; I<5; ++I)
				{
					auto* A=N(I);
					const auto& P=Farm.Sites[Sites[I]];
					if (!Test.TestTrue(TEXT("independent plot with correct owner"),
						P.State.Stage==ETownSiteStage::Waiting && P.Owner==A->Id())) return true;
					Test.TestEqual(TEXT("one debit"),A->Stats().Stamina,4);
					Test.TestEqual(TEXT("delay in game minutes"),P.State.ReadyMinute-Cal.Clock.Now().TotalMinutes,
						Fish(I)?TownFarm::FishingMinutes:TownFarm::GrowMinutes);
					Test.TestTrue(TEXT("cannot collect early"),Work.Request(*A,ETownWork::Harvest,Sites[I])==0);
				}
				Cal.RunClockCommand(TEXT("time 09:00"));
				++Step;
				return false;
			}
			if (Step==4)
			{
				if (Farm.Sites[Sites[0]].State.Stage!=ETownSiteStage::Ready) return false;
				for (int I=0; I<5; ++I)
				{
					Test.TestTrue(TEXT("cannot steal"),Work.Request(*N((I+1)%5),ETownWork::Harvest,Sites[I])==0);
					Test.TestTrue(TEXT("collect"),Work.Request(*N(I),ETownWork::Harvest,Sites[I])>0);
				}
				++Step;
				return false;
			}
			if (Step==5)
			{
				for (int I=0; I<5; ++I)
				{
					Test.TestEqual(TEXT("harvest yield"),N(I)->Stats().CountItem(Item(I)),Counts[I]+TownFarm::Yield);
					Test.TestEqual(TEXT("free harvest"),N(I)->Stats().Stamina,4);
					Test.TestTrue(TEXT("plot clear"),Farm.Sites[Sites[I]].State.Stage==ETownSiteStage::Empty);
					Test.TestTrue(TEXT("no repeated harvest"),Work.Request(*N(I),ETownWork::Harvest,Sites[I])==0);
				}
				Cal.RunClockCommand(TEXT("time 00:00"));
				++Step;
				return false;
			}
			for (int I=0; I<5; ++I) Test.TestEqual(TEXT("midnight stamina"),N(I)->Stats().Stamina,5);
			Cal.RunClockCommand(TEXT("time 08:00"));
			return true;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownProductionTest,"AITown.Integration.ProductionCycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownProductionTest::RunTest(const FString&)
{
	for (const TCHAR* Flag : {TEXT("TownMarketTestDB"),TEXT("TownProductionQA"),TEXT("TownTestClock")})
		if (!FParse::Param(FCommandLine::Get(),Flag))
		{
			AddWarning(TEXT("ProductionCycle requires isolated database, clock and TownProductionQA"));
			return true;
		}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownProductionTest::FCycle(*this,*S));
				return true;
			}
	AddError(TEXT("No dedicated world"));
	return false;
}
#endif
