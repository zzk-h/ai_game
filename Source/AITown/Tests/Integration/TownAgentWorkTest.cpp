#if WITH_DEV_AUTOMATION_TESTS
#include "Server/Core/TownServer.h"
#include "Server/GM/TownTradeCommands.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownAgentWorkQA
{
	static FString Key(int32 I) { return FString::Printf(TEXT("resident_%03d"),I+2); }

	static bool Matches(const FTownResident& Row,const FTownResident& Expected)
	{
		const auto& P=Row.Profile;
		const auto& Q=Expected.Profile;
		for (uint8 Item=1;Item<=4;++Item)
			if (P.CountItem(Item)!=Q.CountItem(Item)) return false;
		return Row.Id==Expected.Id && Row.SafeUntil==Expected.SafeUntil && P.Coins==Q.Coins &&
			P.Stamina==Q.Stamina && P.bArrested==Q.bArrested && P.Crimes==Q.Crimes &&
			P.Meals.Encode()==Q.Meals.Encode() && P.Bag.Num()==Q.Bag.Num();
	}

	class FCycle final : public IAutomationLatentCommand
	{
		using E=ETownWork;
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		double Deadline=FPlatformTime::Seconds()+180.,Until=0;
		int32 Stage=0, StartA=0,StartB=0,Farm=-1,Lake=-1;
		int64 Meal=0;
		FDelegateHandle Handle;
		TArray<E> Wheat,Fish;
		TArray<FTownResident> Original;
		TFuture<TArray<FTownResident>> Read;

		void ReadBack(FTownServerRuntime& R)
		{
			Read=Async(EAsyncExecution::ThreadPool,[Store=R.Writes.Store] {
				TArray<FTownResident> Records;
				for (int32 I=0;I<4;++I)
					if (!Store.LoadNPC(Key(I),Records.AddDefaulted_GetRef(),nullptr,false)) return TArray<FTownResident>{};
				return Records;
			});
		}

		bool Cleanup()
		{
			Stage=20;
			Deadline=FPlatformTime::Seconds()+30.;
			return false;
		}

	public:
		FCycle(FAutomationTestBase& T,FTownServerRuntime& S) : Test(T),Weak(S.Weak()) {}
		~FCycle()
		{
			if (auto S=Weak.Pin()) S->Actions.OnFinished.Remove(Handle);
		}

		bool Update() override
		{
			auto S=Weak.Pin();
			const double Now=FPlatformTime::Seconds();
			if (!S || Now>Deadline)
			{
				Test.AddError(FString::Printf(TEXT("AgentWork timeout or world lost stage=%d"),Stage));
				return S && Stage<20 && Original.Num()==4 ? Cleanup() : true;
			}
			if (S->NPCs.Ids.Num()!=5 || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
			TArray<ATownNpcPawn*> Actors;
			for (int32 I=0;I<4;++I)
			{
				auto* X=S->NPCs.FindBySpawnKey(Key(I));
				if (!X || !S->Agents.Find(X->Id())) {Test.AddError(TEXT("missing QA resident"));return true;}
				Actors.Add(X);
			}
			auto& A=*Actors[0];
			auto& B=*Actors[1];
			auto& Buyer=*Actors[2];
			auto& Rival=*Actors[3];
			auto& Farmer=*S->Agents.Find(A.Id());
			auto& Fisher=*S->Agents.Find(B.Id());
			auto& Trade=S->Trade;
			auto& Jobs=S->Actions;
			auto Place=[&](ATownNpcPawn& At) {
				FVector P=At.GetActorLocation();
				return S->NPCs.ChooseSpot(P,Rival.Id()) && Rival.TeleportTo(P,Rival.GetActorRotation()) &&
					FVector::Dist(Rival.GetActorLocation(),At.GetActorLocation())<=S->State().Duel().Rules.Radius;
			};
			auto Save=[&](ATownNpcPawn& X,FTownResident Row) {
				S->Writes.Save(X,MoveTemp(Row),[](FTownServerRuntime&,ATownCharacter*,bool){});
			};
			switch (Stage)
			{
			case 0:
				for (auto* X : Actors)
				{
					if (S->Agents.Find(X->Id())->Enabled() || Jobs.Active(X->Id()))
					{
						Test.AddError(TEXT("QA requires idle residents"));
						return true;
					}
					Original.Add(X->Snapshot());
				}
				S->Calendar.Clock.Start(S->World()->GetTimeSeconds(),720);
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				Meal=S->Survival.MealRules.At(720).Id;
				for (auto* X : Actors)
				{
					auto Seed=X->Snapshot();
					Seed.SafeUntil=0;
					auto& P=Seed.Profile;
					P.bArrested=false;
					P.Crimes=0;
					P.Meals={};
					P.Bag.Reset();
					P.Coins=X==&Buyer ? 20 : 3;
					P.Stamina=5;
					if (X==&Rival) P.ChangeItem(1,1);
					Save(*X,MoveTemp(Seed));
				}
				break;
			case 1:
				for (int32 I=0;I<4;++I)
					if (!Test.TestTrue(TEXT("QA seed committed"),Actors[I]->Version()==Original[I].Revision+1)) return Cleanup();
				Trade.SetDemand(Buyer,1,{1,6,8});
				Handle=Jobs.OnFinished.AddLambda([this,First=A.Id(),Second=B.Id()](const FTownWorkReceipt& W) {
					if (W.Id!=First && W.Id!=Second) return;
					(W.Id==First ? Wheat : Fish).Add(W.Action);
					if (W.Action==E::Plant) Farm=W.Site;
					if (W.Action==E::Fish) Lake=W.Site;
					Test.TestTrue(TEXT("successful authoritative receipt"),W.Result==ETownWorkResult::Completed);
				});
				StartA=Farmer.RequestCount();
				StartB=Fisher.RequestCount();
				S->Agents.Command(A.Id(),TEXT("once"));
				S->Agents.Command(B.Id(),TEXT("once"));
				break;
			case 2:
				if (Farm<0 || Lake<0 || Jobs.Target(A.Id())!=Farm || Jobs.Target(B.Id())!=Lake) return false;
				Test.TestTrue(TEXT("distinct owned sites"),Farm!=Lake && S->Production.Sites[Farm].Owner==A.Id() &&
					S->Production.Sites[Lake].Owner==B.Id() && A.Stats().Stamina==4 && B.Stats().Stamina==4);
				S->Calendar.RunClockCommand(TEXT("time 12:59"));
				Until=Now+1.;
				break;
			case 3:
				if (Now<Until) return false;
				Test.TestTrue(TEXT("no premature reward or inference"),Wheat.Num()==1 && Fish.Num()==1 &&
					Farmer.RequestCount()==StartA+1 && Fisher.RequestCount()==StartB+1 &&
					A.Stats().Bag.IsEmpty() && B.Stats().Bag.IsEmpty() &&
					S->Production.Sites[Farm].State.Stage==ETownSiteStage::Waiting &&
					S->Production.Sites[Lake].State.Stage==ETownSiteStage::Waiting);
				UE_LOG(LogTemp,Display,TEXT("[AgentWorkQA] minute=779 waiting farm=%d lake=%d requests=%d/%d"),
					Farm,Lake,Farmer.RequestCount()-StartA,Fisher.RequestCount()-StartB);
				S->Calendar.RunClockCommand(TEXT("time 13:00"));
				break;
			case 4:
				if (Farmer.Enabled() || Fisher.Enabled() || Jobs.Active(A.Id()) || Jobs.Active(B.Id())) return false;
				Test.TestTrue(TEXT("one wheat plan resumes after three immediate answers"),
					Wheat==TArray<E>{E::Plant,E::WaitUntilReady,E::HarvestWheat,E::Inquire,E::CounterOffer,E::CounterOffer,E::Accept,E::BuyFood,E::Eat}
					&& Farmer.RequestCount()==StartA+4);
				Test.TestTrue(TEXT("one fish plan"),Fish==TArray<E>{E::Fish,E::WaitUntilReady,E::HarvestFish,E::Sell,E::BuyFood,E::Eat}
					&& Fisher.RequestCount()==StartB+1);
				Test.TestTrue(TEXT("harvest clears both sites"),!S->Production.Sites[Farm].Owner && !S->Production.Sites[Lake].Owner);
				ReadBack(*S);
				break;
			case 5:
			{
				if (!Read.IsReady()) return false;
				const auto Rows=Read.Get();
				if (!Test.TestTrue(TEXT("DB confirms negotiated and retail routes"),Rows.Num()==4 &&
					Rows[0].Profile.Coins==6 && Rows[1].Profile.Coins==3 && Rows[2].Profile.Coins==12 &&
					Rows[0].Profile.Meals.Fed==Meal && Rows[1].Profile.Meals.Fed==Meal &&
					Rows[0].Profile.Bag.IsEmpty() && Rows[1].Profile.Bag.IsEmpty() && Rows[2].Profile.CountItem(1)==1))
					return Cleanup();
				UE_LOG(LogTemp,Display,TEXT("[AgentWorkQA] DB wheatSteps=%d fishSteps=%d coins=6/3/12 meal=%lld"),Wheat.Num(),Fish.Num(),Meal);
				Wheat.Reset();
				auto Seed=A.Snapshot();
				Seed.Profile.Meals={};
				Seed.Profile.Coins=3;
				Seed.Profile.ChangeItem(1,1);
				Save(A,MoveTemp(Seed));
				break;
			}
			case 6:
				Trade.SetDemand(Buyer,1,{1,6,8});
				S->Agents.Command(A.Id(),TEXT("on"));
				break;
			case 7:
			{
				const auto* Session=Trade.Sessions.Find(A.Instance());
				if (!Session || !Session->Talk.Bid.Fixed() || !Farmer.Responding() || !Farmer.Thinking()) return false;
				if (!Test.TestTrue(TEXT("approach same buyer"),Place(Buyer))) return Cleanup();
				Trade.Negotiate(Rival,Buyer,1,0,-1,0,[](const FTownBid&,const FString&,bool){});
				const auto* Other=Trade.Sessions.Find(Rival.Instance());
				if (!Test.TestTrue(TEXT("valid competing bid"),Other!=nullptr)) return Cleanup();
				Trade.Respond(Rival,1,0,Other->Talk.Bid.Token);
				UE_LOG(LogTemp,Display,TEXT("[AgentWorkQA] rival submitted while fixed offer answer pending"));
				break;
			}
			case 8:
				if (A.Stats().Meals.Fed!=Meal || Farmer.Executing()) return false;
				Farmer.Stop();
				Test.TestTrue(TEXT("invalid quote cancelled, shop fallback"),Wheat==TArray<E>{
					E::Inquire,E::CounterOffer,E::CounterOffer,E::Sell,E::BuyFood,E::Eat} && Trade.Sessions.IsEmpty());
				ReadBack(*S);
				break;
			case 9:
			{
				if (!Read.IsReady()) return false;
				const auto Rows=Read.Get();
				Test.TestTrue(TEXT("one rival settlement, no double sale"),Rows.Num()==4 && Rows[0].Profile.Coins==3 &&
					Rows[0].Profile.Bag.IsEmpty() && Rows[0].Profile.Meals.Fed==Meal &&
					Rows[2].Profile.Coins==6 && Rows[2].Profile.CountItem(1)==2 &&
					Rows[3].Profile.Coins==9 && Rows[3].Profile.Bag.IsEmpty());
				UE_LOG(LogTemp,Display,TEXT("[AgentWorkQA] replanned steps=%d coins=%d/%d/%d"),Wheat.Num(),
					A.Stats().Coins,Buyer.Stats().Coins,Rival.Stats().Coins);
				if (!Test.TestTrue(TEXT("combat range"),Place(A))) return Cleanup();
				Farmer.Start(AgentCore::EMode::Auto);
				break;
			}
			case 10:
				if (!Farmer.Thinking()) return false;
				S->Combat.Force(Rival,1);
				if (!Test.TestTrue(TEXT("combat starts during inference"),S->Combat.TryStart(Rival,A).IsEmpty())) return Cleanup();
				break;
			case 11:
				if (S->Combat.Busy(A.Id())) return false;
				Test.TestTrue(TEXT("combat invalidated outstanding decision"),Farmer.Enabled() &&
					Farmer.GetMemory().History.ContainsByPredicate([](const AgentCore::FAgentMemory::FEvent& Ev){
						return Ev.Detail.Contains(TEXT("战斗中断"));
					}) && !Jobs.Active(A.Id()));
				Farmer.Stop();
				{
					auto Seed=B.Snapshot();
					Seed.Profile.Meals={};
					Seed.Profile.ChangeItem(2,1);
					Save(B,MoveTemp(Seed));
				}
				break;
			case 12:
				Trade.SetDemand(Rival,2,{1,6,8});
				Fisher.Start(AgentCore::EMode::Auto);
				break;
			case 13:
			{
				const auto* Session=Trade.Sessions.Find(B.Instance());
				if (!Session || !Fisher.Responding() || !Fisher.Thinking()) return false;
				const auto Token=Session->Talk.Bid.Token;
				TownGM::ReplyToQuote(*S,B,1,7,Token+1);
				Test.TestTrue(TEXT("stale GM token leaves NPC in control"),Fisher.Responding() && Fisher.Thinking());
				TownGM::ReplyToQuote(*S,B,1,7,Token);
				Test.TestTrue(TEXT("manual counteroffer takes over"),!Fisher.Enabled() && !Fisher.Thinking());
				Until=Now+.7;
				break;
			}
			case 14:
			{
				if (Now<Until) return false;
				const auto* Session=Trade.Sessions.Find(B.Instance());
				const bool Kept=Session && Session->Talk.Bid.Offer==7 && Session->Talk.Bid.Fixed() &&
					!Fisher.Enabled() && !Jobs.Active(B.Id()) && B.Stats().CountItem(2)==1;
				Test.TestTrue(TEXT("manual bid survives late model reply"),Kept);
				if (Session) TownGM::ReplyToQuote(*S,B,0,-1,Session->Talk.Bid.Token);
				UE_LOG(LogTemp,Display,TEXT("[AgentWorkQA] manualQuoteKept=%d"),Kept);
				return Cleanup();
			}
			case 20:
				Jobs.OnFinished.Remove(Handle);
				for (auto* X : Actors) S->Agents.TakeOver(X->Id());
				Trade.SetDemand(Buyer,0,{});
				Trade.SetDemand(Rival,0,{});
				break;
			case 21:
				for (int32 I=0;I<Actors.Num();++I)
				{
					auto& X=*Actors[I];
					auto Restore=X.Snapshot();
					Restore.Profile=Original[I].Profile;
					Restore.SafeUntil=Original[I].SafeUntil;
					Save(X,MoveTemp(Restore));
				}
				break;
			case 22:
				for (int32 I=0;I<Actors.Num();++I)
				{
					auto& X=*Actors[I];
					Test.TestTrue(TEXT("restore transform"),X.TeleportTo(Original[I].Position,FRotator(0,Original[I].Yaw,0)));
					S->Writes.SavePosition(X,[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				break;
			case 23:
				ReadBack(*S);
				break;
			default:
			{
				if (!Read.IsReady()) return false;
				const auto Rows=Read.Get();
				bool Clean=Rows.Num()==4;
				for (int32 I=0;I<Rows.Num();++I)
					Clean&=Matches(Rows[I],Original[I]) && Rows[I].Position.Equals(Original[I].Position,1.) &&
						Rows[I].Revision==Actors[I]->Version();
				Test.TestTrue(TEXT("four QA residents restored and read back"),Clean);
				UE_LOG(LogTemp,Display,TEXT("[AgentWorkQA] restored=%d"),Clean);
				return true;
			}
			}
			++Stage;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentWorkTest,"AITown.Integration.AgentWork",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentWorkTest::RunTest(const FString&)
{
	for (const TCHAR* Flag : {TEXT("TownAgentS8QA"),TEXT("TownMarketTestDB"),TEXT("TownTestClock")})
		if (!FParse::Param(FCommandLine::Get(),Flag))
		{
			AddWarning(TEXT("Skipped AgentWork, isolated QA flags required"));
			return true;
		}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer && C.World()->URL.Port==17893)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownAgentWorkQA::FCycle(*this,*S));
				return true;
			}
	AddError(TEXT("AgentWork needs isolated dedicated world on 17893"));
	return false;
}
#endif
