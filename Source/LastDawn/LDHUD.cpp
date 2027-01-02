#include "LDHUD.h"
#include "GameFramework/PlayerController.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h" // FCanvasTileItem 定义处（位置+尺寸+纯色构造为标准重载）
#include "Kismet/GameplayStatics.h"
#include "UI/LDTouchHUDWidget.h"
#include "LDDayNightCycle.h"
#include "Blueprint/UserWidget.h"

void ALDHUD::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* PC = GetOwningPlayerController();
	// 未指定 WBP 时默认用 C++ 类创建：ULDTouchHUDWidget 自带 C++ 兜底布局，
	// 无蓝图的 Development APK 首启即有摇杆/战斗按钮/物品栏。
	// 创建失败才落到 DrawHUD 的 Canvas 占位兜底。
	const TSubclassOf<ULDTouchHUDWidget> HUDClass =
		TouchHUDClass ? TouchHUDClass : TSubclassOf<ULDTouchHUDWidget>(ULDTouchHUDWidget::StaticClass());
	TouchHUD = CreateWidget<ULDTouchHUDWidget>(PC, HUDClass);
	if (!TouchHUD) return;
	TouchHUD->AddToViewport(10);
	if (ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		TouchHUD->BindToPlayer(Player);
	}
	if (AActor* DN = UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass()))
	{
		TouchHUD->BindDayNight(Cast<ALDDayNightCycle>(DN));
	}
}

static void DrawTileItem(UCanvas* Canvas, const FVector2D& Pos,
	const FVector2D& Size, const FLinearColor& Color)
{
	// UCanvas::DrawTile 是贴图版重载；纯色块走 FCanvasTileItem +
	// DrawItem（收非 const 左值，临时对象传不进去，须先命名）。
	FCanvasTileItem Item(Pos, Size, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

static void DrawBar(UCanvas* Canvas, float X, float Y, float W, float H, float Ratio, const FLinearColor& Color)
{
	DrawTileItem(Canvas, FVector2D(X, Y), FVector2D(W, H),
		FLinearColor(0.f, 0.f, 0.f, 0.45f));
	DrawTileItem(Canvas, FVector2D(X, Y),
		FVector2D(W * FMath::Clamp(Ratio, 0.f, 1.f), H), Color);
}

void ALDHUD::DrawHUD()
{
	Super::DrawHUD();
	if (TouchHUD) return; // UMG 触屏 HUD 已上屏（蓝图版或 C++ 默认版），不再画占位
	if (!Canvas) return;
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || !Player->Survival) return;
	ULDSurvivalComponent* S = Player->Survival;
	const float W = Canvas->SizeX;
	const float H = Canvas->SizeY;

	// 左上生存条
	DrawBar(Canvas, 24.f, 24.f, 260.f, 16.f, S->Health / S->MaxHealth, FLinearColor(0.85f, 0.25f, 0.25f));
	DrawBar(Canvas, 24.f, 46.f, 260.f, 12.f, S->Food / S->MaxFood, FLinearColor(0.9f, 0.6f, 0.2f));
	DrawBar(Canvas, 24.f, 64.f, 260.f, 12.f, S->Water / S->MaxWater, FLinearColor(0.25f, 0.55f, 0.95f));
	DrawBar(Canvas, 24.f, 82.f, 260.f, 12.f, S->Stamina / S->MaxStamina, FLinearColor(0.4f, 0.85f, 0.4f));

	// 物品栏：屏幕中间正下方（8 格快捷栏占位）
	const float Slot = 64.f;
	const float BarW = Slot * 8.f;
	for (int32 i = 0; i < 8; ++i)
	{
		DrawTileItem(Canvas,
			FVector2D((W - BarW) * 0.5f + i * Slot, H - Slot - 18.f),
			FVector2D(Slot - 6.f, Slot - 6.f),
			FLinearColor(0.f, 0.f, 0.f, 0.4f));
	}

	// 战斗按钮区占位（右下常驻）：攻击大钮 + 跳跃/疾跑/采集小钮
	DrawTileItem(Canvas, FVector2D(W - 190.f, H - 210.f), FVector2D(150.f, 150.f), FLinearColor(0.7f, 0.2f, 0.2f, 0.35f));
	DrawTileItem(Canvas, FVector2D(W - 330.f, H - 170.f), FVector2D(100.f, 100.f), FLinearColor(1.f, 1.f, 1.f, 0.2f));
}
