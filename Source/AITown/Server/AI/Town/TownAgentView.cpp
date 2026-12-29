#include "Shared/Network/TownAgentView.h"
#include "Server/AI/Town/TownNpcAgent.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"

namespace TownAgentView
{
	using namespace AgentCore;
	using EStatus=FDecisionTrace::EState;

	static FString Clock(int64 Minute)
	{
		const FTownTime T{Minute};
		return FString::Printf(TEXT("第%lld天 %02d:%02d"),T.Day(),T.Hour(),T.Minute());
	}

	static const TCHAR* Goods(const FString& Item)
	{
		if (Item==TEXT("Wheat")) return TEXT("小麦");
		if (Item==TEXT("Fish")) return TEXT("鲜鱼");
		return TEXT("面包");
	}

	static FString Action(const FString& Name)
	{
		static const TMap<FString,FString> Names={
			{TEXT("Plant"),TEXT("播种")},{TEXT("Fish"),TEXT("撒网")},{TEXT("WaitUntilReady"),TEXT("等待成熟")},
			{TEXT("Harvest"),TEXT("收获")},{TEXT("Inquire"),TEXT("询价")},{TEXT("Sell"),TEXT("出售")},
			{TEXT("BuyFood"),TEXT("购买")},{TEXT("Eat"),TEXT("进食")},{TEXT("CounterOffer"),TEXT("还价")},
			{TEXT("Accept"),TEXT("接受报价")},{TEXT("Decline"),TEXT("放弃交易")}};
		const auto* Found=Names.Find(Name);
		return Found ? *Found : Name;
	}

	static FString DescribeStep(const FStep& Step)
	{
		FString Text=Action(Step.Action);
		FString Item;
		int32 N=0;
		if (Step.Params->TryGetStringField(TEXT("item"),Item)) Text+=FString(TEXT("  "))+Goods(Item);
		if (Step.Params->TryGetNumberField(TEXT("quantity"),N)) Text+=FString::Printf(TEXT(" × %d"),N);
		if (Step.Params->TryGetNumberField(TEXT("site"),N)) Text+=N<0 ? FString(TEXT(" · 本轮地块")) : FString::Printf(TEXT(" · 地块 #%d"),N);
		if (Step.Params->TryGetNumberField(TEXT("buyer"),N)) Text+=FString::Printf(TEXT(" · 买家 #%d"),N);
		if (Step.Params->TryGetNumberField(TEXT("ask"),N)) Text+=FString::Printf(TEXT(" · %d 金/份"),N);
		if (Step.bReconsiderAfter) Text+=TEXT(" · 随后重排");
		return Text;
	}

	static FString Receipt(const FString& Message)
	{
		FString Verb,Detail;
		if (Message.Split(TEXT(" ✓ "),&Verb,&Detail)) return Action(Verb)+TEXT("成功  ·  ")+Detail;
		if (Message.Split(TEXT(" × "),&Verb,&Detail)) return Action(Verb)+TEXT("失败  ·  ")+Detail;
		return Message;
	}

	static FString Quote(const FJsonObject& Env)
	{
		const TSharedPtr<FJsonObject>* Obj=nullptr;
		if (!Env.TryGetObjectField(TEXT("quote"),Obj)) return {};
		const auto& Q=**Obj;
		return FString::Printf(TEXT("%s %d 金/份   第 %d 轮   可售 %d 份   %s"),
			Goods(Q.GetStringField(TEXT("item"))),Q.GetIntegerField(TEXT("offer")),Q.GetIntegerField(TEXT("rounds"))+1,
			Q.GetIntegerField(TEXT("limit")),Q.GetBoolField(TEXT("canCounter")) ? TEXT("可还价") : TEXT("已锁价"));
	}

