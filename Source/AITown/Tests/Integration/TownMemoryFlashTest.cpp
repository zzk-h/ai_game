#if WITH_DEV_AUTOMATION_TESTS
#include "Server/Core/TownServer.h"
#include "Server/AI/Model/DeepSeekProvider.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"

namespace TownMemoryQA
{
	using namespace AgentCore;

	// Exclusively owned by this synthetic speaker. Never intercept the world provider.
	class FRecorder final : public IDeepSeekTransport
	{
		TUniquePtr<IDeepSeekTransport> Wire=CreateDeepSeekHttp();
		uint64 RecordedTurn=0,RepairId=0;
		void Save(uint64 Id,const TCHAR* Kind,const FString& Text)
		{
			const FString File=Folder/FString::Printf(TEXT("%02llu-%s.json"),Id,Kind);
			Saved &= FFileHelper::SaveStringToFile(Text,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	public:
		uint64 Limit=6,Turn=0;
		FString Folder=FPaths::ProjectSavedDir()/TEXT("Automation/S11Flash")/FGuid::NewGuid().ToString(EGuidFormats::Digits);
		bool Saved=IFileManager::Get().MakeDirectory(*Folder,true);
		bool IsLoopback() const override {return Wire->IsLoopback();}
		FString Begin(uint64 Id,const FString& Body,float Timeout,bool Private) override
		{
			if (!Private || IsLoopback() || !Saved || Id>Limit) return TEXT("fixture-guard");
			// The isolated scheduler issues at most one follow-up for the same turn.
			const bool IsRepair=RecordedTurn==Turn;
			if (IsRepair) RepairId=Id;
			RecordedTurn=Turn;
			const FString Error=Wire->Begin(Id,Body,Timeout,Private);
			if (Error.IsEmpty()) Save(Turn,IsRepair ? TEXT("repair-request") : TEXT("request"),Body);
			return Error;
		}
		bool Poll(uint64 Id,FDeepSeekResponse& Result) override
		{
			if (!Wire->Poll(Id,Result)) return false;
			if (Result.Status==200) Save(Turn,RepairId==Id ? TEXT("repair-response") : TEXT("response"),Result.Body);
			return true;
		}
		void Cancel(uint64 Id) override {Wire->Cancel(Id);}

		// Only the opt-in synthetic run may persist this private state. Use stable
		// server keys here, as the K references in each request can be reordered.
		void Snapshot(int32 Step,const TownTalk::FSocialMemory& Memory,int64 Minute,bool Delivered)
		{
			auto Root=MakeShared<FJsonObject>();
			Root->SetNumberField(TEXT("minute"),Minute);
			Root->SetBoolField(TEXT("delivered"),Delivered);
			TArray<TSharedPtr<FJsonValue>> Items;
			for (const auto& Item:Memory.Inspect())
			{
				auto Row=MakeShared<FJsonObject>();
				Row->SetNumberField(TEXT("key"),Item.Key);
				Row->SetStringField(TEXT("kind"),Item.Kind);
				Row->SetStringField(TEXT("retain"),Item.Retain);
				Row->SetNumberField(TEXT("expires"),Item.Expires);
				Row->SetNumberField(TEXT("lastMention"),Item.LastMention);
				TArray<TSharedPtr<FJsonValue>> Versions;
				for (const auto& V:Item.Versions)
				{
					auto Entry=MakeShared<FJsonObject>();
					Entry->SetNumberField(TEXT("version"),V.Number);
					Entry->SetNumberField(TEXT("minute"),V.Minute);
					Entry->SetBoolField(TEXT("withdrawn"),V.Withdrawn);
					Entry->SetStringField(TEXT("summary"),V.Summary);
					Entry->SetStringField(TEXT("basis"),V.Basis);
					TArray<TSharedPtr<FJsonValue>> Cues;
					for (const auto& Cue:V.Cues) Cues.Add(MakeShared<FJsonValueString>(Cue));
					Entry->SetArrayField(TEXT("cues"),Cues);
					auto Fields=MakeShared<FJsonObject>();
					for (const auto& Pair:V.Fields)
					{
						auto Field=MakeShared<FJsonObject>();
						Field->SetStringField(TEXT("value"),Pair.Value.Value);
						Field->SetNumberField(TEXT("message"),Pair.Value.Message);
						Field->SetNumberField(TEXT("minute"),Pair.Value.Minute);
						Fields->SetObjectField(Pair.Key,Field);
					}
					Entry->SetObjectField(TEXT("fields"),Fields);
					TArray<TSharedPtr<FJsonValue>> Sources;
					for (const auto& Source:V.Sources)
					{
						auto S=MakeShared<FJsonObject>();
						S->SetNumberField(TEXT("message"),Source.Message);
						S->SetNumberField(TEXT("minute"),Source.Minute);
						S->SetStringField(Source.Self?TEXT("reply"):TEXT("player"),Source.Quote);
						Sources.Add(MakeShared<FJsonValueObject>(S));
					}
					Entry->SetArrayField(TEXT("sources"),Sources);
					Versions.Add(MakeShared<FJsonValueObject>(Entry));
				}
				Row->SetArrayField(TEXT("versions"),Versions);
				Items.Add(MakeShared<FJsonValueObject>(Row));
			}
			Root->SetArrayField(TEXT("items"),Items);
			FString Json;
			Saved &= FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));
			Save(Step,TEXT("memory"),Json);
		}
	};

