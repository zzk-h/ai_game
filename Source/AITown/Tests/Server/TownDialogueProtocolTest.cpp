#if WITH_DEV_AUTOMATION_TESTS
#include "Server/AI/Town/TownDialogue.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDialogueProtocol,"AITown.Server.Agent.Dialogue",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownDialogueProtocol::RunTest(const FString&)
{
	using namespace TownTalk;
	TestTrue(TEXT("within radius"),InRange(FVector(115,0,0),FVector::ZeroVector,115));
	TestFalse(TEXT("out of range"),InRange(FVector(115,0,1),FVector::ZeroVector,115));
	FTownDialogueText Out,In;
	Out.Value=FString::ChrN(120,TCHAR('x'));
	TestTrue(TEXT("limit"),FTownDialogueText::Valid(Out.Value) && !FTownDialogueText::Valid(Out.Value+TEXT("x")));
	TestFalse(TEXT("empty"),FTownDialogueText::Valid(TEXT("  ")));
	TestFalse(TEXT("control"),FTownDialogueText::Valid(TEXT("abc\nhello")));
	TArray<uint8> Bytes;
	bool OK=false;
	FMemoryWriter Writer(Bytes);
	Out.NetSerialize(Writer,nullptr,OK);
	FMemoryReader Reader(Bytes);
	In.NetSerialize(Reader,nullptr,OK);
	TestTrue(TEXT("RPC text roundtrip"),OK && In.Value==Out.Value);
	FString Reply;
	TestFalse(TEXT("action rejected"),Parse(TEXT(R"({"reply":"hello","action":"Sell"})"),Reply));
	TestFalse(TEXT("no number coercion"),Parse(TEXT(R"({"reply":45})"),Reply));
	FTranscript History;
	History.Append({1,11,TEXT("expired"),{}});
	History.Append({2,12,TEXT("private"),TEXT("other reply")});
	for (int32 I=0;I<4;++I) History.Append({1,13+I,FString::Printf(TEXT("第%d轮"),I),TEXT("好")});
	auto Env=MakeShared<FJsonObject>();
	const auto Input=Context(History,1,TEXT("小满"),Env,TEXT("刚才\"说了什么？"));
	TestFalse(TEXT("no other speaker or older turn"),Input.Contains(TEXT("private")) || Input.Contains(TEXT("expired")) || Input.Contains(TEXT("other reply")));
	TestTrue(TEXT("last four turns, latest answer"),Input.Contains(TEXT("第0轮")) && Parse(Local(Input),Reply) && Reply.Contains(TEXT("第3轮")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDialogueRecall,"AITown.Server.Agent.OlderTurns",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownDialogueRecall::RunTest(const FString&)
{
	using namespace TownTalk;
	const int64 P=901311, Other=901312;
	auto Env=MakeShared<FJsonObject>();
	TArray<FTurn> Turns={
		{Other,720,TEXT("邮票上画着鳄鱼"),TEXT("秘密答复"),2000},
		{P,720,TEXT("我收到一张明信片，邮票上画着一只紫色的蜗牛。"),TEXT("真有意思！"),2001},
		{P,720,TEXT("给它取个名吧"),TEXT("面包叫饱穗。"),2002},
		{P,720,TEXT("我的雨伞丢了"),{},2003},
		{Other,720,TEXT("另一位玩家的面包"),TEXT("秘密"),2004}
	};
	for (int32 I=0;I<4;++I) Turns.Add({P,720,FString::Printf(TEXT("第%d轮近况"),I),TEXT("知道了"),2010+I});
	FRecall Recall;
	const FString Query=TEXT("小满，麻烦你把我最新的交接安排完整复述一下。还有，最开始我提到的那枚邮票上画着什么？");
	FTranscript History;
	History.Append(Turns[1]);
	History.Append(Turns[2]);
	const auto Short=Context(History,P,TEXT("小满"),Env,Query,&Recall);
	FString ShortReply;
	TestTrue(TEXT("recent topic before eviction"),Recall.OlderMessages.IsEmpty() && Parse(Local(Short),ShortReply) &&
		ShortReply.Contains(TEXT("紫色的蜗牛")));
	History={};
	for (const auto& Turn:Turns) History.Append(Turn);
	auto Ask=[&](const FString& Q){return Context(History,P,TEXT("小满"),Env,Q,&Recall);};
	const auto Off=Context(History,P,TEXT("小满"),Env,Query);
	TestFalse(TEXT("legacy protocol unchanged"),Off.Contains(TEXT("olderTurns")) || Off.Contains(TEXT("蜗牛")) || Off.Contains(TEXT("replyId")));
	const auto On=Ask(Query);
	FString Reply;
	TestTrue(TEXT("older source plus recent four"),Recall.Recent==4 && Recall.OlderMessages.Num()==1 &&
		Recall.OlderMessages[0]==2001 && Parse(Local(On),Reply) && Reply.Contains(TEXT("紫色的蜗牛")));
	TestFalse(TEXT("no other player or server keys"),On.Contains(TEXT("鳄鱼")) || On.Contains(TEXT("秘密")) ||
		On.Contains(TEXT("901311")) || On.Contains(TEXT("2001")));
	TSharedPtr<FJsonObject> Data;
	if (!TestTrue(TEXT("parse input"),FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(On),Data) && Data)) return false;
	const auto& Recent=Data->GetArrayField(TEXT("conversation"));
	const auto& Older=Data->GetArrayField(TEXT("olderTurns"));
	TestTrue(TEXT("ordered, no current message or overlap"),Recent.Num()==4 && Older.Num()==1 &&
		Recent[0]->AsObject()->GetStringField(TEXT("player"))==TEXT("第0轮近况") &&
		Recent[3]->AsObject()->GetStringField(TEXT("player"))==TEXT("第3轮近况") &&
		Older[0]->AsObject()->GetStringField(TEXT("id"))==TEXT("M1") &&
		Older[0]->AsObject()->GetStringField(TEXT("replyId"))==TEXT("R1"));
	History={};
	for (const auto& Turn:Turns) if (Turn.Speaker==P) History.Append(Turn);
	TestEqual(TEXT("other speaker leaves no trace"),Ask(Query),On);
	TestTrue(TEXT("search my own reply"),Parse(Local(Ask(TEXT("记得之前面包叫什么吗？"))),Reply) &&
		Reply.Contains(TEXT("我之前说过")) && Reply.Contains(TEXT("饱穗")));
	TestTrue(TEXT("heard without reply"),Ask(TEXT("雨伞找到了")).Contains(TEXT("雨伞丢了")) && Recall.OlderMessages.Contains(2003));
	Ask(TEXT("邮票呢？面包呢？雨伞呢？"));
	TestTrue(TEXT("bounded selection"),Recall.Trimmed && Recall.OlderMessages.Num()==2);
	Ask(TEXT("第3轮近况"));
	TestTrue(TEXT("recent not duplicated"),Recall.OlderMessages.IsEmpty() && !Recall.Trimmed);
	for (int32 I=0;I<16;++I) History.Append({P,721,TEXT("天晴了"),TEXT("是呀"),2020+I});
	const auto Miss=Ask(Query);
	TestTrue(TEXT("unknown topic cannot quote unrelated last turn"),Parse(Local(Ask(TEXT("记得之前的邮票吗？"))),Reply) &&
		Reply.Contains(TEXT("记不清")));
	TestTrue(TEXT("evicted, coverage incomplete"),Recall.OlderMessages.IsEmpty() &&
		Miss.Contains(TEXT("noMatch")) && !Miss.Contains(TEXT("蜗牛")) && Parse(Local(Miss),Reply) && Reply.Contains(TEXT("记不清")));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownTranscriptCoverage,"AITown.Server.Agent.TranscriptCoverage",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownTranscriptCoverage::RunTest(const FString&)
{
	using namespace TownTalk;
	FTranscript History;
	FRecall Recall;
	auto Env=MakeShared<FJsonObject>();
	Env->SetNumberField(TEXT("minute"),720);
	FSocialMemory Memory;
	const FString Query=TEXT("邮票图案呢？");
	auto Ask=[&](int64 Speaker){
		const FString Input=Context(History,Speaker,TEXT("小满"),Env,Query,&Recall,&Memory,90100);
		TSharedPtr<FJsonObject> Data;
		TestTrue(TEXT("valid request"),FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Input),Data) && Data);
		return Data;
	};
	auto Stats=[](const TSharedPtr<FJsonObject>& Data){
		return Data->GetObjectField(TEXT("coverage"))->GetObjectField(TEXT("transcript"));
	};
	const auto Empty=Stats(Ask(1));
	TestTrue(TEXT("first turn has no previous range"),Empty->GetIntegerField(TEXT("priorTurns"))==0 &&
		!Empty->HasField(TEXT("firstRetainedTurn")) && !Empty->HasField(TEXT("lastRetainedTurn")));
	for (int32 I=1;I<=23;++I)
	{
		History.Append({1,720,I==1?TEXT("紫色邮票"):TEXT("天气晴朗"),{},80000+I});
		const auto Request=Ask(1);
		const auto Info=Stats(Request);
		const int32 Lost=FMath::Max(0,I-16);
		const int32 Included=FMath::Min(4,I)+(I>4 && I<=16?1:0);
		TestTrue(TEXT("heard turns, including unanswered, count once before current input"),
			Info->GetIntegerField(TEXT("priorTurns"))==I && Info->GetIntegerField(TEXT("evictedTurns"))==Lost &&
			Info->GetIntegerField(TEXT("retainedTurns"))==I-Lost &&
			Info->GetIntegerField(TEXT("omittedRetainedTurns"))==I-Lost-Included &&
			Info->GetIntegerField(TEXT("firstRetainedTurn"))==Lost+1 && Info->GetIntegerField(TEXT("lastRetainedTurn"))==I);
		TestEqual(TEXT("latest absolute number"),Request->GetArrayField(TEXT("conversation")).Last()->AsObject()->GetIntegerField(TEXT("turnNumber")),I);
		TestTrue(TEXT("old source only while retained"),Recall.OlderMessages.Num()==(I>4 && I<=16?1:0));
	}
	TestTrue(TEXT("no out-of-window source"),!Recall.Frame.Sources.Contains(TEXT("M1")) && History.Rows().Num()==16);
	for (int32 I=0;I<16;++I) History.Append({2,721,TEXT("秘密"),{},82000+I});
	const auto Gone=Stats(Ask(1));
	TestTrue(TEXT("other player evicts all, does not inflate own totals"),Gone->GetIntegerField(TEXT("priorTurns"))==23 &&
		Gone->GetIntegerField(TEXT("evictedTurns"))==23 && Gone->GetIntegerField(TEXT("retainedTurns"))==0 &&
		!Gone->HasField(TEXT("firstRetainedTurn")));
	History.Append({1,722,TEXT("又见面了"),{},88000});
	const auto Row=Ask(1)->GetArrayField(TEXT("conversation"))[0]->AsObject();
	TestTrue(TEXT("new local ID, continuous private ordinal"),Row->GetStringField(TEXT("id"))==TEXT("M1") &&
		Row->GetIntegerField(TEXT("turnNumber"))==24 && Stats(Ask(2))->GetIntegerField(TEXT("evictedTurns"))==1);
	TestTrue(TEXT("fresh speaker has no history"),Stats(Ask(3))->Values.Num()==Empty->Values.Num() &&
		Stats(Ask(3))->GetIntegerField(TEXT("priorTurns"))==0);
	History={};
	for (int32 I=1;I<=FTranscript::MaxCounters+FTranscript::Window+1;++I)
		History.Append({I,730,TEXT("x"),{},I});
	const auto Unknown=Ask(FTranscript::MaxCounters+FTranscript::Window+1);
	TestTrue(TEXT("bounded counters never invent a first turn"),!Stats(Unknown)->HasField(TEXT("priorTurns")) &&
		!Stats(Unknown)->HasField(TEXT("evictedTurns")) && Stats(Unknown)->GetIntegerField(TEXT("retainedTurns"))==1 &&
		!Unknown->GetArrayField(TEXT("conversation"))[0]->AsObject()->HasField(TEXT("turnNumber")) &&
		Stats(Ask(1))->GetIntegerField(TEXT("evictedTurns"))==1);
	History={};
	TestTrue(TEXT("resident reset clears counts"),Stats(Ask(1))->GetIntegerField(TEXT("priorTurns"))==0);
	return true;
}
#endif
