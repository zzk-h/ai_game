#include "Shared/Rules/TownMeals.h"
#include "Shared/Data/TownProfile.h"
#include "Misc/ConfigCacheIni.h"
#include "Serialization/JsonSerializer.h"

FString TownMeals::Time(int64 Minutes)
{
	return FString::Printf(TEXT("%02d:%02d"),int32(Minutes/60%24),int32(Minutes%60));
}

const TCHAR* FTownMealWindow::Name() const
{
	return Index==0?TEXT("早餐"):Index==1?TEXT("午餐"):Index==2?TEXT("晚餐"):TEXT("夜间");
}

FString FTownMealWindow::EndText() const { return TownMeals::Time(End); }
FString FTownMealWindow::NextText() const
{
	return (Next/1440>Now/1440 ? FString(TEXT("明早 ")) : FString())+TownMeals::Time(Next);
}

void FTownMealRules::Load()
{
	auto Read=[](const TCHAR* Key,int32& Value){GConfig->GetInt(TEXT("TownMeals"),Key,Value,GGameIni);};
	Read(TEXT("Breakfast"),Breakfast);
	Read(TEXT("Lunch"),Lunch);
	Read(TEXT("Dinner"),Dinner);
	Read(TEXT("WarningMinutes"),WarningMinutes);
	Read(TEXT("NewcomerMinutes"),NewcomerMinutes);
	Read(TEXT("PenaltyPerMiss"),PenaltyPerMiss);
	Read(TEXT("BriocheBonus"),BriocheBonus);
	if (Breakfast<1 || Breakfast>=Lunch || Lunch>=Dinner || Dinner>=1440 ||
		WarningMinutes<1 || WarningMinutes>=1440 || NewcomerMinutes<0 || NewcomerMinutes>=1440 ||
		PenaltyPerMiss<1 || PenaltyPerMiss>20 || BriocheBonus<1 || BriocheBonus>20)
	{
		UE_LOG(LogTemp,Warning,TEXT("[Meals] Invalid TownMeals section, using default rules"));
		*this=FTownMealRules{};
	}
}

FTownMealWindow FTownMealRules::At(int64 Minutes) const
{
	FTownMealWindow W;
	if (Minutes<0) return W;
	W.Now=Minutes;
	const int64 Day=Minutes/1440, Start=Day*1440;
	const int32 M=int32(Minutes%1440);
	W.Index=M<Breakfast?-1:M<Lunch?0:M<Dinner?1:2;
	W.Closed=Day*3+FMath::Max(0,W.Index);
	if (W.Index>=0) W.Id=W.Closed+1;
	W.End=Start+(W.Index<0?Breakfast:W.Index==0?Lunch:W.Index==1?Dinner:1440);
	W.Next=W.End+(W.Index==2?Breakfast:0);
	return W;
}

bool FTownMeals::Valid() const
{
	return Through>=-1 && Fed>=0 && Grace>=0 && Missed>=0 && Missed<=3 && Bonus<=2 &&
		((Bonus==0 && Until==0) || (Bonus!=0 && Until>0 && Missed==0));
}

bool FTownMeals::Join(const FTownMealWindow& W,const FTownMealRules& Rules)
{
	// Offline time advances the settlement cursor but never increases the streak.
	const bool First=Through<0;
	if (First && W.Id && W.End-W.Now<Rules.NewcomerMinutes) Grace=W.Id;
	const bool Changed=Due(W);
	Through=FMath::Max(Through,W.Closed);
	if (Until<=W.Now) { Bonus=0; Until=0; }
	return Changed;
}

bool FTownMeals::Settle(const FTownMealWindow& W)
{
	if (!Due(W)) return false;
	if (Bonus && W.Now>=Until) { Bonus=0; Until=0; }
	while (Through<W.Closed && !Dead())
	{
		++Through;
		if (Through!=Fed && Through!=Grace) ++Missed;
	}
	Through=W.Closed;
	return true;
}

int32 FTownMeals::Effective(int32 Base,uint8 Attribute,const FTownMealRules& Rules,int64 Now) const
{
	const int32 Extra=Bonus==Attribute && Now<Until ? Rules.BriocheBonus : 0;
	return FMath::Clamp(Base+Extra-Missed*Rules.PenaltyPerMiss,1,FTownProfile::MaxAttribute);
}

FString FTownMeals::Encode() const
{
	// Versioned numeric tuple only. Persisted in the same row as the inventory.
	return FString::Printf(TEXT("[1,%lld,%lld,%lld,%d,%d,%lld]"),Through,Fed,Grace,Missed,Bonus,Until);
}

bool FTownMeals::Decode(const FString& Data)
{
	TArray<TSharedPtr<FJsonValue>> A;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data),A) || A.Num()!=7) return false;
	int64 V[7];
	for (int32 I=0;I<7;++I)
	{
		double N=0;
		if (A[I]->Type!=EJson::Number || !A[I]->TryGetNumber(N) || N< -1 || N>1.e12 || N!=int64(N)) return false;
		V[I]=int64(N);
	}
	if (V[0]!=1 || V[4]>3 || V[5]<0 || V[5]>2) return false;
	Through=V[1]; Fed=V[2]; Grace=V[3]; Missed=int32(V[4]); Bonus=uint8(V[5]); Until=V[6];
	return Valid();
}

FString TownMeals::Check(const FTownProfile& P,const FTownMealWindow& W,uint8 Item,uint8 Choice,int64 Expected)
{
	if (P.Meals.Dead()) return TEXT("本次生存已结束");
	if (!W.Id) return TEXT("未到早餐时间");
	if (W.Id!=Expected) return TEXT("餐次已切换，请重新选择");
	if (P.Meals.Through!=W.Closed) return TEXT("正在结算餐次");
	if (P.Meals.Fed==W.Id) return FString(W.Name())+TEXT("已完成");
	if (Item!=Bread && Item!=Brioche) return TEXT("不可直接食用");
	if ((Item==Bread && Choice!=0) || (Item==Brioche && Choice!=1 && Choice!=2)) return TEXT("请选择加成");
	if (!P.CountItem(Item)) return TEXT("没有这种面包");
	return {};
}

FString TownMeals::Eat(FTownProfile& P,const FTownMealWindow& W,uint8 Item,uint8 Choice,int64 Expected)
{
	const FString Error=Check(P,W,Item,Choice,Expected);
	if (!Error.IsEmpty()) return Error;
	if (!P.ChangeItem(Item,-1)) return TEXT("面包不足");
	P.Meals.Fed=W.Id;
	P.Meals.Missed=0;
	P.Meals.Bonus=Choice;
	P.Meals.Until=Choice?W.Next:0;
	return {};
}
