#include "LDGatherable.h"
#include "Audio/LDAudioManager.h"
#include "LDPlayerCharacter.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDSkillComponent.h"
#include "Systems/LDDifficultySettings.h"
#include "Components/StaticMeshComponent.h"
#include "TimerManager.h"

ALDGatherable::ALDGatherable()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Remaining = HarvestCount;
}

void ALDGatherable::Harvest(ALDPlayerCharacter* Player)
{
	if (!Player || Remaining <= 0) return;
	// 任务事件只报「真正入包」的增量：AddResource 装不下的部分进背包
	// 溢出暂存（PendingOverflow，随存档落盘、腾位自动补发，不丢失），
	// 但暂存不算入包——任务目标是「采集木材 x10」这类持有量语义，
	// 若按 AmountPerHarvest 全额报，背包已满时也能刷满进度，与玩家
	// 实际能用的物资脱节。故采集前后各查一次持有量，差值才报。
	// 代价：溢出部分日后补发入包时不再补报（补发路径不区分来源，
	// 奖励溢出也会混进来），玩家需再采一次才计入——宁可少报不误报。
	// 未知物品 Id 时 AddItem 拒绝入包、差值为 0，同样不误报。
	const int32 Before = Player->GetResource(ResourceName);
	// 难度产量倍率（采集/掉落共用）：整数四舍五入，原量 >0
	// 保底 1（末世档 0.75 也不采空手，如单次 1 变 1、3 变 2；
	// 剧情档 1.5 如 3 变 5）；标准档 1.0 恒等。任务/成就仍只报
	// 下方实际入包差值，倍率产量照常计入进度。
	int32 YieldAmount = AmountPerHarvest > 0
		? FMath::Max(1, FMath::RoundToInt(
			AmountPerHarvest * ULDDifficultySettings::GetYieldMultiplier()))
		: AmountPerHarvest;
	// 采集熟练度增益：每刀按概率额外 +1（2%/级、10级 18%；
	// 整数产量直接乘倍率几乎不生效，故掷骰口径同繁荣度作物）。
	// 1级概率为 0 不掷骰、无技能组件不变；额外 1 个照常入包，
	// 下方任务/成就/熟练度只报实际入包差值，不重复结算。
	if (YieldAmount > 0 && Player->Skills)
	{
		const float BonusChance = Player->Skills->GetGatherBonusYieldChance();
		if (BonusChance > 0.f && FMath::FRand() < BonusChance)
		{
			++YieldAmount;
		}
	}
	Player->AddResource(ResourceName, YieldAmount);
	const int32 Gathered = Player->GetResource(ResourceName) - Before;
	if (Gathered > 0)
	{
		if (Player->Quest) Player->Quest->NotifyGathered(ResourceName, Gathered);
		// 成就「累计采集 100」与任务采集同口径：只报真正入包增量
		if (Player->Achievement) Player->Achievement->NotifyGathered(ResourceName, Gathered);
		// 采集熟练度与任务/成就同口径：只报真正入包增量
		if (Player->Skills) Player->Skills->NotifyGathered(ResourceName, Gathered);
		// 图鉴物品条目不在此散接：统一挂背包 OnItemAdded
		// （主角 HandleItemAddedForCodex），采集真正入包时
		// AddItem 已广播，溢出补发入包时同样解锁。
	}
	// 桑叶附带掉落（Docs/MulberryLeaf.md）：Herb/Fiber 植物
	// 节点（野桑混生灌木）每次采集掷骰附带桑叶，蚕架优先
	// 饲料来源。入包走 AddResource 同主产出口径，满包进
	// 溢出暂存不吞；任务/成就/熟练度同样只报实际入包差值
	//（桑叶无任务目标时 NotifyGathered 自然无命中，成就
	// 累计采集照常计）。主产出被难度/熟练度改量不影响
	// 附带掷骰（独立一掷，不叠熟练度概率）。
	int32 LeafGathered = 0;
	if ((ResourceName == FName(TEXT("Herb"))
			|| ResourceName == FName(TEXT("Fiber")))
		&& !MulberryLeafItemId.IsNone()
		&& MulberryLeafBonusCount > 0
		&& MulberryLeafBonusChance01 > 0.f
		&& FMath::FRand() < FMath::Clamp(MulberryLeafBonusChance01, 0.f, 1.f))
	{
		const int32 LeafBefore = Player->GetResource(MulberryLeafItemId);
		Player->AddResource(MulberryLeafItemId, MulberryLeafBonusCount);
		LeafGathered = Player->GetResource(MulberryLeafItemId) - LeafBefore;
		if (LeafGathered > 0)
		{
			if (Player->Quest) Player->Quest->NotifyGathered(MulberryLeafItemId, LeafGathered);
			if (Player->Achievement) Player->Achievement->NotifyGathered(MulberryLeafItemId, LeafGathered);
			if (Player->Skills) Player->Skills->NotifyGathered(MulberryLeafItemId, LeafGathered);
		}
	}
	// 采集音效与任务事件同口径：真正入包（Gathered>0）才播，定位在
	// 节点处。背包已满只进溢出暂存、或未知物品 Id 时不播——与上方
	// 「宁可少报不误报」一致，补发入包时也不补播。节流/距离裁剪
	// 由音频管理器负责（150ms/25m）。桑叶附带真入包同样算
	// 采集成功播音（主产出满包进暂存、桑叶入包时不静默）。
	if (Gathered > 0 || LeafGathered > 0)
	{
		if (ULDAudioManager* Audio = ULDAudioManager::Get(this))
		{
			Audio->PlayGather(GetActorLocation());
		}
	}
	if (--Remaining <= 0)
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		GetWorldTimerManager().SetTimer(RespawnTimer, this, &ALDGatherable::Respawn, RespawnSeconds, false);
	}
}
void ALDGatherable::Respawn()
{
	Remaining = HarvestCount;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}

void ALDGatherable::ForceRespawnAtDawn()
{
	// 未采空不动（口径见头文件）；无 World（蓝图预览/CDO 上误调）
	// 时计时器无从清理，直接跳过不崩
	if (Remaining > 0 || !GetWorld()) return;
	// 先清冷却计时器再恢复：防旧 RespawnTimer 稍后触发、把玩家
	// 黎明后已采了几下的节点又刷满（双重再生）
	GetWorldTimerManager().ClearTimer(RespawnTimer);
	Respawn();
}
