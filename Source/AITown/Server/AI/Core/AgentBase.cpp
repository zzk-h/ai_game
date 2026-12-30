#include "Server/AI/Core/AgentBase.h"
#include "Server/AI/Core/AgentScheduler.h"
#include "Server/AI/Core/AgentTrace.h"

namespace AgentCore
{
	FAgentBase::FAgentBase(FAgentScheduler& InScheduler, FString InLabel, FString InModel,
	                       FString InPersona, FString InRules)
		: Scheduler(InScheduler), Label(MoveTemp(InLabel)), Model(MoveTemp(InModel))
	{
		Memory.Persona=MoveTemp(InPersona);
		Memory.Rules=MoveTemp(InRules);
	}

	void FAgentBase::ArchivePlan()
	{
		if (!PlanId || !Enabled()) return; // A preview has never run.
		Archived=MoveTemp(Current);
		ArchivedId=PlanId;
		ArchivedCursor=Cursor;
		CompletedSteps.Reset();
	}

	void FAgentBase::CancelRequest(bool bTimedOut)
	{
		if (!Ticket) return;
		Scheduler.Cancel(Ticket);
		auto& Call=Traces.Last();
		Call.State=bTimedOut ? FDecisionTrace::EState::TimedOut : FDecisionTrace::EState::Cancelled;
		Call.TotalMs=(LastTick-Call.Submitted)*1000.;
		Audit::Decision(Label,Call);
		Ticket=0;
	}

	void FAgentBase::ResetQueue()
	{
		Memory.Failure.Reset();
		ArchivePlan();
		CancelRequest();
		Ticket=PlanId=CandidateId=0;
		Next.Reset();
		bImmediate=false;
		Reply.Reset();
		Current={};
		Cursor=0;
		Completion.Reset();
		const int64 OldTask=Task;
		Task=0; // Cancellation can synchronously publish a completion.
		if (OldTask) CancelAction(OldTask);
		ReleaseIntent();
	}

	bool FAgentBase::Start(EMode NewMode)
	{
		if (Enabled() || NewMode==EMode::Off) return false;
		ResetQueue();
		Trigger=NewMode==EMode::Preview ? TEXT("preview") : TEXT("start");
		Mode=NewMode;
		Failures=0;
		WakeAt=0;
		return true;
	}

	bool FAgentBase::SetModel(const FString& Name)
	{
		if (Enabled() || Name.IsEmpty()) return false;
		ResetQueue();
		Model=Name;
		InferenceSource.Reset();
		return true;
	}

	void FAgentBase::Stop()
	{
		ArchivePlan();
		Mode=EMode::Off;
		ResetQueue();
		LastFeedback=TEXT("已停止");
	}

	void FAgentBase::Replan()
	{
		const bool Continuous=Mode==EMode::Auto;
		ResetQueue();
		Mode=Continuous ? EMode::Auto : EMode::Once;
		Failures=0;
		Trigger=TEXT("replan");
		WakeAt=0;
	}

	void FAgentBase::RequestDecision(const FString& Reason, double Now)
	{
		Memory.Environment=CollectEnvironment();
		if (!bImmediate) IntentKey=ContextKey();
		SubmittedAt=Now;
		const FString Chosen=SelectModel();
		const auto& Catalog=bImmediate ? GetImmediateDefinitions() : GetActionDefinitions();
		Ticket=Scheduler.Submit(Chosen,Memory.Context(Catalog,Current,Cursor+(bImmediate?1:0),Reason,LastFeedback,bImmediate),bImmediate,
			[Catalog,Immediate=bImmediate](const FString& Json) {
				FStep Single;
				FAgentPlan Plan;
				return Immediate ? FAgentPlan::ParseImmediate(Json,Catalog,Single) : FAgentPlan::Parse(Json,Catalog,Plan);
			});
		if (Traces.Num()>=12) Traces.RemoveAt(0,1,EAllowShrinking::No);
		auto& Trace=Traces.AddDefaulted_GetRef();
		Trace.Id=Ticket;
		Trace.Parent=Memory.Failure ? ArchivedId : PlanId;
		Trace.Model=Chosen;
		Trace.Trigger=Reason;
		Trace.Submitted=Now;
		Audit::Request(Label,Trace,Memory,LastFeedback);
		Memory.Failure.Reset();
		++Requests;
		UE_LOG(LogTemp,Display,TEXT("[Agent] %s request=%llu model=%s trigger=%s history=%d"),
			*Label,Ticket,*Chosen,*Reason,Memory.History.Num());
	}

	void FAgentBase::Retry(double Now,TSharedPtr<FJsonObject> Failure)
	{
		ResetQueue();
		Trigger=TEXT("failure");
		// Two quick attempts per burst. A stable completed plan restores the budget.
		const bool Cooldown=++Failures>=3;
		if (Mode!=EMode::Auto && !(Mode==EMode::Once && Failure && !Cooldown))
		{
			Mode=EMode::Off;
			UE_LOG(LogTemp,Display,TEXT("[Agent] %s invalidated stopped %s"),*Label,*LastFeedback);
			return;
		}
		Memory.Failure=MoveTemp(Failure);
		WakeAt=Now+(Cooldown ? 15. : .25*Failures);
		if (Cooldown) Failures=0;
		UE_LOG(LogTemp,Display,TEXT("[Agent] %s invalidated retryIn=%.2f %s"),*Label,WakeAt-Now,*LastFeedback);
	}

