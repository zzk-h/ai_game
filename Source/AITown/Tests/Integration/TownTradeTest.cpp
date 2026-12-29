#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownTradeTest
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
				Test.AddError(FString::Printf(TEXT("trade timeout step %d"),Step));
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
			auto Quote=[&](ATownNpcPawn& NPC) {return T.Sessions.FindRef(NPC.Instance()).Talk.Bid;};
			auto Ask=[&](ATownNpcPawn& NPC,int Qty,int Price) {
				return T.Respond(NPC,Qty,Price,Quote(NPC).Token);
			};
			auto Start=[&](ATownNpcPawn& NPC,ATownNpcPawn& Buyer) {
				T.Negotiate(NPC,Buyer,1,0,-1,0,[](const FTownBid&,const FString&,bool){});
			};
			switch (Step)
			{
			case 0:
				S->Calendar.RunClockCommand(TEXT("time 08:00"));
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				break;
			case 1:
				for (auto* NPC:{&A,&B,&C})
				{
					auto Next=NPC->Snapshot();
					Next.Profile.Meals={};
					Next.Profile.Coins=NPC==&B ? 24 : 20;
					Next.Profile.Bag.Reset();
					if (NPC!=&B) Next.Profile.ChangeItem(1,7);
					S->Writes.Save(*NPC,MoveTemp(Next),[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				{
					auto Next=T.Snapshot();
					Next.Data.Bag.Reset();
					Next.Data.Meals={};
					Next.Data.Coins=150;
					Next.Data.ChangeItem(1,10);
					Next.Market.Board.Units={30,30};
					Next.Market.Board.Price={8,10};
					Next.Market.Cargo[0]=Next.Market.Cargo[1]=0;
					Next.Market.Due=0;
					T.WriteMarket(Next);
				}
				break;
			case 2:
				T.SetDemand(B,1,{5,6,8});
				Test.TestFalse(TEXT("cannot sell to self"),J.Inquire(A,A,1)>0);
				Test.TestTrue(TEXT("sale cancelled before arrival"),J.Sell(A,1,1,false)>0 && J.Cancel(A));
				Test.TestTrue(TEXT("two sellers approaching"),J.Inquire(A,B,1)>0 && J.Inquire(C,B,1)>0);
				break;
			case 3:
			{
				if (!Test.TestTrue(TEXT("independent quotes"),Quote(A).Offer==6 && Quote(C).Offer==6)) return true;
				const auto Old=Quote(A).Token;
				Ask(A,3,10);
				Test.TestEqual(TEXT("first counter"),Quote(A).Offer,7);
				T.Respond(A,3,0,Old);
				Test.TestFalse(TEXT("stale token"),S->Writes.Busy(A.Id()));
				Ask(A,3,8);
				Test.TestTrue(TEXT("agreed"),Quote(A).Fixed() && Quote(A).Offer==8);
				Ask(A,2,0);
				Test.TestFalse(TEXT("cannot change quantity"),S->Writes.Busy(A.Id()));
				Ask(A,3,0);
				Ask(C,1,0);
				Test.TestTrue(TEXT("one winner"),S->Writes.Busy(A.Id()) && S->Writes.Busy(B.Id()) && !S->Writes.Busy(C.Id()));
				break;
			}
			case 4:
				Test.TestTrue(TEXT("conservation"),A.Stats().Coins==44 && A.Stats().CountItem(1)==4 &&
					B.Stats().Coins==0 && B.Stats().CountItem(1)==3 && C.Stats().Coins==20);
				Test.TestTrue(TEXT("demand after commit"),T.Demands.FindRef(B.Id()).FindRef(1).Left==2);
				Test.TestFalse(TEXT("stale rival invalidated"),Quote(C).Token!=0);
				S->NPCs.Reload(A.Id(),0);
				S->NPCs.Reload(B.Id(),0);
				break;
			case 5:
			{
				Test.TestTrue(TEXT("reloaded both"),A.Stats().Coins==44 && B.Stats().Coins==0);
				Start(A,B);
				Test.TestFalse(TEXT("budget exhausted"),Quote(A).Token!=0);
				auto Next=B.Snapshot();
				Next.Profile.Coins=100;
				S->Writes.Save(B,MoveTemp(Next),[](FTownServerRuntime&,ATownCharacter*,bool){});
				break;
			}
			case 6:
				Start(A,B);
				Test.TestEqual(TEXT("demand limited"),Quote(A).Available,2);
				T.SetDemand(B,1,{5,6,8});
				Test.TestFalse(TEXT("changed demand"),Quote(A).Token!=0);
				Start(A,B);
				Ask(A,1,15);
				Ask(A,1,15);
				Start(A,B);
				Test.TestFalse(TEXT("refusal cooldown"),Quote(A).Token!=0);
				Start(C,B);
				Test.TestTrue(TEXT("other seller unaffected"),Quote(C).Token>0);
				T.TickSessions(S->World()->GetTimeSeconds()+61.);
				Test.TestFalse(TEXT("timeout"),Quote(C).Token!=0);
				Test.TestTrue(TEXT("retail"),J.Sell(A,1,2,false)>0);
				Test.TestTrue(TEXT("merchant bulk"),J.Sell(M,1,10,true)>0);
				break;
			case 7:
				Test.TestTrue(TEXT("retail applied"),A.Stats().Coins==54 && A.Stats().CountItem(1)==2);
				Test.TestTrue(TEXT("merchant and market written once"),M.Stats().Coins==240 &&
					M.Stats().CountItem(1)==0 && T.Market.Board.Left(1)==20);
				Test.TestTrue(TEXT("inquire merchant"),J.Inquire(A,M,1)>0);
				break;
			case 8:
				if (!Test.TestEqual(TEXT("merchant offer"),Quote(A).Offer,6)) return true;
				Ask(A,1,0);
				break;
			default:
				Test.TestTrue(TEXT("merchant exchange"),M.Stats().Coins==234 && A.Stats().Coins==60 &&
					M.Stats().CountItem(1)==1 && T.Market.Cargo[0]==1 && T.Market.Board.Left(1)==20);
				return true;
			}
			UE_LOG(LogTemp,Display,TEXT("[TradeQA] step=%d A=%d B=%d M=%d"),Step,A.Stats().Coins,B.Stats().Coins,M.Stats().Coins);
			++Step;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTradeTest,"AITown.Integration.TradeCycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownTradeTest::RunTest(const FString&)
{
	for (const TCHAR* Flag : {TEXT("TownMarketTestDB"),TEXT("TownTradeQA"),TEXT("TownTestClock")})
		if (!FParse::Param(FCommandLine::Get(),Flag))
		{
			AddWarning(TEXT("TradeCycle requires isolated database, clock and TownTradeQA"));
			return true;
		}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownTradeTest::FCycle(*this,*S));
				return true;
			}
	AddError(TEXT("No dedicated world"));
	return false;
}
#endif
