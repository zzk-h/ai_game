// Disposable QA client. Exercise the same input widget and reliable RPCs as a player.
		int32 TalkStage=0;
		int64 QaResident=0;
		double TalkAt=0;
		void TickDialogueQA(double Now)
		{
			if (!Player->CanUseGM() || Player->GetWorld()->URL.Host!=TEXT("127.0.0.1") || Now<TalkAt) return;
			switch (TalkStage)
			{
			case 0:
				if (!Player->Nearby.IsValid() || Player->Nearby->DialogueMode!=3) return;
				QaResident=Player->Nearby->Instance();
				Player->PickNPC(0);
				if (!Player->DialogueOpen()) return;
				TalkAt=Now+.6;
				break;
			case 1:
				TalkInput->SetText(FText::FromString(TEXT("你好小满，我今天在桥边看见了白鹭。")));
				SubmitDialogue();
				if (Player->Chat.Num()!=1) return;
				{
					FTownDialogueText Duplicate;
					Duplicate.Value=Player->Chat[0].PlayerText;
					Player->ServerSayToNpc(QaResident,1,Duplicate);
				}
				TalkAt=Now+3.5;
				break;
			case 2:
				if (Player->TalkPending() || Player->Chat.Num()!=1 || Player->Chat[0].Reply.IsEmpty()) return;
				Player->CloseDialogue();
				TalkAt=Now+.5;
				break;
			case 3:
				if (!Player->Nearby.IsValid() || Player->Nearby->Instance()!=QaResident) return;
				Player->PickNPC(0);
				if (!Player->DialogueOpen()) return;
				TalkInput->SetText(FText::FromString(TEXT("你记得我刚才看见了什么吗？")));
				SubmitDialogue();
				break;
			case 4:
				if (Player->TalkPending() || Player->Chat.Num()!=2 || !Player->Chat[1].Reply.Contains(TEXT("白鹭"))) return;
				TalkAt=Now+3.2;
				break;
			case 5:
				FScreenshotRequest::RequestScreenshot(TEXT("S11-Dialogue"),true,true);
				TalkAt=Now+1.;
				break;
			case 6:
				if (FScreenshotRequest::IsScreenshotRequested()) return;
				Player->CloseDialogue();
				UE_LOG(LogTemp,Display,TEXT("[TalkQA] verified two turns and reopen"));
				FPlatformMisc::RequestExit(false);
				break;
			default:return;
			}
			++TalkStage;
			UE_LOG(LogTemp,Display,TEXT("[TalkQA] stage=%d"),TalkStage);
		}
