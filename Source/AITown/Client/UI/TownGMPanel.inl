		int32 GMPage=0;
		int32 GMTarget=0;
		int32 ResidentTab=0;
		int32 RaidTarget=5;
		int32 SitePage=0;

		TArray<int32> OwnedSites() const
		{
			TArray<int32> Sites;
			const auto* GS=Town();
			if (!GS || !Player.IsValid() || !Player->GmNpcIds.IsValidIndex(GMTarget)) return Sites;
			const auto Id=Player->GmNpcIds[GMTarget];
			const auto& Plots=GS->GetPlots();
			for (int32 I=0; I<Plots.Num(); ++I)
				if (Plots[I].OwnerId==Id && GS->GetBeds().IsValidIndex(I)) Sites.Add(I);
			return Sites;
		}

		int32 PageCount() const { return FMath::Max(1,(OwnedSites().Num()+1)/2); }

		int32 OwnedIndex(int32 Row) const
		{
			const auto Sites=OwnedSites();
			const int32 Offset=FMath::Min(SitePage,PageCount()-1)*2+Row;
			return Sites.IsValidIndex(Offset) ? Sites[Offset] : INDEX_NONE;
		}

		void InspectResident()
		{
			SitePage=0;
			if (GMPage==AgentPage) { SyncAgent(); return; }
			if (GMTarget==Partner) Partner=GMTarget==0?1:0;
			if (GMTarget==RaidTarget) RaidTarget=5;
			ExecuteGM(ResidentTab==5?TEXT("npc robinfo @"):ResidentTab==4 ? TEXT("npc tradeinfo @") : ResidentTab==3 ? TEXT("npc meal @") : ResidentTab==2 ? TEXT("npc action @") : ResidentTab==1 ? TEXT("npc path @") : TEXT("npc info @"));
		}

		void ExecuteGM(FString Cmd)
		{
			if(!Player.IsValid()) return;
			if (Cmd==TEXT("$map")) { Player->ToggleGM(); Player->ToggleTownMap(); return; }
			if(Cmd.Contains(TEXT("@")))
			{
				if(!Player->GmNpcIds.IsValidIndex(GMTarget)) { Player->SendGM(TEXT("npc list")); return; }
				Cmd.ReplaceInline(TEXT("@"),*LexToString(Player->GmNpcIds[GMTarget]));
			}
			Player->SendGM(Cmd);
		}

		TSharedRef<SWidget> GMPanel()
		{
			auto Switches=[this](bool Residents) {
				auto Strip=SNew(SHorizontalBox);
				const TArray<FString> Categories={TEXT("居民"),TEXT("角色"),TEXT("时间/生存"),TEXT("交易"),TEXT("战斗")};
				for(int I=0;I<5;++I)
				{
					auto Active=[this,Residents,I] {return (Residents ? GMTarget:GMPage)==I;};
					Strip->AddSlot().Padding(2,0).FillWidth(1)
					[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).OnClicked_Lambda([this,Residents,I] {
						if(Residents) { GMTarget=I; InspectResident(); }
						else GMPage=I;
						return FReply::Handled();
					})
					[SNew(SBorder).HAlign(HAlign_Center).Padding(3,7)
						.BorderImage_Lambda([Active]()->const FSlateBrush*{return Active()?&Hint:&Plate;})
						[SNew(STextBlock).Font(Font(12)).ColorAndOpacity_Lambda([Active](){return FSlateColor(Active()?Ivory:Pine);})
							.Text_Lambda([this,Residents,I,Title=Categories[I]]{
								if(!Residents) return FText::FromString(Title);
								return FText::FromString(Player.IsValid() && Player->GmNpcNames.IsValidIndex(I)?
									Player->GmNpcNames[I] : FString(TEXT("…")));
							})]]];
				}
				return Strip;
			};
			auto Tabs=SNew(SVerticalBox);
			auto AddTab=[&](int32 Index){
				auto Body=SNew(SVerticalBox).Visibility_Lambda([this,Index]{
					return GMPage==Index ? EVisibility::Visible:EVisibility::Collapsed;
				});
				Tabs->AddSlot().AutoHeight()[Body];
				return Body;
			};
			auto Label=[](TSharedRef<SVerticalBox> Body,const TCHAR* Title){
				Body->AddSlot().AutoHeight().Padding(4,10,0,3)[Text(Title,11)];
			};
			auto Row=[this](TSharedRef<SVerticalBox> Body,const TArray<TPair<FString,FString>>& Options) {
				auto Buttons=SNew(SHorizontalBox);
				for(const auto& Option:Options)
				{
					Buttons->AddSlot().FillWidth(1).Padding(2,0)
					[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(3,6)).HAlign(HAlign_Center)
						.OnClicked_Lambda([this,Cmd=Option.Value]{
							ExecuteGM(Cmd);
							return FReply::Handled();
						})[Text(*Option.Key,12)]];
				}
				Body->AddSlot().AutoHeight().Padding(0,5,0,0)[Buttons];
			};
			auto Residents=AddTab(0);
			Residents->AddSlot().AutoHeight().Padding(4,10,0,6)
			[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Pine).Text_Lambda([this]{
				if (!Player.IsValid() || !Player->GmNpcIds.IsValidIndex(GMTarget) || !Player->GmNpcNames.IsValidIndex(GMTarget)) return FText::FromString(TEXT("等待居民名单"));
				return FText::FromString(FString::Printf(TEXT("当前居民   %s  #%lld     ·     资产存档，开关重启后关闭"),
					*Player->GmNpcNames[GMTarget],Player->GmNpcIds[GMTarget]));
			})];
			Residents->AddSlot().AutoHeight()[Switches(true)];
			for (int32 Line=0;Line<2;++Line)
			{
			auto Sections=SNew(SHorizontalBox);
			for (int32 Tab=Line*3; Tab<Line*3+3; ++Tab)
				Sections->AddSlot().FillWidth(1).Padding(2,6,2,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).OnClicked_Lambda([this,Tab] {
					ResidentTab=Tab;
					InspectResident();
					return FReply::Handled();
				})[SNew(SBorder).HAlign(HAlign_Center).Padding(2,5)
					.BorderImage_Lambda([this,Tab]()->const FSlateBrush*{return ResidentTab==Tab ? &Hint : &Plate;})
					[SNew(STextBlock).Font(Font(12)).Text(FText::FromString(Tab==5 ? TEXT("抢劫战斗") : Tab==4 ? TEXT("物资交易") : Tab==3 ? TEXT("饮食生存") : Tab==2 ? TEXT("生产行为") : Tab==1 ? TEXT("移动调试") : TEXT("基础资料")))
						.ColorAndOpacity_Lambda([this,Tab]{return FSlateColor(ResidentTab==Tab ? Ivory : Pine);})]]];
			Residents->AddSlot().AutoHeight()[Sections];
			}
			auto Info=SNew(SVerticalBox).Visibility_Lambda([this]{return ResidentTab!=0 ? EVisibility::Collapsed : EVisibility::Visible;});
			auto Travel=SNew(SVerticalBox).Visibility_Lambda([this]{return ResidentTab==1 ? EVisibility::Visible : EVisibility::Collapsed;});
			Residents->AddSlot().AutoHeight()[Info];
			Residents->AddSlot().AutoHeight()[Travel];
			Row(Info,{{TEXT("名单"),TEXT("npc list")},{TEXT("查属性"),TEXT("npc info @")},{TEXT("前往附近"),TEXT("npc goto @")},{TEXT("重新读档"),TEXT("npc reload @")}});
			Label(Info,TEXT("设置金币和体力"));
			Row(Info,{{TEXT("设为 20 金"),TEXT("npc coins @ 20")},{TEXT("设为 100 金"),TEXT("npc coins @ 100")},{TEXT("体力设为 3"),TEXT("npc stamina @ 3")},{TEXT("体力回满"),TEXT("npc stamina @ 5")}});
			Label(Info,TEXT("发放物品"));
			Row(Info,{{TEXT("小麦 +5"),TEXT("npc additem @ 1 5")},{TEXT("鲜鱼 +5"),TEXT("npc additem @ 2 5")},{TEXT("面包 +1"),TEXT("npc additem @ 3 1")},{TEXT("高级面包 +1"),TEXT("npc additem @ 4 1")}});
			Travel->AddSlot().AutoHeight().Padding(4,8,0,2)
			[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Pine).Text_Lambda([this]{
				return FText::FromString(Player.IsValid() && Player->GmRoute.Subject ?
					Player->RouteSummary() : FString(TEXT("选择居民后查看路径，@ 代表当前居民")));
			})];
			Row(Travel,{{TEXT("去商店"),TEXT("npc move @ shop")},{TEXT("去农田"),TEXT("npc move @ farm")},{TEXT("去湖边"),TEXT("npc move @ lake")},{TEXT("去警局"),TEXT("npc move @ police")},{TEXT("回家"),TEXT("npc move @ home")}});
			Row(Travel,{{TEXT("走到我身边"),TEXT("npc come @")},{TEXT("停止移动"),TEXT("npc stop @")},{TEXT("传送至居民"),TEXT("npc goto @")}});
			Row(Travel,{{TEXT("显示路径"),TEXT("npc path @")},{TEXT("隐藏路径"),TEXT("npc path off")},{TEXT("移动详情"),TEXT("npc moveinfo @")},{TEXT("全图查看"),TEXT("$map")}});
			Row(Travel,{{TEXT("全员集合"),TEXT("npc comeall")},{TEXT("全员停止"),TEXT("npc stopall")},{TEXT("全员回家"),TEXT("npc homeall")}});
			auto Work=SNew(SVerticalBox).Visibility_Lambda([this]{return ResidentTab==2 ? EVisibility::Visible : EVisibility::Collapsed;});
			Residents->AddSlot().AutoHeight()[Work];
			Work->AddSlot().AutoHeight().Padding(4,8,0,2)
			[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this]{
				if (!Player.IsValid() || !Player->GmNpcIds.IsValidIndex(GMTarget)) return FText::GetEmpty();
				const auto& V=Player->GmProduction;
				if (V.Id!=Player->GmNpcIds[GMTarget]) return FText::FromString(TEXT("点击「查看行为」同步居民状态"));
				return FText::FromString(FString::Printf(TEXT("体力 %d/%d     %s"),V.Stamina,FTownProfile::MaxStamina,*V.Summary));
			})];
			Row(Work,{{TEXT("自动种植"),TEXT("npc plant @")},{TEXT("自动捕鱼"),TEXT("npc fish @")},{TEXT("收获小麦"),TEXT("npc harvest @ wheat")},{TEXT("收获鲜鱼"),TEXT("npc harvest @ fish")}});
			Row(Work,{{TEXT("查看行为"),TEXT("npc action @")},{TEXT("取消行为"),TEXT("npc cancel @")},{TEXT("传送至居民"),TEXT("npc goto @")},{TEXT("全图查看"),TEXT("$map")}});
			Row(Work,{{TEXT("全员种植"),TEXT("npc plantall")},{TEXT("全员捕鱼"),TEXT("npc fishall")},{TEXT("查看地块"),TEXT("npc sites @")}});
			Work->AddSlot().AutoHeight().Padding(4,7,2,0)
			[SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Pine).Text_Lambda([this]{
					const int32 Count=OwnedSites().Num();
					if (!Count) return FText::FromString(TEXT("暂未拥有农田或鱼网"));
					return FText::FromString(FString::Printf(TEXT("持有 %d 处     第 %d / %d 页"),Count,FMath::Min(SitePage+1,PageCount()),PageCount()));
				})]
				+SHorizontalBox::Slot().AutoWidth().Padding(2,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(9,3)).IsEnabled_Lambda([this]{return SitePage>0;})
					.OnClicked_Lambda([this]{SitePage=FMath::Max(0,FMath::Min(SitePage,PageCount()-1)-1);return FReply::Handled();})[Text(TEXT("上页"),11)]]
				+SHorizontalBox::Slot().AutoWidth()
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(9,3)).IsEnabled_Lambda([this]{return SitePage+1<PageCount();})
					.OnClicked_Lambda([this]{++SitePage;return FReply::Handled();})[Text(TEXT("下页"),11)]]];
			for (int32 SlotIndex=0; SlotIndex<2; ++SlotIndex)
			{
				Work->AddSlot().AutoHeight().Padding(4,4,2,0)
				[SNew(SHorizontalBox).Visibility_Lambda([this,SlotIndex]{
					return OwnedIndex(SlotIndex)>=0 ? EVisibility::Visible : EVisibility::Collapsed;
				})
				+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this,SlotIndex]{
					const int32 I=OwnedIndex(SlotIndex);
					if (I<0) return FText::GetEmpty();
					const auto* GS=Town();
					const auto& Plot=GS->GetPlots()[I];
					const auto State=Plot.Stage==ETownSiteStage::Ready ? FString(TEXT("可收获")) :
						Plot.Stage==ETownSiteStage::Working ? FString(TEXT("工作中")) :
						FString::Printf(TEXT("剩余 %lld 分钟"),FMath::Max<int64>(0,Plot.ReadyMinute-GS->GetTownTime().TotalMinutes));
					return FText::FromString(FString::Printf(TEXT("%s #%d      %s"),GS->GetBeds()[I].bFishing ? TEXT("鱼网") : TEXT("农田"),I,*State));
				})]
				+SHorizontalBox::Slot().AutoWidth()
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(12,4)).IsEnabled_Lambda([this,SlotIndex]{
					const int32 I=OwnedIndex(SlotIndex);
					return I>=0 && Town()->GetPlots()[I].Stage==ETownSiteStage::Ready;
				}).OnClicked_Lambda([this,SlotIndex]{
					const int32 I=OwnedIndex(SlotIndex);
					if (I>=0) ExecuteGM(FString::Printf(TEXT("npc harvest @ %d"),I));
					return FReply::Handled();
				})[Text(TEXT("前往收获"),11)]]];
			}
			auto Food=SNew(SVerticalBox).Visibility_Lambda([this]{return ResidentTab==3 ? EVisibility::Visible : EVisibility::Collapsed;});
			Residents->AddSlot().AutoHeight()[Food];
			auto Selected=[this]() -> const FTownProductionView* {
				if (!Player.IsValid() || !Player->GmNpcIds.IsValidIndex(GMTarget)) return nullptr;
				const auto& V=Player->GmProduction;
				return V.Id==Player->GmNpcIds[GMTarget] ? &V : nullptr;
			};
			auto Banner=SNew(SHorizontalBox);
			Food->AddSlot().AutoHeight().Padding(2,6,2,0)
			[SNew(SBorder).BorderImage(&Hint).Padding(10,5)[Banner]];
			Banner->AddSlot().FillWidth(1).VAlign(VAlign_Center)
			[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Ivory).Text_Lambda([Selected]{
				const auto* V=Selected();
				return FText::FromString(V ? V->Meal : FString(TEXT("点「查餐次」同步居民状态")));
			})];
			for (int32 I=0;I<3;++I)
				Banner->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[SNew(SBox).WidthOverride(19).HeightOverride(19)
					[SNew(SImage).Image(&Art[Heart]).ColorAndOpacity_Lambda([Selected,I]{
						auto* V=Selected();
						return FSlateColor(V && V->Hearts>I ? FLinearColor::White : FLinearColor(.18f,.18f,.18f,.65f));
					})]];
			Food->AddSlot().AutoHeight().Padding(5,4,0,0)
			[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Pine).Text_Lambda([Selected]{
				const auto* V=Selected();
				return V ? FText::FromString(FString::Printf(TEXT("漏餐结算%s    %s\n%s\n行为  ·  %s"),
					V->bSurvival ? TEXT("已开") : TEXT("已关"),*V->Attributes,*V->Assets,*V->Summary)) : FText::GetEmpty();
			})];
			Row(Food,{{TEXT("购普通 ×1"),TEXT("npc buy @ bread 1")},{TEXT("购普通 ×3"),TEXT("npc buy @ bread 3")},{TEXT("购高级 ×1"),TEXT("npc buy @ brioche 1")}});
			Row(Food,{{TEXT("吃普通面包"),TEXT("npc eat @ bread")},{TEXT("吃高级 · 力"),TEXT("npc eat @ brioche power")},{TEXT("吃高级 · 技"),TEXT("npc eat @ brioche skill")}});
			Row(Food,{{TEXT("开启结算"),TEXT("npc survival @ on")},{TEXT("关闭结算"),TEXT("npc survival @ off")},{TEXT("全服下一餐"),TEXT("meal next")}});
			Row(Food,{{TEXT("正常"),TEXT("npc hunger @ 0")},{TEXT("饥饿"),TEXT("npc hunger @ 1")},{TEXT("极饿"),TEXT("npc hunger @ 2")},{TEXT("死亡"),TEXT("npc hunger @ 3")},{TEXT("复活"),TEXT("npc revive @")}});
			Row(Food,{{TEXT("查餐次"),TEXT("npc meal @")},{TEXT("查看路径"),TEXT("npc path @")},{TEXT("取消行为"),TEXT("npc cancel @")},{TEXT("前往附近"),TEXT("npc goto @")}});
			Residents->AddSlot().AutoHeight()[TradePanel()];
			auto Raid=SNew(SVerticalBox).Visibility_Lambda([this]{return ResidentTab==5?EVisibility::Visible:EVisibility::Collapsed;});
			Residents->AddSlot().AutoHeight()[Raid];
			Raid->AddSlot().AutoHeight().Padding(2,6,2,3)
			[SNew(SBorder).BorderImage(&Hint).Padding(10,5)
				[SNew(STextBlock).ColorAndOpacity(Ivory).Font(Font(11)).Text_Lambda([this]{
					const auto* V=TradeView();
					return FText::FromString(V?V->RaidStats:FString(TEXT("同步战斗状态…")));
				})]];
			auto Targets=SNew(SHorizontalBox);
			Raid->AddSlot().AutoHeight().Padding(2,3)[Targets];
			Targets->AddSlot().AutoWidth().Padding(3,0,7,0).VAlign(VAlign_Center)[Text(TEXT("目标"),11)];
			for (int32 I=0;I<=5;++I)
				Targets->AddSlot().FillWidth(1).Padding(2,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0)
					.Visibility_Lambda([this,I]{return GMTarget==I?EVisibility::Collapsed:EVisibility::Visible;})
					.OnClicked_Lambda([this,I]{RaidTarget=I;return FReply::Handled();})
					[SNew(SBorder).HAlign(HAlign_Center).Padding(1,5)
						.BorderImage_Lambda([this,I]()->const FSlateBrush*{return RaidTarget==I?&Hint:&Plate;})
						[SNew(STextBlock).Font(Font(11)).ColorAndOpacity_Lambda([this,I]{return FSlateColor(RaidTarget==I?Ivory:Pine);})
							.Text_Lambda([this,I]{
								if (I==5) return FText::FromString(TEXT("玩家"));
								return Player.IsValid() && Player->GmNpcNames.IsValidIndex(I)?FText::FromString(Player->GmNpcNames[I]):FText::GetEmpty();
							})]]];
			Raid->AddSlot().AutoHeight().Padding(6,4)
			[SNew(STextBlock).ColorAndOpacity(Pine).Font(Font(11)).Text_Lambda([this]{
				const auto* V=TradeView();
				return V && V->RaidTargets.IsValidIndex(RaidTarget)?FText::FromString(V->RaidTargets[RaidTarget]):FText::FromString(TEXT("请选择目标"));
			})];
			auto Chase=SNew(SHorizontalBox);
			Raid->AddSlot().AutoHeight().Padding(0,3)[Chase];
			Chase->AddSlot().FillWidth(1).Padding(2,0)
			[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).OnClicked_Lambda([this]{
				if (TradeView() && (RaidTarget==5 || Player->GmNpcIds.IsValidIndex(RaidTarget)))
					ExecuteGM(FString(TEXT("npc rob @ "))+(RaidTarget==5?FString(TEXT("me")):LexToString(Player->GmNpcIds[RaidTarget])));
				return FReply::Handled();
			})[SNew(SBorder).BorderImage(&Hint).HAlign(HAlign_Center).Padding(1,6)[Text(TEXT("前往抢劫"),12,Ivory)]]];
			for (int32 I=0;I<3;++I)
				Chase->AddSlot().FillWidth(1).Padding(2,0)
				[SNew(SButton).ButtonStyle(&Action).HAlign(HAlign_Center).ContentPadding(FMargin(3,6))
					.OnClicked_Lambda([this,I]{
						ExecuteGM(I==0?TEXT("npc cancel @"):I==1?TEXT("npc path @"):TEXT("npc goto @"));
						return FReply::Handled();
					})[Text(I==0?TEXT("取消追击"):I==1?TEXT("查看路径"):TEXT("前往居民"),12)]];
			Row(Raid,{{TEXT("随机胜负"),TEXT("npc robmode @ auto")},{TEXT("下次必胜"),TEXT("npc robmode @ win")},{TEXT("下次必败"),TEXT("npc robmode @ lose")}});
			Row(Raid,{{TEXT("解除保护"),TEXT("npc protection @ clear")},{TEXT("清除案底"),TEXT("npc crime @ clear")},{TEXT("复活"),TEXT("npc revive @")},{TEXT("战斗列表"),TEXT("battle list")}});
			Raid->AddSlot().AutoHeight().Padding(5,7,0,0)
			[SNew(STextBlock).ColorAndOpacity(Pine).Font(Font(11)).Text_Lambda([this]{
				const auto* V=TradeView();
				return FText::FromString(V && !V->RaidLast.IsEmpty()?FString(TEXT("最近 · "))+V->RaidLast:FString(TEXT("保护、案底、复活作用于上方选中的居民")));
			})];
			auto SelfTab=AddTab(1);
			Label(SelfTab,TEXT("个人资料  ·  修改后自动保存"));
			Row(SelfTab,{{TEXT("小麦 +1"),TEXT("wheat 1")},{TEXT("鲜鱼 +1"),TEXT("fish 1")},{TEXT("金币 +5"),TEXT("coins 5")},{TEXT("金币 -5"),TEXT("coins -5")}});
			Row(SelfTab,{{TEXT("体力 -1"),TEXT("stamina -1")},{TEXT("体力 -3"),TEXT("stamina -3")},{TEXT("体力 -5"),TEXT("stamina -5")}});
			Row(SelfTab,{{TEXT("玩家力 12"),TEXT("power 12")},{TEXT("清除案底"),TEXT("crime clear")},{TEXT("复活"),TEXT("revive")}});
			Label(SelfTab,TEXT("随身食物"));
			Row(SelfTab,{{TEXT("普通面包 +3"),TEXT("bread 3")},{TEXT("高级面包 +3"),TEXT("brioche 3")},{TEXT("重置本餐"),TEXT("meal reset")}});
			auto ClockTab=AddTab(2);
			Label(ClockTab,TEXT("世界时间  ·  全服生效"));
			Row(ClockTab,{{TEXT("上午"),TEXT("time 08:00")},{TEXT("正午"),TEXT("time 12:00")},{TEXT("傍晚"),TEXT("time 18:00")},{TEXT("夜晚"),TEXT("time 21:00")}});
			Row(ClockTab,{{TEXT("暂停"),TEXT("speed 0")},{TEXT("正常"),TEXT("speed 1")},{TEXT("5 倍"),TEXT("speed 5")},{TEXT("10 倍"),TEXT("speed 10")}});
			Label(ClockTab,TEXT("三餐  ·  向前推进时间会触发结算"));
			Row(ClockTab,{{TEXT("截止前 5 分钟"),TEXT("meal edge")},{TEXT("下一餐"),TEXT("meal next")}});
			Label(ClockTab,TEXT("个人饥饿状态"));
			Row(ClockTab,{{TEXT("解饿"),TEXT("hunger 0")},{TEXT("漏一餐"),TEXT("hunger 1")},{TEXT("漏两餐"),TEXT("hunger 2")},{TEXT("饿死"),TEXT("hunger 3")}});
			auto MarketTab=AddTab(3);
			Label(MarketTab,TEXT("个人备货与议价"));
			Row(MarketTab,{{TEXT("鲜鱼 +5"),TEXT("fish 5")},{TEXT("小麦 +5"),TEXT("wheat 5")},{TEXT("重谈两种货"),TEXT("market clear")}});
			Row(MarketTab,{{TEXT("鲜鱼 +10"),TEXT("fish 10")},{TEXT("小麦 +10"),TEXT("wheat 10")}});
			Label(MarketTab,TEXT("世界采购与阿福"));
			Row(MarketTab,{{TEXT("查看采购"),TEXT("market info")},{TEXT("刷新采购"),TEXT("market refresh")},{TEXT("立即交货"),TEXT("market deliver")}});
			Row(MarketTab,{{TEXT("鱼 20 份 × 10 金"),TEXT("market fish 20 10")},{TEXT("麦 20 份 × 8 金"),TEXT("market wheat 20 8")}});
			Row(MarketTab,{{TEXT("鱼已收满"),TEXT("market fish 0 10")},{TEXT("麦已收满"),TEXT("market wheat 0 8")}});
			Row(MarketTab,{{TEXT("阿福 0 金"),TEXT("market cash 0")},{TEXT("阿福 50 金"),TEXT("market cash 50")},{TEXT("阿福 150 金"),TEXT("market cash 150")}});
			auto BattleTab=AddTab(4);
			Label(BattleTab,TEXT("抢劫结果  ·  仅下一次"));
			Row(BattleTab,{{TEXT("下次必胜"),TEXT("rob win")},{TEXT("下次必败"),TEXT("rob lose")},{TEXT("随机胜负"),TEXT("rob auto")}});
			Label(BattleTab,TEXT("阿福  ·  重置会覆盖其资产"));
			Row(BattleTab,{{TEXT("重置阿福"),TEXT("npc reset")},{TEXT("解除保护"),TEXT("npc clear")},{TEXT("阿福力 5"),TEXT("npc power 5")},{TEXT("阿福力 15"),TEXT("npc power 15")}});
			auto Toggle = [this]() {
				if (Player.IsValid()) Player->ToggleGM();
				return FReply::Handled();
			};
			return SNew(SVerticalBox).Visibility_Lambda([this] {
				return Player.IsValid() && Player->CanUseGM() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
			})
			+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SButton).ButtonStyle(&Action).OnClicked_Lambda(Toggle).ContentPadding(FMargin(15,7))
				[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this] {
					return FText::FromString(Player.IsValid() && Player->IsGMOpen() ? TEXT("收起  ·  F2") : TEXT("GM  ·  F2"));
				})]
			]
			+SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
			[SNew(SBox).WidthOverride(844).HeightOverride(536).Visibility_Lambda([this]{
				return GMPage==AgentPage && Player.IsValid() && Player->IsGMOpen()?EVisibility::Visible:EVisibility::Collapsed;
			})[AgentPanel(Switches(true))]]
			+SVerticalBox::Slot().AutoHeight().Padding(120,8,0,0)
			[
				SNew(SBox).WidthOverride(458).Visibility_Lambda([this] {
					return GMPage!=AgentPage && Player.IsValid() && Player->IsGMOpen() ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					SNew(SBorder).BorderImage(&Plate).Padding(15,12)
					[
						SNew(SVerticalBox)
						+SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("GM 调试"),15)]
							+SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)
							[SNew(SButton).ButtonStyle(&HintButton).ContentPadding(FMargin(16,5))
								.OnClicked_Lambda([this]{GMPage=AgentPage; SyncAgent(); return FReply::Handled();})
								[Text(TEXT("AI 决策"),12,Ivory)]]
							+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
							[
								SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this] {
									const auto* GS = Player.IsValid() ? Player->GetWorld()->GetGameState<ATownGameState>() : nullptr;
									if (!GS) return FText::GetEmpty();
									const int32 Rate = GS->GetClockSpeed();
									return FText::FromString(Rate ? FString::Printf(TEXT("全服  ×%d"),Rate) : FString(TEXT("时钟已暂停")));
								})
							]
						]
						+SVerticalBox::Slot().AutoHeight().Padding(0,10,0,0)[Switches(false)]
						+SVerticalBox::Slot().AutoHeight()[Tabs]
						+SVerticalBox::Slot().AutoHeight().Padding(2,10,2,0)
						[
							SNew(SHorizontalBox)
							+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,6,0)
							[
								SNew(SBorder).BorderImage(&Track).Padding(10,5).VAlign(VAlign_Center)
								[
									SAssignNew(Command,SEditableText).Font(Font(13)).ColorAndOpacity(Pine)
									.HintText(FText::FromString(TEXT("输入指令，如 npc move @ 120 208")))
									.OnTextCommitted_Lambda([this](const FText& Value, ETextCommit::Type How) {
										if (How == ETextCommit::OnEnter && Player.IsValid()) ExecuteGM(Value.ToString());
									})
								]
							]
							+SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(14,6))
								.OnClicked_Lambda([this] {
									if (Player.IsValid()) ExecuteGM(Command->GetText().ToString());
									return FReply::Handled();
								})[Text(TEXT("执行"),12)]
							]
						]
						+SVerticalBox::Slot().AutoHeight().Padding(4,8,0,0)
						[
							SNew(SBox).MaxDesiredHeight(82)[SNew(SScrollBox)+SScrollBox::Slot()[
							SNew(STextBlock).Font(Font(11)).AutoWrapText(true).ColorAndOpacity(Pine).Text_Lambda([this] {
								if (!Player.IsValid() || Player->GetGMReply().IsEmpty())
									return FText::FromString(TEXT("@ 代表当前选中的居民，回车执行指令"));
								return FText::FromString(Player->GetGMReply());
							})]]
						]
					]
				]
			];
		}