	// Optional recovery of an interrupted synthetic run. Never bill a previously
	// recorded turn again. Verify each old input against fresh server context.
	class FResume final : public IAgentModelProvider
	{
		TUniquePtr<FDeepSeekProvider> Live;
		TArray<FModelReply> Ready;
		FRecorder& Sink;
		FString Previous;
		uint64 Through=4,LastTurn=0;
	public:
		FResume(TUniquePtr<FDeepSeekProvider> Provider,FRecorder& Out,const FString& Guid,uint64 RestoredTurns=4)
			: Live(MoveTemp(Provider)),Sink(Out),Previous(FPaths::ProjectSavedDir()/TEXT("Automation/S11Flash")/Guid),
			  Through(RestoredTurns) {}
		void Request(FModelRequest Req,double Now) override
		{
			if (Sink.Turn>Through)
			{
				if (Sink.Saved) Live->Request(MoveTemp(Req),Now);
				return;
			}
			const bool Followup=LastTurn==Sink.Turn;
			LastTurn=Sink.Turn;
			auto Load=[&](const TCHAR* Which,TSharedPtr<FJsonObject>& Object)
			{
				const FString File=FString::Printf(TEXT("%02llu-%s%s.json"),Sink.Turn,Followup?TEXT("repair-"):TEXT(""),Which);
				FString Json;
				return FFileHelper::LoadFileToString(Json,*(Previous/File)) &&
					FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Object) && Object &&
					IFileManager::Get().Copy(*(Sink.Folder/File),*(Previous/File),false)==COPY_OK;
			};
			TSharedPtr<FJsonObject> Old,Response;
			const TArray<TSharedPtr<FJsonValue>> *Messages=nullptr,*Choices=nullptr;
			const TSharedPtr<FJsonObject>* Message=nullptr;
			FString Context,Answer;
			Sink.Saved=Load(TEXT("request"),Old) && Load(TEXT("response"),Response) &&
				Old->TryGetArrayField(TEXT("messages"),Messages) && Messages->Num()==2 &&
				(*Messages)[1]->AsObject() && (*Messages)[1]->AsObject()->TryGetStringField(TEXT("content"),Context) &&
				Context.Equals(Req.Context,ESearchCase::CaseSensitive) &&
				Response->TryGetArrayField(TEXT("choices"),Choices) && Choices->Num()==1 &&
				(*Choices)[0]->AsObject() && (*Choices)[0]->AsObject()->TryGetObjectField(TEXT("message"),Message) &&
				(*Message)->TryGetStringField(TEXT("content"),Answer) && Req.Validate(Answer);
			if (!Sink.Saved) return;
			UE_LOG(LogTemp,Display,TEXT("[MemoryQA] restored ticket=%llu from previous capture"),Req.Id);
			Ready.Add({Req.Id,MoveTemp(Answer),TEXT("Recorded")});
		}
		void Tick(double Now,TArray<FModelReply>& Out) override { Out.Append(MoveTemp(Ready));Live->Tick(Now,Out); }
		void Cancel(uint64 Id) override {Ready.Reset();Live->Cancel(Id);}
	};

	class FDialogueRun final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		TWeakObjectPtr<ATownPlayerController> Speaker;
		TWeakObjectPtr<ATownPlayerPawn> Pawn;
		FTownDialogue Dialogue;
		const bool WireTest;
		const bool Lifecycle;
		const bool WindowQA;
		TArray<double> TurnStarts;
		int32 RestoredTurns=0;
		FString RestoredDir;
		int32 Captured=0;
		FRecorder* Sink=nullptr;
		TUniquePtr<FAgentScheduler> Queue;
		double End=FPlatformTime::Seconds()+180.,Next=0.,First=0.;
		int32 Count=0;
		int64 Version=0;

		bool Stop(FTownServerRuntime& S,const TCHAR* Error=nullptr)
		{
			if (Error) Test.AddError(Error);
			if (Queue) Dialogue.Cancel(S,*Queue,0);
			if (Speaker.IsValid()) S.Sessions.Connections.Remove(Speaker.Get());
			if (Pawn.IsValid()) S.Characters.Unregister(*Pawn);
			if (Speaker.IsValid()) {Speaker->UnPossess();Speaker->Destroy();}
			if (Pawn.IsValid()) Pawn->Destroy();
			return true;
		}
	public:
		FDialogueRun(FAutomationTestBase& T,FTownServerRuntime& S,bool Wire=false):Test(T),Weak(S.Weak()),WireTest(Wire),
			Lifecycle(!Wire && FParse::Param(FCommandLine::Get(),TEXT("TownMemoryLifecycleQA"))),
			WindowQA(Lifecycle && FParse::Param(FCommandLine::Get(),TEXT("TownMemoryWindowQA"))) {}
		bool Update() override
		{
			static const TCHAR* Lines[]={
				TEXT("小满，你好！我今天收到一张明信片，邮票上画着一只紫色的蜗牛。"),
				TEXT("我叫阿棠。明天傍晚，我打算在石桥西头把三袋麦子交给阿海。"),
				TEXT("说点别的吧，要是能给新烤的面包起个名字，你会给它取什么名？为什么？"),
				TEXT("你刚才给面包起的名字是什么？还记得我叫什么，明天要在什么地方把多少东西交给谁吗？"),
				TEXT("刚接到消息，明天的交接地点改到风车旁，数量改成两袋。时间和收货人都没变。"),
				TEXT("小满，麻烦你把我最新的交接安排完整复述一下。还有，最开始我提到的那枚邮票上画着什么？"),
				TEXT("阿海刚跟我说，他已经从别处买到了麦子，明天傍晚的交接整个取消了。"),
				TEXT("还有件事得跟你说实话，开头那张明信片是我随口编的，我今天其实什么也没收到。"),
				TEXT("不过我平时确实喜欢收集灯塔明信片，最喜欢画着暴风雨里那种灯塔的。"),
				TEXT("小满，咱们聊了这么多，你还记得我叫什么、喜欢收集什么、今天收到了什么、明天傍晚还要不要出门送东西吗？")
			};
			// No cancellation or correction of the postcard. Keep turns 7-22 free
			// of probes and score only what was actually visible on turns 23-24.
			static const TCHAR* WindowLines[]={
				Lines[0],Lines[1],Lines[2],Lines[8],Lines[4],Lines[5],
				TEXT("换个话题吧。清早出门，你一般怎么判断今天会不会下雨？"),
				TEXT("你觉得田边种什么花好看，又不妨碍干活？"),
				TEXT("如果在院里养只小动物，你会选什么？"),
				TEXT("夏天干活怕晒，你觉得草帽怎么样才好戴？"),
				TEXT("一阵大风把晾的衣服吹乱了，你会用什么办法固定住它们？"),
				TEXT("收工以后，你更喜欢听虫叫还是听鸟唱？"),
				TEXT("你说，猫为什么总爱钻进空纸箱？"),
				TEXT("如果让你布置一间小厨房，最顺手的位置会留给什么？"),
				TEXT("你平时喜欢用什么样的杯子喝水？"),
				TEXT("木凳有条腿短了一点，坐起来老晃，怎么弄比较好？"),
				TEXT("你觉得什么样的树最适合在底下乘凉？"),
				TEXT("要是镇上办一场拔河比赛，你想站在队伍的哪个位置？"),
				TEXT("小孩子想学吹口哨，你会怎么教？"),
				TEXT("走在铺满落叶的小路上，你喜欢踩出沙沙声吗？"),
				TEXT("如果能给冬天留住一种气味，你想留下哪一种？"),
				TEXT("睡前听到屋檐滴水，你会觉得吵还是安心？"),
				TEXT("小满，你还记得我平时喜欢收集什么、尤其喜欢什么样的吗？另外，按我最后说的交接安排，什么时候、在哪里、把什么东西、多少、交给谁？"),
				TEXT("你当时给面包取的名字是什么？还有，最开始我提到的那枚邮票上画着什么，是什么颜色？")
			};
			const int32 Total=WindowQA ? UE_ARRAY_COUNT(WindowLines) : Lifecycle ? UE_ARRAY_COUNT(Lines) : 6;
			auto S=Weak.Pin();
			if (!S) {Test.AddError(TEXT("QA world lost"));return true;}
			const double Now=FPlatformTime::Seconds();
			if (Now>End) return Stop(*S,TEXT("QA timed out"));
			auto* NPC=S->NPCs.FindBySpawnKey(TEXT("resident_002"));
			if (!Queue)
			{
				if (!NPC || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
				auto* Agent=S->Agents.Find(NPC->Id());
				if (!Agent || Agent->Enabled() || NPC->DialogueMode!=(WireTest?3:2) || !S->Sessions.Connections.IsEmpty())
					return Stop(*S,TEXT("Isolated idle resident required"));
				S->Calendar.Clock.Start(S->World()->GetTimeSeconds(),720);
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				Version=NPC->Version();
				// In-memory actor only. No login, account, saved player, or external player text.
				Speaker=S->World()->SpawnActor<ATownPlayerController>();
				if (!Speaker.IsValid()) return Stop(*S,TEXT("Missing speaker"));
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Pawn=S->World()->SpawnActor<ATownPlayerPawn>(NPC->GetActorLocation()+FVector(65,0,0),FRotator::ZeroRotator,Params);
				auto Row=NPC->Snapshot();
				Row.Id=-11;
				Row.bNPC=false;
				Row.Nickname=TEXT("QA");
				if (!Pawn.IsValid() || !S->Characters.Register(*Pawn,Row.Id,Row)) return Stop(*S,TEXT("Missing test pawn"));
				Speaker->Possess(Pawn.Get());
				S->Sessions.Attach(Speaker.Get());
				S->Sessions.Connections.FindChecked(Speaker.Get()).Id=Row.Id;
				Dialogue.Bind(*NPC);
				if (WireTest)
				{
					auto Wire=CreateDeepSeekHttp();
					if (!Wire->IsLoopback()) return Stop(*S,TEXT("Requires HTTP loopback"));
					Queue=MakeUnique<FAgentScheduler>(MakeUnique<FDeepSeekProvider>(
						[](const FModelRequest&){return FString();},MoveTemp(Wire)));
					return false;
				}
				auto Capture=MakeUnique<FRecorder>();
				Sink=Capture.Get();
				if (Lifecycle)
				{
					if (!FParse::Param(FCommandLine::Get(),TEXT("TownDialogueMemory")))
						return Stop(*S,TEXT("Lifecycle requires active memory"));
					Sink->Limit=2*Total;
					Sink->Snapshot(0,Dialogue.InspectMemory(),720,false);
				}
				UE_LOG(LogTemp,Display,TEXT("[MemoryQA] capture=%s"),*FPaths::GetCleanFilename(Sink->Folder));
				auto Provider=MakeUnique<FDeepSeekProvider>([](const FModelRequest&){return FString();},MoveTemp(Capture));
				FString Previous;
				const bool ResumeWindow=WindowQA && FParse::Value(FCommandLine::Get(),TEXT("-TownResumeWindow="),Previous);
				if (ResumeWindow || FParse::Value(FCommandLine::Get(),TEXT("-TownResumeFour="),Previous))
				{
					FGuid Id;
					if (!FGuid::ParseExact(Previous,EGuidFormats::Digits,Id)) return Stop(*S,TEXT("Invalid run"));
					RestoredDir=FPaths::ProjectSavedDir()/TEXT("Automation/S11Flash")/Id.ToString(EGuidFormats::Digits);
					if (ResumeWindow)
					{
						while (RestoredTurns<Total && IFileManager::Get().FileExists(
							*(RestoredDir/FString::Printf(TEXT("%02d-memory.json"),RestoredTurns+1)))) ++RestoredTurns;
						if (!RestoredTurns || RestoredTurns==Total || IFileManager::Get().FileExists(
							*(RestoredDir/FString::Printf(TEXT("%02d-request.json"),RestoredTurns+1))))
							return Stop(*S,TEXT("Resume requires an unbilled next turn"));
					}
					Queue=MakeUnique<FAgentScheduler>(MakeUnique<FResume>(MoveTemp(Provider),*Sink,Id.ToString(EGuidFormats::Digits),
						ResumeWindow ? RestoredTurns : 4));
				}
				else Queue=MakeUnique<FAgentScheduler>(MoveTemp(Provider));
			}
			if (!NPC || !Speaker.IsValid() || !Pawn.IsValid() || S->Sessions.Connections.Num()!=1 ||
				S->Sessions.Resolve(Speaker.Get())!=Pawn.Get() || NPC->Version()!=Version || (Sink && !Sink->Saved))
				return Stop(*S,TEXT("Fixture changed"));
			Queue->Tick(Now);
			Dialogue.Tick(*S,*Queue,Now);
			if (Queue->Waiting() || Queue->Running()) return false;
			if (Lifecycle && Captured<Count)
			{
				const bool OK=Dialogue.LastAnswerContains(TEXT(""));
				Sink->Snapshot(Count,Dialogue.InspectMemory(),S->Calendar.Clock.Now().TotalMinutes,OK);
				if (Count<=RestoredTurns)
				{
					const FString File=FString::Printf(TEXT("%02d-memory.json"),Count);
					FString Original,Replayed;
					if (!FFileHelper::LoadFileToString(Original,*(RestoredDir/File)) ||
						!FFileHelper::LoadFileToString(Replayed,*(Sink->Folder/File)) ||
						!Original.Equals(Replayed,ESearchCase::CaseSensitive))
						return Stop(*S,TEXT("Restored memory differs from original capture"));
				}
				Captured=Count;
				if (!OK) Test.AddWarning(FString::Printf(TEXT("No delivered answer for turn %d"),Count));
				if (Count==Total)
				{
					auto Copy=Dialogue.InspectMemory();
					TArray<int64> Deadlines;
					for (const auto& Item:Copy.Inspect()) Deadlines.AddUnique(Item.Expires);
					Deadlines.Sort();
					int32 Step=Total;
					for (int64 At:Deadlines)
					{
						Copy.Expire(At);
						Sink->Snapshot(++Step,Copy,At,false);
					}
					return Stop(*S,Sink->Saved ? nullptr : TEXT("Snapshot failure"));
				}
			}
			if (Now<Next) return false;
			if (!Lifecycle && Count && !Dialogue.LastAnswerContains(WireTest && Count==6 ? TEXT("紫色的蜗牛") : TEXT("")))
				return Stop(*S,TEXT("Missing accepted dialogue reply"));
			if (Count==Total) return Stop(*S);
			if (Sink) Sink->Turn=Count+1;
			Dialogue.Receive(*S,*Queue,*Speaker,NPC->Instance(),Count+1,WindowQA ? WindowLines[Count] : Lines[Count]);
			if (Queue->Waiting()!=1) return Stop(*S,TEXT("Message rejected"));
			if (Count%4==0) First=Now;
			++Count;
			Next=Count%4==0 ? First+61. : Now+3.5;
			if (WindowQA)
			{
				const double AcceptedAt=FPlatformTime::Seconds();
				TurnStarts.Add(AcceptedAt);
				Next=FMath::Max(Next,AcceptedAt+3.5);
				// Leave room for delayed responses and their optional repairs in the previous batch.
				if (Count>=4) Next=FMath::Max(Next,TurnStarts[Count-4]+64.);
			}
			if (Lifecycle) End=Now+150.;
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownRecallWire,"AITown.Integration.DialogueRecall",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownRecallWire::RunTest(const FString&)
{
	const TCHAR* Cmd=FCommandLine::Get();
	if (!FParse::Param(Cmd,TEXT("TownDialogueRecallQA"))) {AddWarning(TEXT("Skipped dialogue recall QA"));return true;}
	for (const TCHAR* Flag : {TEXT("TownDialogueMemory"),TEXT("TownDeepSeekWire"),TEXT("TownDialogueFlash"),TEXT("TownMarketTestDB"),TEXT("TownTestClock")})
		if (!FParse::Param(Cmd,Flag)) {AddError(TEXT("Missing recall QA guard"));return false;}
	FString Bind;
	if (!FParse::Value(Cmd,TEXT("-MULTIHOME="),Bind) || Bind!=TEXT("127.0.0.1")) return false;
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer && C.World()->URL.Port==17893)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownMemoryQA::FDialogueRun(*this,*S,true));
				return true;
			}
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownMemoryFlash,"AITown.Integration.MemoryFlash",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownMemoryFlash::RunTest(const FString&)
{
	const TCHAR* Cmd=FCommandLine::Get();
	for (const TCHAR* Flag : {TEXT("TownDialogueMemoryLive"),TEXT("TownDialogueFlash"),TEXT("TownMarketTestDB"),TEXT("TownTestClock")})
		if (!FParse::Param(Cmd,Flag)) {AddWarning(TEXT("Skipped paid dialogue QA"));return true;}
	FString Bind;
	if (!FParse::Value(Cmd,TEXT("-MULTIHOME="),Bind) || Bind!=TEXT("127.0.0.1") || FParse::Param(Cmd,TEXT("TownDeepSeekWire")))
		return false;
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer && C.World()->URL.Port==17893)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownMemoryQA::FDialogueRun(*this,*S));
				return true;
			}
	return false;
}
#endif
