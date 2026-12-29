#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/World/TownWalkMap.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace TownMovementTest
{
	class FWalk : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		const double Deadline=FPlatformTime::Seconds()+105;
		FDelegateHandle Handle;
		TMap<int64,ETownMoveResult> Outcomes;
		TArray<int64> Moves;
		TArray<int32> Stamina;
		int Phase=0;
		int64 Bad=0, Cancel=0, Lost=0, Freeze=0;
		double Next=0;
	public:
		FWalk(FAutomationTestBase& InTest, FTownServerRuntime& S) : Test(InTest),Weak(S.Weak()) {}
		~FWalk()
		{
			if (auto S=Weak.Pin()) S->Movement.OnFinished.Remove(Handle);
		}

		bool Update() override
		{
			auto S=Weak.Pin();
			if (!S || FPlatformTime::Seconds()>Deadline)
			{
				Test.AddError(TEXT("Movement world lost or timeout"));
				return true;
			}
			if (S->NPCs.Ids.Num()!=5) return false;
			const double Now=S->World()->GetTimeSeconds();
			auto& M=S->Movement;
			auto N=[&](int I){return S->NPCs.Find(S->NPCs.Ids[I]);};
			if (Phase==0)
			{
				Handle=M.OnFinished.AddLambda([this](int64, int64 Id, ETownMoveResult Result){
					Test.TestFalse(TEXT("one completion per command"),Outcomes.Contains(Id));
					Outcomes.Add(Id,Result);
				});
				const ETownGoal Goals[]={ETownGoal::Lake,ETownGoal::Shop,ETownGoal::Police,ETownGoal::Farm,ETownGoal::Shop};
				for (int I=0; I<5; ++I)
				{
					Stamina.Add(N(I)->Stats().Stamina);
					Test.TestNull(TEXT("no AI controller required"),N(I)->GetController());
					Moves.Add(M.MoveTo(*N(I),{Goals[I]}));
				}
				Next=Now+.6;
				++Phase;
				return false;
			}
			if (Now<Next) return false;
			if (Phase==1)
			{
				Bad=M.MoveTo(*N(1),{ETownGoal::Point,FVector(120,1800,0)});
				++Phase;
				return false;
			}
			auto Expect=[&](int64 Id,ETownMoveResult Result) {
				Test.TestTrue(*FString::Printf(TEXT("move %lld expected %d"),Id,int(Result)),
					Outcomes.Contains(Id) && Outcomes.FindRef(Id)==Result);
			};
			if (Phase==2)
			{
				if (Outcomes.Num()<6) return false;
				Expect(Bad,ETownMoveResult::Unreachable);
				for (int I=0; I<5; ++I)
				{
					Expect(Moves[I],ETownMoveResult::Arrived);
					Test.TestEqual(TEXT("walking costs no stamina"),N(I)->Stats().Stamina,Stamina[I]);
				}
				auto* Map=S->World()->GetSubsystem<UTownWalkMap>();
				Test.TestTrue(TEXT("shop interaction"),Map->AtShop(N(1)->GetActorLocation()) && Map->AtShop(N(4)->GetActorLocation()));
				Test.TestTrue(TEXT("bank interaction"),Map->IsNearWater(N(0)->GetActorLocation(),TownFarm::MaxBankDistance));
				Test.TestTrue(TEXT("farm interaction"),S->State().NearestBed(N(3)->GetActorLocation(),N(3)->Id())!=INDEX_NONE);
				Cancel=M.MoveTo(*N(0),{ETownGoal::Home});
				Lost=M.MoveTo(*N(1),{ETownGoal::Actor,{},MAX_int64});
				N(4)->GetCharacterMovement()->MaxWalkSpeed=0;
				Freeze=M.MoveTo(*N(4),{ETownGoal::Home});
				Next=Now+.4;
				++Phase;
				return false;
			}
			if (Phase==3)
			{
				M.Stop(N(0)->Id());
				++Phase;
				return false;
			}
			if (!Outcomes.Contains(Freeze)) return false;
			N(4)->GetCharacterMovement()->MaxWalkSpeed=128;
			Expect(Cancel,ETownMoveResult::Cancelled);
			Expect(Lost,ETownMoveResult::TargetLost);
			Expect(Freeze,ETownMoveResult::Blocked);
			return true;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownNpcWalkTest,"AITown.Integration.ResidentMovement",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownNpcWalkTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("TownMarketTestDB")) ||
		!FParse::Param(FCommandLine::Get(),TEXT("TownMovementQA")))
	{
		AddWarning(TEXT("Requires isolated MySQL and TownMovementQA"));
		return true;
	}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownMovementTest::FWalk(*this,*S));
				return true;
			}
	AddError(TEXT("No dedicated world"));
	return false;
}
#endif
