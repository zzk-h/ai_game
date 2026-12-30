namespace TownPlay
{
	TSharedRef<SWidget> STownPlayUI::EncounterPanel()
	{
		static const FButtonStyle Danger=FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(WarningRed,18.f,Gold,2.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("D44224"))),18.f,Ivory,2.f))
			.SetPressed(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("802412"))),18.f,Gold,2.f));
		auto Canvas=SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
		auto Anchor=[this](float X,float Y,float W,float H){
			const auto* GS=Town();
			if (!GS) return FMargin(-1000,-1000,W,H);
			auto* Target=Player->Nearby.IsValid()?static_cast<ATownCharacter*>(Player->Nearby.Get()):GS->Duel().Merchant.Get();
			if (!Target) return FMargin(-1000,-1000,W,H);
			FMargin Box=AtWorld(Target->GetActorLocation()+FVector(0,0,38),W,H);
			Box.Left+=X; Box.Top+=Y;
			return Box;
		};
		Canvas->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Anchor]{return Anchor(0,-3,110,26);})
		[SNew(SBorder).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).BorderImage(&Hint)
			.Visibility_Lambda([this]{
				const auto* GS=Town();
				return GS && (Player->Nearby.IsValid() || (GS->Duel().Merchant && !GS->Duel().Find(GS->Duel().Merchant))) && !Player->RobLocked() &&
					Player->GetPawn() && !Player->IsGMOpen() && !Player->Dead() &&
					(Player->Nearby.IsValid() || FVector::DistSquared(Player->GetPawn()->GetActorLocation(),GS->Duel().Merchant->GetActorLocation())<475.*475.)?
					EVisibility::HitTestInvisible:EVisibility::Collapsed;
			})[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ivory).Text_Lambda([this]{
				return FText::FromString(Player.IsValid() && Player->Nearby.IsValid() && Town() && Town()->Duel().Merchant.Get()!=Player->Nearby.Get()?
					Player->Nearby->PublicName:FString(TEXT("商人 · 阿福")));
			})]];
		for (int32 I=0;I<3;++I)
		{
			Canvas->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Anchor,I]{
				return Anchor(I==2?0:I==0?-83:83,I==2?-33:28,76,34);
			})
			[SNew(SButton).ButtonStyle(I==2?&Danger:&Action).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.Visibility_Lambda([this,I]{
					return Player.IsValid() && Player->Nearby.IsValid() && !Player->RobLocked() &&
						(I==2 || (I==0 && Player->Nearby->DialogueMode) ||
						 (Town() && Town()->Duel().Merchant.Get()==Player->Nearby.Get() && Player->NearMerchant()))?EVisibility::Visible:EVisibility::Collapsed;
				}).OnClicked_Lambda([this,I]{if(Player.IsValid()) Player->PickNPC(I);return FReply::Handled();})
				[Text(I==0?TEXT("对话"):I==1?TEXT("交易"):TEXT("抢劫"),14,I==2?Ivory:Pine)]];
		}
		auto Odds=[this]{return Player.IsValid() && Player->ShowingOdds();};
		return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
			+SOverlay::Slot()[Canvas]
			+SOverlay::Slot()[SAssignNew(Fights,SConstraintCanvas).Visibility(EVisibility::HitTestInvisible)]
			+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,65,0,0)
			[SNew(SBorder).BorderImage(&Plate).Padding(17,7).Visibility_Lambda([this]{
				return Player.IsValid() && !Player->AmbushText.IsEmpty()?EVisibility::HitTestInvisible:EVisibility::Collapsed;
			})[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(WarningRed).Text_Lambda([this]{
				return Player.IsValid()?FText::FromString(Player->AmbushText):FText::GetEmpty();
			})]]
			+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBorder).BorderImage(&Plate).Padding(28,19).Visibility_Lambda([this,Odds]{
				const auto* GS=Town();
				if (!GS || Player->Dead()) return EVisibility::Collapsed;
				const auto* E=GS->Duel().Find(Cast<ATownCharacter>(Player->GetPawn()));
				const bool bDone=!Player->RaidResult().IsEmpty() && (!E || (E->FallAt && GS->GetServerWorldTimeSeconds()>=E->FallAt+1.12));
				return Odds() || bDone?EVisibility::Visible:EVisibility::Collapsed;
			})[SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Font(20)).ColorAndOpacity(Pine).Text_Lambda([this,Odds]{
					if (!Player.IsValid()) return FText::GetEmpty();
					return FText::FromString(Odds()?FString(TEXT("抢劫"))+Player->RaidName+TEXT("？"):
						Player->DefenseTitle.IsEmpty()?FString(TEXT("抢劫成功")):Player->DefenseTitle);
				})]
				+SVerticalBox::Slot().AutoHeight().Padding(0,13,0,10).HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Pine).Text_Lambda([this,Odds]{
					const auto* GS=Town();
					if (!GS) return FText::GetEmpty();
					if (!Odds()) return FText::FromString(Player->RaidResult());
					const int32 A=Player->QuotedPower,D=Player->QuotedDefense;
					return FText::FromString(FString::Printf(TEXT("你的力 %d    对方力 %d    胜率 %d%%"),A,D,GS->Duel().Rules.Odds(A,D,Player->GetProfile().Profession)));
				})]
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Umber).Text_Lambda([this,Odds]{
					const auto* GS=Town();
					if (!GS) return FText::GetEmpty();
					if (!Odds()) return Player->DefenseTitle.IsEmpty()?FText::FromString(TEXT("物资已放入背包，抢劫记录 +1")):FText::GetEmpty();
					return FText::FromString(FString::Printf(TEXT("消耗 %d 点体力，自动战斗，途中无法退出"),GS->Duel().Rules.StaminaCost));
				})]
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,6,0,0)
				[SNew(SBox).Visibility_Lambda([Odds]{return Odds()?EVisibility::Visible:EVisibility::Collapsed;})
					[Text(TEXT("成功将留下案底，失败将被捕并结束本次生存"),12,WarningRed)]]
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,17,0,0)
				[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth().Padding(6,0)
					[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(29,8))
						.OnClicked_Lambda([this]{if(Player.IsValid()) Player->DismissRobbery();return FReply::Handled();})
						[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([Odds]{return FText::FromString(Odds()?TEXT("放弃"):TEXT("确定"));})]]
					+SHorizontalBox::Slot().AutoWidth().Padding(6,0)
					[SNew(SButton).ButtonStyle(&Danger).ContentPadding(FMargin(24,8))
						.Visibility_Lambda([Odds]{return Odds()?EVisibility::Visible:EVisibility::Collapsed;})
						.OnClicked_Lambda([this]{if(Player.IsValid()) Player->ConfirmRobbery();return FReply::Handled();})
						[Text(TEXT("确认抢劫"),13,Ivory)]]]]];
	}

	void STownPlayUI::AddFight(int32 Index)
	{
		auto Progress=[this,Index]{
			const auto* GS=Town();
			if (!GS || !GS->Duel().Battles.IsValidIndex(Index)) return -1.f;
			const auto& E=GS->Duel().Battles[Index];
			return FMath::Clamp(float((GS->GetServerWorldTimeSeconds()-E.Start)/GS->Duel().Rules.Duration),0.f,1.f);
		};
		auto Center=[this,Index](float Z,float W,float H){
			const auto* GS=Town();
			if (!GS || !GS->Duel().Battles.IsValidIndex(Index)) return FMargin(-1000,-1000,W,H);
			const auto& E=GS->Duel().Battles[Index];
			auto* C=E.Attacker ? E.Attacker.Get():E.Defender.Get();
			if (!C) return FMargin(-1000,-1000,W,H);
			const auto P=E.Attacker && E.Defender?(E.Attacker->GetActorLocation()+E.Defender->GetActorLocation())*.5:C->GetActorLocation();
			return AtWorld(P+FVector(0,0,Z),W,H);
		};
		Fights->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([this,Index]{return FightPositions.IsValidIndex(Index)?FightPositions[Index]:FMargin(-1000,-1000,0,0);})
		[SNew(SBorder).Padding(14,3).BorderImage(&Hint).Visibility_Lambda([Progress]{
			return Progress()>=0?EVisibility::HitTestInvisible:EVisibility::Collapsed;
		})[SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[SNew(STextBlock).ColorAndOpacity(Ivory).Font(Font(11)).Text_Lambda([this,Index,Progress]{
				const auto* GS=Town();
				if (!GS || !GS->Duel().Battles.IsValidIndex(Index)) return FText::GetEmpty();
				const auto& B=GS->Duel().Battles[Index];
				if (B.bFailed) return FText::FromString(TEXT("结算未成功"));
				if (B.FallAt) return FText::FromString(B.RaiderName+(B.bWon?TEXT(" 抢劫成功"):TEXT(" 被捕")));
				if (Progress()>=1) return FText::FromString(TEXT("正在结算"));
				return FText::FromString(B.RaiderName.Left(5)+TEXT("  抢劫  ")+B.TargetName.Left(5));
			})]
			+SVerticalBox::Slot().AutoHeight().Padding(0,3)
			[SNew(SBox).HeightOverride(6)[SNew(SOverlay)
				+SOverlay::Slot()[SNew(SImage).Image(&Track)]
				+SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride_Lambda([Progress]{
					return FOptionalSize(174.f*FMath::Max(0.f,Progress()));
				})[SNew(SImage).Image(&Cell)]]]]]];
		static const FSlateVectorImageBrush Flash(FPaths::ProjectContentDir()/TEXT("Slate/TownImpact.svg"),FVector2f(64,64));
		static const FSlateVectorImageBrush Dust(FPaths::ProjectContentDir()/TEXT("Slate/TownDust.svg"),FVector2f(120,32));
		for (bool bDust:{true,false})
		{
			auto Age=[Progress,bDust]{
				const float T=Progress();
				return T<.17f || T>.91f?2.f:FMath::Frac((T-.17f)*3.35f)/(bDust?.62f:.24f);
			};
			Fights->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Age,Center,bDust]{
				const float A=Age();
				auto Box=bDust?Center(-31,94+54*A,22+10*A):Center(1,40+20*A,40+20*A);
				Box.Top+=bDust?6:20;
				return Box;
			})[SNew(SImage).Image(bDust?&Dust:&Flash).Visibility_Lambda([Age]{
				return Age()<1?EVisibility::HitTestInvisible:EVisibility::Collapsed;
			}).ColorAndOpacity_Lambda([Age,bDust]{return FSlateColor(FLinearColor(1,1,1,FMath::Max(0.f,1.f-Age())*(bDust?.65f:1.f)));})];
		}
	}
}
