#include "Top/TopPlayerController.h"
#include "Top/TopActor.h"
#include "Top/TopGameMode.h"
#include "TaptapGameInstance.h"
#include "InputCoreTypes.h"
#include "Greybox/ClayAudio.h"

ATopPlayerController::ATopPlayerController()
{
	bShowMouseCursor = false;
}

void ATopPlayerController::BeginPlay()
{
	Super::BeginPlay();
	// 同 2D 关卡：游戏 + UI 模式，按住鼠标时不隐藏光标（选卡、菜单要点）
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
}

void ATopPlayerController::SetMenuOpen(bool bOpen)
{
	if (bOpen != IsPaused())
	{
		ClayAudio::Play(this, bOpen ? TEXT("UI.PauseOpen") : TEXT("UI.PauseClose"));
	}
	PauseMenu.SetPage(bOpen ? FGreyboxPauseMenu::EPage::Menu : FGreyboxPauseMenu::EPage::Closed, 0);
	SetPause(bOpen);
}

FGreyboxPauseMenu::FHooks ATopPlayerController::MenuHooks()
{
	// 暂停菜单和 2D 关卡共用（决策 G31）：重启游戏 = 整局重来，关机 = 返回卧室
	FGreyboxPauseMenu::FHooks H;
	H.SetOpen = [this](bool bOpen) { SetMenuOpen(bOpen); };
	H.Restart = [this]() { if (ATopGameMode* GM = ATopGameMode::Get(this)) { GM->ResetLevel(); } };
	H.Quit = [this]() { if (ATopGameMode* GM = ATopGameMode::Get(this)) { GM->ConfirmReturn(); } };
	H.DisplayChanged = [this]() { if (ATopGameMode* GM = ATopGameMode::Get(this)) { GM->ApplyDisplaySettings(); } };
	return H;
}

bool ATopPlayerController::Clicked(const FName& Name) const
{
	return WasInputKeyJustPressed(EKeys::LeftMouseButton) && PauseMenu.MouseIn(*this, Name);
}

void ATopPlayerController::DebugSetMenu(bool bOpen, int32 Page)
{
	SetMenuOpen(bOpen);
	if (bOpen && Page > 0)
	{
		PauseMenu.SetPage((FGreyboxPauseMenu::EPage)Page, Page >= 3 ? 1 : 0);
	}
}

void ATopPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	ATopGameMode* GM = ATopGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	const bool bScripted = GM->IsScripted();

	// ---- 暂停菜单（决策 G31） ----
	if (PauseMenu.IsOpen())
	{
		bShowMouseCursor = true;
		PauseMenu.Tick(*this, MenuHooks());
		return;
	}
	// 咬合：只收连打空格（决策 G25）
	if (GM->IsDueling())
	{
		bShowMouseCursor = false;
		if (WasInputKeyJustPressed(EKeys::SpaceBar) && !bScripted)
		{
			GM->OnMashPressed();
		}
		return;
	}
	bShowMouseCursor = GM->IsChoosing() || GM->IsTutorial() || GM->IsResultScreen() || GM->IsFailScreen();
	if (bScripted)
	{
		return;
	}
	// Esc / 顶部栏菜单按钮：打开暂停菜单（结算界面时也能开）
	if ((WasInputKeyJustPressed(EKeys::Escape) && !GM->IsTutorial()) || PauseMenu.ClickedMenuButton(*this))
	{
		SetMenuOpen(true);
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F2))
	{
		// 陀螺关是最后一关，F2 回到引导关（换回 2D 关卡的 GameMode，要重新打开场景）
		UTaptapGameInstance::OpenGreyboxLevel(this, 0);
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F1))
	{
		GM->bShowDebug = !GM->bShowDebug;
	}

	// ---- 操作教学：Enter / 空格 / 点击下一张，Esc 跳过（决策 G33） ----
	if (GM->IsTutorial())
	{
		if (WasInputKeyJustPressed(EKeys::Escape) || Clicked(TEXT("tutorialSkip")))
		{
			GM->SkipTutorial();
		}
		else if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar) || Clicked(TEXT("tutorialNext")))
		{
			GM->NextTutorial();
		}
		return;
	}
	// ---- 失败界面：R 重来，Enter 返回卧室（决策 G34） ----
	if (GM->IsFailScreen())
	{
		if (WasInputKeyJustPressed(EKeys::R) || Clicked(TEXT("resultA")))
		{
			GM->Retry();
		}
		else if (WasInputKeyJustPressed(EKeys::Enter) || Clicked(TEXT("resultB")))
		{
			GM->ConfirmReturn();
		}
		return;
	}
	// ---- 完成界面：Enter 返回卧室，C 继续玩（决策 G27、G34） ----
	if (GM->IsResultScreen())
	{
		if (WasInputKeyJustPressed(EKeys::Enter) || Clicked(TEXT("resultA")))
		{
			GM->ConfirmReturn();
		}
		else if (WasInputKeyJustPressed(EKeys::C) || Clicked(TEXT("resultB")))
		{
			GM->ContinueFreePlay();
		}
		return;
	}
	// 自由模式：Enter 回到完成界面（G34，原来是 Esc）
	if (GM->IsFreePlay() && WasInputKeyJustPressed(EKeys::Enter))
	{
		GM->OpenResult();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F5) || WasInputKeyJustPressed(EKeys::R))
	{
		GM->ResetLevel();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::H) && !GM->IsChoosing())
	{
		GM->ShowTutorial();
		return;
	}
	// ---- 升级三选一：1 / 2 / 3 或点卡片 ----
	if (GM->IsChoosing())
	{
		const FKey Keys[3][2] = { { EKeys::One, EKeys::NumPadOne }, { EKeys::Two, EKeys::NumPadTwo }, { EKeys::Three, EKeys::NumPadThree } };
		for (int32 i = 0; i < 3; ++i)
		{
			if (WasInputKeyJustPressed(Keys[i][0]) || WasInputKeyJustPressed(Keys[i][1]))
			{
				GM->ChooseOffer(i);
				return;
			}
		}
		float MX = 0.f, MY = 0.f;
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && GetMousePosition(MX, MY))
		{
			for (int32 i = 0; i < GM->CardRects.Num(); ++i)
			{
				if (GM->CardRects[i].IsInside(FVector2D(MX, MY)))
				{
					GM->ChooseOffer(i);
					return;
				}
			}
		}
		return;
	}
	// 开场水泡时不能动
	ATop* Top = GM->GetPlayerTop();
	if (!Top || GM->IsIntro())
	{
		if (Top)
		{
			Top->InputDir = FVector2D::ZeroVector;
		}
		return;
	}
	auto Down = [this](const FKey& A, const FKey& B) { return IsInputKeyDown(A) || IsInputKeyDown(B); };
	FVector2D Dir = FVector2D::ZeroVector;
	if (Down(EKeys::D, EKeys::Right)) { Dir.X += 1.0; }
	if (Down(EKeys::A, EKeys::Left)) { Dir.X -= 1.0; }
	if (Down(EKeys::W, EKeys::Up)) { Dir.Y += 1.0; }
	if (Down(EKeys::S, EKeys::Down)) { Dir.Y -= 1.0; }
	Top->InputDir = Dir.GetSafeNormal();
	Top->bBrake = Down(EKeys::LeftShift, EKeys::RightShift);
	if (WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		Top->bDashPressed = true;
	}
}
