#if WITH_DEV_AUTOMATION_TESTS
#include "Server/AI/Core/AgentBase.h"
#include "Server/AI/Core/AgentScheduler.h"
#include "Server/AI/Model/MockProvider.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonSerializer.h"

namespace TownAgentTest
{
	using namespace AgentCore;
	static const TCHAR* One=TEXT(R"({"goal":"deliver","summary":"one","actions":[{"action":"Send","params":{"size":2}}]})");
	static const TCHAR* Node=TEXT(R"({"goal":"deliver","summary":"ask","actions":[{"action":"Send","params":{"size":1},"reconsiderAfter":true}]})");

	// Intentionally independent of town actors, goods and meal rules.
	struct FSender final : FAgentBase
	{
		explicit FSender(FAgentScheduler& Owner) : FAgentBase(Owner,TEXT("test"),TEXT("local"),TEXT("careful"),TEXT("rules")) {}
		int64 Sequence=0, Cancelled=0;
		bool bAsk=false, bRejectDispatch=false;
		int64 Context=1;
		int64 ContextKey() const override {return Context;}
		bool NeedsImmediateDecision() const override {return bAsk;}
		const TArray<FActionDefinition>& GetImmediateDefinitions() const override
		{
			static const TArray<FActionDefinition> Answers={{TEXT("Agree"),TEXT("agree"),{}}};
			return Answers;
		}
		TSharedPtr<FJsonObject> CollectEnvironment() const override
		{
			auto State=MakeShared<FJsonObject>();
			State->SetNumberField(TEXT("sent"),Sequence);
			return State;
		}
		const TArray<FActionDefinition>& GetActionDefinitions() const override
		{
			static const TArray<FActionDefinition> Catalog={{TEXT("Send"),TEXT("send"),{{TEXT("size"),{},1,3}}}};
			return Catalog;
		}
		bool Available() const override { return true; }
		FString ValidateAction(const FStep&) const override { return {}; }
		int64 ExecuteAction(const FStep&) override { return bRejectDispatch ? 0 : ++Sequence; }
		void CancelAction(int64 Serial) override { Cancelled=Serial; }
	};

