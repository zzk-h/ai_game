#pragma once

#include "Server/AI/Core/AgentPlan.h"

namespace AgentCore
{
	class FAgentScheduler;
	enum class EMode : uint8 { Off, Preview, Once, Auto };
	enum class EResult : uint8 { Completed, Rejected, Interrupted, Failed };

	// Diagnostic data is never inserted into the prompt or used as an executable queue.
	struct FDecisionTrace
	{
		uint64 Id=0, Parent=0;
		FString Model, Trigger, Source;
		double Submitted=0., TotalMs=0., ServiceMs=0.;
		enum class EState : uint8 { Pending, Valid, Invalid, Cancelled, TimedOut };
		EState State=EState::Pending;
		TOptional<FStep> Answer;
	};

	struct FPlanView
	{
		const FAgentPlan& Plan;
		const TOptional<FAgentPlan>& Candidate;
		uint64 Id;
		int32 Cursor;
		EMode Mode;
		bool bArchived;
	};

	class FAgentBase
	{
	public:
		FAgentBase(FAgentScheduler& InScheduler, FString InLabel, FString InModel, FString InPersona, FString InRules);
		virtual ~FAgentBase() = default;
		bool Start(EMode NewMode);
		void Replan();
		void Stop();
		void Tick(double Now, int64 Minute);
		bool OnActionFinished(int64 Serial, EResult Result, const FString& Message, int64 Minute);

		bool Enabled() const { return Mode!=EMode::Off; }
		bool Thinking() const { return Ticket!=0; }
		bool Responding() const { return bImmediate; }
		void SetDialoguePending(bool Pending) { bDialoguePending=Pending; }
		bool HasCandidate() const { return Next.IsSet(); }
		int64 Executing() const { return Task; }
		int32 RequestCount() const { return Requests; }
		const FAgentMemory& GetMemory() const { return Memory; }
		const TArray<FDecisionTrace>& Calls() const { return Traces; }
		FPlanView InspectPlan() const
		{
			return PlanId ? FPlanView{Current,Next,PlanId,Cursor,Mode,false} :
				FPlanView{Archived,Next,ArchivedId,ArchivedCursor,Mode,true};
		}
		const FString& Feedback() const { return LastFeedback; }
		FString Describe() const;
		FString DescribePlan() const;
		virtual FString SelectModel() const { return Model; }
		bool SetModel(const FString& Name);
		const FString& LastSource() const { return InferenceSource; }

	protected:
		virtual TSharedPtr<FJsonObject> CollectEnvironment() const = 0;
		virtual const TArray<FActionDefinition>& GetActionDefinitions() const = 0;
		virtual bool NeedsImmediateDecision() const { return false; }
		virtual const TArray<FActionDefinition>& GetImmediateDefinitions() const
		{
			static const TArray<FActionDefinition> Empty;
			return Empty;
		}
		virtual bool Available() const = 0;
		virtual bool NeedsPlan() const { return true; }
		virtual FString ValidateAction(const FStep& Step) const = 0;
		virtual int64 ExecuteAction(const FStep& Step) = 0;
		virtual FString DispatchFailure(const FStep&) const { return TEXT("行动未接取"); }
		virtual void CancelAction(int64 Serial) = 0;
		// Domain-specific boundary invalidating the entire intent, independent of asset revisions.
		virtual int64 ContextKey() const { return 0; }
		virtual FString InvalidationReason() const { return {}; }
		virtual void ReleaseIntent() {}
		virtual bool CanPreplan(const FStep& LastStep) const { return true; }

	private:
		void RequestDecision(const FString& Reason, double Now);
		void ResetQueue();
		void ArchivePlan();
		void CancelRequest(bool bTimedOut=false);
		void Retry(double Now,TSharedPtr<FJsonObject> Failure={});
		void RecordAction(EResult Result,const FString& Message,int64 Minute,const TCHAR* Phase,double Now);
		void EndPlan(const FString& Reason, double Now, bool bRemember, int64 Minute);
		void ReceivePlan(FString Json, double Now, int64 Minute);

		FAgentScheduler& Scheduler;
		FString Label, Model;
		FAgentMemory Memory;
		EMode Mode=EMode::Off;
		FAgentPlan Current, Archived;
		uint64 ArchivedId=0;
		int32 ArchivedCursor=0;
		double LastTick=0.;
		TArray<FDecisionTrace> Traces;
		TOptional<FAgentPlan> Next;
		bool bImmediate=false, bDialoguePending=false;
		TOptional<FStep> Reply;
		TArray<TSharedPtr<FJsonValue>> CompletedSteps;
		int32 Cursor=0, Requests=0, Failures=0;
		int64 Task=0, IntentKey=0;
		uint64 Ticket=0, PlanId=0, CandidateId=0;
		double WakeAt=0, SubmittedAt=0;
		FString LastFeedback, Trigger, InferenceSource;
		struct FCompletion { EResult Result; FString Message; int64 Minute; };
		TOptional<FCompletion> Completion;
	};
}
