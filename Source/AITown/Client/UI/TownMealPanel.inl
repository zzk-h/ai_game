// STownPlayUI meal controls, using the same inventory atlas and palette as the shop.
namespace TownPlay
{
	const FLinearColor WarningRed(FColor::FromHex(TEXT("98381F")));
	const FSlateRoundedBoxBrush Hungry(WarningRed,14.f,Gold,1.5f);
	const FSlateRoundedBoxBrush Healthy(Pine,14.f,Gold,1.5f);

	TSharedRef<SWidget> STownPlayUI::MealHint()
	{
		auto Tone=[this]()->const FSlateBrush* {
			if (!Player.IsValid()) return &Plate;
			const auto W=Player->Meal();
			const auto& M=Player->GetProfile().Meals;
			if (W.Id && W.Id==M.Fed) return &Healthy;
			if (M.Missed==2 || (W.Id && W.End-W.Now<=Player->FoodRules().WarningMinutes && W.Id!=M.Grace)) return &Hungry;
			return &Plate;
		};
		auto Color=[Tone]{return FSlateColor(Tone()==&Plate?Pine:Ivory);};
		return SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).IsFocusable(false)
		.Visibility_Lambda([this]{return Player.IsValid() && !Player->Dead()?EVisibility::Visible:EVisibility::Collapsed;})
		.OnClicked_Lambda([this]{if(Player.IsValid()) Player->OpenFood();return FReply::Handled();})
		[
			SNew(SBorder).BorderImage_Lambda(Tone).Padding(8,5)
			[
				SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SBox).WidthOverride(37).HeightOverride(37)
					[SNew(SImage).Image_Lambda([this] {
						if (!Player.IsValid()) return &Goods[3];
						const auto& P=Player->GetProfile();
						return &Goods[(P.Meals.Bonus || (!P.CountItem(3) && P.CountItem(4)))?4:3];
					})]]
				+SHorizontalBox::Slot().AutoWidth().Padding(5,0).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight()
					[SNew(STextBlock).Font(Font(12)).ColorAndOpacity_Lambda(Color).Text_Lambda([this]{
						if (!Player.IsValid()) return FText::GetEmpty();
						const auto W=Player->Meal();
						const auto& M=Player->GetProfile().Meals;
						if (!W.Id) return FText::FromString(TEXT("夜间  ·  休息"));
						if (W.Id==M.Fed) return FText::FromString(FString(W.Name())+TEXT("  ·  已吃"));
						if (W.End-W.Now<=Player->FoodRules().WarningMinutes)
							return FText::FromString(FString::Printf(TEXT("%s剩 %lld 分钟"),W.Name(),W.End-W.Now));
						return FText::FromString(FString(W.Name())+TEXT("  ·  待进食"));
					})]
					+SVerticalBox::Slot().AutoHeight()
					[SNew(STextBlock).Font(Font(10)).ColorAndOpacity_Lambda(Color).Text_Lambda([this]{
						if (!Player.IsValid()) return FText::GetEmpty();
						const auto W=Player->Meal();
						const auto& M=Player->GetProfile().Meals;
						if (!W.Id) return FText::FromString(W.NextText()+TEXT(" 开早餐"));
						if (W.Id==M.Fed) return FText::FromString(TEXT("下餐 ")+W.NextText());
						if (W.Id==M.Grace) return FText::FromString(TEXT("新居民本餐免罚"));
						if (M.Missed==2) return FText::FromString(TEXT("再漏一餐将死亡"));
						return FText::FromString(W.EndText()+TEXT(" 截止 · 去进食"));
					})]
				]
			]
		];
	}

	TSharedRef<SWidget> STownPlayUI::MealStatus()
	{
		return SNew(SBorder).Padding(12,5).BorderImage_Lambda([this]{
			return Player.IsValid() && Player->GetProfile().Meals.Missed?&Hungry:&Healthy;
		}).Visibility_Lambda([this]{
			if (!Player.IsValid() || Player->Dead()) return EVisibility::Collapsed;
			const auto& M=Player->GetProfile().Meals;
			return M.Missed || (M.Bonus && M.Until>Player->Meal().Now)?EVisibility::HitTestInvisible:EVisibility::Collapsed;
		})
		[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Ivory).Text_Lambda([this]{
			if (!Player.IsValid()) return FText::GetEmpty();
			const auto& P=Player->GetProfile();
			const auto& M=P.Meals;
			if (M.Missed)
			{
				FString Status=M.Missed==1?TEXT("饥饿"):TEXT("极度饥饿");
				if (P.Power>Player->Stat(1)) Status+=FString::Printf(TEXT("  ·  力 −%d"),P.Power-Player->Stat(1));
				if (P.Skill>Player->Stat(2)) Status+=FString::Printf(TEXT("  ·  技 −%d"),P.Skill-Player->Stat(2));
				return FText::FromString(Status);
			}
			return FText::FromString(FString::Printf(TEXT("%s +%d  ·  至 %s%s"),M.Bonus==1?TEXT("力"):TEXT("技"),
				Player->Stat(M.Bonus)-(M.Bonus==1?P.Power:P.Skill),M.Until/1440>Player->Meal().Now/1440?TEXT("明早 "):TEXT(""),*TownMeals::Time(M.Until)));
		})];
	}

	TSharedRef<SWidget> STownPlayUI::MealChoice(uint8 Attribute)
	{
		auto On=[this,Attribute]{return Player.IsValid() && Player->FoodChoice()==Attribute;};
		return SNew(SBox).HeightOverride(31)
		[SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).IsFocusable(false)
			.OnClicked_Lambda([this,Attribute]{if(Player.IsValid()) Player->ChooseBonus(Attribute);return FReply::Handled();})
			[SNew(SBorder).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).BorderImage_Lambda([On]{return On()?&Forest:&Selected;})
				[SNew(STextBlock).Font(Font(11)).ColorAndOpacity_Lambda([On]{return FSlateColor(On()?Ivory:Pine);})
					.Text_Lambda([this,Attribute]{
						if (!Player.IsValid()) return FText::GetEmpty();
						const auto& P=Player->GetProfile();
						const int32 BaseValue=Attribute==1?P.Power:P.Skill;
						const int32 Target=FMath::Min(P.MaxAttribute,BaseValue+Player->FoodRules().BriocheBonus);
						return FText::FromString(FString::Printf(TEXT("%s +%d  →  %d"),Attribute==1?TEXT("力"):TEXT("技"),Target-BaseValue,Target));
					})]]];
	}

	TSharedRef<SWidget> STownPlayUI::MealDetail()
	{
		auto HasFood=[this]{
			if (!Player.IsValid()) return false;
			const auto& P=Player->GetProfile();
			return P.CountItem(TownMeals::Bread) || P.CountItem(TownMeals::Brioche);
		};
		auto Chosen=[this]()->uint8{return Player.IsValid()?Player->SelectedFood():0;};
		auto CanPick=[this,Chosen]{
			if (Chosen()!=TownMeals::Brioche || !Player.IsValid()) return EVisibility::Collapsed;
			const auto W=Player->Meal();
			return W.Id && W.Id!=Player->GetProfile().Meals.Fed?EVisibility::Visible:EVisibility::Collapsed;
		};
		return SNew(SVerticalBox)
		.Visibility_Lambda([this,Chosen,HasFood]{
			return Player.IsValid() && (Chosen() || !HasFood())?EVisibility::SelfHitTestInvisible:EVisibility::Collapsed;
		})
		+SVerticalBox::Slot().AutoHeight().Padding(3,7,3,5)
		[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&Rule)]]
		+SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(48).HeightOverride(48)[SNew(SImage).Image_Lambda([this,Chosen]{return &Goods[Chosen()?Chosen():3];})]]
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(7,0,0,0)
			[
				SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()
				[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this,Chosen]{
					if (!Player.IsValid()) return FText::GetEmpty();
					if (!Chosen()) return FText::FromString(TEXT("背包里没有面包"));
					return FText::FromString(FString::Printf(TEXT("%s ×%d"),FTownProfile::ItemName(Chosen()),Player->GetProfile().CountItem(Chosen())));
				})]
				+SVerticalBox::Slot().AutoHeight().Padding(0,2,0,0)
				[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Umber).Text_Lambda([this,Chosen]{
					if (!Player.IsValid()) return FText::GetEmpty();
					const auto W=Player->Meal();
					if (!Chosen())
					{
						const auto* Map=Player->GetWorld()->GetSubsystem<UTownWalkMap>();
						FString Where=TEXT("绿白篷商店");
						if (Map && Map->ShopStep.IsSet() && Player->GetPawn() && Player->PlayerCameraManager)
						{
							const FVector Here=Player->GetPawn()->GetActorLocation();
							const FVector D=Player->PlayerCameraManager->GetCameraRotation().UnrotateVector(Map->ShopStep.GetValue()-Here);
							const TCHAR* Labels[]={TEXT("右"),TEXT("右上"),TEXT("上"),TEXT("左上"),TEXT("左"),TEXT("左下"),TEXT("下"),TEXT("右下")};
							const int32 Direction=(FMath::RoundToInt32(FMath::Atan2(D.Z,D.Y)*4/UE_DOUBLE_PI)+8)%8;
							Where=Map->AtShop(Here)?FString(TEXT("按 E 交易")):FString::Printf(TEXT("商店在%s方"),Labels[Direction]);
						}
						return FText::FromString(FString::Printf(TEXT("%s · 普通面包 %d 金币"),*Where,Player->ShopPrice(3)));
					}
					if (Chosen()<3) return FText::FromString(TEXT("交易物资，可在商店出售"));
					if (!W.Id || W.Id==Player->GetProfile().Meals.Fed) return FText::FromString(TEXT("下次进食  ")+W.NextText());
					if (Chosen()==4) return FText::FromString(TEXT("解除饥饿，任选一项加成至 ")+W.NextText());
					return FText::FromString(TEXT("饱餐一顿，解除饥饿和属性惩罚"));
				})]
			]
		]
		+SVerticalBox::Slot().AutoHeight().Padding(2,4)
		[SNew(SHorizontalBox).Visibility_Lambda(CanPick)
			+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,4,0)[MealChoice(1)]
			+SHorizontalBox::Slot().FillWidth(1).Padding(4,0,0,0)[MealChoice(2)]]
		+SVerticalBox::Slot().AutoHeight()
		[SNew(SBox).HeightOverride(38).Visibility_Lambda([Chosen]{return Chosen()?EVisibility::Visible:EVisibility::Collapsed;})
			[SNew(SButton).ButtonStyle(&Pay).HAlign(HAlign_Center).VAlign(VAlign_Center).ContentPadding(0).IsFocusable(false)
				.IsEnabled_Lambda([this]{return Player.IsValid() && Player->EatProblem().IsEmpty();})
				.OnClicked_Lambda([this]{if(Player.IsValid()) Player->EatSelected();return FReply::Handled();})
				[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ivory).Text_Lambda([this]{
					if (!Player.IsValid()) return FText::GetEmpty();
					const FString Problem=Player->EatProblem();
					return FText::FromString(Problem.IsEmpty()?FString(TEXT("吃掉 1 份  ·  "))+Player->Meal().Name():Problem);
				})]]];
	}

	TSharedRef<SWidget> STownPlayUI::FoodEffect()
	{
		return SNew(SBorder).BorderImage(&Healthy).Padding(7,2).Visibility_Lambda([this]{
			return Player.IsValid() && Player->FoodFlash()>0 ? EVisibility::HitTestInvisible:EVisibility::Collapsed;
		})
		[SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(32).HeightOverride(32)[SNew(SImage).Image_Lambda([this]{
				return &Goods[Player.IsValid() && Player->EatenItem()==4?4:3];
			})]]
			+SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[Text(TEXT("已饱餐"),12,FLinearColor(FColor::FromHex(TEXT("B5FF99"))))]];
	}

	TSharedRef<SWidget> STownPlayUI::DeathPanel()
	{
		return SNew(SBorder).BorderImage(&Plate).Padding(27,21)
		.Visibility_Lambda([this]{const auto* GS=Town();
				const auto* Fight=GS && Player.IsValid()?GS->Duel().Find(Cast<ATownCharacter>(Player->GetPawn())):nullptr;
				if (Fight && (!Fight->FallAt || GS->GetServerWorldTimeSeconds()<Fight->FallAt+1.12)) return EVisibility::Collapsed;
				return Player.IsValid() && Player->Dead() && !Player->IsGMOpen()?EVisibility::Visible:EVisibility::Collapsed;})
		[SNew(SVerticalBox)
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(STextBlock).Font(Font(20)).ColorAndOpacity(WarningRed).Text_Lambda([this]{return FText::FromString(Player.IsValid() && Player->GetProfile().bArrested?TEXT("抢劫失败 · 已被捕"):TEXT("连续三餐未进食"));})]
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,8)
			[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this]{return FText::FromString(Player.IsValid() && Player->GetProfile().bArrested?TEXT("被押往警局，本次生存结束"):TEXT("因饥饿死亡，本次生存结束"));})]
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Umber).Text_Lambda([this]{
				return Player.IsValid() && Player->CanUseGM()?FText::FromString(TEXT("测试服可按 F2 选择「复活」")):FText::GetEmpty();
			})]];
	}
}
