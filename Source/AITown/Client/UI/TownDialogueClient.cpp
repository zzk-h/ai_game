#include "Shared/Network/TownPlayerController.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"

bool ATownPlayerController::OpenDialogue(ATownNpcPawn* NPC)
{
	if (!NPC || !NPC->DialogueMode || !NPC->Instance() || !bInTown || RobLocked() || Dead() ||
		bGMOpen || bShopOpen || bMapOpen || bBagOpen || LakeView || TradePending() || !GetPawn()) return false;
	if (TalkInstance!=NPC->Instance() || TalkTarget.Get()!=NPC)
	{
		Chat.Reset();
		PendingSpeech=TalkMessage=0;
		TalkNotice.Reset();
	}
	TalkInstance=NPC->Instance();
	TalkTarget=NPC;
	bRemoteTalk=NPC->DialogueMode==2;
	if (!DialogueInRange()) return false;
	ClearRoute();
	bTalkOpen=true;
	++ChatRevision;
	return true;
}

void ATownPlayerController::CloseDialogue()
{
	if (!bTalkOpen) return;
	bTalkOpen=false;
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

bool ATownPlayerController::DialogueInRange() const
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	const auto* NPC=TalkTarget.Get();
	return GS && NPC && GetPawn() && NPC->Instance()==TalkInstance && NPC->DialogueMode && !NPC->bUnavailable &&
		!GS->Duel().Find(NPC) && FVector::DistSquared(GetPawn()->GetActorLocation(),NPC->GetActorLocation())<=
			FMath::Square(double(GS->Duel().Rules.Radius));
}

FString ATownPlayerController::DialogueStatus() const
{
	if (PendingSpeech) return TalkMessage ? TEXT("小满听到了，正在回答…") : TEXT("发送中…");
	if (!DialogueInRange()) return TEXT("距离太远，靠近小满后再继续");
	if (!TalkNotice.IsEmpty()) return TalkNotice;
	const double Left=TalkSentAt+3.-FPlatformTime::Seconds();
	if (TalkSentAt && Left>0.) return FString::Printf(TEXT("%d 秒后可以继续说话"),FMath::CeilToInt32(Left));
	if (TalkTarget->DialogueMode==3) return TEXT("本地回环测试  ·  不会发送到外部");
	return bRemoteTalk ? TEXT("发言将交给 DeepSeek Flash 处理") : TEXT("本地模拟回复  ·  不会发送到外部");
}

bool ATownPlayerController::SendDialogue(const FString& Text)
{
	if (!bTalkOpen || PendingSpeech || !DialogueInRange()) return false;
	const double Now=FPlatformTime::Seconds();
	if (TalkSentAt && Now-TalkSentAt<3.) return false;
	if (!FTownDialogueText::Valid(Text))
	{
		TalkNotice=TEXT("请输入 1 至 120 个字的单行文字");
		return false;
	}
	FTownDialogueText Line;
	Line.Value=Text.TrimStartAndEnd();
	if (Chat.Num()>=8) Chat.RemoveAt(0);
	Chat.Add({Line.Value,{},{}});
	++ChatRevision;
	TalkSentAt=Now;
	TalkNotice.Reset();
	PendingSpeech=++TalkSeq;
	TalkMessage=0;
	ServerSayToNpc(TalkInstance,PendingSpeech,Line);
	return true;
}

void ATownPlayerController::ClientTalkEvent_Implementation(int64 Target,int64 Seq,int64 Message,
	ETownTalkStatus Status,const FString& Text)
{
	if (!PendingSpeech || Seq!=PendingSpeech || Target!=TalkInstance || Chat.IsEmpty() ||
		(TalkMessage && TalkMessage!=Message)) return;
	if (Status==ETownTalkStatus::Heard) { TalkMessage=Message; return; }
	if (Status==ETownTalkStatus::Answered) Chat.Last().Reply=Text;
	else Chat.Last().Notice=Status==ETownTalkStatus::Unanswered ? TEXT("已听见，这次没能回答") : TEXT("未送达 · ")+Text;
	PendingSpeech=0;
	++ChatRevision;
}
