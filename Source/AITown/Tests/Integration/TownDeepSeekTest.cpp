#if WITH_DEV_AUTOMATION_TESTS
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Async/Async.h"
#include "Misc/AutomationTest.h"

namespace TownDeepSeekQA
{
	static const TCHAR* Keys[]={TEXT("resident_002"),TEXT("resident_004")};

	class FTrade final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		FString Expected;
		const bool Panel=FParse::Param(FCommandLine::Get(),TEXT("TownAgentPanelQA"));
		const bool Recovery=FParse::Param(FCommandLine::Get(),TEXT("TownAgentRecoveryQA"));
		bool ClockHeld=false,WaitForCapture=false;
		TWeakObjectPtr<ATownPlayerController> Observer;
		TSet<int64> Seen;
		double Deadline=FPlatformTime::Seconds()+(Panel?220.:105.);
		int32 Stage=0,Start=0;
		int64 Meal=0;
		bool CorrectSource=true;
		FDelegateHandle Handle;
		TArray<ETownWork> Receipts;
		TArray<FTownResident> Original;
		TFuture<TArray<FTownResident>> Read;

		void ReadBack(FTownServerRuntime& R)
		{
			Read=Async(EAsyncExecution::ThreadPool,[Store=R.Writes.Store] {
				TArray<FTownResident> Rows;
				for (const auto* Key : Keys)
					if (!Store.LoadNPC(Key,Rows.AddDefaulted_GetRef(),nullptr,false)) return TArray<FTownResident>{};
				return Rows;
			});
		}

