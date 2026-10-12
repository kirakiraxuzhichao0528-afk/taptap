#include "Top/TopPlayerController.h"
#include "Top/TopActor.h"
#include "Top/TopGameMode.h"
#include "InputCoreTypes.h"

ATopPlayerController::ATopPlayerController()
{
	bShowMouseCursor = false;
}

void ATopPlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetInputMode(FInputModeGameOnly());
}

void ATopPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	ATopGameMode* GM = ATopGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F5) || WasInputKeyJustPressed(EKeys::R))
	{
		GM->ResetLevel();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F1))
	{
		GM->bShowDebug = !GM->bShowDebug;
	}
	ATop* Top = GM->GetPlayerTop();
	if (!Top || GM->IsScripted())
	{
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
