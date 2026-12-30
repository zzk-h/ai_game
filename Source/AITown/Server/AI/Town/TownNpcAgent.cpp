#include "Server/AI/Town/TownNpcAgent.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

namespace TownAgent
{
	static FString Rules(const FTownServerRuntime& R)
	{
		const auto& Meals=R.Survival.MealRules;
		return FString::Printf(TEXT("每日第 %d、%d、%d 分钟开餐，零点后至早餐前禁食。每餐一次。启用漏餐处罚时连漏三餐死亡。"
			"fed 表示本餐已吃，survival 表示启用漏餐处罚，missed 是连续漏餐数。"
			"hearts 是生命，power 是当前力量，skill 是当前技巧，stamina 是剩余体力。"
			"canPlant、canFish 分别表示当前是否满足空地、体力和背包空间条件。"
			"播种和撒网各耗 %d 点体力，均无需背包材料，分别在 %lld、%lld 游戏分钟后可收获。"
			"site=-1 指本轮实际分配的地块。"
			"本轮行动仅在餐次开放且尚未进食时可执行。移动由服务端处理，每步执行时校验当前库存和余额。"
			"coins 是金币余额，wheat、fish、bread、brioche 是小麦、鲜鱼、普通面包、高级面包的库存，breadRoom 是还能装下的普通面包数量。"
			"sellWheat、sellFish 是商店收购单价，buyBread 是商店出售普通面包的单价。"
			"buyers 列出收购居民的编号 buyer、姓名 name 和物品 item。询价收到报价时原计划暂停，quote.buyer 是报价人编号。"
			"offer 是当前单价，limit 是可卖数量。最多还价两轮，买家可更新报价、锁价或拒绝。"
			"locked 大于零时只能按锁定数量接受或放弃。询价、还价和放弃均不转移资产。"
			"成交金额为单价乘数量。卖出时减库存、加金币，买入时加库存、减金币。"),
			Meals.Breakfast,Meals.Lunch,Meals.Dinner,TownFarm::StaminaCost,TownFarm::GrowMinutes,TownFarm::FishingMinutes);
	}

	static uint8 Goods(const AgentCore::FStep& Step)
	{
		const auto Item=Step.Params->GetStringField(TEXT("item"));
		return Item==TEXT("Wheat") ? TownFarm::Wheat : Item==TEXT("Fish") ? TownFarm::Fish : TownMeals::Bread;
	}
}

FTownNpcAgent::FTownNpcAgent(FTownServerRuntime& InRuntime, AgentCore::FAgentScheduler& SchedulerRef,
                             const FString& Key, const ATownNpcPawn& NPC, const FTownAgentConfig& Config)
	: FAgentBase(SchedulerRef,Key,Config.Model,Config.Persona,TownAgent::Rules(InRuntime)),
	  R(InRuntime), Id(NPC.Id()), Instance(NPC.Instance())
{
}

ATownNpcPawn* FTownNpcAgent::Actor() const
{
	auto* A=R.NPCs.Find(Id);
	return A && A->Instance()==Instance ? A : nullptr;
}

bool FTownNpcAgent::IsAlive() const
{
	const auto* A=Actor();
	return A && !A->IsDead();
}

bool FTownNpcAgent::Available() const
{
	const auto* A=Actor();
	if (!A || R.Blocked(*A) || R.Actions.Active(Id) || R.Movement.IsMoving(Id)) return false;
	for (const auto& Pair : R.Trade.Sessions)
		if ((Pair.Key==Instance && !OwnsQuote()) || Pair.Value.Buyer==Instance) return false;
	return true;
}

bool FTownNpcAgent::OwnsQuote() const
{
	const auto* Session=R.Trade.Sessions.Find(Instance);
	return Token && Session && Session->Buyer==Buyer && Session->Talk.Bid.Token==Token;
}

void FTownNpcAgent::AvoidFailedBuyer()
{
	AvoidBuyer=Buyer;
	AvoidUntil=FPlatformTime::Seconds()+60.;
}

FString FTownNpcAgent::InvalidationReason() const
{
	if (R.Combat.Busy(Id)) return TEXT("战斗中断计划");
	if (Token && !OwnsQuote()) return TEXT("原报价已失效，重新选择销路");
	return {};
}

