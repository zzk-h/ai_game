#include "Server/AI/Town/TownDialogue.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Network/TownPlayerController.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/CommandLine.h"

namespace TownTalk
{
	bool Parse(const FString& Json,FString& Reply)
	{
		TSharedPtr<FJsonObject> Obj;
		FString Value;
		if (Json.Len()>2048 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Obj) ||
			!Obj || Obj->Values.Num()!=1 || !Obj->HasTypedField<EJson::String>(TEXT("reply")) ||
			!Obj->TryGetStringField(TEXT("reply"),Value) || !FTownDialogueText::Valid(Value,100)) return false;
		Reply=Value.TrimStartAndEnd();
		return true;
	}
}

void FTownDialogue::Bind(ATownNpcPawn& NPC)
{
	Resident=NPC.Id();
	Instance=NPC.Instance();
	RecallEnabled=FParse::Param(FCommandLine::Get(),TEXT("TownDialogueMemory"));
	Memory.Reset();
	PendingFrame={};
	History={};
	Peers.Reset();
	NPC.DialogueMode=FParse::Param(FCommandLine::Get(),TEXT("TownDialogueFlash")) ? 2 :
		FParse::Param(FCommandLine::Get(),TEXT("TownDialogue")) ? 1 : 0;
#if WITH_DEV_AUTOMATION_TESTS
	if (NPC.DialogueMode==2 && FParse::Param(FCommandLine::Get(),TEXT("TownDeepSeekWire"))) NPC.DialogueMode=3;
#endif
	NPC.ForceNetUpdate();
}

void FTownDialogue::Receive(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,
	ATownPlayerController& PC,int64 Target,int64 Seq,const FString& Text)
{
	using E=ETownTalkStatus;
	auto Reject=[&](const TCHAR* Why){ PC.ClientTalkEvent(Target,Seq,0,E::Rejected,Why); };
	auto* A=R.Sessions.Resolve(&PC);
	auto* NPC=R.NPCs.Find(Resident);
	auto* Agent=R.Agents.Find(Resident);
	if (Seq<=0 || !A || !NPC || !Agent || !NPC->DialogueMode || Target!=Instance || NPC->Instance()!=Instance)
		return Reject(TEXT("这位居民暂时无法交谈"));
	const uint64 Sender=R.Sessions.Connections.FindChecked(&PC).Epoch;
	auto& Peer=Peers.FindOrAdd(Sender);
	if (Seq<=Peer.Latest)
	{
		const auto* Old=Peer.Events.FindByPredicate([Seq](const FEvent& Evt){return Evt.Seq==Seq;});
		if (!Old || Old->Text!=Text) return Reject(TEXT("消息序号已使用"));
		UE_LOG(LogTemp,Verbose,TEXT("[TownTalk] replay message=%lld"),Old->Message);
		return PC.ClientTalkEvent(Target,Seq,Old->Message,Old->Status,Old->Response);
	}
	Peer.Latest=Seq;
	if (!FTownDialogueText::Valid(Text)) return Reject(TEXT("请输入 1 至 120 个字的单行文字"));
	if (!A->CanStartAction() || NPC->IsDead() || R.Combat.Busy(Resident) || R.Combat.Busy(A->Id()))
		return Reject(TEXT("现在不方便交谈"));
	if (!TownTalk::InRange(A->GetActorLocation(),NPC->GetActorLocation(),R.State().Duel().Rules.Radius))
		return Reject(TEXT("请靠近小满再说"));
	if (Ticket || Agent->Thinking() || Agent->Responding() || Agent->GetMemory().Failure)
		return Reject(TEXT("小满正忙，请稍后再说"));
	const double Now=FPlatformTime::Seconds();
	auto Recent=[Now](double T){return Now-T>=60.;};
	auto& Times=PlayerStarts.FindOrAdd(A->Id());
	Times.RemoveAll(Recent);
	Starts.RemoveAll(Recent);
	if (Times.Num()>=6 || (Times.Num() && Now-Times.Last()<3.)) return Reject(TEXT("说得太快了，稍后再试"));
	const bool Remote=NPC->DialogueMode>=2;
	if (Remote && Starts.Num()>=4) return Reject(TEXT("对话繁忙，稍后再试"));
	// A new accepted turn takes precedence over any late private write.
	CancelRepair(Scheduler,TEXT("superseded"));
	if (Remote) Starts.Add(Now);
	Times.Add(Now);

	const auto Time=R.Calendar.Clock.Now();
	const auto Meal=R.Survival.MealRules.At(Time.TotalMinutes);
	auto Env=MakeShared<FJsonObject>();
	Env->SetNumberField(TEXT("minute"),Time.TotalMinutes);
	Env->SetStringField(TEXT("meal"),Meal.Name());
	Env->SetBoolField(TEXT("fed"),Meal.Id && NPC->Stats().Meals.Fed==Meal.Id);
	Env->SetStringField(TEXT("profession"),NPC->Stats().ProfessionName());
	Env->SetNumberField(TEXT("shopWheatPrice"),R.Trade.ShopPrices.Price(false,TownFarm::Wheat));
	Env->SetNumberField(TEXT("shopBreadPrice"),R.Trade.ShopPrices.Price(true,TownMeals::Bread));
	const FString Said=Text.TrimStartAndEnd();
	ActiveMessage=++NextMessage;
	TownTalk::FRecall Recall;
	const FString Input=TownTalk::Context(History,A->Id(),Agent->GetMemory().Persona,Env,Said,
		RecallEnabled?&Recall:nullptr,RecallEnabled?&Memory:nullptr,ActiveMessage);
	if (RecallEnabled)
	{
		PendingFrame=MoveTemp(Recall.Frame);
		UE_LOG(LogTemp,Verbose,TEXT("[TownMemory] message=%lld candidates=%d"),ActiveMessage,PendingFrame.Targets.Num());
		UE_LOG(LogTemp,Display,TEXT("[TownTalk] recall message=%lld recent=%d older=%d trimmed=%d"),
			ActiveMessage,Recall.Recent,Recall.OlderMessages.Num(),Recall.Trimmed);
		for (int64 Source:Recall.OlderMessages)
			UE_LOG(LogTemp,Verbose,TEXT("[TownTalk] recall message=%lld source=%lld"),ActiveMessage,Source);
	}
	Ticket=Scheduler.Submit(Remote ? TEXT("DeepSeek/Flash") : TEXT("Mock/Dialogue"),Input,false,
		[UseMemory=RecallEnabled](const FString& Json){
			if (UseMemory) return TownTalk::FSocialMemory::ValidEnvelope(Json);
			FString Reply;
			return TownTalk::Parse(Json,Reply);
		},true);
	Agent->SetDialoguePending(true);
	History.Append({A->Id(),Time.TotalMinutes,Said,{},ActiveMessage});
	Receiver=&PC;
	Epoch=Sender;
	Deadline=Now+5.;
	if (Peer.Events.Num()>=64) Peer.Events.RemoveAt(0);
	Peer.Events.Add({Seq,ActiveMessage,Text,{},E::Heard});
	PC.ClientTalkEvent(Target,Seq,ActiveMessage,E::Heard,{});
	UE_LOG(LogTemp,Display,TEXT("[TownTalk] heard message=%lld ticket=%llu history=%d"),ActiveMessage,Ticket,History.Rows().Num()-1);
}