	void FAgentBase::RecordAction(EResult Result,const FString& Message,int64 Minute,const TCHAR* Phase,double Now)
	{
		const auto& Step=Reply ? Reply.GetValue() : Current.Steps[Cursor];
		const bool Success=Result==EResult::Completed;
		LastFeedback=Step.Action+(Success ? TEXT(" ✓ ") : TEXT(" × "))+Message;
		Memory.Remember(Minute,LastFeedback);
		Audit::Result(Label,PlanId,Reply ? Traces.Last().Id : 0,Task,Minute,Cursor,Result,LastFeedback,Phase);
		UE_LOG(LogTemp,Display,TEXT("[Agent] %s plan=%llu step=%d/%d task=%lld result=%d %s"),
			*Label,PlanId,Cursor+1,Current.Steps.Num(),Task,int32(Result),*LastFeedback);
		Task=0;

		auto Record=Step.ToJson();
		Record->SetNumberField(TEXT("step"),Cursor+1);
		Record->SetNumberField(TEXT("minute"),Minute);
		Record->SetBoolField(TEXT("immediate"),Reply.IsSet());
		if (Success)
		{
			Record->SetStringField(TEXT("result"),Message);
			CompletedSteps.Add(MakeShared<FJsonValueObject>(Record));
			return;
		}
		Record->SetStringField(TEXT("phase"),Phase);
		Record->SetStringField(TEXT("status"),Result==EResult::Rejected ? TEXT("rejected") :
			Result==EResult::Interrupted ? TEXT("interrupted") : TEXT("failed"));
		Record->SetStringField(TEXT("reason"),Message);
		auto Original=MakeShared<FJsonObject>();
		Original->SetStringField(TEXT("goal"),Current.Goal);
		Original->SetStringField(TEXT("summary"),Current.Summary);
		TArray<TSharedPtr<FJsonValue>> Steps;
		for (const auto& S : Current.Steps) Steps.Add(MakeShared<FJsonValueObject>(S.ToJson()));
		Original->SetArrayField(TEXT("actions"),Steps);
		auto Failure=MakeShared<FJsonObject>();
		Failure->SetObjectField(TEXT("originalPlan"),Original);
		Failure->SetArrayField(TEXT("completedActions"),CompletedSteps);
		Failure->SetObjectField(TEXT("failedAction"),Record);
		Retry(Now,Failure);
	}

	void FAgentBase::EndPlan(const FString& Reason, double Now, bool bRemember, int64 Minute)
	{
		if (bRemember) Memory.Remember(Minute,Reason);
		LastFeedback=Reason;
		if (bRemember) return Retry(Now);
		Failures=0;
		ResetQueue();
		if (Mode!=EMode::Auto) Mode=EMode::Off;
		Trigger=TEXT("idle");
		WakeAt=Now+15.;
	}

	void FAgentBase::ReceivePlan(FString Json, double Now, int64 Minute)
	{
		const uint64 Id=Ticket;
		Ticket=0;
		auto& Call=Traces.Last();
		Call.TotalMs=(Now-SubmittedAt)*1000.;
		Call.Source=InferenceSource;
		Call.State=FDecisionTrace::EState::Invalid;
		if (bImmediate)
		{
			FStep Answer;
			FString Reason;
			if (!FAgentPlan::ParseImmediate(Json,GetImmediateDefinitions(),Answer,&Reason))
			{
				Audit::Decision(Label,Call);
				return EndPlan(TEXT("即时答复无效"),Now,true,Minute);
			}
			UE_LOG(LogTemp,Display,TEXT("[Agent] %s immediate=%llu plan=%llu answer=%s elapsedMs=%.1f"),
				*Label,Id,PlanId,*Answer.Action,(Now-SubmittedAt)*1000.);
			Call.State=FDecisionTrace::EState::Valid;
			Call.Answer=Answer;
			Audit::Decision(Label,Call,nullptr,Reason);
			Reply=MoveTemp(Answer);
			return;
		}
		FAgentPlan Parsed;
		const bool Valid=FAgentPlan::Parse(Json,GetActionDefinitions(),Parsed);
		UE_LOG(LogTemp,Display,TEXT("[Agent] %s response=%llu valid=%d steps=%d elapsedMs=%.1f"),
			*Label,Id,Valid,Parsed.Steps.Num(),(Now-SubmittedAt)*1000.);
		// A bad speculative response must never interrupt an accepted action.
		if (!Valid)
		{
			Audit::Decision(Label,Call);
			if (!Task) EndPlan(TEXT("模型计划无效"),Now,true,Minute);
			return;
		}
		Call.State=FDecisionTrace::EState::Valid;
		Audit::Decision(Label,Call,&Parsed);
		if (Task)
		{
			Next=MoveTemp(Parsed);
			CandidateId=Id;
			return;
		}
		PlanId=Id;
		Current=MoveTemp(Parsed);
		if (Mode==EMode::Preview)
		{
			Mode=EMode::Off;
			LastFeedback=TEXT("仅预览 · ")+Current.Summary;
		}
	}

