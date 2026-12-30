#include "Server/AI/Core/AgentScheduler.h"

namespace AgentCore
{
	uint64 FAgentScheduler::Submit(FString Model, FString Context, bool bImmediate, FValidateReply Validate,bool bDialogue)
	{
		FModelRequest Request{++Sequence,MoveTemp(Model),MoveTemp(Context),bImmediate,MoveTemp(Validate),bDialogue};
		// Stable FIFO within each class. Running requests retain their slots.
		const int32 FirstPlan=Pending.IndexOfByPredicate([bImmediate,bDialogue](const FModelRequest& R){
			return bImmediate ? !R.bImmediate : (!bDialogue && R.bDialogue);
		});
		if (FirstPlan==INDEX_NONE) Pending.Add(MoveTemp(Request));
		else Pending.Insert(MoveTemp(Request),FirstPlan);
		return Sequence;
	}

	void FAgentScheduler::Tick(double Now)
	{
		TArray<FModelReply> Replies;
		if (!Active.IsEmpty()) Provider->Tick(Now,Replies);
		for (auto& Reply : Replies)
		{
			double Started=0.;
			if (!Active.RemoveAndCopyValue(Reply.Id,Started)) continue;
			Reply.ServiceMs=(Now-Started)*1000.;
			Ready.Add(Reply.Id,MoveTemp(Reply));
		}
		while (Active.Num()<Limit && !Pending.IsEmpty())
		{
			Active.Add(Pending[0].Id,Now);
			Provider->Request(MoveTemp(Pending[0]),Now);
			Pending.RemoveAt(0);
		}
	}

	void FAgentScheduler::Cancel(uint64 Id)
	{
		if (!Id) return;
		Pending.RemoveAll([Id](const FModelRequest& Req){return Req.Id==Id;});
		if (Active.Remove(Id)) Provider->Cancel(Id);
		Ready.Remove(Id);
	}

	bool FAgentScheduler::Take(uint64 Id, FString& Json,FString* Source,double* ServiceMs)
	{
		FModelReply Answer;
		if (!Ready.RemoveAndCopyValue(Id,Answer)) return false;
		Json=MoveTemp(Answer.Json);
		if (Source) *Source=MoveTemp(Answer.Source);
		if (ServiceMs) *ServiceMs=Answer.ServiceMs;
		return true;
	}
}