void FTownNpcAgent::ReleaseIntent()
{
	if (OwnsQuote()) R.Trade.Close(Instance,TEXT("计划结束，放弃报价"));
	else if (Enabled() && Token) AvoidFailedBuyer();
	Buyer=Token=LastReady=0;
	LastSite=INDEX_NONE;
}

int32 FTownNpcAgent::SiteOf(const AgentCore::FStep& Step) const
{
	const int32 Requested=Step.Params->GetIntegerField(TEXT("site"));
	return Requested==INDEX_NONE ? LastSite : Requested;
}

ATownNpcPawn* FTownNpcAgent::InterestedBuyer(int64 Target,uint8 Item) const
{
	if (Target==Instance || (Target==AvoidBuyer && FPlatformTime::Seconds()<AvoidUntil)) return nullptr;
	auto* B=Cast<ATownNpcPawn>(R.Characters.FindPublic(Target));
	if (!B || B->IsDead()) return nullptr;
	const auto* List=R.Trade.Demands.Find(B->Id());
	return List && List->FindRef(Item).Left>0 ? B : nullptr;
}

int64 FTownNpcAgent::ContextKey() const
{
	return R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes).Id;
}

const TArray<AgentCore::FActionDefinition>& FTownNpcAgent::GetActionDefinitions() const
{
	static const AgentCore::FParameter Count{TEXT("quantity"),{},1,FTownProfile::StackLimit};
	static const AgentCore::FParameter Bread{TEXT("item"),{TEXT("Bread")}};
	static const AgentCore::FParameter Goods{TEXT("item"),{TEXT("Wheat"),TEXT("Fish")}};
	static const AgentCore::FParameter Site{TEXT("site"),{},INDEX_NONE,MAX_int32};
	static const TArray<AgentCore::FActionDefinition> Catalog={
		{TEXT("Plant"),TEXT("自动选空田播种"),{}},
		{TEXT("Fish"),TEXT("自动选空捕鱼点撒网"),{}},
		{TEXT("WaitUntilReady"),TEXT("等待本人指定地块成熟"),{Goods,Site}},
		{TEXT("Harvest"),TEXT("前往本人指定地块收获"),{Goods,Site}},
		{TEXT("Inquire"),TEXT("向 buyers 中对应 buyer 编号的居民询价出售物资，报价由即时动作处理"),{Goods,{TEXT("buyer"),{},1,MAX_int32}}},
		{TEXT("Sell"),TEXT("向商店按标价出售指定数量的物资"),{{TEXT("item"),{TEXT("Wheat"),TEXT("Fish")}},Count}},
		{TEXT("BuyFood"),TEXT("前往商店购买普通面包"),{Bread,Count}},
		{TEXT("Eat"),TEXT("当前餐次吃一份普通面包"),{Bread}}
	};
	return Catalog;
}

const TArray<AgentCore::FActionDefinition>& FTownNpcAgent::GetImmediateDefinitions() const
{
	static const AgentCore::FParameter Count{TEXT("quantity"),{},1,FTownProfile::StackLimit};
	static const TArray<AgentCore::FActionDefinition> Responses={
		{TEXT("CounterOffer"),TEXT("向当前买家还价，每份单价须高于报价"),{Count,{TEXT("ask"),{},1,9999}}},
		{TEXT("Accept"),TEXT("按当前报价成交"),{Count}},
		{TEXT("Decline"),TEXT("放弃当前会话"),{}}
	};
	static const TArray<AgentCore::FActionDefinition> Fixed={Responses[1],Responses[2]};
	if (OwnsQuote() && R.Trade.Sessions.FindChecked(Instance).Talk.Bid.Fixed()) return Fixed;
	return Responses;
}

