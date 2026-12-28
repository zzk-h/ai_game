#include "TownServer.h"
#include "TownGameModeBase.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

FTownServerRuntime* FTownServerRuntime::From(UWorld* World)
{
	auto* ModePtr = World ? World->GetAuthGameMode<ATownGameModeBase>() : nullptr;
	return ModePtr ? ModePtr->Server() : nullptr;
}
UWorld* FTownServerRuntime::World() const
{
	return Mode.GetWorld();
}
ATownGameState& FTownServerRuntime::State() const
{
	return *CastChecked<ATownGameState>(World()->GetGameState());
}

void FTownServerRuntime::Init()
{
	Trade.ShopPrices.Load();
	Trade.MarketRules.Load();
	Survival.MealRules.Load();
	if (!Writes.Store.Initialize())
		UE_LOG(LogTemp, Warning, TEXT("[TownStore] MySQL unavailable"));
}
void FTownServerRuntime::Start()
{
	Production.Start();
	if (World()->GetMapName().Contains(TEXT("Breeze_Paved_Avenue")))
		NPCs.SpawnMerchant();
}
void FTownServerRuntime::Tick()
{
	if (!Calendar.Clock.Now().IsReady())
		return;
	const double Now = World()->GetTimeSeconds();
	Writes.Tick(Now);
	Calendar.AdvanceClock(Now);
	Survival.SettleMeals();
	if (Survival.bRefillDue)
		Survival.TryDailyRefill(Now);
	Production.TickPlots(Now);
	NPCs.UpdateFacing(Now);
	Combat.TickDuel(Now);
	Trade.TickMarket(Now);
}
void FTownServerRuntime::Stop()
{
	Calendar.SaveClock();
	NPCs.Despawn();
}
bool FTownServerRuntime::Blocked(const ATownCharacter& A) const
{
	return !A.CanStartAction() || Survival.bRefillDue || Survival.NeedsSettlement(A) || Writes.Busy(A.Id());
}
void FTownCalendar::Start()
{
	const double StartSeconds = R.World()->GetTimeSeconds();
	if (R.World()->GetNetMode() == NM_DedicatedServer)
		ClockFile = FPaths::ProjectSavedDir() / FString::Printf(TEXT("TownClock-%d.txt"), R.World()->URL.Port);
#if WITH_DEV_AUTOMATION_TESTS
	if (FParse::Param(FCommandLine::Get(), TEXT("TownTestClock")))
	{
		Clock.Start(StartSeconds, FTownTime::MinutesPerDay - 30);
	}
	else
#endif
	{
		FString Text;
		int64 Saved = 480;
		if (!ClockFile.IsEmpty() && FFileHelper::LoadFileToString(Text, *ClockFile) &&
		    (!LexTryParseString(Saved, *Text) || Saved < 0 || Saved > 100000000000LL))
			Saved = 480;
		Clock.Start(StartSeconds, Saved);
	}
	const FTownTime Time = Clock.Now();
	R.State().PublishTime(Time, Clock.Speed());
	UE_LOG(LogTemp, Display, TEXT("[TownClock] Start day=%lld %02d:%02d total=%lld"), Time.Day(), Time.Hour(),
	       Time.Minute(), Time.TotalMinutes);
}

void FTownCalendar::AdvanceClock(double WorldSeconds)
{
	const int64 Before = Clock.Now().TotalMinutes;
	Clock.AdvanceTo(WorldSeconds,
	                [this](FTownTime Time)
	                {
		                R.State().PublishTime(Time, Clock.Speed());
		                if (Time.IsMidnight())
		                {
			                R.Survival.bRefillDue = true;
			                UE_LOG(LogTemp, Display, TEXT("[TownClock] Midnight day=%lld 00:00 total=%lld"), Time.Day(),
			                       Time.TotalMinutes);
		                }
		                OnTownMinute.Broadcast(Time);
	                });
	const int64 After = Clock.Now().TotalMinutes;
	if (After != Before &&
	    (After / 5 != Before / 5 || R.Survival.MealRules.At(After).Next != R.Survival.MealRules.At(Before).Next ||
	     R.Survival.MealRules.At(After).Id != R.Survival.MealRules.At(Before).Id))
		SaveClock();
}

void FTownCalendar::SaveClock()
{
	const int64 Now = Clock.Now().TotalMinutes;
	if (ClockFile.IsEmpty() || Checkpoint == Now)
		return;
	const FString Temp = ClockFile + TEXT(".tmp");
	if (FFileHelper::SaveStringToFile(LexToString(Now), *Temp) && IFileManager::Get().Move(*ClockFile, *Temp, true))
		Checkpoint = Now;
	else
		UE_LOG(LogTemp, Warning, TEXT("[Meals] Cannot checkpoint world time"));
}

FString FTownCalendar::RunClockCommand(const FString& Command)
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST

	{
		const double Seconds = R.World()->GetTimeSeconds();
		AdvanceClock(Seconds);
		const FString Arg = Command.TrimStartAndEnd().ToLower();
		const int64 Now = Clock.Now().TotalMinutes;
		int64 Target = Now;
		if (Arg == TEXT("meal edge") || Arg == TEXT("meal next"))
		{
			const auto W = R.Survival.MealRules.At(Now);
			Target = Arg == TEXT("meal next") ? W.Next : FMath::Max(Now, W.End - 5);
		}
		else if (Arg.StartsWith(TEXT("time ")))
		{
			if (Arg.Len() != 10 || Arg[7] != ':' || !FChar::IsDigit(Arg[5]) || !FChar::IsDigit(Arg[6]) ||
			    !FChar::IsDigit(Arg[8]) || !FChar::IsDigit(Arg[9]))
				return TEXT("请输入 time HH:MM");
			const int32 Hour = FCString::Atoi(*Arg.Mid(5, 2));
			const int32 Minute = FCString::Atoi(*Arg.Right(2));
			if (Hour > 23 || Minute > 59)
				return TEXT("时间范围为 00:00 至 23:59");
			Target = (Clock.Now().Day() - 1) * FTownTime::MinutesPerDay + Hour * 60 + Minute;
			if (Target < Now)
				Target += FTownTime::MinutesPerDay;
		}
		else if (Arg == TEXT("speed 0") || Arg == TEXT("speed 1") || Arg == TEXT("speed 5") || Arg == TEXT("speed 10"))
		{
			Clock.SetSpeed(Seconds, FCString::Atoi(*Arg.RightChop(6)));
		}
		else
			return TEXT("支持 time HH:MM 或 speed 0 / 1 / 5 / 10");
		if (Target > Now)
		{
			if (Now / 1440 != Target / 1440)
				R.Survival.bRefillDue = true;
			Clock.Start(Seconds, Target);
			SaveClock();
			R.Survival.SettleMeals();
		}
		const FTownTime Time = Clock.Now();
		R.State().PublishTime(Time, Clock.Speed());
		UE_LOG(LogTemp, Display, TEXT("[TownClock] GM day=%lld %02d:%02d speed=%d"), Time.Day(), Time.Hour(),
		       Time.Minute(), Clock.Speed());
		return FString::Printf(TEXT("已设置  %02d:%02d"), Time.Hour(), Time.Minute());
	}
#else
	return TEXT("当前无法使用 GM");
#endif
}
