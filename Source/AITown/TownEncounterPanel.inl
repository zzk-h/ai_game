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
			if (!GS || !GS->Duel().Merchant) return FMargin(-1000,-1000,W,H);
			FMargin Box=AtWorld(GS->Duel().Merchant->GetActorLocation()+FVector(0,0,38),W,H);
			Box.Left+=X; Box.Top+=Y;
			return Box;
		};
		Canvas->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Anchor]{return Anchor(0,-3,110,26);})
		[SNew(SBorder).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).BorderImage(&Hint)
			.Visibility_Lambda([this]{
				const auto* GS=Town();
				return GS && GS->Duel().Merchant && !GS->Duel().Attacker && !Player->RobLocked() &&
					Player->GetPawn() && !Player->IsGMOpen() && !Player->Dead() &&
					FVector::DistSquared(Player->GetPawn()->GetActorLocation(),GS->Duel().Merchant->GetActorLocation())<475.*475.?
					EVisibility::HitTestInvisible:EVisibility::Collapsed;
			})[Text(TEXT("商人 · 阿福"),12,Ivory)]];
		for (int32 I=0;I<3;++I)
		{
			Canvas->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Anchor,I]{
				return Anchor(I==2?0:I==0?-83:83,I==2?-33:28,76,34);
			})
			[SNew(SButton).ButtonStyle(I==2?&Danger:&Action).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.Visibility_Lambda([this]{
					return Player.IsValid() && !Player->RobLocked() && Player->NearMerchant()?EVisibility::Visible:EVisibility::Collapsed;
				}).OnClicked_Lambda([this,I]{if(Player.IsValid()) Player->PickNPC(I);return FReply::Handled();})
				[Text(I==0?TEXT("对话"):I==1?TEXT("交易"):TEXT("抢劫"),14,I==2?Ivory:Pine)]];
		}
		auto Progress=[this]{
			const auto* GS=Town();
			if (!GS || !GS->Duel().Attacker || !GS->Duel().Merchant) return -1.f;
			const auto& E=GS->Duel();
			return FMath::Clamp(float((GS->GetServerWorldTimeSeconds()-E.Start)/E.Rules.Duration),0.f,1.f);
		};
		auto Center=[this](float Z,float W,float H){
			const auto* GS=Town();
			if (!GS || !GS->Duel().Attacker || !GS->Duel().Merchant) return FMargin(-1000,-1000,W,H);
			const auto& E=GS->Duel();
			return AtWorld((E.Attacker->GetActorLocation()+E.Merchant->GetActorLocation())*.5+FVector(0,0,Z),W,H);
		};
		Canvas->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Center]{return Center(70,148,39);})
		[SNew(SBorder).Padding(14,3).BorderImage(&Hint).Visibility_Lambda([Progress]{
			return Progress()>=0?EVisibility::HitTestInvisible:EVisibility::Collapsed;
		})[SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[SNew(STextBlock).ColorAndOpacity(Ivory).Font(Font(12)).Text_Lambda([Progress]{
				return FText::FromString(Progress()>=1?TEXT("正在结算"):TEXT("自动交锋中"));
			})]
			+SVerticalBox::Slot().AutoHeight().Padding(0,3)
			[SNew(SBox).HeightOverride(6)[SNew(SOverlay)
				+SOverlay::Slot()[SNew(SImage).Image(&Track)]
				+SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride_Lambda([Progress]{
					return FOptionalSize(120.f*FMath::Max(0.f,Progress()));
				})[SNew(SImage).Image(&Cell)]]]]]];
		static const FSlateVectorImageBrush Flash(FPaths::ProjectContentDir()/TEXT("Slate/TownImpact.svg"),FVector2f(64,64));
		static const FSlateVectorImageBrush Dust(FPaths::ProjectContentDir()/TEXT("Slate/TownDust.svg"),FVector2f(120,32));
		for (bool bDust:{true,false})
		{
			auto Age=[Progress,bDust]{
				const float T=Progress();
				return T<.17f || T>.91f?2.f:FMath::Frac((T-.17f)*3.35f)/(bDust?.62f:.24f);
			};
			Canvas->AddSlot().Alignment(FVector2D::ZeroVector).Offset_Lambda([Age,Center,bDust]{
				const float A=Age();
				auto Box=bDust?Center(-31,94+54*A,22+10*A):Center(1,40+20*A,40+20*A);
				Box.Top+=bDust?6:20;
				return Box;
			})[SNew(SImage).Image(bDust?&Dust:&Flash).Visibility_Lambda([Age]{
				return Age()<1?EVisibility::HitTestInvisible:EVisibility::Collapsed;
			}).ColorAndOpacity_Lambda([Age,bDust]{return FSlateColor(FLinearColor(1,1,1,FMath::Max(0.f,1.f-Age())*(bDust?.65f:1.f)));})];
		}
		auto Odds=[this]{return Player.IsValid() && Player->ShowingOdds();};
		return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
			+SOverlay::Slot()[Canvas]
			+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBorder).BorderImage(&Plate).Padding(28,19).Visibility_Lambda([this,Odds]{
				const auto* GS=Town();
				if (!GS || Player->Dead()) return EVisibility::Collapsed;
				const auto& E=GS->Duel();
				const bool bDone=!Player->RaidResult().IsEmpty() && (!E.Fallen || GS->GetServerWorldTimeSeconds()>=E.FallAt+1.12);
				return Odds() || bDone?EVisibility::Visible:EVisibility::Collapsed;
			})[SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Font(20)).ColorAndOpacity(Pine).Text_Lambda([Odds]{
					return FText::FromString(Odds()?TEXT("抢劫商人阿福？"):TEXT("抢劫成功"));
				})]
				+SVerticalBox::Slot().AutoHeight().Padding(0,13,0,10).HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Pine).Text_Lambda([this,Odds]{
					const auto* GS=Town();
					if (!GS) return FText::GetEmpty();
					if (!Odds()) return FText::FromString(Player->RaidResult());
					const int32 A=Player->QuotedPower,D=Player->QuotedDefense;
					return FText::FromString(FString::Printf(TEXT("你的力 %d    阿福的力 %d    胜率 %d%%"),A,D,GS->Duel().Rules.Odds(A,D,Player->GetProfile().Profession)));
				})]
				+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Umber).Text_Lambda([this,Odds]{
					const auto* GS=Town();
					if (!GS) return FText::GetEmpty();
					if (!Odds()) return FText::FromString(TEXT("物资已放入背包，抢劫记录 +1"));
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
}
