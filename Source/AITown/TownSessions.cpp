#include "TownServer.h"
#include "TownGameModeBase.h"
#include "Algo/AllOf.h"
#include "Async/Async.h"

bool FTownCharacterManager::Register(ATownCharacter& A, const FString& Id, const FTownResident& Data)
{
	if (Id.IsEmpty() || Find(Id) || !A.Id().IsEmpty() || !A.HasAuthority() || !Data.Profile.IsValid())
		return false;
	A.CharacterId = Id;
	A.PublicId = ++Sequence;
	A.Profile = Data.Profile;
	A.Nickname = Data.Nickname;
	A.Revision = Data.Revision;
	A.SetProfessionLook(Data.Profile.Profession);
	A.RefreshMovement();
	ById.Add(Id, &A);
	ByPublic.Add(A.Instance(), &A);
	return true;
}

void FTownCharacterManager::Unregister(ATownCharacter& A)
{
	if (ById.FindRef(A.Id()).HasSameIndexAndSerialNumber(TWeakObjectPtr<ATownCharacter>(&A)))
		ById.Remove(A.Id());
	ByPublic.Remove(A.Instance());
}

ATownCharacter* FTownCharacterManager::Find(const FString& Id, int64 Instance) const
{
	auto* A = ById.FindRef(Id).Get();
	return A && (!Instance || A->Instance() == Instance) ? A : nullptr;
}
ATownCharacter* FTownCharacterManager::FindPublic(int64 Instance) const
{
	return ByPublic.FindRef(Instance).Get();
}
TArray<ATownCharacter*> FTownCharacterManager::OnlinePlayers() const
{
	TArray<ATownCharacter*> Players;
	for (const auto& Pair : ById)
		if (auto* Pawn = Cast<ATownPlayerPawn>(Pair.Value.Get()))
			Players.Add(Pawn);
	return Players;
}

void FTownSessions::Attach(ATownPlayerController* PC)
{
	Connections.Add(PC, FBinding{++Epoch, {}, false});
}
bool FTownSessions::Bound(ATownPlayerController* PC) const
{
	const auto* B = Connections.Find(PC);
	return B && !B->Id.IsEmpty();
}
ATownCharacter* FTownSessions::Resolve(ATownPlayerController* PC) const
{
	const auto* B = Connections.Find(PC);
	if (!B || B->Id.IsEmpty())
		return nullptr;
	auto* A = R.Characters.Find(B->Id);
	return A && PC->GetPawn() == A ? A : nullptr;
}
ATownPlayerController* FTownSessions::Receiver(const ATownCharacter& A) const
{
	auto* PC = Cast<ATownPlayerController>(A.GetController());
	return PC && Resolve(PC) == &A ? PC : nullptr;
}
void FTownSessions::Detach(ATownPlayerController* PC)
{
	FBinding B;
	if (!Connections.RemoveAndCopyValue(PC, B))
		return;
	if (B.Pending)
		--PendingCount;
	if (auto* A = R.Characters.Find(B.Id))
	{
		R.Production.Cancel(*A);
		R.Survival.DirtyMeals.Remove(A->Id());
		R.Characters.Unregister(*A);
	}
}
void FTownSessions::EnterTown(ATownPlayerController* PC, FString Name, const FString& Code, bool bRegister)
{
	auto* Binding = Connections.Find(PC);
	if (!Binding || Binding->Pending || Bound(PC))
		return;
	Name.TrimStartAndEndInline();
	if (Name.Len() < 2 || Name.Len() > 12 ||
	    !Algo::AllOf(Name, [](TCHAR C) { return FChar::IsAlnum(C) || (C >= 0x4e00 && C <= 0x9fff) || C == '_'; }))
	{
		PC->ClientEntryReply(TEXT("昵称需要 2–12 个汉字、字母、数字或下划线"), false);
		return;
	}
	if (Code.Len() != 4 || !Algo::AllOf(Code, [](TCHAR C) { return C >= '0' && C <= '9'; }))
	{
		PC->ClientEntryReply(TEXT("请输入 4 位数字测试码"), false);
		return;
	}
	if (R.Survival.bRefillDue || R.Writes.Busy(FTownCharacterManager::PlayerId(Name)) || PendingCount >= 8)
	{
		PC->ClientEntryReply(TEXT("正在处理数据，请稍后重试"), false);
		return;
	}
	Binding->Pending = true;
	++PendingCount;
	const auto LoginEpoch = Binding->Epoch;
	Async(
	    EAsyncExecution::ThreadPool,
	    [WeakThis = R.Weak(), LoginEpoch, WeakPC = MakeWeakObjectPtr(PC), DB = R.Writes.Store, Name, Code, bRegister]()
	    {
		    FTownResident Record;
		    const FString Error = DB.Enter(Name, Code, bRegister, Record);
		    AsyncTask(ENamedThreads::GameThread,
		              [WeakThis, LoginEpoch, WeakPC, Error, bRegister, Record = MoveTemp(Record)]() mutable
		              {
			              auto Mode = WeakThis.Pin();
			              auto* Player = WeakPC.Get();
			              if (!Mode || !Player)
				              return;
			              auto& S = Mode->Sessions;
			              auto* Pending = S.Connections.Find(Player);
			              if (!Pending || Pending->Epoch != LoginEpoch || !Pending->Pending)
				              return;
			              Pending->Pending = false;
			              --S.PendingCount;
			              if (!Error.IsEmpty())
				              Player->ClientEntryReply(Error, false);
			              else if (bRegister)
				              Player->ClientEntryReply(TEXT("注册成功，点击登录进入小镇"), true);
			              else
				              S.FinishEntry(Player, MoveTemp(Record));
		              });
	    });
}

void FTownSessions::FinishEntry(ATownPlayerController* PC, FTownResident Record)
{
	const FString Id = FTownCharacterManager::PlayerId(Record.Nickname);
	if (R.Writes.Busy(Id) || R.Survival.bRefillRunning)
		return PC->ClientEntryReply(TEXT("档案正在保存，请稍后重试"), false);
	for (const auto& P : Connections)
		if (P.Value.Id == Id)
			return PC->ClientEntryReply(TEXT("该居民已在小镇中"), false);
	auto& B = Connections.FindChecked(PC);
	B.Id = Id;
	auto& Rules = R.Survival.MealRules;
	const bool Changed = Record.Profile.Meals.Join(Rules.At(R.Calendar.Clock.Now().TotalMinutes), Rules);
	auto* Pawn = R.Mode.SpawnPlayer(PC) ? Cast<ATownPlayerPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn || !R.Characters.Register(*Pawn, Id, Record))
	{
		B.Id.Reset();
		if (Pawn)
			Pawn->Destroy();
		return PC->ClientEntryReply(TEXT("入口有人，请稍后重试"), false);
	}
	R.Mode.ChangeName(PC, Record.Nickname, true);
	if (Changed)
		R.Survival.DirtyMeals.Add(Id);
	R.Publish.Owner(*Pawn);
	UE_LOG(LogTemp, Display, TEXT("[Town] Enter pc=%s pawn=%s"), *PC->GetName(), *Pawn->GetName());
}
