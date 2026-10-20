#include "Greybox/GreyboxPauseMenu.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/ClayAudio.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"

void FGreyboxPauseMenu::SetPage(EPage NewPage, int32 NewIndex)
{
	Page = NewPage;
	Index = NewIndex;
	DragSlider = INDEX_NONE;
}

int32 FGreyboxPauseMenu::ItemCount() const
{
	switch (Page)
	{
	case EPage::Menu: return 3;
	case EPage::Settings: return NumSettingsRows;
	case EPage::ConfirmRestart:
	case EPage::ConfirmQuit: return 2;
	default: return 0;
	}
}

bool FGreyboxPauseMenu::MouseIn(const APlayerController& PC, const FName& Name, FVector2D* OutMouse) const
{
	float X = 0.f, Y = 0.f;
	const FBox2D* R = UIRects.Find(Name);
	if (!R || !PC.GetMousePosition(X, Y))
	{
		return false;
	}
	if (OutMouse)
	{
		*OutMouse = FVector2D(X, Y);
	}
	return R->IsInside(FVector2D(X, Y));
}

bool FGreyboxPauseMenu::ClickedMenuButton(const APlayerController& PC) const
{
	float MouseX = 0.f, MouseY = 0.f;
	return PC.WasInputKeyJustPressed(EKeys::LeftMouseButton) && MenuButtonRect.bIsValid
		&& PC.GetMousePosition(MouseX, MouseY) && MenuButtonRect.IsInside(FVector2D(MouseX, MouseY));
}

void FGreyboxPauseMenu::Activate(int32 Item, const FHooks& Hooks)
{
	switch (Page)
	{
	case EPage::Menu:
		// 确认框默认选中「取消」，避免误操作
		SetPage(Item == 0 ? EPage::Settings : (Item == 1 ? EPage::ConfirmRestart : EPage::ConfirmQuit), Item == 0 ? 0 : 1);
		break;
	case EPage::ConfirmRestart:
	case EPage::ConfirmQuit:
		if (Item == 1)
		{
			SetPage(EPage::Menu, Page == EPage::ConfirmRestart ? 1 : 2);
			break;
		}
		{
			const bool bRestart = Page == EPage::ConfirmRestart;
			if (Hooks.SetOpen)
			{
				Hooks.SetOpen(false);
			}
			const TFunction<void()>& Then = bRestart ? Hooks.Restart : Hooks.Quit;
			if (Then)
			{
				Then();
			}
		}
		break;
	case EPage::Settings:
		if (Item == 7)
		{
			FClaySettings::Get().ResetToDefaults();
			if (Hooks.DisplayChanged)
			{
				Hooks.DisplayChanged();
			}
		}
		else if (Item == 8)
		{
			SetPage(EPage::Menu, 0);
		}
		else if (Item >= 5)
		{
			AdjustSetting(Item, 1, Hooks);
		}
		break;
	default:
		break;
	}
}

void FGreyboxPauseMenu::AdjustSetting(int32 Row, int32 Dir, const FHooks& Hooks)
{
	FClaySettings& S = FClaySettings::Get();
	if (Row < NumSliders)
	{
		S.SetSlider(Row, S.GetSlider(Row) + 0.1f * Dir);
		S.Save();
		ClayAudio::ApplyVolumes();
	}
	else if (Row == 5)
	{
		FClaySettings::SetQuality((FClaySettings::GetQuality() + Dir + 3) % 3);
	}
	else if (Row == 6)
	{
		FClaySettings::SetFullscreen(!FClaySettings::IsFullscreen());
	}
	if (Hooks.DisplayChanged)
	{
		Hooks.DisplayChanged();
	}
}

