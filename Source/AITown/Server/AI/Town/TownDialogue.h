#pragma once

#include "Shared/Network/TownDialogueTypes.h"
#include "Server/AI/Town/TownSocialMemory.h"

class FJsonObject;
class ATownPlayerController;
class ATownNpcPawn;
struct FTownServerRuntime;
namespace AgentCore { class FAgentScheduler; }

namespace TownTalk
{
	inline bool InRange(const FVector& Speaker,const FVector& NPC,double Radius)
	{
		return FVector::DistSquared(Speaker,NPC)<=FMath::Square(Radius);
	}
	struct FTurn
	{
		int64 Speaker=0, Minute=0;
		FString Said, Answer;
		int64 Message=0;
	};
	class FTranscript
	{
	public:
		static constexpr int32 Window=16, MaxCounters=256;
		void Append(FTurn Turn);
		TOptional<int64> EvictedFor(int64 Speaker) const;
		const TArray<FTurn>& Rows() const {return Turns;}
		FTurn* Find(int64 Message)
		{
			return Turns.FindByPredicate([Message](const FTurn& Row){return Row.Message==Message;});
		}
	private:
		TArray<FTurn> Turns;
		TMap<int64,int64> Evictions;
	};
	struct FRecall
	{
		FMemoryFrame Frame;
		int32 Recent=0;
		TArray<int64> OlderMessages; // server-only event keys, never sent to the model
		bool Trimmed=false;
	};
	FString Context(const FTranscript& History,int64 Speaker,const FString& Persona,
		const TSharedRef<FJsonObject>& Environment,const FString& Said,FRecall* Recall=nullptr,
		FSocialMemory* Memory=nullptr,int64 Message=0);
	bool Parse(const FString& Json,FString& Reply);
	FString Local(const FString& Context);
}

// S11.1 has one conversational resident. Its transcript is never part of the action queue.
struct FTownDialogue
{
	void Bind(ATownNpcPawn& NPC);
	void Receive(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,ATownPlayerController& PC,
		int64 Target,int64 Seq,const FString& Text);
	void Tick(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,double Now);
	void Cancel(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,int64 NPC);
#if WITH_DEV_AUTOMATION_TESTS
	const TownTalk::FSocialMemory& InspectMemory() const {return Memory;}
	bool LastAnswerContains(const FString& Fragment) const
	{
		const auto& Turns=History.Rows();
		return !Turns.IsEmpty() && !Turns.Last().Answer.IsEmpty() &&
			(Fragment.IsEmpty() || Turns.Last().Answer.Contains(Fragment));
	}
#endif
private:
	struct FEvent
	{
		int64 Seq=0, Message=0;
		FString Text, Response;
		ETownTalkStatus Status=ETownTalkStatus::Heard;
	};
	struct FPeer
	{
		int64 Latest=0;
		TArray<FEvent> Events;
	};
	int64 Resident=0, Instance=0, NextMessage=0, ActiveMessage=0;
	bool RecallEnabled=false;
	TownTalk::FSocialMemory Memory;
	TownTalk::FMemoryFrame PendingFrame;
	struct FBackgroundRepair
	{
		uint64 Ticket=0,Epoch=0;
		double Deadline=0.;
		TWeakObjectPtr<ATownPlayerController> Receiver;
		TownTalk::FMemoryFrame Frame;
		TownTalk::FMemoryRepair Request;
	};
	FBackgroundRepair Repair;
	TArray<double> RepairStarts;
	uint64 Epoch=0, Ticket=0;
	double Deadline=0.;
	double NextPrune=0.;
	TWeakObjectPtr<ATownPlayerController> Receiver;
	TMap<uint64,FPeer> Peers;
	TownTalk::FTranscript History;
	TArray<double> Starts;
	TMap<int64,TArray<double>> PlayerStarts;
	void Finish(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,const FString& Json,double Now);
	void CancelRepair(AgentCore::FAgentScheduler& Scheduler,const TCHAR* Reason);
	void TickRepair(FTownServerRuntime& R,AgentCore::FAgentScheduler& Scheduler,double Now);
};
