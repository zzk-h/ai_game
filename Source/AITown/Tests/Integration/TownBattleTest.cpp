#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownBattleTest
{
	class FCycle final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		double Deadline=FPlatformTime::Seconds()+110.;
		int32 Step=0;
	public:
		FCycle(FAutomationTestBase& T, FTownServerRuntime& S) : Test(T), Weak(S.Weak()) {}
		bool Update() override
		{
			auto S=Weak.Pin();
			if (!S || FPlatformTime::Seconds()>Deadline)
			{
				Test.AddError(FString::Printf(TEXT("raid timeout step %d"),Step));
				return true;
			}
			if (S->NPCs.Ids.Num()!=5 || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
			auto& A=*S->NPCs.FindBySpawnKey(TEXT("resident_002"));
			auto& B=*S->NPCs.FindBySpawnKey(TEXT("resident_003"));
			auto& C=*S->NPCs.FindBySpawnKey(TEXT("resident_004"));
			auto& M=*S->NPCs.Afu();
			auto& T=S->Trade;
			auto& J=S->Actions;
			if (J.Active(A.Id()) || J.Active(B.Id()) || J.Active(C.Id()) || J.Active(M.Id())) return false;
			auto& D=*S->NPCs.FindBySpawnKey(TEXT("resident_005"));
			auto& Fight=S->Combat;
			if (!Fight.Battles.IsEmpty()) return false;
			auto Place=[&](ATownCharacter& X, ATownCharacter& Y){
				FVector Loc=Y.GetActorLocation();
				return S->NPCs.ChooseSpot(Loc,X.Id()) && X.TeleportTo(Loc,X.GetActorRotation()) &&
					FVector::Dist(X.GetActorLocation(),Y.GetActorLocation())<=S->State().Duel().Rules.Radius;
			};
			switch (Step)
			{
			case 0:
				S->Calendar.RunClockCommand(TEXT("time 08:00"));
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				break;
			case 1:
				for (auto* X:{&A,&B,&C,&D,&M})
				{
					auto Row=X->Snapshot();
					Row.Profile.Meals={};
					Row.Profile.bArrested=false;
					Row.Profile.Crimes=0;
					Row.Profile.Stamina=5;
					Row.Profile.Bag.Reset();
					Row.Profile.ChangeItem(1,5);
					Row.Profile.ChangeItem(2,3);
					Row.Profile.Coins=20;
					Row.SafeUntil=0;
					S->Writes.Save(*X,MoveTemp(Row),[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				break;
			case 2:
			{
				if (!Test.TestTrue(TEXT("close pairs"),Place(A,B) && Place(C,D))) return true;
				T.SetDemand(B,1,{4,6,8});
				T.Negotiate(A,B,1,0,-1,0,[](const FTownBid&,const FString&,bool){});
				Test.TestTrue(TEXT("talk before battle"),T.Sessions.Contains(A.Instance()));
				Fight.Force(A,1);
				Fight.Force(C,0);
				Test.TestTrue(TEXT("no self"),!Fight.TryStart(B,B).IsEmpty());
				Test.TestTrue(TEXT("start A"),Fight.TryStart(A,B).IsEmpty());
				Test.TestFalse(TEXT("bid interrupted"),T.Sessions.Contains(A.Instance()));
				Test.TestTrue(TEXT("reject shared opponent"),!Fight.TryStart(D,B).IsEmpty());
				Test.TestTrue(TEXT("start C"),Fight.TryStart(C,D).IsEmpty());
				Test.TestTrue(TEXT("parallel"),Fight.Battles.Num()==2 && Fight.CharacterBattles.Num()==4 &&
					S->State().Duel().Battles.Num()==2 && !S->Writes.MerchantBusy() && !S->State().Duel().bBusy);
				Test.TestTrue(TEXT("no early loot"),A.Stats().Coins==20 && B.Stats().Coins==20);
				break;
			}
			case 3:
				Test.TestTrue(TEXT("loot conserved"),A.Stats().Coins==30 && B.Stats().Coins==10 &&
					A.Stats().CountItem(1)==7 && A.Stats().CountItem(2)==4 && B.Stats().CountItem(1)==3 &&
					A.Stats().Crimes==1 && A.Stats().Stamina==4 && B.Stats().Stamina==5);
				Test.TestTrue(TEXT("arrest"),C.IsDead() && C.Stats().bArrested && !D.IsDead() && D.Stats().Coins==20);
				Test.TestTrue(TEXT("safe"),!Fight.TryStart(A,B).IsEmpty());
				Test.TestTrue(TEXT("released"),Fight.CharacterBattles.IsEmpty() && S->State().Duel().Battles.IsEmpty());
				S->NPCs.Reload(A.Id(),0);
				S->NPCs.Reload(B.Id(),0);
				break;
			case 4:
			{
				Test.TestTrue(TEXT("raid reload"),A.Stats().Coins==30 && B.SafeUntil>FDateTime::UtcNow().ToUnixTimestamp());
				auto Next=T.Snapshot();
				Next.Market.Cargo[0]=5;
				Next.Market.Cargo[1]=3;
				Next.Market.Due=S->Calendar.Clock.Now().TotalMinutes+500;
				T.WriteMarket(Next);
				break;
			}
			case 5:
				Fight.Force(D,1);
				Test.TestTrue(TEXT("cancel chase"),J.Pursue(D,M).IsEmpty() && J.Cancel(D));
				Test.TestTrue(TEXT("pursue merchant"),J.Pursue(D,M).IsEmpty());
				break;
			case 6:
				if (J.Active(D.Id())) return false;
				Test.TestTrue(TEXT("merchant stock and cargo"),M.Stats().Coins==10 && M.Stats().CountItem(1)==3 &&
					T.Market.Cargo[0]==3 && T.Market.Cargo[1]==2 && D.Stats().Stamina==4);
				for (auto* X:{&A,&B,&C,&D,&M})
				{
					auto Row=X->Snapshot();
					Row.Profile.bArrested=false;
					Row.Profile.Stamina=5;
					Row.SafeUntil=0;
					S->Writes.Save(*X,MoveTemp(Row),[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				break;
			default:
				return true;
			}
			UE_LOG(LogTemp,Display,TEXT("[RaidQA] completed step %d"),Step);
			++Step;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownBattleTest,"AITown.Integration.ParallelRaids",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownBattleTest::RunTest(const FString&)
{
	for (const TCHAR* Flag : {TEXT("TownMarketTestDB"),TEXT("TownRaidQA"),TEXT("TownTestClock")})
		if (!FParse::Param(FCommandLine::Get(),Flag))
		{
			AddWarning(TEXT("ParallelRaids requires isolated database, clock and TownRaidQA"));
			return true;
		}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownBattleTest::FCycle(*this,*S));
				return true;
			}
	AddError(TEXT("No dedicated world"));
	return false;
}
#endif