void FTownDialogue::Finish(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,const FString& Json,double Now)
{
	if (auto* Agent=R.Agents.Find(Resident)) Agent->SetDialoguePending(false);
	auto* PC=Receiver.Get();
	const auto* Binding=PC ? R.Sessions.Connections.Find(PC) : nullptr;
	auto* Peer=Peers.Find(Epoch);
	auto* Turn=History.Find(ActiveMessage);
	auto* Event=Peer ? Peer->Events.FindByPredicate([this](const FEvent& Row){return Row.Message==ActiveMessage;}) : nullptr;
	const bool Deliver=Binding && Binding->Epoch==Epoch && Turn && Event && R.Sessions.Resolve(PC) &&
		Binding->Id==Turn->Speaker && Event->Status==ETownTalkStatus::Heard;
	FString Answer;
	if (Deliver)
	{
		if (!Json.IsEmpty())
		{
			const bool OK=RecallEnabled ? (PendingFrame.Speaker==Binding->Id && PendingFrame.Message==ActiveMessage &&
				TownTalk::FSocialMemory::ReadAnswer(Json,Answer)) : TownTalk::Parse(Json,Answer);
			if (!OK)
			{
				Answer.Reset();
				UE_LOG(LogTemp,Display,TEXT("[TownTalk] rejected response message=%lld"),ActiveMessage);
			}
		}
		Event->Status=Answer.IsEmpty() ? ETownTalkStatus::Unanswered : ETownTalkStatus::Answered;
		Turn->Answer=Answer;
		Event->Response=Answer;
		PC->ClientTalkEvent(Instance,Event->Seq,Event->Message,Event->Status,Answer);
		if (RecallEnabled && !Answer.IsEmpty())
		{
			FString Ignored;
			TownTalk::FMemoryRepair Failure;
			if (!Memory.Commit(PendingFrame,R.Calendar.Clock.Now().TotalMinutes,Json,Ignored,&Failure))
			{
				const auto* NPC=R.NPCs.Find(Resident);
				RepairStarts.RemoveAll([Now](double T){return Now-T>=60.;});
				if (Failure.Input.IsEmpty() || Failure.Input.Len()>32768 || !NPC || NPC->DialogueMode<2 ||
					RepairStarts.Num()>=4)
				{
					UE_LOG(LogTemp,Display,TEXT("[TownMemory] message=%lld repair=skipped"),ActiveMessage);
				}
				else
				{
					RepairStarts.Add(Now);
					Repair.Receiver=Receiver;
					Repair.Epoch=Epoch;
					Repair.Deadline=Now+5.;
					Repair.Frame=MoveTemp(PendingFrame);
					Repair.Request=MoveTemp(Failure);
					Repair.Ticket=Scheduler.Submit(TEXT("DeepSeek/Flash"),MoveTemp(Repair.Request.Input),false,
						&TownTalk::FSocialMemory::ValidRepair,true);
					UE_LOG(LogTemp,Display,TEXT("[TownMemory] message=%lld repair=queued ticket=%llu"),ActiveMessage,Repair.Ticket);
				}
			}
		}
	}
	UE_LOG(LogTemp,Display,TEXT("[TownTalk] finished message=%lld ticket=%llu answered=%d"),ActiveMessage,Ticket,Deliver && !Answer.IsEmpty());
	ActiveMessage=0;
	PendingFrame={};
	Ticket=0;
	Receiver.Reset();
}