	struct FBadTransport final : IAgentModelProvider
	{
		TArray<FModelReply> Incoming;
		void Request(FModelRequest Input,double) override
		{
			Incoming.Add({Input.Id,Input.Context});
			Incoming.Add({Input.Id,TEXT("duplicate")});
		}
		void Cancel(uint64) override {} // Deliberately delivers late.
		void Tick(double,TArray<FModelReply>& Out) override { Out=MoveTemp(Incoming); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentPlanTest,"AITown.Server.Agent.Plan",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentPlanTest::RunTest(const FString&)
{
	using namespace AgentCore;
	using namespace TownAgentTest;
	FAgentScheduler Scheduler(MakeUnique<FBadTransport>());
	FSender Sender(Scheduler);
	FAgentPlan Plan;
	auto Parse=[&](const FString& Text){return FAgentPlan::Parse(Text,Sender.GetActionDefinitions(),Plan);};
	TestTrue(TEXT("catalog supplied by subclass"),Parse(One) && Plan.Steps.Num()==1);
	TestTrue(TEXT("model may mark final node"),Parse(Node) && Plan.Steps[0].bReconsiderAfter);
	TestFalse(TEXT("empty"),Parse(TEXT(" ")));
	TestFalse(TEXT("truncated"),Parse(FString(One).LeftChop(2)));
	TestFalse(TEXT("unknown action"),Parse(FString(One).Replace(TEXT("Send"),TEXT("GM"))));
	TestFalse(TEXT("unexpected parameter"),Parse(FString(One).Replace(TEXT("size"),TEXT("size\":1,\"coins"))));
	for (const TCHAR* N : {TEXT("0"),TEXT("4"),TEXT("1.5"),TEXT("\"2\""),TEXT("true")})
		TestFalse(TEXT("strict integer bounds"),Parse(FString(One).Replace(TEXT(":2"),*(FString(TEXT(":"))+N))));
	const FString BadTail=FString(One).LeftChop(2)+TEXT(R"(,{"action":"Unknown","params":{}}]})");
	TestFalse(TEXT("invalid tail rejects entire response"),Parse(BadTail));
	TArray<FString> Steps;
	Steps.Init(TEXT(R"({"action":"Send","params":{"size":1}})"),9);
	TestFalse(TEXT("plan length limit"),Parse(TEXT("{\"goal\":\"x\",\"summary\":\"x\",\"actions\":[")+FString::Join(Steps,TEXT(","))+TEXT("]}")));
	FAgentMemory Memory;
	for (int64 I=0; I<40; ++I) Memory.Remember(I,TEXT("event"));
	TestTrue(TEXT("bounded chronological memory"),Memory.History.Num()==32 &&
		Memory.History[0].Minute==8 && Memory.History.Last().Minute==39);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentSchedulerTest,"AITown.Server.Agent.Scheduler",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentSchedulerTest::RunTest(const FString&)
{
	using namespace AgentCore;
	FAgentScheduler Scheduler(MakeUnique<TownAgentTest::FBadTransport>(),1);
	const uint64 Old=Scheduler.Submit(TEXT("test"),TEXT("old"));
	const uint64 Fresh=Scheduler.Submit(TEXT("test"),TEXT("fresh"));
	Scheduler.Tick(0);
	TestTrue(TEXT("bounded admission"),Scheduler.Running()==1 && Scheduler.Waiting()==1);
	Scheduler.Cancel(Old);
	Scheduler.Tick(1);
	Scheduler.Tick(2);
	FString Text;
	TestFalse(TEXT("cancelled reply discarded"),Scheduler.Take(Old,Text));
	double ServiceMs=0.;
	TestTrue(TEXT("first response wins"),Scheduler.Take(Fresh,Text,nullptr,&ServiceMs) && Text==TEXT("fresh"));
	TestTrue(TEXT("model time excludes pending queue"),ServiceMs==1000.);
	TestFalse(TEXT("consume once"),Scheduler.Take(Fresh,Text));
	const auto Later=Scheduler.Submit(TEXT("test"),TEXT("plan"));
	const auto Urgent=Scheduler.Submit(TEXT("test"),TEXT("reply"),true);
	Scheduler.Tick(3); Scheduler.Tick(4);
	TestTrue(TEXT("immediate priority respects single slot"),!Scheduler.Take(Later,Text) &&
		Scheduler.Take(Urgent,Text) && Text==TEXT("reply") && Scheduler.Running()==1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentQueueTest,"AITown.Server.Agent.Queue",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentQueueTest::RunTest(const FString&)
{
	using namespace AgentCore;
	using namespace TownAgentTest;
	FString Response=One;
	TSharedPtr<FJsonObject> LastInput;
	FAgentScheduler Scheduler(MakeUnique<FMockProvider>([&](const FModelRequest& Input) -> FString {
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Input.Context),LastInput);
		return Response;
	}));
	FSender Agent(Scheduler);
	auto Tick=[&](double T){Scheduler.Tick(T); Agent.Tick(T,100);};
	Agent.Start(EMode::Auto);
	Tick(0); Tick(.1); Tick(.2);
	TestTrue(TEXT("one outstanding request"),Agent.Thinking() && !Agent.Executing() && Agent.RequestCount()==1);
	Tick(.4);
	TestTrue(TEXT("independent execution and inference"),Agent.Executing()==1 && Agent.Thinking());
	Tick(.5); Tick(1);
	TestTrue(TEXT("candidate cannot preempt"),Agent.HasCandidate() && Agent.Sequence==1);
	TestTrue(TEXT("preplan includes remaining step and all memories"),LastInput && LastInput->GetArrayField(TEXT("remaining")).Num()==1 &&
		LastInput->HasField(TEXT("environment")) && LastInput->HasField(TEXT("history")) &&
		LastInput->HasField(TEXT("rules")) && LastInput->HasField(TEXT("persona")) && LastInput->HasField(TEXT("capabilities")));
	TestFalse(TEXT("wrong action"),Agent.OnActionFinished(2,EResult::Completed,TEXT("old"),100));
	TestTrue(TEXT("matched"),Agent.OnActionFinished(1,EResult::Completed,TEXT("ok"),100));
	TestFalse(TEXT("duplicate"),Agent.OnActionFinished(1,EResult::Completed,TEXT("ok"),100));
	Tick(1.1); Tick(1.2);
	TestTrue(TEXT("candidate promoted after receipt"),Agent.Executing()==2 && Agent.GetMemory().History.Num()==1);
	Agent.Stop();
	Tick(2);
	TestTrue(TEXT("cancelled pending task and preplan"),Agent.Cancelled==2 && !Agent.Thinking() && !Agent.Enabled());
	TestTrue(TEXT("aborted view retained separately from execution"),Agent.InspectPlan().bArchived &&
		Agent.InspectPlan().Plan.Steps.Num()==1 && Agent.InspectPlan().Cursor==0 &&
		Agent.Calls().Last().State==FDecisionTrace::EState::Cancelled);
	Response=Node;
	Agent.Start(EMode::Auto);
	Tick(3); Tick(3.1); Tick(3.5);
	TestTrue(TEXT("decision node waits for evidence"),Agent.Executing()==3 && !Agent.Thinking());
	Agent.OnActionFinished(3,EResult::Completed,TEXT("confirmed"),101);
	Tick(4); Tick(4.1); Tick(4.2); Tick(5);
	TestTrue(TEXT("fresh decision sees new history"),LastInput && LastInput->GetStringField(TEXT("trigger"))==TEXT("reconsider")
		&& LastInput->GetArrayField(TEXT("history")).Num()==2 && Agent.Executing()==4);
	Agent.OnActionFinished(4,EResult::Failed,TEXT("failed"),102);
	Tick(6);
	TestTrue(TEXT("failure invalidates queue"),!Agent.Executing() && !Agent.HasCandidate() && !Agent.Thinking());
	Agent.Stop();
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentRecoveryTest,"AITown.Server.Agent.Recovery",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentRecoveryTest::RunTest(const FString&)
{
	using namespace AgentCore;
	using namespace TownAgentTest;
	TSharedPtr<FJsonObject> Input;
	FString Response=One;
	FAgentScheduler Scheduler(MakeUnique<FMockProvider>([&](const FModelRequest& R) -> FString {
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(R.Context),Input);
		return Response;
	},0.));
	FSender Agent(Scheduler);
	auto Tick=[&](double T){Scheduler.Tick(T); Agent.Tick(T,100);};
	auto Run=[&](double T){ Tick(T); Tick(T+.01); Tick(T+.02); };
	Agent.Start(EMode::Auto);
	Run(0); Tick(.03); Tick(.04);
	TestTrue(TEXT("prediction ready"),Agent.HasCandidate());
	Agent.OnActionFinished(1,EResult::Failed,TEXT("unreachable"),101);
	Tick(.05);
	TestTrue(TEXT("failed execution discards prediction"),!Agent.HasCandidate() && !Agent.Executing());
	TestFalse(TEXT("late success ignored"),Agent.OnActionFinished(1,EResult::Completed,TEXT("late"),101));
	Agent.Sequence=5; // Environment changes again before the replacement is requested.
	Response=Node;
	Run(1);
	if (!TestTrue(TEXT("replacement receives failure"),Input && Input->HasField(TEXT("failure")))) return false;
	const auto Failure=Input->GetObjectField(TEXT("failure"));
	const auto Failed=Failure->GetObjectField(TEXT("failedAction"));
	TestTrue(TEXT("failed task, original parameters and fresh observation"),
		Failed->GetStringField(TEXT("phase"))==TEXT("execution") && Failed->GetStringField(TEXT("reason"))==TEXT("unreachable") &&
		Failed->GetObjectField(TEXT("params"))->GetIntegerField(TEXT("size"))==2 &&
		Input->GetObjectField(TEXT("environment"))->GetIntegerField(TEXT("sent"))==5 &&
		Input->GetArrayField(TEXT("remaining")).IsEmpty() && Agent.Executing()==6 && !Agent.Thinking());
	Agent.Stop();
	Agent.bRejectDispatch=true;
	Agent.Start(EMode::Once);
	const int32 Start=Agent.RequestCount();
	Run(2); Run(3);
	TestTrue(TEXT("refused dispatch replans"),Input->HasField(TEXT("failure")) &&
		Input->GetObjectField(TEXT("failure"))->GetObjectField(TEXT("failedAction"))->GetStringField(TEXT("phase"))==TEXT("dispatch"));
	Run(4); Run(5);
	TestTrue(TEXT("once stops after two replacements"),!Agent.Enabled() && Agent.RequestCount()==Start+3);
	Agent.Start(EMode::Once);
	Run(6);
	TestFalse(TEXT("new start has no stale failure"),Input->HasField(TEXT("failure")));
	++Agent.Context;
	Run(7);
	TestTrue(TEXT("expired intent suppresses recovery"),!Agent.Enabled() && Agent.RequestCount()==Start+4);
	Agent.Start(EMode::Once);
	Run(8);
	Agent.Stop(); Run(9);
	TestTrue(TEXT("stop cancels pending recovery"),!Agent.Enabled() && Agent.RequestCount()==Start+5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownAgentImmediateTest,"AITown.Server.Agent.Immediate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownAgentImmediateTest::RunTest(const FString&)
{
	using namespace AgentCore;
	using namespace TownAgentTest;
	const FString Yes=TEXT(R"({"action":"Agree","params":{}})");
	FAgentScheduler Scheduler(MakeUnique<FMockProvider>([&](const FModelRequest& R)->FString {
		return R.bImmediate ? Yes : FString(One);
	}));
	FSender Agent(Scheduler);
	FStep Answer;
	TestFalse(TEXT("no plan as an immediate answer"),FAgentPlan::ParseImmediate(One,Agent.GetImmediateDefinitions(),Answer));
	TestFalse(TEXT("no response as a planned action"),FAgentPlan::ParseImmediate(Yes,Agent.GetActionDefinitions(),Answer));
	TestTrue(TEXT("only one immediate action"),FAgentPlan::ParseImmediate(Yes,Agent.GetImmediateDefinitions(),Answer));
	FString Reason;
	auto Parse=[&](const FString& Extra) {
		return FAgentPlan::ParseImmediate(Yes.LeftChop(1)+Extra+TEXT("}"),Agent.GetImmediateDefinitions(),Answer,&Reason);
	};
	TestTrue(TEXT("diagnostic outside parameters"),Parse(TEXT(",\"reason\":\"报价足够买饭\"")) &&
		Reason==TEXT("报价足够买饭") && Answer.Params->Values.IsEmpty());
	TestTrue(TEXT("legacy reply clears reason"),Parse(TEXT("")) && Reason.IsEmpty());
	TestFalse(TEXT("unknown explanation key"),Parse(TEXT(",\"other\":\"x\"")));
	TestFalse(TEXT("non-text reason"),Parse(TEXT(",\"reason\":3")));
	TestFalse(TEXT("oversized reason"),Parse(TEXT(",\"reason\":\"")+FString::ChrN(257,TCHAR('a'))+TEXT("\"")));
	TestFalse(TEXT("additional fields"),Parse(TEXT(",\"reason\":\"x\",\"other\":0")));
	auto Tick=[&](double T){Scheduler.Tick(T);Agent.Tick(T,123);};
	Agent.Start(EMode::Auto);
	Tick(0); Tick(.1); Tick(.5); Tick(.6); Tick(1);
	TestTrue(TEXT("candidate before interaction"),Agent.HasCandidate());
	Agent.bAsk=true;
	Agent.OnActionFinished(1,EResult::Completed,TEXT("needs response"),123);
	Tick(1.1); Tick(1.2); Tick(1.3);
	TestTrue(TEXT("candidate discarded, queue suspended"),Agent.Responding() && Agent.Thinking() && !Agent.HasCandidate());
	Tick(1.7);
	TestTrue(TEXT("one immediate dispatch"),Agent.Executing()==2 && !Agent.Thinking());
	TestTrue(TEXT("answer points to suspended parent"),Agent.Calls().Last().Parent==Agent.InspectPlan().Id &&
		Agent.Calls().Last().Answer && Agent.Calls().Last().Answer->Action==TEXT("Agree") &&
		Agent.Calls().Last().TotalMs>Agent.Calls().Last().ServiceMs);
	Agent.OnActionFinished(2,EResult::Completed,TEXT("another round"),123);
	Tick(2); Tick(2.1); Tick(2.2); Tick(8);
	TestTrue(TEXT("timeout clears transaction"),!Agent.Responding() && !Agent.Thinking() && !Agent.Executing());
	TestTrue(TEXT("trace records timeout"),Agent.Calls().Last().State==FDecisionTrace::EState::TimedOut);
	Agent.Stop();
	FAgentScheduler Broken(MakeUnique<FMockProvider>([](const FModelRequest&)->FString {return {};},0.));
	FSender Retry(Broken);
	Retry.Start(EMode::Auto);
	for (int32 I=0;I<100;++I) { Broken.Tick(I*.1); Retry.Tick(I*.1,1); }
	TestTrue(TEXT("bounded burst on persistent invalid input"),Retry.RequestCount()==3 && !Retry.Executing());
	for (int32 I=0;I<20;++I) { Retry.Replan(); Retry.Tick(100.+I,1); }
	TestTrue(TEXT("bounded diagnostics"),Retry.Calls().Num()==12 && Retry.Calls().Last().State==FDecisionTrace::EState::Pending);
	Retry.Stop();
	return true;
}
#endif
