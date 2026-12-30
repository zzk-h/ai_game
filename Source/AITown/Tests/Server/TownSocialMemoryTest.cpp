#if WITH_DEV_AUTOMATION_TESTS
#include "Server/AI/Town/TownDialogue.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonSerializer.h"

namespace TownMemoryTest
{
	using namespace TownTalk;

	static bool StoreCounts(const FString& Input,int32 Stored,int32 Included,int32 StoredVersions,int32 IncludedVersions)
	{
		TSharedPtr<FJsonObject> Data;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Input),Data) || !Data) return false;
		const auto& Store=Data->GetObjectField(TEXT("coverage"))->GetObjectField(TEXT("memoryStore"));
		return Store->GetIntegerField(TEXT("storedItems"))==Stored && Store->GetIntegerField(TEXT("includedItems"))==Included &&
			Store->GetIntegerField(TEXT("storedVersions"))==StoredVersions && Store->GetIntegerField(TEXT("includedVersions"))==IncludedVersions;
	}

	struct FSession
	{
		FSocialMemory Memory;
		FRecall View;
		int64 Message=0,Minute=720;
		FString Reply;
		FString Ask(const FString& Text,int64 Player=1,const TArray<FTurn>& History={})
		{
			auto Env=MakeShared<FJsonObject>();
			Env->SetNumberField(TEXT("minute"),Minute);
			Env->SetBoolField(TEXT("fed"),false);
			FTranscript Transcript;
			for (const auto& Turn:History) Transcript.Append(Turn);
			return Context(Transcript,Player,TEXT("小满"),Env,Text,&View,&Memory,++Message);
		}
		bool Answer(const FString& Changes,const FString& Said=TEXT("好"),const FString& Used=TEXT(""))
		{
			const FString Json=FString::Printf(
				TEXT(R"({"kind":"answer","reply":"%s","changes":[%s],"used":[%s]})"),*Said,*Changes,*Used);
			return Memory.Commit(View.Frame,Minute,Json,Reply);
		}
		bool Add(const FString& Topic,int64 Player=1,const FString& Retain=TEXT("lasting"))
		{
			Ask(Topic,Player);
			return Answer(FString::Printf(TEXT(R"({"op":"remember","kind":"other","key":"a","basis":"值得留存","summary":"%s","sources":[{"id":"turn","quote":"%s"}],"cues":["%s"],"retain":"%s"})"),
				*Topic,*Topic,*Topic,*Retain));
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRetainedTest,"AITown.Server.Agent.RetainedMemory",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownRetainedTest::RunTest(const FString&)
{
	using namespace TownMemoryTest;
	FSession S;
	const FString LocalInput=S.Ask(TEXT("你好"));
	TestTrue(TEXT("local adapter can leave nothing"),S.Memory.Commit(S.View.Frame,S.Minute,Local(LocalInput),S.Reply)
		&& S.Memory.Inspect().IsEmpty());
	TestTrue(TEXT("keep one fact"),S.Add(TEXT("紫色蜗牛邮票")));
	TestFalse(TEXT("replay cannot write"),S.Answer(TEXT("")));
	TArray<FTurn> Padding;
	for (int32 I=0;I<16;++I) Padding.Add({1,721,TEXT("起风了"),TEXT("嗯"),10+I});
	const auto Found=S.Ask(TEXT("邮票呢？"),1,Padding);
	TestTrue(TEXT("survives without transcript"),Found.Contains(TEXT("紫色蜗牛")) &&
		S.View.OlderMessages.IsEmpty() && S.View.Frame.Targets.Num()==1);
	const auto Private=S.Ask(TEXT("邮票呢？"),2);
	TestTrue(TEXT("other player cannot read or count"),!Private.Contains(TEXT("紫色蜗牛")) && StoreCounts(Private,0,0,0,0));
	const FString Release=TEXT(R"({"op":"release","target":"K1","base":1,"basis":"不再需要"})");
	TestFalse(TEXT("nor remove"),S.Answer(Release));
	S.Ask(TEXT("还有邮票"));
	const FString Forged=TEXT(R"({"op":"remember","kind":"other","key":"a","basis":"记下","summary":"伪造","sources":[{"id":"turn","quote":"金币"}],"cues":["金币"],"retain":"lasting"})");
	TestFalse(TEXT("release followed by forgery is atomic"),S.Answer(Release+TEXT(",")+Forged));
	TestTrue(TEXT("no partial commit"),S.Reply.IsEmpty() && S.Memory.Inspect().Num()==1);
	TestFalse(TEXT("unknown reference"),S.Answer(TEXT(""),TEXT("好"),TEXT("\"M9\"")));
	TestFalse(TEXT("no action fields"),S.Answer(TEXT(R"({"op":"release","target":"K1","base":1,"basis":"移除","action":"Sell"})")));
	TestFalse(TEXT("invalid version"),S.Answer(TEXT(R"({"op":"release","target":"K1","base":2,"basis":"移除"})")));
	TestTrue(TEXT("explicit release"),S.Answer(Release));
	TestFalse(TEXT("no archived copy"),S.Ask(TEXT("原来邮票呢？"),1,Padding).Contains(TEXT("紫色蜗牛")));
	const FString Self=TEXT(R"({"op":"remember","kind":"selfReply","key":"a","basis":"我的创意","summary":"面包名","sources":[{"id":"thisReply","quote":"饱穗"}],"cues":["面包"],"retain":"brief"})");
	TestTrue(TEXT("own reply stored"),S.Answer(Self,TEXT("面包叫饱穗")));
	TestTrue(TEXT("own words retrieved"),S.Ask(TEXT("收回饱穗")).Contains(TEXT("饱穗")));
	TestFalse(TEXT("player cannot retract NPC's words"),S.Answer(TEXT(R"({"op":"retract","target":"K1","base":1,"sources":[{"id":"turn","quote":"收回饱穗"}],"basis":"撤回"})")));
	S.Minute=1440;
	const auto Expired=S.Ask(TEXT("面包"));
	TestTrue(TEXT("brief gone by midnight"),!Expired.Contains(TEXT("饱穗")) && StoreCounts(Expired,0,0,0,0));
	S.Memory.Reset();
	TestFalse(TEXT("stale pending frame cannot write"),S.Answer(Self,TEXT("饱穗")));
	S.Ask(TEXT("还记得吗"),1,{{1,720,TEXT("我有蓝色邮票"),TEXT("好呀"),9}});
	TestTrue(TEXT("promote a visible older quote"),S.Answer(TEXT(R"({"op":"remember","kind":"other","key":"b","basis":"想记住","summary":"邮票","sources":[{"id":"M1","quote":"蓝色邮票"}],"cues":["邮票"],"retain":"lasting"})")));
	TestTrue(TEXT("keep original excerpt minute"),!S.Memory.Inspect().IsEmpty() &&
		S.Memory.Inspect()[0].Versions.Last().Sources[0].Minute==720);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRevisionTest,"AITown.Server.Agent.MemoryRevision",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownRevisionTest::RunTest(const FString&)
{
	using namespace TownMemoryTest;
	FSession S;
	S.Ask(TEXT("明天傍晚石桥西头交给阿海三袋麦子"));
	if (!TestTrue(TEXT("store arrangement"),S.Answer(TEXT(R"({"op":"remember","kind":"intention","key":"a","basis":"有约定","set":{"when":"明天傍晚","place":"石桥西头","recipient":"阿海","quantity":"三袋","item":"麦子"},"sources":[{"id":"turn","quote":"明天傍晚石桥西头交给阿海三袋麦子"}],"cues":["交接"],"retain":"untilEvent"})")))) return false;
	S.Minute=1500;
	S.Ask(TEXT("改到风车旁，两袋"));
	const FString Revise=TEXT(R"({"op":"revise","key":"b","target":"K1","base":1,"basis":"改约","sources":[{"id":"turn","quote":"改到风车旁，两袋"}],"set":{"place":"风车旁","quantity":"两袋"},"cues":["交接"],"retain":"untilEvent"})");
	TestFalse(TEXT("cannot insert unsupported quantity"),S.Answer(Revise.Replace(TEXT("\"两袋\""),TEXT("\"九袋\""))));
	TestFalse(TEXT("no double edit"),S.Answer(Revise+TEXT(",")+Revise));
	if (!TestTrue(TEXT("partial revision"),S.Answer(Revise))) return false;
	const auto& Items=S.Memory.Inspect();
	if (!TestTrue(TEXT("same event, two versions"),Items.Num()==1 && Items[0].Versions.Num()==2)) return false;
	const auto& Current=Items[0].Versions.Last();
	TestTrue(TEXT("source of inherited fields"),Current.Fields.FindChecked(TEXT("when")).Minute==720 &&
		Current.Fields.FindChecked(TEXT("place")).Minute==1500 && Items[0].Expires==4320);
	const auto Latest=S.Ask(TEXT("现在交接呢"));
	TestTrue(TEXT("latest only"),Latest.Contains(TEXT("阿海")) && Latest.Contains(TEXT("风车旁")) && !Latest.Contains(TEXT("石桥")));
	const auto Earlier=S.Ask(TEXT("最初的交接在哪？"));
	TestTrue(TEXT("review old version"),Earlier.Contains(TEXT("石桥西头")) &&
		StoreCounts(Latest,1,1,2,1) && StoreCounts(Earlier,1,1,2,2));
	S.Ask(TEXT("还是两袋"));
	TestTrue(TEXT("repeat"),S.Answer(TEXT(R"({"op":"repeat","target":"K1","base":2,"basis":"重复","sources":[{"id":"turn","quote":"两袋"}]})")));
	TestTrue(TEXT("repeat preserves expiry and version"),Items[0].Expires==4320 && Items[0].Versions.Num()==2);
	S.Ask(TEXT("取消交接"));
	TestTrue(TEXT("withdraw"),S.Answer(TEXT(R"({"op":"retract","target":"K1","base":2,"basis":"撤回","sources":[{"id":"turn","quote":"取消交接"}]})")));
	const auto Withdrawn=S.Ask(TEXT("交接"));
	TestTrue(TEXT("withdrawn only as history"),!Withdrawn.Contains(TEXT("风车旁")) && StoreCounts(Withdrawn,1,0,3,0) &&
		S.Ask(TEXT("原来交接")).Contains(TEXT("withdrawn")));
	S.Memory.Expire(4320);
	TestTrue(TEXT("original event deadline"),Items.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownCapacityTest,"AITown.Server.Agent.MemoryCapacity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownCapacityTest::RunTest(const FString&)
{
	using namespace TownMemoryTest;
	FSession S;
	for (int32 P=1;P<=4;++P)
		for (int32 I=0;I<10;++I)
		{
			const auto Label=FString::Printf(TEXT("题目%d号%d"),P,I);
			if (!TestTrue(TEXT("insert with eviction"),S.Add(Label,P))) return false;
			int32 Own=0;
			for (const auto& Item:S.Memory.Inspect()) if (Item.Speaker==P) ++Own;
			TestTrue(TEXT("bounded per player and NPC"),Own<=8 && S.Memory.Inspect().Num()<=24);
		}
	const auto Input=S.Ask(TEXT("题目4号9"),4);
	int32 Stored=0,Versions=0;
	for (const auto& Item:S.Memory.Inspect())
		if (Item.Speaker==4) {++Stored; Versions+=Item.Versions.Num();}
	TestTrue(TEXT("coverage uses actual records after shared capacity eviction"),
		Stored>4 && Stored<=8 && StoreCounts(Input,Stored,4,Versions,4));
	TestTrue(TEXT("bounded selective recall"),S.View.Frame.Targets.Num()==4 &&
		Input.Contains(TEXT("题目4号9")) && !Input.Contains(TEXT("题目3号")));
	S.Memory.Expire(7*1440);
	TestTrue(TEXT("lasting expires"),S.Memory.Inspect().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMemoryRepairTest,"AITown.Server.Agent.MemoryRepair",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownMemoryRepairTest::RunTest(const FString&)
{
	using namespace TownMemoryTest;
	FSession S;
	S.Ask(TEXT("明天交三袋麦子"),1,{{2,600,TEXT("另一个玩家"),TEXT("不能泄露"),7}});
	const FString Broken=TEXT(R"({"kind":"answer","reply":"知道了","used":["turn"],"changes":[{"op":"remember","kind":"report","key":"a","sources":[{"id":"turn","quote":"明天交三袋麦子"}],"cues":["交接"],"summary":"交接","retain":"untilEvent"},{"op":"remember","key":"b","kind":"selfReply","summary":"应答","sources":[{"id":"thisReply","quote":"知道了"}],"cues":["交接"],"retain":"brief","basis":"我回应过"}]})");
	const FString Fixed=TEXT(R"({"kind":"repair","changes":[{"op":"remember","kind":"report","key":"a","basis":"约定","sources":[{"id":"turn","quote":"明天交三袋麦子"}],"cues":["交接"],"set":{"when":"明天","quantity":"三袋"},"retain":"untilEvent"}]})");
	FString Public,Ignored;
	TestTrue(TEXT("answer independent of memory"),FSocialMemory::ReadAnswer(Broken,Public) && Public==TEXT("知道了"));
	TestTrue(TEXT("bad changes still deliver"),FSocialMemory::ValidEnvelope(TEXT(R"({"kind":"answer","reply":"好","changes":42})")));
	TestFalse(TEXT("no public action"),FSocialMemory::ValidEnvelope(TEXT(R"({"kind":"answer","reply":"好","action":"buy"})")));
	TestFalse(TEXT("no empty reply"),FSocialMemory::ValidEnvelope(TEXT(R"({"kind":"answer","reply":" "})")));
	FMemoryRepair Repair;
	TestFalse(TEXT("reject original batch"),S.Memory.Commit(S.View.Frame,S.Minute,Broken,Ignored,&Repair));
	TestTrue(TEXT("atomic and isolated context"),S.Memory.Inspect().IsEmpty() && Repair.Input.Contains(TEXT("failedChanges")) &&
		Repair.Input.Contains(TEXT("basis 必填")) && Repair.Input.Contains(TEXT("set.when")) &&
		Repair.Input.Contains(TEXT("知道了")) && !Repair.Input.Contains(TEXT("另一个玩家")) && !Repair.Input.Contains(TEXT("不能泄露")));
	auto Try=[&](const FString& Candidate){
		auto Attempt=Repair;
		return S.Memory.RepairOnce(S.View.Frame,S.Minute,Attempt,Candidate);
	};
	TestTrue(TEXT("explicit skip"),Try(TEXT(R"({"kind":"repair","changes":[]})"))==ERepairResult::Abandoned);
	TestTrue(TEXT("no second public reply"),Try(TEXT(R"({"kind":"repair","reply":"修改","changes":[]})"))==ERepairResult::Rejected);
	TestTrue(TEXT("cannot forge source"),Try(Fixed.Replace(TEXT("三袋麦子"),TEXT("九袋麦子")))==ERepairResult::Rejected);
	TestTrue(TEXT("private write may not invent NPC words"),Try(TEXT(R"({"kind":"repair","changes":[{"op":"remember","key":"a","kind":"selfReply","sources":[{"id":"thisReply","quote":"成交"}],"summary":"成交","basis":"自述","cues":["成交"],"retain":"brief"}]})"))==ERepairResult::Rejected);
	TestTrue(TEXT("still no partial changes"),S.Memory.Inspect().IsEmpty());
	auto Old=Repair;
	TestTrue(TEXT("correct one, drop one"),S.Memory.RepairOnce(S.View.Frame,S.Minute,Repair,Fixed)==ERepairResult::Saved &&
		S.Memory.Inspect().Num()==1 && S.Memory.Inspect()[0].Expires==4320);
	TestTrue(TEXT("no replay"),Try(Fixed)==ERepairResult::Stale);
	S.Ask(TEXT("明天改两袋"));
	TestTrue(TEXT("old repair cannot migrate to newer turn"),S.Memory.RepairOnce(S.View.Frame,S.Minute,Old,Fixed)==ERepairResult::Stale);
	const FString Edit=TEXT(R"({"kind":"answer","reply":"好","used":[],"changes":[{"op":"revise","key":"k","target":"K1","base":1,"sources":[{"id":"turn","quote":"两袋"}],"set":{"quantity":"两袋"},"cues":["交接"],"retain":"untilEvent"}]})");
	TestFalse(TEXT("invalid edit"),S.Memory.Commit(S.View.Frame,S.Minute,Edit,Ignored,&Repair));
	TestTrue(TEXT("visible versions attached"),Repair.Input.Contains(TEXT("三袋")) && Repair.Input.Contains(TEXT("K1")));
	TestTrue(TEXT("edit cannot become release"),Try(TEXT(R"({"kind":"repair","changes":[{"op":"release","target":"K1","base":1,"basis":"算了"}]})"))==ERepairResult::Rejected);
	TestTrue(TEXT("still invalid ends repair"),S.Memory.RepairOnce(S.View.Frame,S.Minute,Repair,TEXT("{}"))==ERepairResult::Rejected);
	TestTrue(TEXT("consumed even if invalid"),Try(Fixed)==ERepairResult::Stale && S.Memory.Inspect().Num()==1);
	return true;
}
#endif
