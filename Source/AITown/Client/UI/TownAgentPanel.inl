// Included in STownPlayUI. The selected actor is always matched by server ID.
		static constexpr int32 AgentPage=5;
		int32 AgentTab=0;
		int64 RequestedAgent=0;
		TArray<TSharedPtr<SScrollBox>> AgentScroll;

		int64 SelectedAgentId() const
		{
			return Player.IsValid() && Player->CanUseGM() && Player->IsGMOpen() && GMPage==AgentPage &&
				Player->GmNpcIds.IsValidIndex(GMTarget) ? Player->GmNpcIds[GMTarget] : 0;
		}

		const FTownAgentView* SelectedAgent() const
		{
			const auto Id=SelectedAgentId();
			return Id && Player->GmAgent.Id==Id ? &Player->GmAgent : nullptr;
		}

		void SyncAgent()
		{
			const int64 Id=SelectedAgentId();
			if (RequestedAgent==Id) return;
			RequestedAgent=Id;
			for (const auto& Scroll : AgentScroll) Scroll->ScrollToStart();
			if (Player.IsValid()) Player->ServerWatchAgent(Id);
		}

		using FAgentField=FString FTownAgentView::*;
		TSharedRef<SWidget> AgentField(FAgentField Field,int32 Size=12,FLinearColor Color=Pine)
		{
			return SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(Color).AutoWrapText(true).LineHeightPercentage(1.18f)
				.Text_Lambda([this,Field]{
					const auto* V=SelectedAgent();
					return V ? FText::FromString(V->*Field) : FText::GetEmpty();
				}).Visibility_Lambda([this,Field]{
					const auto* V=SelectedAgent();
					return V && !(V->*Field).IsEmpty()?EVisibility::Visible:EVisibility::Collapsed;
				});
		}

		TSharedRef<SWidget> AgentBody()
		{
			using V=FTownAgentView;
			auto Pages=SNew(SOverlay);
			auto Page=[&](int32 Index){
				auto Row=SNew(SHorizontalBox).Visibility_Lambda([this,Index]{
					return AgentTab==Index?EVisibility::Visible:EVisibility::Collapsed;
				});
				Pages->AddSlot()[Row];
				return Row;
			};
			auto Column=[this](TSharedRef<SHorizontalBox> Row,float Weight) {
				auto Body=SNew(SVerticalBox);
				TSharedPtr<SScrollBox> Scroll;
				Row->AddSlot().FillWidth(Weight).Padding(5,0)
				[SAssignNew(Scroll,SScrollBox).ScrollBarThickness(FVector2D(5,5))+SScrollBox::Slot().Padding(3,0,6,4)[Body]];
				AgentScroll.Add(Scroll);
				return Body;
			};
			auto Head=[](TSharedRef<SVerticalBox> Body,const TCHAR* Title){
				Body->AddSlot().AutoHeight().Padding(0,5,0,6)
				[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(SBox).WidthOverride(5).HeightOverride(15)[SNew(SImage).Image(&Rule).ColorAndOpacity(Gold)]]
					+SHorizontalBox::Slot().AutoWidth().Padding(7,0)[Text(Title,13)]
					+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&Rule)]]];
			};
			auto Main=Page(0);
			auto Plan=Column(Main,1.17f);
			Plan->AddSlot().AutoHeight().Padding(0,4)[AgentField(&V::Plan,12,Toast)];
			Plan->AddSlot().AutoHeight()[AgentField(&V::Goal,15)];
			Plan->AddSlot().AutoHeight().Padding(0,4)[AgentField(&V::Summary,11)];
			Head(Plan,TEXT("执行队列"));
			for (int32 I=0;I<8;++I)
			{
				auto Active=[this,I]{const auto* Data=SelectedAgent();return Data && Data->ActiveStep==I;};
				Plan->AddSlot().AutoHeight()
				[SNew(SBox).Padding(0,2).Visibility_Lambda([this,I]{
					const auto* Data=SelectedAgent();
					return Data && Data->Steps.IsValidIndex(I)?EVisibility::Visible:EVisibility::Collapsed;
				})[SNew(SBorder).Padding(12,5).BorderImage_Lambda([Active]()->const FSlateBrush*{return Active()?&Hint:&Track;})
					[SNew(STextBlock).Font(Font(12)).AutoWrapText(true)
						.ColorAndOpacity_Lambda([Active]{return FSlateColor(Active()?Ivory:Pine);})
						.Text_Lambda([this,I]{
							const auto* Data=SelectedAgent();
							return Data && Data->Steps.IsValidIndex(I)?FText::FromString(Data->Steps[I]):FText::GetEmpty();
						})]]];
			}
			Plan->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Toast).Text_Lambda([this]{
				const auto* Data=SelectedAgent();
				return Data && Data->Steps.IsEmpty()?FText::FromString(TEXT("没有待执行的步骤")):FText::GetEmpty();
			})];
			Plan->AddSlot().AutoHeight()[AgentField(&V::Candidate,11)];
			auto Detail=Column(Main,1.f);
			Head(Detail,TEXT("即时决策"));
			Detail->AddSlot().AutoHeight().Padding(0,1,0,8)[AgentField(&V::Instant)];
			Head(Detail,TEXT("执行反馈"));
			Detail->AddSlot().AutoHeight().Padding(0,1,0,8)[AgentField(&V::Feedback)];
			Head(Detail,TEXT("最近调用耗时"));
			Detail->AddSlot().AutoHeight()[AgentField(&V::Timing)];
			auto Memory=Page(1);
			auto Identity=Column(Memory,1.f);
			Head(Identity,TEXT("人设"));
			Identity->AddSlot().AutoHeight().Padding(0,0,0,5)[AgentField(&V::Persona)];
			Head(Identity,TEXT("游戏规则"));
			Identity->AddSlot().AutoHeight()[AgentField(&V::Rules,11)];
			auto Facts=Column(Memory,1.17f);
			Head(Facts,TEXT("实时环境"));
			Facts->AddSlot().AutoHeight().Padding(0,0,0,4)[AgentField(&V::Environment,11)];
			Head(Facts,TEXT("历史记忆"));
			Facts->AddSlot().AutoHeight()[AgentField(&V::History,11)];
			auto Log=Page(2);
			auto Calls=Column(Log,1.f);
			Head(Calls,TEXT("模型调用  ·  由新到旧"));
			Calls->AddSlot().AutoHeight().Padding(0,0,0,8)[Text(TEXT("首行是模型耗时，总计包含调度等待。"),11,Toast)];
			Calls->AddSlot().AutoHeight()[AgentField(&V::Calls)];
			auto Past=Column(Log,1.17f);
			Head(Past,TEXT("执行记录  ·  游戏时间"));
			Past->AddSlot().AutoHeight()[AgentField(&V::History)];
			return Pages;
		}

		TSharedRef<SWidget> AgentPanel(TSharedRef<SWidget> Residents)
		{
			auto Top=SNew(SHorizontalBox);
			Top->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(5,0)[Icon(Portrait,32)];
			Top->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("居民决策"),17)];
			const TCHAR* Tabs[]={TEXT("当前计划"),TEXT("四类记忆"),TEXT("调用与反馈")};
			for (int32 I=0; I<3; ++I)
			{
				Top->AddSlot().AutoWidth().Padding(3,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).OnClicked_Lambda([this,I]{
					AgentTab=I;
					return FReply::Handled();
				})[SNew(SBorder).Padding(17,7).BorderImage_Lambda([this,I]()->const FSlateBrush*{return AgentTab==I?&Hint:&Plate;})
					[SNew(STextBlock).Text(FText::FromString(Tabs[I])).Font(Font(12))
						.ColorAndOpacity_Lambda([this,I]{return FSlateColor(AgentTab==I?Ivory:Pine);})]]];
			}
			Top->AddSlot().AutoWidth().Padding(20,0,2,0)
			[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(14,6)).OnClicked_Lambda([this]{
				GMPage=0;
				SyncAgent();
				return FReply::Handled();
			})[Text(TEXT("返回 GM"),12)]];
			auto Controls=SNew(SHorizontalBox);
			const TPair<FString,FString> Commands[]={
				{TEXT("Mock"),TEXT("mock")},{TEXT("Flash"),TEXT("deepseek")},{TEXT("Pro"),TEXT("pro")},
				{TEXT("仅预览"),TEXT("preview")},{TEXT("单次执行"),TEXT("once")},{TEXT("自动"),TEXT("on")},
				{TEXT("重新规划"),TEXT("replan")},{TEXT("停止"),TEXT("off")}};
			for (int32 I=0; I<UE_ARRAY_COUNT(Commands); ++I)
			{
				Controls->AddSlot().FillWidth(1).Padding(I==3?16:2,0,2,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(1,6)).HAlign(HAlign_Center)
					.IsEnabled_Lambda([this,I]{
						const auto* V=SelectedAgent();
						return V && (I>=6 || !V->bEnabled);
					}).OnClicked_Lambda([this,Op=Commands[I].Value]{
						if (SelectedAgent()) ExecuteGM(TEXT("npc ai @ ")+Op);
						return FReply::Handled();
					})[Text(*Commands[I].Key,12)]];
			}
			return SNew(SBorder).BorderImage(&Plate).Padding(16,13)
			[SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()[Top]
				+SVerticalBox::Slot().AutoHeight().Padding(0,10,0,8)[Residents]
				+SVerticalBox::Slot().AutoHeight().Padding(2,0)
				[SNew(SBorder).BorderImage(&Hint).Padding(17,8)
					[SNew(SHorizontalBox)
						+SHorizontalBox::Slot().FillWidth(1)
						[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ivory).Text_Lambda([this]{
							const auto* V=SelectedAgent();
							return V && Player->GmNpcNames.IsValidIndex(GMTarget) ? FText::FromString(FString::Printf(TEXT("%s    /    %s     ·     %s"),
								*Player->GmNpcNames[GMTarget],*V->Model,*V->State)) : FText::FromString(TEXT("等待居民决策数据…"));
						})]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ivory).Text_Lambda([this]{
							const auto* V=SelectedAgent();
							return V?FText::FromString(FString::Printf(TEXT("累计请求   %d 次"),V->Requests)):FText::GetEmpty();
						})]]]
				+SVerticalBox::Slot().FillHeight(1).Padding(0,6,0,9)[AgentBody()]
				+SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)[Controls]
				+SVerticalBox::Slot().AutoHeight().Padding(6,0)
				[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().FillWidth(1)[Text(TEXT("查看免费   ·   Flash / Pro 发起决策时计费"),10,Toast)]
					+SHorizontalBox::Slot().AutoWidth()
					[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Pine).Text_Lambda([this]{
						if (!SelectedAgent() || !Player->GmNpcNames.IsValidIndex(GMTarget)) return FText::GetEmpty();
						const auto& Msg=Player->GetGMReply();
						return Msg.StartsWith(Player->GmNpcNames[GMTarget]+TEXT(" · ")) ?
							FText::FromString(Msg.Left(34).Replace(TEXT("\n"),TEXT(" "))) : FText::GetEmpty();
					})]]];
		}