TSharedPtr<FJsonObject> FTownNpcAgent::CollectEnvironment() const
{
	auto Env=MakeShared<FJsonObject>();
	const auto* A=Actor();
	if (!A) return Env;
	const auto& P=A->Stats();
	const auto Time=R.Calendar.Clock.Now();
	const auto Meal=R.Survival.MealRules.At(Time.TotalMinutes);
	const auto& Prices=R.Trade.ShopPrices;
	Env->SetNumberField(TEXT("minute"),Time.TotalMinutes);
	Env->SetStringField(TEXT("meal"),Meal.Name());
	Env->SetNumberField(TEXT("mealId"),Meal.Id);
	Env->SetNumberField(TEXT("minutesLeft"),Meal.End-Meal.Now);
	Env->SetBoolField(TEXT("fed"),Meal.Id && Meal.Id==P.Meals.Fed);
	Env->SetBoolField(TEXT("survival"),R.Survival.Enabled(*A));
	Env->SetNumberField(TEXT("missed"),P.Meals.Missed);
	Env->SetNumberField(TEXT("hearts"),FMath::Min(P.Hearts,P.MaxHearts-P.Meals.Missed));
	Env->SetNumberField(TEXT("power"),A->GetEffectivePower());
	Env->SetNumberField(TEXT("skill"),A->GetEffectiveSkill());
	Env->SetNumberField(TEXT("stamina"),P.Stamina);
	Env->SetNumberField(TEXT("bonusUntil"),P.Meals.Until);
	Env->SetStringField(TEXT("profession"),P.ProfessionName());
	Env->SetNumberField(TEXT("x"),A->GetActorLocation().X);
	Env->SetNumberField(TEXT("y"),A->GetActorLocation().Y);
	Env->SetNumberField(TEXT("coins"),P.Coins);
	Env->SetNumberField(TEXT("wheat"),P.CountItem(TownFarm::Wheat));
	Env->SetNumberField(TEXT("fish"),P.CountItem(TownFarm::Fish));
	Env->SetNumberField(TEXT("bread"),P.CountItem(TownMeals::Bread));
	Env->SetNumberField(TEXT("brioche"),P.CountItem(TownMeals::Brioche));
	Env->SetNumberField(TEXT("breadRoom"),P.RoomFor(TownMeals::Bread));
	Env->SetNumberField(TEXT("sellWheat"),Prices.Price(false,TownFarm::Wheat));
	Env->SetNumberField(TEXT("sellFish"),Prices.Price(false,TownFarm::Fish));
	Env->SetNumberField(TEXT("buyBread"),Prices.Price(true,TownMeals::Bread));
	TArray<TSharedPtr<FJsonValue>> Owned, Nearby, Buyers;
	// Public NPC identity and interest only. Reservation limits and balances stay private.
	for (int64 OtherId : R.NPCs.Ids)
	{
		const auto* B=R.NPCs.Find(OtherId);
		if (!B || B->Instance()>MAX_int32) continue;
		for (uint8 Item : {TownFarm::Wheat,TownFarm::Fish})
		{
			if (!InterestedBuyer(B->Instance(),Item)) continue;
			auto Entry=MakeShared<FJsonObject>();
			Entry->SetNumberField(TEXT("buyer"),B->Instance());
			Entry->SetStringField(TEXT("name"),B->DisplayName());
			Entry->SetStringField(TEXT("item"),Item==TownFarm::Wheat ? TEXT("Wheat") : TEXT("Fish"));
			Buyers.Add(MakeShared<FJsonValueObject>(Entry));
		}
	}
	Env->SetArrayField(TEXT("buyers"),Buyers);
	if (OwnsQuote())
	{
		const auto& Q=R.Trade.Sessions.FindChecked(Instance).Talk.Bid;
		auto Quote=MakeShared<FJsonObject>();
		Quote->SetNumberField(TEXT("buyer"),Buyer);
		Quote->SetStringField(TEXT("item"),Q.Item==TownFarm::Wheat ? TEXT("Wheat") : TEXT("Fish"));
		Quote->SetNumberField(TEXT("offer"),Q.Offer);
		Quote->SetNumberField(TEXT("rounds"),Q.Rounds);
		Quote->SetNumberField(TEXT("limit"),Q.Limit(P));
		Quote->SetNumberField(TEXT("locked"),Q.LockedCount);
		Quote->SetBoolField(TEXT("canCounter"),!Q.Fixed());
		Env->SetObjectField(TEXT("quote"),Quote);
	}
	bool CanPlant=false,CanFish=false;
	const auto& Beds=R.State().GetBeds();
	for (int32 I=0; I<R.Production.Sites.Num(); ++I)
	{
		const auto& Site=R.Production.Sites[I];
		if (!Beds.IsValidIndex(I)) continue;
		if (Site.State.Stage==ETownSiteStage::Empty && !Beds[I].Roots.IsEmpty() && P.Stamina>=TownFarm::StaminaCost)
		{
			if (Beds[I].bFishing) CanFish=P.RoomFor(TownFarm::Fish)>0;
			else CanPlant=P.RoomFor(TownFarm::Wheat)>0;
		}
		if (Site.Owner!=Id || Site.State.Stage==ETownSiteStage::Working) continue;
		auto Plot=MakeShared<FJsonObject>();
		Plot->SetNumberField(TEXT("site"),I);
		Plot->SetBoolField(TEXT("fishing"),Beds[I].bFishing);
		Plot->SetNumberField(TEXT("readyMinute"),Site.State.ReadyMinute);
		Plot->SetBoolField(TEXT("ready"),Site.State.Stage==ETownSiteStage::Ready);
		Owned.Add(MakeShared<FJsonValueObject>(Plot));
	}
	// Only nearby public identities. Never include a player's account name or another resident's profile.
	for (const auto* Other : R.Characters.Nearby(A->GetActorLocation(),R.State().Duel().Rules.Radius))
	{
		if (Other==A || Nearby.Num()>=12) continue;
		auto View=MakeShared<FJsonObject>();
		View->SetStringField(TEXT("kind"),Other->IsA<ATownNpcPawn>() ? Other->DisplayName() : FString(TEXT("玩家")));
		View->SetNumberField(TEXT("distance"),FMath::RoundToInt(FVector::Dist2D(A->GetActorLocation(),Other->GetActorLocation())));
		Nearby.Add(MakeShared<FJsonValueObject>(View));
	}
	Env->SetBoolField(TEXT("canPlant"),CanPlant);
	Env->SetBoolField(TEXT("canFish"),CanFish);
	Env->SetArrayField(TEXT("ownedSites"),Owned);
	Env->SetArrayField(TEXT("nearby"),Nearby);
	return Env;
}