void FGreyboxPauseMenu::Tick(APlayerController& PC, const FHooks& Hooks)
{
	// 音效（决策 A3）：选中项变了「悬停」，点了「确认」，返回上一页「点击」；打开 / 关闭暂停菜单由控制器播
	const int32 PrevIndex = Index;
	const EPage PrevPage = Page;
	ON_SCOPE_EXIT
	{
		if (Page != PrevPage && Page != EPage::Closed && PrevPage != EPage::Closed)
		{
			ClayAudio::Play(&PC, TEXT("UI.Confirm"));
		}
		else if (Page == PrevPage && Index != PrevIndex)
		{
			ClayAudio::Play(&PC, TEXT("UI.Hover"));
		}
	};
	// Esc / 菜单按钮：子页面回到目录，目录关掉
	if (PC.WasInputKeyJustPressed(EKeys::Escape) || ClickedMenuButton(PC))
	{
		if (Page == EPage::Menu)
		{
			if (Hooks.SetOpen)
			{
				Hooks.SetOpen(false);
			}
		}
		else
		{
			SetPage(EPage::Menu, Page == EPage::Settings ? 0 : (Page == EPage::ConfirmRestart ? 1 : 2));
		}
		return;
	}
	const int32 Count = ItemCount();
	if (Count > 0 && (PC.WasInputKeyJustPressed(EKeys::Up) || PC.WasInputKeyJustPressed(EKeys::W)))
	{
		Index = (Index + Count - 1) % Count;
	}
	if (Count > 0 && (PC.WasInputKeyJustPressed(EKeys::Down) || PC.WasInputKeyJustPressed(EKeys::S)))
	{
		Index = (Index + 1) % Count;
	}
	if (Page == EPage::Settings)
	{
		if (PC.WasInputKeyJustPressed(EKeys::Left) || PC.WasInputKeyJustPressed(EKeys::A))
		{
			AdjustSetting(Index, -1, Hooks);
		}
		if (PC.WasInputKeyJustPressed(EKeys::Right) || PC.WasInputKeyJustPressed(EKeys::D))
		{
			AdjustSetting(Index, 1, Hooks);
		}
	}

	// ---- 鼠标 ----
	const bool bClick = PC.WasInputKeyJustPressed(EKeys::LeftMouseButton);
	for (int32 i = 0; i < Count; ++i)
	{
		if (MouseIn(PC, *FString::Printf(TEXT("item_%d"), i)))
		{
			Index = i;
			// 设置窗口里点滑条 / 箭头 / 圆点由下面单独处理，点这一行的其他地方只选中
			if (bClick && (Page != EPage::Settings || i >= 7))
			{
				Activate(i, Hooks);
				return;
			}
		}
	}
	if (Page == EPage::Settings)
	{
		if (bClick)
		{
			for (int32 k = 0; k < NumSliders; ++k)
			{
				if (MouseIn(PC, *FString::Printf(TEXT("slider_%d"), k)))
				{
					DragSlider = k;
					Index = k;
				}
			}
			if (MouseIn(PC, TEXT("qualityL")) || MouseIn(PC, TEXT("qualityR")) || MouseIn(PC, TEXT("radioYes")) || MouseIn(PC, TEXT("radioNo")))
			{
				ClayAudio::Play(&PC, TEXT("UI.Click"));
			}
			if (MouseIn(PC, TEXT("qualityL"))) { Index = 5; AdjustSetting(5, -1, Hooks); }
			if (MouseIn(PC, TEXT("qualityR"))) { Index = 5; AdjustSetting(5, 1, Hooks); }
			if (MouseIn(PC, TEXT("radioYes")) && !FClaySettings::IsFullscreen()) { Index = 6; AdjustSetting(6, 1, Hooks); }
			if (MouseIn(PC, TEXT("radioNo")) && FClaySettings::IsFullscreen()) { Index = 6; AdjustSetting(6, 1, Hooks); }
		}
		// 拖动滑条：鼠标在滑条可拖范围里的横向位置 = 数值
		if (DragSlider != INDEX_NONE)
		{
			float X = 0.f, Y = 0.f;
			const FBox2D* Fill = UIRects.Find(*FString::Printf(TEXT("sliderfill_%d"), DragSlider));
			if (Fill && PC.GetMousePosition(X, Y) && Fill->GetSize().X > 1.0)
			{
				FClaySettings::Get().SetSlider(DragSlider, (X - Fill->Min.X) / Fill->GetSize().X);
				ClayAudio::ApplyVolumes();
				if (Hooks.DisplayChanged)
				{
					Hooks.DisplayChanged();
				}
			}
			if (!PC.IsInputKeyDown(EKeys::LeftMouseButton))
			{
				FClaySettings::Get().Save();
				DragSlider = INDEX_NONE;
			}
		}
	}
	if (PC.WasInputKeyJustPressed(EKeys::Enter) || PC.WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		Activate(Index, Hooks);
	}
}