	bool FAgentBase::OnActionFinished(int64 Serial, EResult Result, const FString& Message, int64 Minute)
	{
		if (!Task || Task!=Serial || Completion) return false;
		Completion=FCompletion{Result,Message.Left(200),Minute};
		return true; // No dispatch from inside an action or storage callback.
	}

	void FAgentBase::Tick(double Now, int64 Minute)
	{
		if (!Enabled()) return;
		LastTick=Now;
		if (Completion)
		{
			const auto Done=MoveTemp(Completion.GetValue());
			Completion.Reset();
			RecordAction(Done.Result,Done.Message,Done.Minute,TEXT("execution"),Now);
			if (Done.Result!=EResult::Completed) return;
			Reply.Reset();
			bImmediate=NeedsImmediateDecision();
			if (bImmediate)
			{
				// Keep the original cursor until the interaction ends. Never promote an older prediction.
				CancelRequest();
				CandidateId=0;
				Next.Reset();
				return;
			}
			const bool Reconsider=Current.Steps[Cursor].bReconsiderAfter;
			if (++Cursor==Current.Steps.Num())
			{
				ArchivePlan();
				Current={};
				Cursor=0;
				PlanId=0;
				Trigger=Reconsider ? TEXT("reconsider") : TEXT("completed");
				if (!Reconsider) Failures=0;
				if (Mode!=EMode::Auto)
				{
					Mode=EMode::Off;
					ReleaseIntent();
				}
				else if (Next)
				{
					PlanId=CandidateId;
					Current=MoveTemp(Next.GetValue());
					Next.Reset();
				}
			}
			return;
		}

		// Accepted actions own their completion. Discard stale requests before consuming their replies.
		if (!Task && (Ticket || PlanId || Memory.Failure || Trigger==TEXT("reconsider")))
		{
			const FString Why=InvalidationReason();
			if (!Why.IsEmpty()) return EndPlan(Why,Now,true,Minute);
			if (ContextKey()!=IntentKey) return EndPlan(TEXT("计划条件已变化"),Now,true,Minute);
		}
		if (Ticket)
		{
			if (bImmediate && Now-SubmittedAt>=5.)
			{
				CancelRequest(true);
				return EndPlan(TEXT("即时答复超时"),Now,true,Minute);
			}
			FString Json;
			if (!Scheduler.Take(Ticket,Json,&InferenceSource,&Traces.Last().ServiceMs)) return;
			ReceivePlan(MoveTemp(Json),Now,Minute);
			if (!Enabled()) return;
		}
		if (Task || Now<WakeAt || !Available() || bDialoguePending) return;
		if (bImmediate && !Reply) return RequestDecision(TEXT("immediate"),Now);
		if (!PlanId)
		{
			if (Mode==EMode::Auto && !NeedsPlan()) { WakeAt=Now+1.; return; }
			return RequestDecision(Trigger,Now);
		}
		if (Current.Steps.IsEmpty()) return EndPlan(Current.Summary,Now,false,Minute);

		const auto& Step=Reply ? Reply.GetValue() : Current.Steps[Cursor];
		const FString Error=ValidateAction(Step);
		if (!Error.IsEmpty()) return RecordAction(EResult::Rejected,Error,Minute,TEXT("validation"),Now);
		Task=ExecuteAction(Step);
		if (!Task) return RecordAction(EResult::Rejected,DispatchFailure(Step),Minute,TEXT("dispatch"),Now);
		UE_LOG(LogTemp,Display,TEXT("[Agent] %s plan=%llu dispatch=%s task=%lld"),*Label,PlanId,*Step.Action,Task);
		if (!bImmediate && Mode==EMode::Auto && Cursor+1==Current.Steps.Num() && !Step.bReconsiderAfter && CanPreplan(Step))
			RequestDecision(TEXT("preplan"),Now);
	}

	FString FAgentBase::Describe() const
	{
		const TCHAR* State=Mode==EMode::Off ? TEXT("关闭") : Mode==EMode::Preview ? TEXT("预览") :
			Mode==EMode::Once ? TEXT("单次") : TEXT("自动");
		return FString::Printf(TEXT("%s · %s%s · 任务 %lld · 请求 %d · %s · %s"),*SelectModel(),State,
			bImmediate ? TEXT(" 即时交互") : Thinking()?TEXT(" 规划中"):TEXT(""),Task,Requests,InferenceSource.IsEmpty() ? TEXT("尚无答复") : *InferenceSource,*LastFeedback);
	}

	FString FAgentBase::DescribePlan() const
	{
		if (!PlanId) return Thinking() ? TEXT("正在规划") : TEXT("暂无计划");
		FString Text=Current.Goal;
		if (bImmediate) Text+=TEXT("（等待即时交互结束）");
		for (int32 I=Cursor; I<Current.Steps.Num(); ++I) Text+=TEXT(" → ")+Current.Steps[I].Action;
		return Text;
	}
}