	public:
		FTrade(FAutomationTestBase& T,FTownServerRuntime& R,bool Wire)
			: Test(T),Weak(R.Weak()),Expected(Wire ? TEXT("Loopback") : TEXT("DeepSeek")) {}
		~FTrade()
		{
			if (auto S=Weak.Pin()) S->Actions.OnFinished.Remove(Handle);
		}
		bool Update() override
		{
			auto S=Weak.Pin();
			if (!S) {Test.AddError(TEXT("QA world lost"));return true;}
			if (FPlatformTime::Seconds()>Deadline)
			{
				Test.AddError(FString::Printf(TEXT("DeepSeek trade timeout stage=%d"),Stage));
				if (Stage>4 || Original.Num()!=2 || (Stage==4 && !WaitForCapture)) return true;
				WaitForCapture=false;
				Stage=4;
				Deadline=FPlatformTime::Seconds()+30.;
			}
			if (S->NPCs.Ids.Num()!=5 || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
			auto* A=S->NPCs.FindBySpawnKey(Keys[0]);
			auto* B=S->NPCs.FindBySpawnKey(Keys[1]);
			if (!A || !B || !S->Agents.Find(A->Id())) {Test.AddError(TEXT("missing QA pair"));return true;}
			if (Panel && Stage==0)
			{
				if (!ClockHeld)
				{
					S->Calendar.Clock.Start(S->World()->GetTimeSeconds(),720);
					S->Calendar.RunClockCommand(TEXT("speed 0"));
					ClockHeld=true;
					UE_LOG(LogTemp,Display,TEXT("[PanelQA] waiting for GM client"));
				}
				for (const auto& Pair : S->Sessions.Connections)
					if (Pair.Key && Pair.Key->CanUseGM() && Pair.Key->GmAgent.Id==A->Id()) Observer=Pair.Key;
				if (!Observer.IsValid()) return false;
				Seen.Add(A->Id());
			}
			// AgentWork can leave this seller avoiding the same buyer for 60 seconds.
			// Use a fresh QA agent, with no history from earlier tests in a paid prompt.
			if (Stage==0 && !S->Agents.Find(A->Id())->Enabled()) S->Agents.Attach(Keys[0],*A);
			auto& Agent=*S->Agents.Find(A->Id());
			auto Save=[&](ATownNpcPawn& X,FTownResident Row) {
				S->Writes.Save(X,MoveTemp(Row),[](FTownServerRuntime&,ATownCharacter*,bool){});
			};
			using E=ETownWork;
			switch (Stage)
			{
			case 0:
				if (!Test.TestTrue(TEXT("isolated idle NPCs"),!Agent.Enabled() && !S->Actions.Active(A->Id()) &&
					!S->Actions.Active(B->Id()) && S->Trade.Sessions.IsEmpty() && S->Trade.Demands.IsEmpty())) return true;
				S->Calendar.Clock.Start(S->World()->GetTimeSeconds(),720);
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				Meal=S->Survival.MealRules.At(720).Id;
				for (auto* X : {A,B})
				{
					Original.Add(X->Snapshot());
					auto Seed=Original.Last();
					Seed.Profile.bArrested=false;
					Seed.Profile.Meals={};
					Seed.Profile.Coins=X==A ? 3 : 20;
					Seed.Profile.Stamina=0;
					Seed.Profile.Bag.Reset();
					if (X==A) Seed.Profile.ChangeItem(1,1);
					Save(*X,MoveTemp(Seed));
				}
				break;
			case 1:
				if (!Test.TestTrue(TEXT("seed committed"),A->Version()==Original[0].Revision+1 && B->Version()==Original[1].Revision+1))
				{Stage=4;return false;}
				Start=Agent.RequestCount();
				S->Trade.SetDemand(*B,1,{1,6,8});
				Handle=S->Actions.OnFinished.AddLambda([this,Id=A->Id()](const FTownWorkReceipt& W) {
					if (W.Id!=Id) return;
					const auto Server=Weak.Pin();
					const auto* Owner=Server ? Server->Agents.Find(Id) : nullptr;
					CorrectSource&=Owner && Owner->LastSource()==Expected && W.Result==ETownWorkResult::Completed;
					Receipts.Add(W.Action);
				});
				S->Agents.Command(A->Id(),TEXT("deepseek"));
				S->Agents.Command(A->Id(),TEXT("once"));
				break;
			case 2:
				if (Agent.Enabled() || S->Actions.Active(A->Id())) return false;
				ReadBack(*S);
				break;
			case 3:
			{
				if (!Read.IsReady()) return false;
				const auto Rows=Read.Get();
				const int32 Requests=Agent.RequestCount()-Start;
				const int32 Price=Receipts.Contains(E::Accept) ? 20-B->Stats().Coins : 0;
				const int32 Accept=Receipts.Find(E::Accept);
				bool Ordered=Receipts.Num()>=4 && Receipts[0]==E::Inquire && Accept==Receipts.Num()-3 &&
					Receipts.Last(1)==E::BuyFood && Receipts.Last()==E::Eat;
				for (int32 I=1;I<Accept;++I) Ordered&=Receipts[I]==E::CounterOffer;
				bool Valid=CorrectSource && Ordered && Requests==Accept+1 && Requests>=2 && Requests<=4;
				bool Stored=Rows.Num()==2 && Price>=6 && Price<=8 && Rows[0].Profile.Meals.Fed==Meal &&
					Rows[0].Profile.Bag.IsEmpty() && Rows[0].Profile.Coins==Price-2 && A->Stats().Coins==Price-2 &&
					Rows[1].Profile.Coins==20-Price && Rows[1].Profile.CountItem(1)==1;
				if (Recovery)
				{
					const auto& Calls=Agent.Calls();
					const TArray<E> Route={E::Inquire,E::Decline,E::Sell,E::BuyFood,E::Eat};
					Valid=CorrectSource && Receipts==Route && Requests==4 && Calls.Num()==4 &&
						Calls[2].Trigger==TEXT("failure") && Calls[2].Parent==Calls[0].Id &&
						Calls[3].Trigger==TEXT("failure") && Calls[3].Parent==Calls[2].Id;
					for (const auto& Call : Calls) Valid&=Call.Source==Expected;
					Stored=Rows.Num()==2 && Rows[0].Profile.Meals.Fed==Meal && Rows[0].Profile.Bag.IsEmpty() &&
						Rows[0].Profile.Coins==3 && Rows[1].Profile.Coins==20 && Rows[1].Profile.Bag.IsEmpty();
				}
				Test.TestTrue(TEXT("expected action sequence and model calls without fallback"),Valid);
				Test.TestTrue(TEXT("QA DB confirms both sides and meal"),Stored);
				UE_LOG(LogTemp,Display,TEXT("[DeepSeekQA] expected=%s source=%s requests=%d receipts=%d valid=%d stored=%d price=%d"),
					*Expected,*Agent.LastSource(),Requests,Receipts.Num(),Valid,Stored,Price);
				FTownAgentView Snapshot;
				Agent.BuildView(Snapshot,FPlatformTime::Seconds());
				Test.TestTrue(TEXT("retained completed queue and matching call count"),
					Snapshot.bCompleted && Snapshot.Steps.Num()>=3 && Snapshot.Requests==Requests && Snapshot.Calls.Contains(Expected));
				for (const TCHAR* Verb : {TEXT("rules"),TEXT("persona"),TEXT("env"),TEXT("history"),TEXT("queue"),TEXT("instant"),TEXT("feedback"),TEXT("timing")})
					Test.TestTrue(Verb,!S->Agents.Command(A->Id(),Verb).IsEmpty());
				Test.TestTrue(TEXT("diagnostics issue no decisions"),Agent.RequestCount()==Start+Requests);
				WaitForCapture=Panel && Valid && Stored;
				if (WaitForCapture) Deadline=FPlatformTime::Seconds()+35.;
				break;
			}
			case 4:
				if (WaitForCapture)
				{
					if (const auto* PC=Observer.Get())
					{
						if (PC->GmAgent.Id) Seen.Add(PC->GmAgent.Id);
						if (PC->WatchedAgent || PC->GmAgent.Id) return false;
					}
					Test.TestTrue(TEXT("GM inspected all residents"),Seen.Num()==5);
					UE_LOG(LogTemp,Display,TEXT("[PanelQA] inspected=%d"),Seen.Num());
					WaitForCapture=false;
				}
				S->Actions.OnFinished.Remove(Handle);
				Agent.Stop();
				S->Agents.Command(A->Id(),TEXT("mock"));
				S->Trade.SetDemand(*B,0,{});
				break;
			case 5:
				for (auto* X : {A,B})
				{
					auto Row=X->Snapshot();
					Row.Profile=Original[X==A ? 0 : 1].Profile;
					Save(*X,MoveTemp(Row));
				}
				break;
			case 6:
				for (auto* X : {A,B})
				{
					const auto& Old=Original[X==A ? 0 : 1];
					Test.TestTrue(TEXT("restore position"),X->TeleportTo(Old.Position,FRotator(0,Old.Yaw,0)));
					S->Writes.SavePosition(*X,[](FTownServerRuntime&,ATownCharacter*,bool){});
				}
				break;
			case 7:
				ReadBack(*S);
				break;
			default:
			{
				if (!Read.IsReady()) return false;
				const auto Rows=Read.Get();
				bool Clean=Rows.Num()==2;
				for (int32 I=0;I<Rows.Num();++I)
				{
					const auto& P=Rows[I].Profile;
					const auto& Q=Original[I].Profile;
					Clean&=Rows[I].Id==Original[I].Id && Rows[I].Position.Equals(Original[I].Position,1.) &&
						P.Coins==Q.Coins && P.Stamina==Q.Stamina && P.bArrested==Q.bArrested && P.Meals.Encode()==Q.Meals.Encode();
					for (uint8 J=1;J<=4;++J) Clean&=P.CountItem(J)==Q.CountItem(J);
				}
				Test.TestTrue(TEXT("QA profiles restored"),Clean);
				UE_LOG(LogTemp,Display,TEXT("[DeepSeekQA] restored=%d"),Clean);
				return true;
			}
			}
			++Stage;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDeepSeekTradeTest,"AITown.Integration.DeepSeek",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownDeepSeekTradeTest::RunTest(const FString&)
{
	const auto* Line=FCommandLine::Get();
	const bool Wire=FParse::Param(Line,TEXT("TownDeepSeekWire"));
	if (!Wire && FParse::Param(Line,TEXT("TownAgentRecoveryQA")))
	{
		AddError(TEXT("Recovery fixture requires loopback"));
		return false;
	}
	if (Wire==FParse::Param(Line,TEXT("TownDeepSeekLive")) || !FParse::Param(Line,TEXT("TownMarketTestDB")) ||
		!FParse::Param(Line,TEXT("TownTestClock")))
	{
		AddWarning(TEXT("Skipped DeepSeek trade, choose exactly one isolated transport"));
		return true;
	}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer && C.World()->URL.Port==17893)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownDeepSeekQA::FTrade(*this,*S,Wire));
				return true;
			}
	AddError(TEXT("Isolated dedicated world required"));
	return false;
}
#endif
