// STownPlayUI, development only. Observe the isolated integration scenario without issuing a paid command.
		int32 QAViewStep=0;
		double QANext=0.;
		bool bCapturedOffer=false;
		void TickAgentQA(double Now)
		{
			if (Now<QANext || !Player->CanUseGM() || Player->GmNpcNames.Num()!=5 || Player->GmNpcIds.Num()!=5 ||
				Player->GetWorld()->URL.Host!=TEXT("127.0.0.1") || FScreenshotRequest::IsScreenshotRequested()) return;
			const int32 Seller=Player->GmNpcNames.IndexOfByKey(FString(TEXT("小满")));
			if (Seller<0) return;
			auto Capture=[](const TCHAR* Name){
				UE_LOG(LogTemp,Display,TEXT("[PanelQA] capture %s"),Name);
				FScreenshotRequest::RequestScreenshot(Name,true,true);
			};
			if (QAViewStep==0)
			{
				if (!Player->IsGMOpen()) Player->ToggleGM();
				if (!Player->IsGMOpen()) return;
				GMTarget=Seller;
				GMPage=AgentPage;
				InspectResident();
				++QAViewStep;
				return;
			}
			if (QAViewStep==11)
			{
				if (Player->GmAgent.Id) return;
				UE_LOG(LogTemp,Display,TEXT("[PanelQA] verified roster=5, memories, plan, instant, feedback, timing, unsubscribed"));
				++QAViewStep;
				FPlatformMisc::RequestExit(false);
				return;
			}
			const auto* V=SelectedAgent();
			if (!V || V->Rules.IsEmpty() || V->Environment.IsEmpty() || !V->Persona.Contains(Player->GmNpcNames[GMTarget])) return;
			if (QAViewStep==1)
			{
				if (!bCapturedOffer && V->bResponding && V->Instant.Contains(TEXT("金/份")))
				{
					bCapturedOffer=true;
					Capture(TEXT("S10-Offer"));
					return;
				}
				if (!V->bCompleted || V->Steps.Num()<3 || !V->Instant.Contains(TEXT("接受报价")) ||
					!V->Feedback.Contains(TEXT("进食成功")) || !V->History.Contains(TEXT("询价成功")) ||
					!V->Calls.Contains(TEXT("即时")) || V->Requests<2 || !V->Timing.Contains(TEXT("ms"))) return;
				Capture(TEXT("S10-Plan"));
			}
			else if (QAViewStep==2) { AgentTab=1; }
			else if (QAViewStep==3) Capture(TEXT("S10-Memory"));
			else if (QAViewStep==4) { AgentTab=2; }
			else if (QAViewStep==5)
			{
				Capture(TEXT("S10-Calls"));
				ExecuteGM(TEXT("npc ai @ timing"));
			}
			else if (QAViewStep==6 && !Player->GetGMReply().Contains(TEXT("总计"))) return;
			if (QAViewStep==10)
			{
				Player->ToggleGM();
				SyncAgent();
			}
			if (QAViewStep>=6 && QAViewStep<=9)
			{
				GMTarget=(Seller+QAViewStep-5)%5;
				AgentTab=1;
				InspectResident();
				if (SelectedAgent()) UE_LOG(LogTemp,Error,TEXT("[PanelQA] stale view after switch"));
			}
			if (QAViewStep>=7 && (V->Requests || V->bCompleted))
				UE_LOG(LogTemp,Error,TEXT("[PanelQA] unexpected resident history"));
			++QAViewStep;
			QANext=Now+.55;
		}