	static FString Environment(const FJsonObject& Env)
	{
		auto N=[&](const TCHAR* Key){return Env.GetIntegerField(Key);};
		auto B=[&](const TCHAR* Key){return Env.GetBoolField(Key);};
		FString Text=FString::Printf(TEXT("%s    %s    %s%s  ·  余 %d 分钟\n生命 %d   体力 %d   力量 %d   技巧 %d   漏餐 %d 次\n")
			TEXT("金币 %d   小麦 %d   鲜鱼 %d   面包 %d   高级面包 %d\n商店收麦 %d 金   收鱼 %d 金   面包 %d 金\n")
			TEXT("位置 (%lld, %lld)   %s播种   %s撒网   生存结算%s"),
			*Clock(int64(Env.GetNumberField(TEXT("minute")))),*Env.GetStringField(TEXT("profession")),*Env.GetStringField(TEXT("meal")),
			B(TEXT("fed")) ? TEXT("已吃") : TEXT("未吃"),N(TEXT("minutesLeft")),N(TEXT("hearts")),N(TEXT("stamina")),
			N(TEXT("power")),N(TEXT("skill")),N(TEXT("missed")),N(TEXT("coins")),N(TEXT("wheat")),N(TEXT("fish")),
			N(TEXT("bread")),N(TEXT("brioche")),N(TEXT("sellWheat")),N(TEXT("sellFish")),N(TEXT("buyBread")),
			FMath::RoundToInt(Env.GetNumberField(TEXT("x"))),FMath::RoundToInt(Env.GetNumberField(TEXT("y"))),
			B(TEXT("canPlant"))?TEXT("可"):TEXT("不可"),B(TEXT("canFish"))?TEXT("可"):TEXT("不可"),B(TEXT("survival"))?TEXT("开"):TEXT("关"));
		if (Env.GetNumberField(TEXT("bonusUntil"))>Env.GetNumberField(TEXT("minute")))
			Text+=TEXT("\n餐食加成至  ")+Clock(int64(Env.GetNumberField(TEXT("bonusUntil"))));
		const auto& Sites=Env.GetArrayField(TEXT("ownedSites"));
		if (!Sites.Num()) Text+=TEXT("\n田网   暂无");
		for (const auto& Entry : Sites)
		{
			const auto& S=*Entry->AsObject();
			Text+=FString::Printf(TEXT("\n%s #%d   %s"),S.GetBoolField(TEXT("fishing"))?TEXT("鱼网"):TEXT("农田"),S.GetIntegerField(TEXT("site")),
				S.GetBoolField(TEXT("ready")) ? TEXT("可收获") : *(Clock(int64(S.GetNumberField(TEXT("readyMinute"))))+TEXT(" 成熟")));
		}
		Text+=TEXT("\n附近  ");
		if (Env.GetArrayField(TEXT("nearby")).IsEmpty()) Text+=TEXT(" 暂无人");
		for (const auto& Entry : Env.GetArrayField(TEXT("nearby")))
		{
			const auto& P=*Entry->AsObject();
			Text+=FString::Printf(TEXT(" %s %.1f 米  "),*P.GetStringField(TEXT("kind")),P.GetNumberField(TEXT("distance"))/100.);
		}
		Text+=TEXT("\n收购  ");
		if (Env.GetArrayField(TEXT("buyers")).IsEmpty()) Text+=TEXT(" 暂无需求");
		for (const auto& Entry : Env.GetArrayField(TEXT("buyers")))
		{
			const auto& P=*Entry->AsObject();
			Text+=FString::Printf(TEXT(" #%d %s  "),P.GetIntegerField(TEXT("buyer")),Goods(P.GetStringField(TEXT("item"))));
		}
		const auto Bid=Quote(Env);
		if (!Bid.IsEmpty()) Text+=TEXT("\n报价   ")+Bid;
		return Text.Left(4096);
	}

	static FString Elapsed(const FDecisionTrace& C,double Now)
	{
		if (C.State==EStatus::Pending) return FString::Printf(TEXT("等待 %.1f 秒"),Now-C.Submitted);
		if (C.State==EStatus::Cancelled || C.State==EStatus::TimedOut)
			return FString::Printf(TEXT("%s %.0f ms"),C.State==EStatus::TimedOut?TEXT("超时"):TEXT("取消"),C.TotalMs);
		return FString::Printf(TEXT("%.0f ms"),C.ServiceMs);
	}

