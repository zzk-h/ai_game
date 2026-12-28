#include "TownRobbery.h"
#include "Misc/ConfigCacheIni.h"

void FTownRobRules::Load()
{
	const TCHAR* Section=TEXT("TownRobbery");
	auto Read=[&](const TCHAR* Name,int32& Out,int32 Low,int32 High){
		int32 Input;
		if (GConfig->GetInt(Section,Name,Input,GGameIni)) Out=FMath::Clamp(Input,Low,High);
	};
	GConfig->GetFloat(Section,TEXT("Duration"),Duration,GGameIni);
	GConfig->GetFloat(Section,TEXT("Radius"),Radius,GGameIni);
	Radius=FMath::Clamp(Radius,50.f,150.f);
	Duration=FMath::Clamp(Duration,1.f,12.f);
	Read(TEXT("StaminaCost"),StaminaCost,1,5);
	Read(TEXT("Minimum"),Minimum,0,99);
	Read(TEXT("Maximum"),Maximum,Minimum,100);
	Maximum=FMath::Max(Maximum,Minimum);
	Read(TEXT("BanditBonus"),BanditBonus,0,100);
	Read(TEXT("LootPercent"),LootPercent,1,100);
	Read(TEXT("ProtectionSeconds"),ProtectionSeconds,0,86400);
}

int32 FTownRobRules::Odds(int32 Attack,int32 Defense,uint8 Role) const
{
	return FMath::Clamp(FMath::RoundToInt(100.f*Attack/FMath::Max(Attack+Defense,1))+(Role==4?BanditBonus:0),Minimum,Maximum);
}

FTownMerchant FTownMerchant::Initial()
{
	FTownMerchant M;
	auto& P=M.Data;
	P.Profession=2; P.Hearts=3; P.Power=8; P.Skill=12; P.Coins=50;
	P.ChangeItem(1,5); P.ChangeItem(2,3); P.ChangeItem(3,2);
	return M;
}

FString FTownRaid::Prepare(const FTownRobRules& Rules,bool Win)
{
	auto P=Player.Profile;
	auto N=NPC.Data;
	if (P.Dead() || N.Dead()) return TEXT("本次生存已结束");
	if (!P.SpendStamina(Rules.StaminaCost)) return TEXT("体力不足");
	auto Share=[&](int32 Value){return int32(int64(Value)*Rules.LootPercent/100);};
	const int32 Gold=Share(N.Coins), Grain=Share(N.CountItem(1)), Catch=Share(N.CountItem(2));
	if (!Gold && !Grain && !Catch) return TEXT("阿福已经没有可抢物资了");
	// Reject capacity problems before the outcome is exposed.
	if (P.Coins>MAX_int32-Gold || P.RoomFor(1)<Grain || P.RoomFor(2)<Catch)
		return TEXT("金币或背包空间不足");
	bWon=Win;
	if (Win)
	{
		Coins=Gold; Wheat=Grain; Fish=Catch;
		N.Coins-=Coins; P.Coins+=Coins;
		if ((Grain && (!N.ChangeItem(1,-Grain) || !P.ChangeItem(1,Grain))) ||
			(Catch && (!N.ChangeItem(2,-Catch) || !P.ChangeItem(2,Catch)))) return TEXT("背包空间不足");
		if (P.Crimes<MAX_int32) ++P.Crimes;
		for (int I=0;I<2;++I) NPC.Market.Cargo[I]=FMath::Min(NPC.Market.Cargo[I],N.CountItem(I+1));
	}
	else P.bArrested=true;
	Player.Profile=MoveTemp(P);
	NPC.Data=MoveTemp(N);
	Id=FGuid::NewGuid();
	return {};
}