FString FTownNpcAgent::ValidateAction(const AgentCore::FStep& Step) const
{
	const auto* NPC=Actor();
	if (!NPC) return TEXT("角色已离场");
	const auto& Profile=NPC->Stats();
	const auto Meal=R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
	if (!Meal.Id || Meal.Id==Profile.Meals.Fed) return TEXT("餐次无效或已经进食");
	const bool IsResponse=Step.Action==TEXT("CounterOffer") || Step.Action==TEXT("Accept") || Step.Action==TEXT("Decline");
	if (IsResponse!=OwnsQuote()) return TEXT("必须先处理当前有效报价");
	if (IsResponse)
	{
		if (Step.Action==TEXT("Decline")) return {};
		const auto& Q=R.Trade.Sessions.FindChecked(Instance).Talk.Bid;
		const auto Qty=Step.Params->GetIntegerField(TEXT("quantity"));
		if (Qty>Q.Limit(Profile) || (Q.Fixed() && Qty!=Q.LockedCount)) return TEXT("数量不符合报价");
		if (Step.Action==TEXT("CounterOffer") && (Q.Fixed() || Step.Params->GetIntegerField(TEXT("ask"))<=Q.Offer))
			return TEXT("不允许此次还价");
		return {};
	}
	if (Step.Action==TEXT("Plant") || Step.Action==TEXT("Fish"))
	{
		const uint8 Item=Step.Action==TEXT("Plant") ? TownFarm::Wheat : TownFarm::Fish;
		if (Profile.Stamina<TownFarm::StaminaCost) return TEXT("体力不足");
		if (!Profile.RoomFor(Item)) return TEXT("背包空间不足");
		return {};
	}
	if (Step.Action==TEXT("WaitUntilReady") || Step.Action==TEXT("Harvest"))
	{
		const int32 I=SiteOf(Step);
		const auto& Beds=R.State().GetBeds();
		if (!Beds.IsValidIndex(I) || !R.Production.Sites.IsValidIndex(I)) return TEXT("地块无效");
		const auto& Plot=R.Production.Sites[I];
		const uint8 Item=TownAgent::Goods(Step);
		if (Plot.Owner!=Id || Beds[I].bFishing!=(Item==TownFarm::Fish) ||
			(Plot.State.Stage!=ETownSiteStage::Waiting && Plot.State.Stage!=ETownSiteStage::Ready) ||
			(I==LastSite && LastReady!=Plot.State.ReadyMinute)) return TEXT("地块或归属已变化");
		if (Step.Action==TEXT("Harvest") && Plot.State.Stage!=ETownSiteStage::Ready) return TEXT("尚未成熟");
		if (Step.Action==TEXT("Harvest") && !Profile.RoomFor(Item)) return TEXT("背包空间不足");
		return {};
	}
	if (Step.Action==TEXT("Inquire"))
	{
		const auto Item=TownAgent::Goods(Step);
		if (!Profile.CountItem(Item)) return TEXT("没有该物资");
		if (!InterestedBuyer(Step.Params->GetIntegerField(TEXT("buyer")),Item)) return TEXT("收购居民不可用");
		return {};
	}
	if (Step.Action==TEXT("Eat"))
	{
		auto Copy=Profile;
		if (!R.Survival.Enabled(*NPC)) Copy.Meals.Join(Meal,R.Survival.MealRules);
		return TownMeals::Check(Copy,Meal,TownMeals::Bread,0,Meal.Id);
	}
	const auto& Prices=R.Trade.ShopPrices;
	const auto Item=TownAgent::Goods(Step);
	const bool Buy=Step.Action==TEXT("BuyFood");
	return Prices.Check(Profile,Buy,Item,Step.Params->GetIntegerField(TEXT("quantity")),Prices.Price(Buy,Item));
}