	static void DescribeCalls(FTownAgentView& V,const FAgentBase& Agent,double Now)
	{
		const auto& Calls=Agent.Calls();
		FString PlanTime,InstantTime;
		for (int32 I=Calls.Num()-1; I>=0; --I)
		{
			const auto& C=Calls[I];
			const bool Immediate=C.Trigger==TEXT("immediate");
			const TCHAR* Kind=Immediate?TEXT("即时"):C.Trigger==TEXT("preplan")?TEXT("预排"):TEXT("计划");
			const FString Time=Elapsed(C,Now);
			const FString Source=C.Source.IsEmpty() ? C.Model : C.Source;
			if (Immediate && InstantTime.IsEmpty())
			{
				InstantTime=Time;
				V.Instant=FString::Printf(TEXT("计划 #%llu   %s   %s"),C.Parent,*Source,*Time);
				if (C.Answer) V.Instant+=TEXT("\n")+DescribeStep(C.Answer.GetValue());
				else if (C.State==EStatus::Invalid) V.Instant+=TEXT("\n答复无效");
				if (I==Calls.Num()-1 && Agent.GetMemory().Environment)
				{
					const FString Bid=Quote(*Agent.GetMemory().Environment);
					if (!Bid.IsEmpty()) V.Instant+=TEXT("\n当时报价   ")+Bid;
				}
			}
			if (!Immediate && PlanTime.IsEmpty()) PlanTime=C.Trigger==TEXT("preplan") ? FString(TEXT("预排 "))+Time : Time;
			if (I!=Calls.Num()-1) V.Calls+=TEXT("\n\n");
			V.Calls+=FString::Printf(TEXT("#%llu   %s   %s   %s"),C.Id,Kind,*C.Model,*Time);
			if (!C.Source.IsEmpty())
				V.Calls+=FString::Printf(TEXT("\n%s  ·  %s  ·  总计 %.0f ms"),*C.Source,C.State==EStatus::Valid?TEXT("通过"):TEXT("无效"),C.TotalMs);
			if (C.Answer) V.Calls+=TEXT("\n")+DescribeStep(C.Answer.GetValue());
		}
		if (V.Calls.IsEmpty()) V.Calls=TEXT("尚未请求模型");
		if (V.Instant.IsEmpty()) V.Instant=Agent.Responding() ? TEXT("原计划暂停，等待即时答复") : TEXT("暂无即时交互");
		if (Agent.Responding()) V.Instant=TEXT("原计划暂停  ·  处理中\n")+V.Instant;
		V.Timing=FString::Printf(TEXT("计划   %s      即时   %s"),PlanTime.IsEmpty()?TEXT("—"):*PlanTime,InstantTime.IsEmpty()?TEXT("—"):*InstantTime);
	}
}

void FTownNpcAgent::BuildView(FTownAgentView& Out,double Now) const
{
	using namespace TownAgentView;
	using AgentCore::EMode;
	FTownAgentView V;
	if (!Actor()) { Out={}; return; }
	const auto P=InspectPlan();
	const auto& M=GetMemory();
	V.Id=Id;
	V.Model=SelectModel();
	V.bEnabled=Enabled();
	V.bResponding=Responding();
	V.Requests=RequestCount();
	V.Rules=M.Rules;
	V.Persona=M.Persona;
	V.Environment=Environment(*CollectEnvironment());
	for (const auto& Event : M.History)
	{
		if (!V.History.IsEmpty()) V.History+=TEXT("\n\n");
		V.History+=Clock(Event.Minute)+TEXT("    ")+TownAgentView::Receipt(Event.Detail);
	}
	if (V.History.IsEmpty()) V.History=TEXT("尚无经历");
	V.Feedback=Feedback().IsEmpty() ? FString(TEXT("等待第一条执行反馈")) : TownAgentView::Receipt(Feedback());
	V.State=P.Mode==EMode::Auto ? TEXT("自动") : P.Mode==EMode::Once ? TEXT("单次") : P.Mode==EMode::Preview ? TEXT("预览") : TEXT("已关闭");
	if (Responding()) V.State+=TEXT(" · 议价中");
	else if (Thinking()) V.State+=Executing()?TEXT(" · 预规划中"):TEXT(" · 规划中");
	else if (Executing()) V.State+=FString::Printf(TEXT(" · 任务 #%lld"),Executing());
	V.bCompleted=P.Id && P.bArchived && P.Cursor==P.Plan.Steps.Num();
	if (P.Id)
	{
		const TCHAR* Status=P.bArchived ? (V.bCompleted ? TEXT("最近完成") : TEXT("已中断")) :
			!Enabled()?TEXT("仅预览"):Responding()?TEXT("暂挂"):TEXT("当前计划");
		V.Plan=FString::Printf(TEXT("%s  #%llu     %d / %d 步"),Status,P.Id,P.Cursor,P.Plan.Steps.Num());
		V.Goal=P.Plan.Goal;
		V.Summary=P.Plan.Summary;
		if (!P.bArchived && Enabled()) V.ActiveStep=P.Cursor;
		for (int32 I=0; I<P.Plan.Steps.Num(); ++I)
		{
			const TCHAR* Tag=I<P.Cursor ? TEXT("完成") : P.bArchived ? TEXT("终止") : !Enabled() ? TEXT("预览") :
				I!=P.Cursor ? TEXT("待办") : Responding() ? TEXT("交互") : Executing() ? TEXT("执行") : TEXT("待发");
			V.Steps.Add(FString::Printf(TEXT("%02d    %s      %s"),I+1,Tag,*DescribeStep(P.Plan.Steps[I])));
		}
	}
	else V.Plan=Thinking()?TEXT("等待模型返回计划"):TEXT("暂无计划");
	if (P.Candidate)
	{
		V.Candidate=TEXT("候选计划  ·  ")+P.Candidate->Goal;
		for (const auto& Step : P.Candidate->Steps) V.Candidate+=TEXT("\n")+DescribeStep(Step);
	}
	DescribeCalls(V,*this,Now);
	Out=MoveTemp(V);
}
