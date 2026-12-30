#include "Server/AI/Town/TownMockDecisions.h"
#include "Server/AI/Town/TownDialogue.h"
#include "Serialization/JsonSerializer.h"

namespace TownAgent
{
	// Only the serialized observation is accessible here, including the visible bid.
	static FString Bargain(const FJsonObject& Env)
	{
		const TSharedPtr<FJsonObject>* Quote=nullptr;
		if (!Env.TryGetObjectField(TEXT("quote"),Quote)) return {};
		const auto& Q=**Quote;
		const int32 Offer=Q.GetIntegerField(TEXT("offer"));
		const int32 Rounds=Q.GetIntegerField(TEXT("rounds"));
		const int32 Locked=Q.GetIntegerField(TEXT("locked"));
		const int32 Unit=Env.GetIntegerField(Q.GetStringField(TEXT("item"))==TEXT("Fish") ? TEXT("sellFish") : TEXT("sellWheat"));
		if (Q.GetIntegerField(TEXT("limit"))<FMath::Max(1,Locked) || Offer<Unit)
			return TEXT(R"({"action":"Decline","params":{}})");
		if (!Locked && Rounds<2 && Offer<9999)
		{
			const int32 Ask=FMath::Min(9999,Offer+(Rounds==0 ? 4 : 1));
			return FString::Printf(TEXT(R"({"action":"CounterOffer","params":{"quantity":1,"ask":%d}})"),Ask);
		}
		return FString::Printf(TEXT(R"({"action":"Accept","params":{"quantity":%d}})"),FMath::Max(1,Locked));
	}

	static FString Plan(const TArray<FString>& Steps)
	{
		return FString::Printf(TEXT(R"({"goal":"完成本餐","summary":"用现有食物或靠生产交易筹集餐费","actions":[%s]})"),
			*FString::Join(Steps,TEXT(",")));
	}

	static bool Produce(const FJsonObject& E,bool& Fish,TArray<FString>& Steps)
	{
		int32 Site=INDEX_NONE;
		bool Ready=false;
		for (const auto& Value : E.GetArrayField(TEXT("ownedSites")))
		{
			const auto Plot=Value->AsObject();
			const bool Fishing=Plot->GetBoolField(TEXT("fishing"));
			const bool Ripe=Plot->GetBoolField(TEXT("ready"));
			if (Site!=INDEX_NONE && (Ready!=Ripe ? !Ripe : Fishing!=Fish)) continue;
			Ready=Ripe;
			Site=Plot->GetIntegerField(TEXT("site"));
			Fish=Fishing;
		}
		if (Site==INDEX_NONE)
		{
			const bool CanPlant=E.GetBoolField(TEXT("canPlant")), CanFish=E.GetBoolField(TEXT("canFish"));
			if (!CanPlant && !CanFish) return false;
			Fish=CanFish && (Fish || !CanPlant);
			Steps.Add(Fish ? TEXT(R"({"action":"Fish","params":{}})") : TEXT(R"({"action":"Plant","params":{}})"));
		}
		const auto Args=FString::Printf(TEXT(R"({"item":"%s","site":%d})"),Fish ? TEXT("Fish") : TEXT("Wheat"),Site);
		if (!Ready) Steps.Add(FString::Printf(TEXT(R"({"action":"WaitUntilReady","params":%s})"),*Args));
		Steps.Add(FString::Printf(TEXT(R"({"action":"Harvest","params":%s})"),*Args));
		return true;
	}

	FString MockDecision(const AgentCore::FModelRequest& Request)
	{
		if (Request.bDialogue) return TownTalk::Local(Request.Context);
		TSharedPtr<FJsonObject> Context;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Request.Context),Context) || !Context) return {};
		const TSharedPtr<FJsonObject>* Env=nullptr;
		if (!Context->TryGetObjectField(TEXT("environment"),Env)) return {};
		const auto& E=**Env;
		if (Request.bImmediate) return Bargain(E);
		const FString Wait=TEXT(R"({"goal":"等待下一次机会","summary":"暂无可执行的用餐步骤","actions":[]})");
		if (!E.GetIntegerField(TEXT("mealId")) || E.GetBoolField(TEXT("fed")) ||
			!Context->GetArrayField(TEXT("remaining")).IsEmpty()) return Wait;

		TArray<FString> Steps;
		if (!E.GetIntegerField(TEXT("bread")))
		{
			const int32 Price=E.GetIntegerField(TEXT("buyBread"));
			if (Price<=0) return Wait;
			int32 Needed=Price-E.GetIntegerField(TEXT("coins"));
			bool Room=E.GetIntegerField(TEXT("breadRoom"))>0;
			bool Fish=Request.Model==TEXT("Mock/FishFirst");
			int32 WheatCount=E.GetIntegerField(TEXT("wheat")), FishCount=E.GetIntegerField(TEXT("fish"));
			if (Needed>0 && !WheatCount && !FishCount)
			{
				if (!Produce(E,Fish,Steps)) return Wait;
				if (Fish) ++FishCount;
				else ++WheatCount;
			}
			// The next steps assume only the shop price. Recheck actual proceeds before buying.
			for (bool UseFish : {Fish,!Fish})
			{
				const int32 Count=UseFish ? FishCount : WheatCount;
				const int32 Unit=E.GetIntegerField(UseFish ? TEXT("sellFish") : TEXT("sellWheat"));
				if (Needed<=0 || Count<=0 || Unit<=0) continue;
				const TCHAR* Item=UseFish ? TEXT("Fish") : TEXT("Wheat");
				const int32 N=FMath::Min((Needed+Unit-1)/Unit,Count);
				int32 Buyer=0;
				if (N==1)
					for (const auto& Entry : E.GetArrayField(TEXT("buyers")))
					{
						const auto Demand=Entry->AsObject();
						if (Demand->GetStringField(TEXT("item"))!=Item) continue;
						Buyer=Demand->GetIntegerField(TEXT("buyer"));
						break;
					}
				if (Buyer) Steps.Add(FString::Printf(TEXT(R"({"action":"Inquire","params":{"item":"%s","buyer":%d}})"),Item,Buyer));
				else Steps.Add(FString::Printf(TEXT(R"({"action":"Sell","params":{"item":"%s","quantity":%d}})"),Item,N));
				Needed-=N*Unit;
				Room|=N==Count;
			}
			if (Needed>0 || !Room)
			{
				if (Steps.IsEmpty()) return Wait;
				Steps.Last().LeftChopInline(1);
				Steps.Last()+=TEXT(R"(,"reconsiderAfter":true})");
				return Plan(Steps);
			}
			Steps.Add(TEXT(R"({"action":"BuyFood","params":{"item":"Bread","quantity":1}})"));
		}
		Steps.Add(TEXT(R"({"action":"Eat","params":{"item":"Bread"}})"));
		return Plan(Steps);
	}
}