void FTownDialogue::CancelRepair(AgentCore::FAgentScheduler& Scheduler,const TCHAR* Reason)
{
	if (!Repair.Ticket) return;
	Scheduler.Cancel(Repair.Ticket);
	UE_LOG(LogTemp,Display,TEXT("[TownMemory] message=%lld repair=%s"),Repair.Frame.Message,Reason);
	Repair={};
}

void FTownDialogue::TickRepair(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,double Now)
{
	if (!Repair.Ticket) return;
	auto* PC=Repair.Receiver.Get();
	const auto* B=PC ? R.Sessions.Connections.Find(PC) : nullptr;
	auto* NPC=R.NPCs.Find(Resident);
	auto* Agent=R.Agents.Find(Resident);
	const int64 Minute=R.Calendar.Clock.Now().TotalMinutes;
	if (Now>=Repair.Deadline) return CancelRepair(Scheduler,TEXT("timeout"));
	if (!B || B->Epoch!=Repair.Epoch || B->Id!=Repair.Frame.Speaker || !R.Sessions.Resolve(PC) ||
		!NPC || NPC->Instance()!=Instance || NPC->DialogueMode<2 || NPC->IsDead() || !Agent ||
		Agent->Responding() || R.Combat.Busy(Resident) || !Memory.Current(Repair.Frame,Minute))
		return CancelRepair(Scheduler,TEXT("stale"));
	FString Json;
	if (!Scheduler.Take(Repair.Ticket,Json)) return;
	using TownTalk::ERepairResult;
	const auto Result=Memory.RepairOnce(Repair.Frame,Minute,Repair.Request,Json);
	const TCHAR* Status=Result==ERepairResult::Saved ? TEXT("saved") :
		Result==ERepairResult::Abandoned ? TEXT("abandoned") :
		Result==ERepairResult::Stale ? TEXT("stale") : Json.IsEmpty() ? TEXT("unavailable") : TEXT("rejected");
	UE_LOG(LogTemp,Display,TEXT("[TownMemory] message=%lld repair=%s ticket=%llu"),Repair.Frame.Message,Status,Repair.Ticket);
	Repair={};
}

void FTownDialogue::Cancel(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,int64 NPC)
{
	if (NPC && Resident!=NPC) return;
	CancelRepair(Scheduler,TEXT("cancelled"));
	if (!Ticket) return;
	Scheduler.Cancel(Ticket);
	Finish(R,Scheduler,{},0.);
}

void FTownDialogue::Tick(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,double Now)
{
	if (Now>=NextPrune && (!Peers.IsEmpty() || !PlayerStarts.IsEmpty()))
	{
		NextPrune=Now+5.;
		TSet<uint64> Connected;
		for (const auto& Pair : R.Sessions.Connections) Connected.Add(Pair.Value.Epoch);
		for (auto It=Peers.CreateIterator();It;++It)
			if (!Connected.Contains(It.Key())) It.RemoveCurrent();
		for (auto It=PlayerStarts.CreateIterator();It;++It)
			if (It.Value().IsEmpty() || Now-It.Value().Last()>=60.) It.RemoveCurrent();
	}
	if (!Ticket)
	{
		if (RecallEnabled) Memory.Expire(R.Calendar.Clock.Now().TotalMinutes);
		TickRepair(R,Scheduler,Now);
		return;
	}
	auto* NPC=R.NPCs.Find(Resident);
	auto* Agent=R.Agents.Find(Resident);
	const auto* B=R.Sessions.Connections.Find(Receiver.Get());
	if (Now>=Deadline || !B || B->Epoch!=Epoch || !NPC || NPC->Instance()!=Instance || NPC->IsDead() ||
		!Agent || Agent->Responding() || R.Combat.Busy(Resident))
		return Cancel(R,Scheduler,0);
	FString Json;
	if (!Scheduler.Take(Ticket,Json)) return;
	Finish(R,Scheduler,Json,Now);
}