int64 FTownNpcAgent::ExecuteAction(const AgentCore::FStep& Step)
{
	auto* A=Actor();
	if (!A) return 0;
	if (Step.Action==TEXT("Plant")) return R.Actions.Request(*A,ETownWork::Plant);
	if (Step.Action==TEXT("Fish")) return R.Actions.Request(*A,ETownWork::Fish);
	if (Step.Action==TEXT("WaitUntilReady"))
	{
		LastSite=SiteOf(Step);
		LastReady=R.Production.Sites[LastSite].State.ReadyMinute;
		return R.Actions.WaitForSite(*A,LastSite,LastReady,TownAgent::Goods(Step)==TownFarm::Fish);
	}
	if (Step.Action==TEXT("Harvest"))
		return R.Actions.Request(*A,TownAgent::Goods(Step)==TownFarm::Fish ? ETownWork::HarvestFish : ETownWork::HarvestWheat,SiteOf(Step));
	if (Step.Action==TEXT("Inquire"))
	{
		Buyer=Step.Params->GetIntegerField(TEXT("buyer"));
		const auto Item=TownAgent::Goods(Step);
		auto* B=InterestedBuyer(Buyer,Item);
		const auto Serial=B ? R.Actions.Inquire(*A,*B,Item) : 0;
		if (!Serial) AvoidFailedBuyer();
		return Serial;
	}
	if (Step.Action==TEXT("Decline")) return R.Actions.ReplyToBid(*A,Buyer,Token,0,-1);
	if (Step.Action==TEXT("Eat")) return R.Actions.Eat(*A,TownMeals::Bread,0);
	const int32 Count=Step.Params->GetIntegerField(TEXT("quantity"));
	if (Step.Action==TEXT("CounterOffer")) return R.Actions.ReplyToBid(*A,Buyer,Token,Count,Step.Params->GetIntegerField(TEXT("ask")));
	if (Step.Action==TEXT("Accept")) return R.Actions.ReplyToBid(*A,Buyer,Token,Count,0);
	if (Step.Action==TEXT("BuyFood")) return R.Actions.BuyFood(*A,TownMeals::Bread,Count);
	if (Step.Action==TEXT("Sell")) return R.Actions.Sell(*A,TownAgent::Goods(Step),Count,false);
	return 0;
}

FString FTownNpcAgent::DispatchFailure(const AgentCore::FStep& Step) const
{
	if (!Actor()) return TEXT("角色已离场");
	if (Step.Action==TEXT("WaitUntilReady")) return TEXT("等待请求未接取，角色或地块不可用");
	if (Responding()) return TEXT("报价答复未接取，角色或报价不可用");
	// Production requests and orders record their synchronous rejection before returning zero.
	return R.Actions.Describe(Id);
}

bool FTownNpcAgent::NeedsPlan() const
{
	if (!SelectModel().StartsWith(TEXT("DeepSeek/"))) return true;
	const auto* NPC=Actor();
	const auto Meal=ContextKey();
	return NPC && Meal && NPC->Stats().Meals.Fed!=Meal;
}

