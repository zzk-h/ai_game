#if WITH_DEV_AUTOMATION_TESTS
#include "Server/AI/Model/DeepSeekProvider.h"
#include "Misc/AutomationTest.h"

namespace TownDeepSeekTest
{
	using namespace AgentCore;
	struct FFake final : IDeepSeekTransport
	{
		int32 Sent=0, Cancelled=0, Code=200;
		bool Wait=false;
		FString Body,Answer=TEXT(R"({"choices":[{"finish_reason":"stop","message":{"content":"{}"}}]})");
		bool bPrivate=false;
		FString Begin(uint64,const FString& In,float,bool Private) override {++Sent; Body=In; bPrivate=Private; return {};}
		bool Poll(uint64,FDeepSeekResponse& Response) override
		{
			Response.Status=Code;
			Response.Body=Answer;
			return !Wait;
		}
		void Cancel(uint64) override {++Cancelled;}
		bool IsLoopback() const override {return true;}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDeepSeekProviderTest,"AITown.Server.Agent.DeepSeek",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownDeepSeekProviderTest::RunTest(const FString&)
{
	using namespace AgentCore;
	auto Transport=MakeUnique<TownDeepSeekTest::FFake>();
	auto& Wire=*Transport;
	FDeepSeekProvider Provider([](const FModelRequest&)->FString {return TEXT("local");},MoveTemp(Transport));
	uint64 Id=0;
	auto Send=[&](double T,bool Immediate=false) {
		Provider.Request({++Id,TEXT("DeepSeek/Flash"),TEXT("{}"),Immediate,
			[](const FString& Json){return Json==TEXT("{}");}},T);
	};
	auto Get=[&](double T) {
		TArray<FModelReply> Out;
		Provider.Tick(T,Out);
		return Out.Num()==1 && Out[0].Id==Id ? Out[0].Source : FString();
	};
	Send(0);
	TestTrue(TEXT("Flash plan body"),Wire.Body.Contains(TEXT("deepseek-flash")) && Wire.Body.Contains(TEXT("json_object")) &&
		Wire.Body.Contains(TEXT("disabled")) && Wire.Body.Contains(TEXT("900")) && !Wire.Body.Contains(TEXT("Bearer")));
	TestTrue(TEXT("decoded"),Get(.1)==TEXT("Loopback"));
	Provider.Request({++Id,TEXT("DeepSeek/Flash"),TEXT("{}"),false,
		[](const FString& Json){return Json==TEXT("{}");},true},.2);
	TestTrue(TEXT("private dialogue has separate schema"),Wire.bPrivate && Wire.Body.Contains(TEXT("480")) &&
		Wire.Body.Contains(TEXT("reply")) && !Wire.Body.Contains(TEXT("reconsiderAfter")) && Get(.3)==TEXT("Loopback"));
	Send(1,true);
	TestTrue(TEXT("distinct immediate request"),Wire.Body.Contains(TEXT("160")) && Get(1.1)==TEXT("Loopback"));
	Wire.Wait=true;
	Send(2,true);
	TestTrue(TEXT("no blocking, bounded wait"),Get(3).IsEmpty() && Get(6.1)==TEXT("Mock/timeout") && Wire.Cancelled==1);
	Send(7);
	Provider.Cancel(Id);
	TestTrue(TEXT("cancel forgets late reply"),Wire.Cancelled==2 && Get(8).IsEmpty());
	Wire.Wait=false;
	Wire.Answer=TEXT(R"({"choices":[{"finish_reason":"length","message":{"content":"{}"}}]})");
	Send(9);
	TestTrue(TEXT("truncation"),Get(9.1)==TEXT("Mock/bad-response"));
	Wire.Answer=TEXT(R"({"choices":[{"finish_reason":"stop","message":{"content":"wrong"}}]})");
	Send(10);
	TestTrue(TEXT("invalid business schema"),Get(10.1)==TEXT("Mock/bad-schema"));
	Send(11);
	TestTrue(TEXT("circuit opens after three failures"),Get(11.1)==TEXT("Mock/circuit-open") && Wire.Sent==7);
	Wire.Code=429;
	Send(42);
	TestTrue(TEXT("rate response"),Get(42.1)==TEXT("Mock/http-429"));
	Send(99);
	TestTrue(TEXT("rate cooldown"),Get(99.1)==TEXT("Mock/circuit-open"));
	Wire.Code=401;
	Send(103);
	TestTrue(TEXT("credentials cooldown"),Get(103.1)==TEXT("Mock/http-401"));
	Send(400);
	TestTrue(TEXT("no repeated authentication"),Get(400.1)==TEXT("Mock/circuit-open"));
	Wire.Code=200;
	Wire.Answer=TEXT(R"({"choices":[{"finish_reason":"stop","message":{"content":"{}"}}]})");
	for (int32 I=0;I<8;++I) {Send(410+I); TestTrue(TEXT("plan within budget"),Get(410.1+I)==TEXT("Loopback"));}
	Send(420);
	TestTrue(TEXT("plan cap"),Get(420.1)==TEXT("Mock/rate-limit"));
	Send(421,true);
	TestTrue(TEXT("reserve for instant reply"),Get(421.1)==TEXT("Loopback"));
	return true;
}
#endif