bool FTownNpcAgent::CanPreplan(const AgentCore::FStep& LastStep) const
{
	return LastStep.Action==TEXT("Eat") && SelectModel().StartsWith(TEXT("Mock/")); // Avoid a paid prediction of an idle meal.
}

void FTownNpcAgent::CancelAction(int64 Serial)
{
	if (auto* A=Actor(); A && R.Actions.Owns(Id,Serial)) R.Actions.Cancel(*A);
}

void FTownNpcAgent::Receipt(const FTownWorkReceipt& Work)
{
	using AgentCore::EResult;
	if (Work.Instance!=Instance || Work.Id!=Id) return;
	const auto Status=Work.Result==ETownWorkResult::Completed ? EResult::Completed :
		Work.Result==ETownWorkResult::Interrupted ? EResult::Interrupted :
		Work.Result==ETownWorkResult::Rejected ? EResult::Rejected : EResult::Failed;
	const FString Detail=Work.Site==INDEX_NONE || Work.Action==ETownWork::WaitUntilReady ? Work.Message : FString::Printf(TEXT("#%d %s"),Work.Site,*Work.Message);
	if (!OnActionFinished(Work.Serial,Status,Detail,R.Calendar.Clock.Now().TotalMinutes)) return;
	if (Status==EResult::Completed && (Work.Action==ETownWork::Plant || Work.Action==ETownWork::Fish))
	{
		LastSite=Work.Site;
		LastReady=R.Production.Sites[LastSite].State.ReadyMinute;
	}
	if (Work.Action==ETownWork::Inquire || Work.Action==ETownWork::CounterOffer)
	{
		const auto* Session=R.Trade.Sessions.Find(Instance);
		if (Status==EResult::Completed && Session && Session->Buyer==Buyer) Token=Session->Talk.Bid.Token;
		else AvoidFailedBuyer();
	}
	if (Work.Action==ETownWork::Accept || Work.Action==ETownWork::Decline)
	{
		if (Work.Action==ETownWork::Decline || Status!=EResult::Completed) AvoidFailedBuyer();
		if (Status==EResult::Completed) Buyer=Token=0;
	}
	if (const auto* A=Actor())
		UE_LOG(LogTemp,Display,TEXT("[AgentReceipt] id=%lld serial=%lld outcome=%d coins=%d wheat=%d fish=%d bread=%d fed=%lld rev=%lld"),
			Id,Work.Serial,int32(Work.Result),A->Stats().Coins,A->Stats().CountItem(1),A->Stats().CountItem(2),
			A->Stats().CountItem(3),A->Stats().Meals.Fed,A->Version());
}

FString FTownNpcAgent::Sense() const
{
	const auto Env=CollectEnvironment();
	if (!Actor()) return TEXT("角色已离场");
	return FString::Printf(TEXT("%s · %s%s · 体力 %d · %d 金 · 麦 %d 鱼 %d 面包 %d · 田网 %d · 附近 %d 人"),
		*Env->GetStringField(TEXT("profession")),*Env->GetStringField(TEXT("meal")),
		Env->GetBoolField(TEXT("fed")) ? TEXT("已吃") : TEXT("未吃"),Env->GetIntegerField(TEXT("stamina")),
		Env->GetIntegerField(TEXT("coins")),Env->GetIntegerField(TEXT("wheat")),Env->GetIntegerField(TEXT("fish")),
		Env->GetIntegerField(TEXT("bread")),Env->GetArrayField(TEXT("ownedSites")).Num(),Env->GetArrayField(TEXT("nearby")).Num());
}

FString FTownNpcAgent::Recent() const
{
	const auto& Past=GetMemory().History;
	TArray<FString> Lines;
	for (int32 I=FMath::Max(0,Past.Num()-3); I<Past.Num(); ++I)
	{
		const FTownTime Time{Past[I].Minute};
		Lines.Add(FString::Printf(TEXT("第%lld天 %02d:%02d %s"),Time.Day(),Time.Hour(),Time.Minute(),*Past[I].Detail));
	}
	return Lines.IsEmpty() ? FString(TEXT("暂无经历")) : FString::Join(Lines,TEXT("\n"));
}
