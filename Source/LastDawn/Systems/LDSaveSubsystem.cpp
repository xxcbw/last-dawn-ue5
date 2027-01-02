#include "Systems/LDSaveSubsystem.h"
#include "HAL/PlatformTime.h"
#include "Components/ActorComponent.h"
#include "Systems/LDSystemSerializable.h"
#include "LDPlayerCharacter.h"
#include "LDSettings.h"
#include "LDSurvivalComponent.h"
#include "LDDayNightCycle.h"
#include "Combat/LDCombatComponent.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDWeaponBase.h"
#include "Combat/LDCombatData.h"
#include "Systems/LDInventoryComponent.h"
#include "Systems/LDStoryComponent.h"
#include "Systems/LDCraftingComponent.h"
#include "Systems/LDBuildingComponent.h"
#include "Systems/LDQuestComponent.h"
#include "World/LDCampfire.h"
#include "World/LDCropPlot.h"
#include "World/LDRainCollector.h"
#include "World/LDSpikeTrap.h"
#include "World/LDTripwireAlarm.h"
#include "World/LDStorageChest.h"
#include "World/LDCompanionDog.h"
#include "World/LDWanderingTrader.h"
#include "World/LDWaterPurifier.h"
#include "World/LDRadiationZone.h"
#include "World/LDMotorcycle.h"
#include "World/LDGenerator.h"
#include "World/LDElectricFence.h"
#include "World/LDAutoTurret.h"
#include "World/LDSearchlight.h"
#include "World/LDWatchtower.h"
#include "World/LDFermentBarrel.h"
#include "World/LDGreenhouse.h" // 温室大棚收集/恢复（v34）
#include "World/LDRootCellar.h" // 地窖收集/恢复（v35）
#include "World/LDWeatherStation.h" // 气象站收集/恢复（v36）
#include "World/LDSolarPanel.h" // 太阳能板收集/恢复（v37）
#include "World/LDBatteryBank.h" // 蓄电池组收集/恢复（v38）
#include "World/LDDryingRack.h" // 晾晒架收集/恢复（v38 并入）
#include "World/LDCompostBin.h" // 堆肥箱收集/恢复（v39）
#include "World/LDIrrigation.h" // 灌溉塔收集/恢复（v39）
#include "World/LDBeehive.h" // 蜂箱收集/恢复（v39）
#include "World/LDCandleStand.h" // 烛台收集/恢复（v40）
#include "World/LDTanningRack.h" // 鞣皮架收集/恢复（v40）
#include "World/LDWindTurbine.h" // 风力发电机收集/恢复（v41）
#include "World/LDKiln.h" // 土窑收集/恢复（v41）
#include "World/LDSmokehouse.h" // 熏肉架收集/恢复（v41）
#include "World/LDLoom.h" // 织布机收集/恢复（v42）
#include "World/LDFishTrap.h" // 捕鱼笼收集/恢复（v43）
#include "World/LDSaltPan.h" // 制盐盘收集/恢复（v43）
#include "World/LDWaterTank.h" // 储水罐收集/恢复（v43）
#include "World/LDCheesePress.h" // 奶酪压制架收集/恢复（v44）
#include "World/LDGlassworks.h" // 玻璃工坊收集/恢复（v44）
#include "World/LDScarecrow.h" // 稻草人诱饵收集/恢复+耐久镜像（v44）
#include "World/LDMill.h" // 石磨磨坊收集/恢复（v45）
#include "World/LDOilPress.h" // 榨油坊收集/恢复（v45）
#include "World/LDPottery.h" // 陶器坊收集/恢复（字段待集成升版）
#include "World/LDClayPot.h" // 陶罐容器收集/恢复（v47）
#include "World/LDSilkwormRack.h" // 蚕架收集/恢复（v48）
#include "World/LDDyeVat.h" // 染坊收集/恢复（v49）
#include "World/LDRadioTower.h" // 信号塔收集/恢复（v50）
#include "World/LDStill.h" // 蒸馏器收集/恢复（v51）
#include "Systems/LDWeatherForecastComponent.h" // 读档后预报档位注入
#include "World/LDLivestockPen.h"
#include "World/LDAnimalCaptureComponent.h" // 携带动物物种（v25）
#include "World/LDDeathCache.h" // 死亡遗物包（v26）
#include "World/LDSnareTrap.h" // 捕兽陷阱（v26）
#include "Systems/LDWoundComponent.h" // 伤势（v27）
#include "Systems/LDCodexComponent.h" // 图鉴播报挂起（读档补发防误弹/丢解锁）
#include "Systems/LDFoodSpoilageComponent.h" // 食物新鲜度（v27）
#include "Systems/LDTraderReputationComponent.h" // 游商声望（v28）
#include "Systems/LDCampPopulationComponent.h" // 营地居民收集/重建（v32）
#include "Systems/LDMapExplorationComponent.h" // 地图迷雾探索收集/恢复（v33）
#include "LDObjectPool.h" // 遗物包读档恢复对象池
#include "World/LDBedroll.h"
#include "World/LDScavengePoint.h"
#include "World/LDLootRefreshPoint.h" // 搜刮刷新点（v29）
#include "Systems/LDDogGearComponent.h" // 伙伴犬装备（v29）
#include "Systems/LDWeaponModComponent.h"
#include "Systems/LDCampProsperityComponent.h"
#include "Systems/LDSkillComponent.h"
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDCodexComponent.h"
#include "World/LDBloodMoonManager.h"
#include "World/LDFastTravelSign.h"
#include "World/LDWeatherSystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
// 存档收集/恢复前把全图储物箱与伙伴犬鞍袋登记进食物腐败
// 组件（v27/v31）：箱子 BeginPlay 自登记、腐败组件 BeginPlay
// 扫犬覆盖常规路径，此处扫描兜底 BeginPlay 顺序漏登（预置
// 箱/犬先于主角）与读档重生件，防新鲜度漏结算/漏归一化。
// 重复登记幂等，只在存/读档瞬间扫，不轮询。
void RegisterAllChestsForSpoilage(ALDPlayerCharacter* Player)
{
	if (!Player || !Player->FoodSpoilage) return;
	TArray<AActor*> ChestActors;
	UGameplayStatics::GetAllActorsOfClass(Player,
		ALDStorageChest::StaticClass(), ChestActors);
	for (AActor* Actor : ChestActors)
	{
		if (ALDStorageChest* Chest = Cast<ALDStorageChest>(Actor))
		{
			if (!Chest->IsActorBeingDestroyed())
			{
				Player->FoodSpoilage->RegisterChest(Chest);
			}
		}
	}
	// 伙伴犬鞍袋（v31）：全图一只，登记后腐败组件按背包
	// 速率结算鞍袋食物；新鲜度数组住犬装备组件、随
	// CompanionDogGear 同结构落盘，此处只补登记不搬数据。
	TArray<AActor*> DogActors;
	UGameplayStatics::GetAllActorsOfClass(Player,
		ALDCompanionDog::StaticClass(), DogActors);
	for (AActor* Actor : DogActors)
	{
		if (ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor))
		{
			if (!Dog->IsActorBeingDestroyed() && Dog->Gear)
			{
				Player->FoodSpoilage->RegisterSaddlebag(Dog->Gear);
				break;
			}
		}
	}
}
}

void ULDSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	SessionStartSeconds = FPlatformTime::Seconds();
}

void ULDSaveSubsystem::Deinitialize()
{
	// 退出兜底：有脏数据同步落一次自动槽（进程都要退了，卡帧无所谓）
	if (bDirty) SaveAutoSync();
	Super::Deinitialize();
}

ULDSaveSubsystem* ULDSaveSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext) return nullptr;
	if (const UWorld* World = WorldContext->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<ULDSaveSubsystem>();
		}
	}
	return nullptr;
}

void ULDSaveSubsystem::MarkDirty(const UObject* WorldContext)
{
	if (ULDSaveSubsystem* Sub = Get(WorldContext))
	{
		Sub->bDirty = true;
		Sub->ScheduleAutoSave();
	}
}

FString ULDSaveSubsystem::SlotNameForIndex(int32 SlotIndex)
{
	// 0 号槽沿用现有单槽名，老存档无缝接续
	if (SlotIndex <= 0) return FString(LDSettings::SaveSlotName);
	return FString::Printf(TEXT("LastDawnUE5_Save%02d"), SlotIndex + 1);
}

FString ULDSaveSubsystem::AutoSaveSlotName()
{
	return TEXT("LastDawnUE5_AutoSave");
}

bool ULDSaveSubsystem::DoesSlotExist(int32 SlotIndex) const
{
	return UGameplayStatics::DoesSaveGameExist(SlotNameForIndex(SlotIndex), LDSettings::SaveUserIndex);
}

bool ULDSaveSubsystem::GetSlotHeader(int32 SlotIndex, FLDSaveHeader& OutHeader) const
{
	const FString Slot = SlotNameForIndex(SlotIndex);
	if (!UGameplayStatics::DoesSaveGameExist(Slot, LDSettings::SaveUserIndex)) return false;
	USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(Slot, LDSettings::SaveUserIndex);
	if (ULDSaveGameEx* Ex = Cast<ULDSaveGameEx>(Loaded))
	{
		OutHeader = Ex->Header;
		OutHeader.SlotName = Slot;
		return true;
	}
	if (ULDSaveGame* Legacy = Cast<ULDSaveGame>(Loaded))
	{
		// 旧版存档：合成一个头，UI 能显示天数即可
		OutHeader = FLDSaveHeader();
		OutHeader.SaveVersion = 1;
		OutHeader.DayCount = Legacy->DayCount;
		OutHeader.SlotName = Slot;
		return true;
	}
	return false;
}

ALDPlayerCharacter* ULDSaveSubsystem::GetPlayer() const
{
	return Cast<ALDPlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
}

ULDSaveGameEx* ULDSaveSubsystem::CaptureCurrentState(const FString& SlotName)
{
	ALDPlayerCharacter* Player = GetPlayer();
	if (!Player) return nullptr;
	ULDSaveGameEx* Save = Cast<ULDSaveGameEx>(
		UGameplayStatics::CreateSaveGameObject(ULDSaveGameEx::StaticClass()));
	if (!Save) return nullptr;
	// 写档前先把旧 TMap 镜像与格子背包对齐，防 PrepareForSave 汇总覆盖丢资源
	Player->SyncLegacyInventoryMirror();
	Save->CaptureFromPlayer(Player); // 位置/生存/旧背包（现有逻辑）
	CapturePlayerAndWorldState(Player, Save); // 昼夜/战斗/体力/体温/手电/篝火/天气/种植地块/雨水收集器/防御陷阱/储物箱/伙伴犬/游商库存/净水器/辐射/摩托/成就
	// 各系统组件统一收集
	TArray<UActorComponent*> Components;
	Player->GetComponents(Components);
	for (UActorComponent* Comp : Components)
	{
		if (ILDSystemSerializable* Serializable = Cast<ILDSystemSerializable>(Comp))
		{
			Serializable->ExportToSave(Save);
		}
	}
	// 组件导出后镜像自建尖刺耐久回存档内建造记录（须在建造组件
	// ExportToSave 写完 BuildingData 之后，见函数注释）
	SyncSpikeTrapDurabilityToBuildingData(Save);
	SyncSnareTrapDurabilityToBuildingData(Save);
	PlaySeconds += FPlatformTime::Seconds() - SessionStartSeconds;
	SessionStartSeconds = FPlatformTime::Seconds();
	Save->PrepareForSave(SlotName, PlaySeconds);
	return Save;
}

void ULDSaveSubsystem::ApplyLoadedState(ULDSaveGameEx* Save)
{
	ALDPlayerCharacter* Player = GetPlayer();
	if (!Save || !Player) return;
	// 图鉴播报挂起：背包/制作补发入包早于图鉴 ImportState，
	// 不挂起会把存档已解锁条目误弹、真新解锁被整表覆盖抹掉；
	// 挂起后由图鉴 ImportState 对账，读档末尾 End 配对延后播报
	if (Player->Codex) Player->Codex->BeginUnlockAnnouncementSuspension();
	// 迁移前先记读入版本：MigrateIfNeeded 会把 Header.SaveVersion
	// 抬到当前版，伙伴犬/游商/净水器恢复须按读入版本判定
	// （<13 旧档跳过犬 ImportState 防默认未收服态重置已收服
	// 犬；<14 旧档跳过游商 ImportState，库存按黎明刷新逻辑
	// 正常生成；<15 旧档跳过净水器恢复，保持关卡初始状态）
	const int32 LoadedSaveVersion = Save->Header.SaveVersion;
	Save->MigrateIfNeeded();
	// 建筑升级档位（v30）：旧档 <30 的 Pieces[i].UpgradeTier
	// 是反序列化默认木质（与旧档实际状态一致），整段归木质
	// 再进建造 Import——建筑位置/耐久照常恢复、不重置，只
	// 跳过档位段（防降级构建回写/外部改档串入档位）；判定
	// 用迁移前 LoadedSaveVersion，同 v13~v29 口径。
	if (LoadedSaveVersion < 30)
	{
		for (FLDPlacedBuildRecord& Piece : Save->BuildingData.Pieces)
		{
			Piece.UpgradeTier = ELDBuildUpgradeTier::Wood;
		}
	}
	// 读档作废待执行的标脏自动存：否则读手动槽后计时器把读入状态
	// 写进自动槽，污染自动档
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoSaveTimer);
	}
	Save->ApplyToPlayer(Player); // 位置/生存数值先恢复（刷怪/剧情判定在 OnLoadFinished 之后）
	// 组件恢复顺序必须确定，不能靠 GetComponents 的未定义顺序：
	// 1) 背包先行——制作 Import 会把 PendingOutput 补发进背包，
	//    背包后恢复会整表覆盖、补发物丢失；
	// 2) 剧情次之——建造 Import 重建后 SyncDefenseToStory 写防御计数器，
	//    剧情后恢复会用存档旧计数器覆盖刚算出的真值；
	// 3) 制作/建造/任务随后；其余未来组件最后统一分发。
	auto ImportOne = [Save](UActorComponent* Comp)
	{
		if (ILDSystemSerializable* Serializable = Cast<ILDSystemSerializable>(Comp))
		{
			Serializable->ImportFromSave(Save);
		}
	};
	TArray<UActorComponent*> Done;
	auto ImportTyped = [&](UActorComponent* Comp)
	{
		if (Comp && !Done.Contains(Comp)) { Done.Add(Comp); ImportOne(Comp); }
	};
	ImportTyped(Player->InventoryComp);
	ImportTyped(Player->Story);
	ImportTyped(Player->Crafting);
	ImportTyped(Player->Building);
	// 每日委托锚点（v23）：旧档 <23 的 QuestData.DailyCommissionDay
	// 是默认 0，任务 Import 会把当前会话锚点清零、GameMode 补刷时
	// 同日重复刷新可刷奖励。读入版本 <23 时先记会话锚点、Import
	// 后写回（判定用迁移前 LoadedSaveVersion，同 v13~v22 口径）；
	// 任务状态本身照常按旧档恢复，不重置
	const int32 SessionDailyCommissionDay =
		(LoadedSaveVersion < 23 && Player->Quest)
			? Player->Quest->GetDailyCommissionDay() : 0;
	ImportTyped(Player->Quest);
	if (LoadedSaveVersion < 23 && Player->Quest)
	{
		Player->Quest->RestoreDailyCommissionDayForLegacyLoad(
			SessionDailyCommissionDay);
	}
	TArray<UActorComponent*> Components;
	Player->GetComponents(Components);
	for (UActorComponent* Comp : Components)
	{
		if (!Done.Contains(Comp)) ImportOne(Comp);
	}
	ApplyPlayerAndWorldState(Player, Save, LoadedSaveVersion); // 战斗/体力/体温/手电/昼夜/篝火/天气/种植地块/雨水收集器/防御陷阱/储物箱/伙伴犬/游商库存/净水器/成就
	Player->SyncLegacyInventoryMirror();
	// 死亡标记复位：读入的是活人时，清生存组件 bDeathFired（经
	// RestoreFull 后回填数值）与受击组件 bDead，否则本局死过一次后
	// 读档复活、再死 OnDeath/受击结算永不触发（软锁/无敌）。
	// 读入的是尸体则不复位，交 GameMode OnLoadFinished 营地重生兜底。
	if (Player->Survival && Player->Survival->IsAlive())
	{
		const float H = Player->Survival->Health;
		const float F = Player->Survival->Food;
		const float W = Player->Survival->Water;
		const float S = Player->Survival->Stamina;
		const float T = Player->Survival->BodyTemperature;
		Player->Survival->RestoreFull();
		Player->Survival->Health = H;
		Player->Survival->Food = F;
		Player->Survival->Water = W;
		Player->Survival->Stamina = S;
		Player->Survival->BodyTemperature = T; // RestoreFull 会回中性，须回填读入值
		if (Player->DamageReceiver) Player->DamageReceiver->ResetForPool();
	}
	PlaySeconds = Save->Header.PlaySeconds;
	// 计时基线必须随读档重置：CaptureCurrentState 用
	// PlaySeconds += 现在 - SessionStartSeconds 累计，不重置
	// 会把读档前本局已玩时长再加一遍进读入档的累计时长
	SessionStartSeconds = FPlatformTime::Seconds();
	bDirty = false;
	// 与入口挂起配对：保留的真补发解锁在此后合并延后播报，
	// End 内部补标脏（bDirty=false 已清掉补发标脏）保证落盘
	if (Player->Codex) Player->Codex->EndUnlockAnnouncementSuspension();
}

// ---- 非组件状态捕获/恢复（无 Tick，只在存/读档瞬间各查一次世界 Actor）----

void ULDSaveSubsystem::CapturePlayerAndWorldState(ALDPlayerCharacter* Player, ULDSaveGameEx* Save)
{
	if (!Player || !Save) return;
	// 昼夜：此前 CaptureFromPlayer 从不写 DayCount/TimeOfDay，恒为默认
	// 1 天 9:30，读档天数/夜袭强度/曙光一日全部错位
	if (ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
	{
		Save->DayCount = FMath::Max(1, DayNight->DayCount);
		Save->TimeOfDay = FMath::Clamp(DayNight->TimeOfDay, 0.f, 24.f);
	}
	FLDPlayerStateSaveData& State = Save->PlayerStateData;
	if (Player->Survival)
	{
		State.Stamina = Player->Survival->Stamina;
		State.BodyTemperature = Player->Survival->BodyTemperature;
	}
	State.bFlashlightOn = Player->IsFlashlightOn();
	// 成就（v12）：已解锁集合+累计进度计数整包导出（组件未挂
	// 时保持默认空，读档 ImportState 同样守空）。解锁/进度事件
	// 本身标脏由成就组件负责，这里只在存档瞬间取快照，无 Tick。
	if (Player->Achievement)
	{
		Save->AchievementData = Player->Achievement->ExportState();
	}
	// 武器改装+营地繁荣度（v17）：显式收集（同成就口径，不走
	// ILDSystemSerializable 通用分发防双写/顺序问题）
	if (Player->WeaponMods)
	{
		Save->WeaponModData = Player->WeaponMods->ExportState();
	}
	if (Player->CampProsperity)
	{
		Save->ProsperityData = Player->CampProsperity->ExportState();
	}
	// 技能熟练度（v18）：显式收集（同繁荣度口径，不走
	// ILDSystemSerializable 通用分发防双写/顺序问题）
	if (Player->Skills)
	{
		Save->SkillData = Player->Skills->ExportState();
	}
	// 睡眠记录（v19）：全图共享口收集（同辐射值口径，无床在册
	// 也能暂存 LastSleptDay），不走通用分发防双写
	Save->SleepData = ALDBedroll::ExportSharedState();
	// 图鉴+血月+路牌（v22）：显式收集（同成就/睡眠口径，不走
	// ILDSystemSerializable 通用分发防双写）。血月管理器由
	// GameMode 开机自动生成（关卡预置则用预置的），存档瞬间
	// 查一次世界取其防重复锚点；查不到（测试关卡无管理器）
	// 保持默认 0，不编造轮次。路牌走全图共享静态口（同睡眠
	// 记录），无路牌在册也能暂存已解锁列表。
	if (Player->Codex)
	{
		Save->CodexData = Player->Codex->ExportState();
	}
	if (ALDBloodMoonManager* BloodMoon = Cast<ALDBloodMoonManager>(
		UGameplayStatics::GetActorOfClass(this, ALDBloodMoonManager::StaticClass())))
	{
		Save->BloodMoonData = BloodMoon->ExportState();
	}
	Save->FastTravelData = ALDFastTravelSign::ExportUnlockedState();
	// 地图迷雾探索（v33）：显式收集位图+网格几何+里程碑掩码
	//（同图鉴口径，不走 ILDSystemSerializable 通用分发防双写；
	// 组件未挂时保持默认空位图，读档恢复侧同样守空）。
	if (Player->MapExploration)
	{
		Save->MapExplorationData = Player->MapExploration->ExportState();
	}
	if (ULDCombatComponent* Combat = Player->Combat)
	{
		State.CurrentWeaponSlot = Combat->CurrentSlot;
		State.WeaponSlots.Reset();
		for (ALDWeaponBase* Weapon : Combat->WeaponSlots)
		{
			FLDWeaponSlotSaveData Slot;
			if (Weapon)
			{
				Slot.WeaponId = Weapon->Data ? Weapon->Data->WeaponId : NAME_None;
				Slot.Durability = Weapon->Durability;
				Slot.AmmoInMagazine = Weapon->AmmoInMagazine;
			}
			State.WeaponSlots.Add(Slot);
		}
	}
	FLDWorldSaveData& World = Save->WorldData;
	if (ALDCampfire* Campfire = Cast<ALDCampfire>(
		UGameplayStatics::GetActorOfClass(this, ALDCampfire::StaticClass())))
	{
		World.bHasCampfire = true;
		World.CampfireFuelSeconds = Campfire->FuelRemaining;
		World.CampfireHealth = Campfire->Health;
		World.bCampfireLit = Campfire->IsLit();
		World.bCampfireFell = Campfire->IsFell();
	}
	if (ALDWeatherSystem* Weather = Cast<ALDWeatherSystem>(
		UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass())))
	{
		World.bHasWeather = true;
		World.Weather = static_cast<int32>(Weather->CurrentWeather);
	}
	// 种植地块（v7）：全图地块按 PlotId 捕获。只在存档瞬间查一次
	// 世界（与篝火/天气同口径，无 Tick）；PlotId 为空的地块无对号
	// 标记、读档无法恢复，不入档并警告（关卡摆放须填唯一 PlotId，
	// 见 create_main_level.py CROP_PLOT_PLACEMENTS）；重复 PlotId
	// 只捕获第一块，防读档串地块。
	World.CropPlots.Reset();
	TArray<AActor*> PlotActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDCropPlot::StaticClass(), PlotActors);
	TSet<FName> SeenPlotIds;
	for (AActor* Actor : PlotActors)
	{
		ALDCropPlot* Plot = Cast<ALDCropPlot>(Actor);
		if (!Plot) continue;
		if (Plot->PlotId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 种植地块 %s PlotId 为空，不进存档（读档回关卡初始状态）"),
				*Plot->GetName());
			continue;
		}
		if (SeenPlotIds.Contains(Plot->PlotId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 种植地块 PlotId %s 重复（%s），只捕获第一块"),
				*Plot->PlotId.ToString(), *Plot->GetName());
			continue;
		}
		SeenPlotIds.Add(Plot->PlotId);
		World.CropPlots.Add(Plot->ExportState());
	}
	// 雨水收集器（v9）：全图收集器按 CollectorId 捕获蓄水（只在
	// 存档瞬间查一次世界，同地块口径）。CollectorId 在 BeginPlay
	// 已保证非空（关卡预置填 Rain_Camp_01/02、自建件按落点派生），
	// 这里仍守空值与重复：重复只捕获第一台防读档串台。
	World.RainCollectors.Reset();
	TArray<AActor*> CollectorActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDRainCollector::StaticClass(), CollectorActors);
	TSet<FName> SeenCollectorIds;
	for (AActor* Actor : CollectorActors)
	{
		ALDRainCollector* Collector = Cast<ALDRainCollector>(Actor);
		if (!Collector || Collector->IsActorBeingDestroyed()) continue;
		if (Collector->CollectorId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 雨水收集器 %s CollectorId 为空（BeginPlay 未跑？），不进存档"),
				*Collector->GetName());
			continue;
		}
		if (SeenCollectorIds.Contains(Collector->CollectorId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 雨水收集器 CollectorId %s 重复（%s），只捕获第一台"),
				*Collector->CollectorId.ToString(), *Collector->GetName());
			continue;
		}
		SeenCollectorIds.Add(Collector->CollectorId);
		World.RainCollectors.Add(Collector->ExportState());
	}
	// 尖刺陷阱（v11）：全图尖刺按 TrapId 捕获耐久（只在存档
	// 瞬间查一次世界，同收集器口径，无 Tick）。关卡预置
	// Spike_Camp_01..04 与玩家自建件（TrapId 按落点派生）同
	// 覆盖；TrapId 在 BeginPlay 已保证非空，这里仍守空值与
	// 重复：重复只捕获第一座防读档串座（同点叠放自建件派生
	// 同 Id 是已知局限，同收集器）。耗尽座（耐久<=0）同样入
	// 档，读档恢复失效态待修理，不自动复活。
	World.SpikeTraps.Reset();
	TArray<AActor*> SpikeActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDSpikeTrap::StaticClass(), SpikeActors);
	TSet<FName> SeenTrapIds;
	for (AActor* Actor : SpikeActors)
	{
		ALDSpikeTrap* Trap = Cast<ALDSpikeTrap>(Actor);
		if (!Trap || Trap->IsActorBeingDestroyed()) continue;
		if (Trap->TrapId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 尖刺陷阱 %s TrapId 为空（BeginPlay 未跑？），不进存档"),
				*Trap->GetName());
			continue;
		}
		if (SeenTrapIds.Contains(Trap->TrapId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 尖刺陷阱 TrapId %s 重复（%s），只捕获第一座"),
				*Trap->TrapId.ToString(), *Trap->GetName());
			continue;
		}
		SeenTrapIds.Add(Trap->TrapId);
		World.SpikeTraps.Add(Trap->ExportState());
	}
	// 绊索警报（v11）：全图绊索按 AlarmId 捕获武装状态（同上
	// 口径）。一次性已触发 bArmed=false 入档，读档不重新武装；
	// 冷却型触发后 bArmed 仍为 true（冷却不进存档，读档直接
	// 武装）。预置 Tripwire_Camp_01/02 与自建件同覆盖。
	World.TripwireAlarms.Reset();
	TArray<AActor*> AlarmActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDTripwireAlarm::StaticClass(), AlarmActors);
	TSet<FName> SeenAlarmIds;
	for (AActor* Actor : AlarmActors)
	{
		ALDTripwireAlarm* Alarm = Cast<ALDTripwireAlarm>(Actor);
		if (!Alarm || Alarm->IsActorBeingDestroyed()) continue;
		if (Alarm->AlarmId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 绊索警报 %s AlarmId 为空（BeginPlay 未跑？），不进存档"),
				*Alarm->GetName());
			continue;
		}
		if (SeenAlarmIds.Contains(Alarm->AlarmId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 绊索警报 AlarmId %s 重复（%s），只捕获第一道"),
				*Alarm->AlarmId.ToString(), *Alarm->GetName());
			continue;
		}
		SeenAlarmIds.Add(Alarm->AlarmId);
		World.TripwireAlarms.Add(Alarm->ExportState());
	}
	// 储物箱（v12）：全图储物箱按 ChestId 捕获全部格子（只在
	// 存档瞬间查一次世界，同收集器口径，无 Tick）。关卡预置
	// Chest_Camp_01 与玩家自建件（ChestId 按落点派生
	// StorageChest_Built_<X>_<Y>）同覆盖；ChestId 在 BeginPlay
	// 已保证非空，这里仍守空值与重复：重复只捕获第一台防读档
	// 串箱（同点叠放自建件派生同 Id 是已知局限，同收集器）。
	// 空箱同样入档：读档整表覆盖清掉关卡初始内容，不会因空箱
	// 跳过而把 InitialContents 刷回来。
	World.StorageChests.Reset();
	TArray<AActor*> ChestActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDStorageChest::StaticClass(), ChestActors);
	TSet<FName> SeenChestIds;
	for (AActor* Actor : ChestActors)
	{
		ALDStorageChest* Chest = Cast<ALDStorageChest>(Actor);
		if (!Chest || Chest->IsActorBeingDestroyed()) continue;
		if (Chest->ChestId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 储物箱 %s ChestId 为空（BeginPlay 未跑？），不进存档"),
				*Chest->GetName());
			continue;
		}
		if (SeenChestIds.Contains(Chest->ChestId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 储物箱 ChestId %s 重复（%s），只捕获第一台"),
				*Chest->ChestId.ToString(), *Chest->GetName());
			continue;
		}
		SeenChestIds.Add(Chest->ChestId);
		World.StorageChests.Add(Chest->ExportState());
	}
	// 伙伴犬（v13）：全图只放一只（关卡预置 LD_CompanionDog），
	// 找到第一只 ExportState 落盘（只在存档瞬间查一次世界，同
	// 储物箱口径，无 Tick）。多于一只属关卡摆放错误：只捕获
	// 第一只并警告（校验脚本对重复 FAIL）；关卡无犬时保持
	// 默认未收服态写入，读档恢复同样找不到犬、只警告不崩。
	{
		TArray<AActor*> DogActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCompanionDog::StaticClass(), DogActors);
		ALDCompanionDog* FoundDog = nullptr;
		int32 DogCount = 0;
		for (AActor* Actor : DogActors)
		{
			ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor);
			if (!Dog || Dog->IsActorBeingDestroyed()) continue;
			++DogCount;
			if (!FoundDog) FoundDog = Dog;
		}
		if (DogCount > 1)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 关卡里有 %d 只伙伴犬（应恰好 1 只），只捕获第一只 %s"),
				DogCount, *FoundDog->GetName());
		}
		if (FoundDog)
		{
			World.CompanionDog = FoundDog->ExportState();
			// 犬装备（v29/v31）：三槽+鞍袋储物+鞍袋新鲜度
			// 平行数组随犬同处捕获（ExportState 同结构导出）
			if (FoundDog->Gear)
			{
				World.CompanionDogGear = FoundDog->Gear->ExportState();
			}
		}
	}
	// 游商当日库存（v14）：全图只放一名（关卡预置
	// Trader_Camp_01），找到第一名 ExportState 落盘当日剩余量
	// + 刷新日（只在存档瞬间查一次世界，同伙伴犬口径，无
	// Tick）。多于一名属关卡摆放错误：只捕获第一名并警告；
	// 关卡无游商时写入默认无库存数据（bHasTraderStock=false），
	// 读档恢复跳过、绝不拿空库存覆盖另一关卡的活游商。
	{
		World.WanderingTrader = FLDWanderingTraderSaveData();
		TArray<AActor*> TraderActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWanderingTrader::StaticClass(), TraderActors);
		ALDWanderingTrader* FoundTrader = nullptr;
		int32 TraderCount = 0;
		for (AActor* Actor : TraderActors)
		{
			ALDWanderingTrader* Trader = Cast<ALDWanderingTrader>(Actor);
			if (!Trader || Trader->IsActorBeingDestroyed()) continue;
			++TraderCount;
			if (!FoundTrader) FoundTrader = Trader;
		}
		if (TraderCount > 1)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 关卡里有 %d 名游商（应恰好 1 名），只捕获第一名 %s"),
				TraderCount, *FoundTrader->GetName());
		}
		if (FoundTrader)
		{
			World.WanderingTrader = FoundTrader->ExportState();
		}
	}
	// 净水器（v15）：全图净水器按 PurifierId 捕获浑水队列/净水
	// 内仓/滤芯次数/过滤进度（只在存档瞬间查一次世界，同收集器
	// 口径）。PurifierId 在 BeginPlay 已保证非空（关卡预置填
	// Purifier_Camp_01、自建件按落点派生），这里仍守空值与
	// 重复：重复只捕获第一台防读档串台。
	World.WaterPurifiers.Reset();
	TArray<AActor*> PurifierActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDWaterPurifier::StaticClass(), PurifierActors);
	TSet<FName> SeenPurifierIds;
	for (AActor* Actor : PurifierActors)
	{
		ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(Actor);
		if (!Purifier || Purifier->IsActorBeingDestroyed()) continue;
		if (Purifier->PurifierId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 净水器 %s PurifierId 为空（BeginPlay 未跑？），不进存档"),
				*Purifier->GetName());
			continue;
		}
		if (SeenPurifierIds.Contains(Purifier->PurifierId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 净水器 PurifierId %s 重复（%s），只捕获第一台"),
				*Purifier->PurifierId.ToString(), *Purifier->GetName());
			continue;
		}
		SeenPurifierIds.Add(Purifier->PurifierId);
		World.WaterPurifiers.Add(Purifier->ExportState());
	}
	// 辐射值（v16）：全局单值走静态共享口收集——无区在册时
	// 共享状态里仍有暂存/活值（流式卸载全部区时数值保留），
	// 不依赖关卡里恰好有区实例。防护贡献不入档。
	World.RadiationData = ALDRadiationZone::ExportSharedState();
	// 摩托车（v16）：全图摩托按 MotorcycleId 捕获位置/Yaw/
	// 燃料/耐久（只在存档瞬间查一次世界，同净水器口径）。
	// MotorcycleId 在 BeginPlay 已保证非空（关卡预置填
	// Motorcycle_Camp_01、留空按落点派生），这里仍守空值与
	// 重复：重复只捕获第一台防读档串车。正在被骑乘的车同样
	// 入档（位置即当刻位置）；燃料/耐久小数变化不标脏，靠
	// 下一次存档捕获当刻值（见 LDMotorcycle.h 存档注释）。
	World.Motorcycles.Reset();
	TArray<AActor*> MotorcycleActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDMotorcycle::StaticClass(), MotorcycleActors);
	TSet<FName> SeenMotorcycleIds;
	for (AActor* Actor : MotorcycleActors)
	{
		ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(Actor);
		if (!Motorcycle || Motorcycle->IsActorBeingDestroyed()) continue;
		if (Motorcycle->MotorcycleId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 摩托车 %s MotorcycleId 为空（BeginPlay 未跑？），不进存档"),
				*Motorcycle->GetName());
			continue;
		}
		if (SeenMotorcycleIds.Contains(Motorcycle->MotorcycleId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 摩托车 MotorcycleId %s 重复（%s），只捕获第一台"),
				*Motorcycle->MotorcycleId.ToString(), *Motorcycle->GetName());
			continue;
		}
		SeenMotorcycleIds.Add(Motorcycle->MotorcycleId);
		World.Motorcycles.Add(Motorcycle->ExportState());
	}

	// 发电机（v17）：全图按 GeneratorId 捕获燃料/运转（同净水器
	// 口径，重复只收第一台）。连续耗油不标脏，靠下一次存档捕获。
	World.Generators.Reset();
	{
		TArray<AActor*> GeneratorActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDGenerator::StaticClass(), GeneratorActors);
		TSet<FName> SeenGeneratorIds;
		for (AActor* Actor : GeneratorActors)
		{
			ALDGenerator* Generator = Cast<ALDGenerator>(Actor);
			if (!Generator || Generator->IsActorBeingDestroyed()) continue;
			if (Generator->GeneratorId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 发电机 %s GeneratorId 为空，不进存档"), *Generator->GetName());
				continue;
			}
			if (SeenGeneratorIds.Contains(Generator->GeneratorId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 发电机 GeneratorId %s 重复，只捕获第一台"), *Generator->GeneratorId.ToString());
				continue;
			}
			SeenGeneratorIds.Add(Generator->GeneratorId);
			World.Generators.Add(Generator->ExportState());
		}
	}
	// 电网围栏（v17）：全图按 FenceId 捕获耐久（通电状态不存，
	// 读档重新注册由发电机分配；逐跳损耗不标脏同发电机口径）。
	World.ElectricFences.Reset();
	{
		TArray<AActor*> FenceActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDElectricFence::StaticClass(), FenceActors);
		TSet<FName> SeenFenceIds;
		for (AActor* Actor : FenceActors)
		{
			ALDElectricFence* Fence = Cast<ALDElectricFence>(Actor);
			if (!Fence || Fence->IsActorBeingDestroyed()) continue;
			if (Fence->FenceId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 电网围栏 %s FenceId 为空，不进存档"), *Fence->GetName());
				continue;
			}
			if (SeenFenceIds.Contains(Fence->FenceId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 电网围栏 FenceId %s 重复，只捕获第一段"), *Fence->FenceId.ToString());
				continue;
			}
			SeenFenceIds.Add(Fence->FenceId);
			World.ElectricFences.Add(Fence->ExportState());
		}
	}
	// 自动弩塔（v18）：全图按 TurretId 捕获耐久+弹仓（同围栏口径，
	// 重复只收第一座；逐箭消耗不标脏，靠下一次存档捕获）。
	World.AutoTurrets.Reset();
	{
		TArray<AActor*> TurretActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDAutoTurret::StaticClass(), TurretActors);
		TSet<FName> SeenTurretIds;
		for (AActor* Actor : TurretActors)
		{
			ALDAutoTurret* Turret = Cast<ALDAutoTurret>(Actor);
			if (!Turret || Turret->IsActorBeingDestroyed()) continue;
			if (Turret->TurretId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 自动弩塔 %s TurretId 为空，不进存档"), *Turret->GetName());
				continue;
			}
			if (SeenTurretIds.Contains(Turret->TurretId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 自动弩塔 TurretId %s 重复，只捕获第一座"), *Turret->TurretId.ToString());
				continue;
			}
			SeenTurretIds.Add(Turret->TurretId);
			World.AutoTurrets.Add(Turret->ExportState());
		}
	}
	// 探照灯（v21）：全图按 SearchlightId 捕获耐久（同弩塔口径，
	// 重复只收第一盏；通电/亮灯/手动覆盖不存，读档重新注册
	// 由发电机分配+昼夜决定）。
	World.Searchlights.Reset();
	{
		TArray<AActor*> SearchlightActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSearchlight::StaticClass(), SearchlightActors);
		TSet<FName> SeenSearchlightIds;
		for (AActor* Actor : SearchlightActors)
		{
			ALDSearchlight* Searchlight = Cast<ALDSearchlight>(Actor);
			if (!Searchlight || Searchlight->IsActorBeingDestroyed()) continue;
			if (Searchlight->SearchlightId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 探照灯 %s SearchlightId 为空，不进存档"), *Searchlight->GetName());
				continue;
			}
			if (SeenSearchlightIds.Contains(Searchlight->SearchlightId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 探照灯 SearchlightId %s 重复，只捕获第一盏"), *Searchlight->SearchlightId.ToString());
				continue;
			}
			SeenSearchlightIds.Add(Searchlight->SearchlightId);
			World.Searchlights.Add(Searchlight->ExportState());
		}
	}
	// 瞭望塔（v28）：全图按 WatchtowerId 捕获警戒开关/驻守
	// NPC（同探照灯口径，重复只收第一座；耐久走建造记录
	// Health 镜像不双存，警报/威胁数不存）。
	World.Watchtowers.Reset();
	{
		TArray<AActor*> WatchtowerActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWatchtower::StaticClass(), WatchtowerActors);
		TSet<FName> SeenWatchtowerIds;
		for (AActor* Actor : WatchtowerActors)
		{
			ALDWatchtower* Tower = Cast<ALDWatchtower>(Actor);
			if (!Tower || Tower->IsActorBeingDestroyed()) continue;
			if (Tower->WatchtowerId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 瞭望塔 %s WatchtowerId 为空，不进存档"), *Tower->GetName());
				continue;
			}
			if (SeenWatchtowerIds.Contains(Tower->WatchtowerId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 瞭望塔 WatchtowerId %s 重复，只捕获第一座"), *Tower->WatchtowerId.ToString());
				continue;
			}
			SeenWatchtowerIds.Add(Tower->WatchtowerId);
			World.Watchtowers.Add(Tower->ExportState());
		}
	}
	// 发酵桶（v33）：全图发酵桶按 BarrelId 捕获待发酵批次/
	// 成酿仓/当前批进度（只在存档瞬间查一次世界，同净水器口径）。
	// BarrelId 在 BeginPlay 已保证非空（关卡预置填
	// FermentBarrel_Camp_01、自建件按落点派生），这里仍守空值与
	// 重复：重复只捕获第一桶防读档串桶。发酵进度推进不标脏，
	// 靠本次存档捕获当刻值。
	World.FermentBarrels.Reset();
	TArray<AActor*> BarrelActors;
	UGameplayStatics::GetAllActorsOfClass(this, ALDFermentBarrel::StaticClass(), BarrelActors);
	TSet<FName> SeenBarrelIds;
	for (AActor* Actor : BarrelActors)
	{
		ALDFermentBarrel* Barrel = Cast<ALDFermentBarrel>(Actor);
		if (!Barrel || Barrel->IsActorBeingDestroyed()) continue;
		if (Barrel->BarrelId.IsNone())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 发酵桶 %s BarrelId 为空（BeginPlay 未跑？），不进存档"),
				*Barrel->GetName());
			continue;
		}
		if (SeenBarrelIds.Contains(Barrel->BarrelId))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 发酵桶 BarrelId %s 重复（%s），只捕获第一桶"),
				*Barrel->BarrelId.ToString(), *Barrel->GetName());
			continue;
		}
		SeenBarrelIds.Add(Barrel->BarrelId);
		World.FermentBarrels.Add(Barrel->ExportState());
	}
	// 温室大棚（v34）：全图温室按 GreenhouseId 捕获通风口
	// 开关（只在存档瞬间查一次世界，同发酵桶口径）。
	// GreenhouseId 在 BeginPlay 已保证非空（关卡预置填
	// Greenhouse_Camp_01、自建座按落点派生），这里仍守空值
	// 与重复：重复只捕获第一座防读档串座。位置/耐久走建造
	// 记录不双存；开关通风口时温室已标脏，靠本次存档捕获。
	World.Greenhouses.Reset();
	{
		TArray<AActor*> GreenhouseActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDGreenhouse::StaticClass(), GreenhouseActors);
		TSet<FName> SeenGreenhouseIds;
		for (AActor* Actor : GreenhouseActors)
		{
			ALDGreenhouse* Greenhouse = Cast<ALDGreenhouse>(Actor);
			if (!Greenhouse || Greenhouse->IsActorBeingDestroyed()) continue;
			if (Greenhouse->GreenhouseId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 温室 %s GreenhouseId 为空（BeginPlay 未跑？），不进存档"),
					*Greenhouse->GetName());
				continue;
			}
			if (SeenGreenhouseIds.Contains(Greenhouse->GreenhouseId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 温室 GreenhouseId %s 重复（%s），只捕获第一座"),
					*Greenhouse->GreenhouseId.ToString(), *Greenhouse->GetName());
				continue;
			}
			SeenGreenhouseIds.Add(Greenhouse->GreenhouseId);
			World.Greenhouses.Add(Greenhouse->ExportState());
		}
	}
	// 地窖保鲜储藏（v35）：全图地窖按 CellarId 捕获窖内
	// 格子+平行新鲜度（只在存档瞬间查一次世界，同温室口径；
	// ExportState 内部先惰性结算新鲜度再导出）。CellarId 在
	// BeginPlay 已保证非空（关卡预置填 RootCellar_Camp_01、
	// 自建座按落点派生），这里仍守空值与重复：重复只捕获
	// 第一座防读档串窖。空窖同样入档，防预置窖初始内容
	// 读档刷回；位置/耐久走建造记录不双存。
	World.RootCellars.Reset();
	{
		TArray<AActor*> CellarActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDRootCellar::StaticClass(), CellarActors);
		TSet<FName> SeenCellarIds;
		for (AActor* Actor : CellarActors)
		{
			ALDRootCellar* Cellar = Cast<ALDRootCellar>(Actor);
			if (!Cellar || Cellar->IsActorBeingDestroyed()) continue;
			if (Cellar->CellarId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 地窖 %s CellarId 为空（BeginPlay 未跑？），不进存档"),
					*Cellar->GetName());
				continue;
			}
			if (SeenCellarIds.Contains(Cellar->CellarId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 地窖 CellarId %s 重复（%s），只捕获第一座"),
					*Cellar->CellarId.ToString(), *Cellar->GetName());
				continue;
			}
			SeenCellarIds.Add(Cellar->CellarId);
			World.RootCellars.Add(Cellar->ExportState());
		}
	}
	// 气象站（v36）：全图气象站按 StationId 捕获开关
	// bEnabled（只在存档瞬间查一次世界，同地窖口径）。
	// StationId 在 BeginPlay 已保证非空（关卡预置填
	// WeatherStation_Camp_01、自建座按落点派生），这里仍
	// 守空值与重复：重复只捕获第一座防读档串座（至多一座
	// 守卫下正常仅一条）。位置/耐久走建造记录不双存
	// （Health 随导出写当刻值、仅预置座恢复兜底）。
	World.WeatherStations.Reset();
	{
		TArray<AActor*> WeatherStationActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWeatherStation::StaticClass(), WeatherStationActors);
		TSet<FName> SeenStationIds;
		for (AActor* Actor : WeatherStationActors)
		{
			ALDWeatherStation* Station = Cast<ALDWeatherStation>(Actor);
			if (!Station || Station->IsActorBeingDestroyed()) continue;
			if (Station->StationId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 气象站 %s StationId 为空（BeginPlay 未跑？），不进存档"),
					*Station->GetName());
				continue;
			}
			if (SeenStationIds.Contains(Station->StationId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 气象站 StationId %s 重复（%s），只捕获第一座"),
					*Station->StationId.ToString(), *Station->GetName());
				continue;
			}
			SeenStationIds.Add(Station->StationId);
			World.WeatherStations.Add(Station->ExportState());
		}
	}
	// 太阳能板（v37）：全图太阳能板按 SolarId 捕获耐久
	// （只在存档瞬间查一次世界，同气象站口径）。SolarId 在
	// BeginPlay 已保证非空（关卡预置填 SolarPanel_Camp_01、
	// 自建块按落点派生），这里仍守空值与重复：重复只捕获
	// 第一块防读档串板。位置/耐久走建造记录不双存（Health
	// 随导出写当刻值、仅预置块恢复兜底）；出力/并网不存档。
	World.SolarPanels.Reset();
	{
		TArray<AActor*> SolarPanelActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSolarPanel::StaticClass(), SolarPanelActors);
		TSet<FName> SeenSolarIds;
		for (AActor* Actor : SolarPanelActors)
		{
			ALDSolarPanel* Panel = Cast<ALDSolarPanel>(Actor);
			if (!Panel || Panel->IsActorBeingDestroyed()) continue;
			if (Panel->SolarId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 太阳能板 %s SolarId 为空（BeginPlay 未跑？），不进存档"),
					*Panel->GetName());
				continue;
			}
			if (SeenSolarIds.Contains(Panel->SolarId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 太阳能板 SolarId %s 重复（%s），只捕获第一块"),
					*Panel->SolarId.ToString(), *Panel->GetName());
				continue;
			}
			SeenSolarIds.Add(Panel->SolarId);
			World.SolarPanels.Add(Panel->ExportState());
		}
	}
	// 蓄电池组（v38）：全图蓄电池组按 BatteryId 捕获电量
	// StoredWh（只在存档瞬间查一次世界，同太阳能板口径）。
	// BatteryId 在 BeginPlay 已保证非空（关卡预置填
	// BatteryBank_Camp_01、自建座按落点派生），这里仍守空
	// 值与重复：重复只捕获第一座防读档串柜（至多 2 座守卫
	// 下正常至多两条）。位置/朝向/耐久走建造记录不双存
	// （Location/Yaw/Health 随导出写当刻值、仅预置座恢复
	// 兜底）；充放/并网不存档，离线不结算。
	World.BatteryBanks.Reset();
	{
		TArray<AActor*> BatteryBankActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDBatteryBank::StaticClass(), BatteryBankActors);
		TSet<FName> SeenBatteryIds;
		for (AActor* Actor : BatteryBankActors)
		{
			ALDBatteryBank* Bank = Cast<ALDBatteryBank>(Actor);
			if (!Bank || Bank->IsActorBeingDestroyed()) continue;
			if (Bank->BatteryId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蓄电池组 %s BatteryId 为空（BeginPlay 未跑？），不进存档"),
					*Bank->GetName());
				continue;
			}
			if (SeenBatteryIds.Contains(Bank->BatteryId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蓄电池组 BatteryId %s 重复（%s），只捕获第一座"),
					*Bank->BatteryId.ToString(), *Bank->GetName());
				continue;
			}
			SeenBatteryIds.Add(Bank->BatteryId);
			World.BatteryBanks.Add(Bank->ExportState());
		}
	}
	// 晾晒架（v38 并入）：全图晾晒架按 RackId 捕获架位/
	// 成品仓（只在存档瞬间查一次世界，同蓄电池组口径）。
	// RackId 在 BeginPlay 已保证非空（关卡预置填
	// DryingRack_Camp_01、自建座按落点派生），这里仍守空
	// 值与重复：重复只捕获第一座防读档串架。空架同样入档
	// （ExportState 照常导出），防预置架初始内容读档刷回；
	// 位置/朝向走建造记录不双存（Location/Rotation/Health
	// 随导出写当刻值、仅预置座恢复兜底）；离线晾晒不结算。
	World.DryingRacks.Reset();
	{
		TArray<AActor*> DryingRackActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDDryingRack::StaticClass(), DryingRackActors);
		TSet<FName> SeenRackIds;
		for (AActor* Actor : DryingRackActors)
		{
			ALDDryingRack* Rack = Cast<ALDDryingRack>(Actor);
			if (!Rack || Rack->IsActorBeingDestroyed()) continue;
			if (Rack->RackId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 晾晒架 %s RackId 为空（BeginPlay 未跑？），不进存档"),
					*Rack->GetName());
				continue;
			}
			if (SeenRackIds.Contains(Rack->RackId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 晾晒架 RackId %s 重复（%s），只捕获第一座"),
					*Rack->RackId.ToString(), *Rack->GetName());
				continue;
			}
			SeenRackIds.Add(Rack->RackId);
			World.DryingRacks.Add(Rack->ExportState());
		}
	}
	// 堆肥箱（v39）：全图堆肥箱按 BinId 捕获料仓点数/成肥仓/进度（只
	// 在存档瞬间查一次世界，同晾晒架口径）。BinId 在
	// BeginPlay 已保证非空（关卡预置填 CompostBin_Camp_01、自建座按
	// 落点派生），这里仍守空值与重复：重复只捕获第一座防
	// 读档串座。位置/朝向走建造记录不双存（Location/
	// Rotation/Health 随导出写当刻值、仅预置座恢复兜底）；
	// 离线不结算。
	World.CompostBins.Reset();
	{
		TArray<AActor*> CompostBinActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCompostBin::StaticClass(), CompostBinActors);
		TSet<FName> SeenBinIds;
		for (AActor* Actor : CompostBinActors)
		{
			ALDCompostBin* CompostBin = Cast<ALDCompostBin>(Actor);
			if (!CompostBin || CompostBin->IsActorBeingDestroyed()) continue;
			if (CompostBin->BinId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 堆肥箱 %s BinId 为空（BeginPlay 未跑？），不进存档"),
					*CompostBin->GetName());
				continue;
			}
			if (SeenBinIds.Contains(CompostBin->BinId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 堆肥箱 BinId %s 重复（%s），只捕获第一座"),
					*CompostBin->BinId.ToString(), *CompostBin->GetName());
				continue;
			}
			SeenBinIds.Add(CompostBin->BinId);
			World.CompostBins.Add(CompostBin->ExportState());
		}
	}
	// 灌溉塔（v39）：全图灌溉塔按 IrrigationId 捕获开关/水箱余水（只
	// 在存档瞬间查一次世界，同晾晒架口径）。IrrigationId 在
	// BeginPlay 已保证非空（关卡预置填 Irrigation_Camp_01、自建座按
	// 落点派生），这里仍守空值与重复：重复只捕获第一座防
	// 读档串座。位置/朝向走建造记录不双存（Location/
	// Rotation/Health 随导出写当刻值、仅预置座恢复兜底）；
	// 离线不结算。
	World.Irrigations.Reset();
	{
		TArray<AActor*> IrrigationActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDIrrigation::StaticClass(), IrrigationActors);
		TSet<FName> SeenIrrigationIds;
		for (AActor* Actor : IrrigationActors)
		{
			ALDIrrigation* Irrigation = Cast<ALDIrrigation>(Actor);
			if (!Irrigation || Irrigation->IsActorBeingDestroyed()) continue;
			if (Irrigation->IrrigationId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 灌溉塔 %s IrrigationId 为空（BeginPlay 未跑？），不进存档"),
					*Irrigation->GetName());
				continue;
			}
			if (SeenIrrigationIds.Contains(Irrigation->IrrigationId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 灌溉塔 IrrigationId %s 重复（%s），只捕获第一座"),
					*Irrigation->IrrigationId.ToString(), *Irrigation->GetName());
				continue;
			}
			SeenIrrigationIds.Add(Irrigation->IrrigationId);
			World.Irrigations.Add(Irrigation->ExportState());
		}
	}
	// 蜂箱（v39）：全图蜂箱按 HiveId 捕获蜂群/产蜜进度/存货（只
	// 在存档瞬间查一次世界，同晾晒架口径）。HiveId 在
	// BeginPlay 已保证非空（关卡预置填 Beehive_Camp_01、自建座按
	// 落点派生），这里仍守空值与重复：重复只捕获第一座防
	// 读档串座。位置/朝向走建造记录不双存（Location/
	// Rotation/Health 随导出写当刻值、仅预置座恢复兜底）；
	// 离线不结算。
	World.Beehives.Reset();
	{
		TArray<AActor*> BeehiveActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDBeehive::StaticClass(), BeehiveActors);
		TSet<FName> SeenHiveIds;
		for (AActor* Actor : BeehiveActors)
		{
			ALDBeehive* Beehive = Cast<ALDBeehive>(Actor);
			if (!Beehive || Beehive->IsActorBeingDestroyed()) continue;
			if (Beehive->HiveId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蜂箱 %s HiveId 为空（BeginPlay 未跑？），不进存档"),
					*Beehive->GetName());
				continue;
			}
			if (SeenHiveIds.Contains(Beehive->HiveId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蜂箱 HiveId %s 重复（%s），只捕获第一座"),
					*Beehive->HiveId.ToString(), *Beehive->GetName());
				continue;
			}
			SeenHiveIds.Add(Beehive->HiveId);
			World.Beehives.Add(Beehive->ExportState());
		}
	}
	// 烛台（v40）：全图烛台按 StandId 捕获燃料/当前块余量/
	// 点燃态（只在存档瞬间查一次世界，同蜂箱口径）。StandId
	// 在 BeginPlay 已保证非空（关卡预置填
	// CandleStand_Camp_01、自建台按落点派生），这里仍守空值
	// 与重复：重复只捕获第一台防读档串台。位置/朝向走建造
	// 记录不双存（Location/Rotation/Health 随导出写当刻值、
	// 仅预置台恢复兜底）；空台同样入档；离线不结算。
	World.CandleStands.Reset();
	{
		TArray<AActor*> CandleStandActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCandleStand::StaticClass(), CandleStandActors);
		TSet<FName> SeenStandIds;
		for (AActor* Actor : CandleStandActors)
		{
			ALDCandleStand* CandleStand = Cast<ALDCandleStand>(Actor);
			if (!CandleStand || CandleStand->IsActorBeingDestroyed()) continue;
			if (CandleStand->StandId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 烛台 %s StandId 为空（BeginPlay 未跑？），不进存档"),
					*CandleStand->GetName());
				continue;
			}
			if (SeenStandIds.Contains(CandleStand->StandId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 烛台 StandId %s 重复（%s），只捕获第一台"),
					*CandleStand->StandId.ToString(), *CandleStand->GetName());
				continue;
			}
			SeenStandIds.Add(CandleStand->StandId);
			World.CandleStands.Add(CandleStand->ExportSave());
		}
	}
	// 鞣皮架（v40）：全图鞣皮架按 RackId 捕获架位剩余秒数/
	// 成品仓皮革（同烛台口径）。RackId 在 BeginPlay 已保证非
	// 空（关卡预置填 TanningRack_Camp_01、自建架按落点派
	// 生），空值/重复守卫同上；空架同样入档；离线不结算。
	World.TanningRacks.Reset();
	{
		TArray<AActor*> TanningRackActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDTanningRack::StaticClass(), TanningRackActors);
		TSet<FName> SeenTanningRackIds;
		for (AActor* Actor : TanningRackActors)
		{
			ALDTanningRack* TanningRack = Cast<ALDTanningRack>(Actor);
			if (!TanningRack || TanningRack->IsActorBeingDestroyed()) continue;
			if (TanningRack->RackId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 鞣皮架 %s RackId 为空（BeginPlay 未跑？），不进存档"),
					*TanningRack->GetName());
				continue;
			}
			if (SeenTanningRackIds.Contains(TanningRack->RackId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 鞣皮架 RackId %s 重复（%s），只捕获第一架"),
					*TanningRack->RackId.ToString(), *TanningRack->GetName());
				continue;
			}
			SeenTanningRackIds.Add(TanningRack->RackId);
			World.TanningRacks.Add(TanningRack->ExportSave());
		}
	}
	// 风力发电机（v41）：全图风力发电机按 TurbineId 捕获开关/耐久（同
	// 鞣皮架口径，只在存档瞬间查一次世界）。TurbineId 在
	// BeginPlay 已保证非空（关卡预置填 WindTurbine_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空台同样入档；离线
	// 不结算。
	World.WindTurbines.Reset();
	{
		TArray<AActor*> WindTurbineActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWindTurbine::StaticClass(), WindTurbineActors);
		TSet<FName> SeenWindTurbineIds;
		for (AActor* Actor : WindTurbineActors)
		{
			ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(Actor);
			if (!WindTurbine || WindTurbine->IsActorBeingDestroyed()) continue;
			if (WindTurbine->TurbineId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 风力发电机 %s TurbineId 为空（BeginPlay 未跑？），不进存档"),
					*WindTurbine->GetName());
				continue;
			}
			if (SeenWindTurbineIds.Contains(WindTurbine->TurbineId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 风力发电机 TurbineId %s 重复（%s），只捕获第一台"),
					*WindTurbine->TurbineId.ToString(), *WindTurbine->GetName());
				continue;
			}
			SeenWindTurbineIds.Add(WindTurbine->TurbineId);
			World.WindTurbines.Add(WindTurbine->ExportSave());
		}
	}
	// 土窑（v41）：全图土窑按 KilnId 捕获批状态/闷烧剩余/成品木炭（同
	// 鞣皮架口径，只在存档瞬间查一次世界）。KilnId 在
	// BeginPlay 已保证非空（关卡预置填 Kiln_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空座同样入档；离线
	// 不结算。
	World.Kilns.Reset();
	{
		TArray<AActor*> KilnActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDKiln::StaticClass(), KilnActors);
		TSet<FName> SeenKilnIds;
		for (AActor* Actor : KilnActors)
		{
			ALDKiln* Kiln = Cast<ALDKiln>(Actor);
			if (!Kiln || Kiln->IsActorBeingDestroyed()) continue;
			if (Kiln->KilnId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 土窑 %s KilnId 为空（BeginPlay 未跑？），不进存档"),
					*Kiln->GetName());
				continue;
			}
			if (SeenKilnIds.Contains(Kiln->KilnId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 土窑 KilnId %s 重复（%s），只捕获第一座"),
					*Kiln->KilnId.ToString(), *Kiln->GetName());
				continue;
			}
			SeenKilnIds.Add(Kiln->KilnId);
			World.Kilns.Add(Kiln->ExportSave());
		}
	}
	// 熏肉架（v41）：全图熏肉架按 SmokehouseId 捕获挂位/熏料/成品熏肉（同
	// 鞣皮架口径，只在存档瞬间查一次世界）。SmokehouseId 在
	// BeginPlay 已保证非空（关卡预置填 Smokehouse_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空架同样入档；离线
	// 不结算。
	World.Smokehouses.Reset();
	{
		TArray<AActor*> SmokehouseActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSmokehouse::StaticClass(), SmokehouseActors);
		TSet<FName> SeenSmokehouseIds;
		for (AActor* Actor : SmokehouseActors)
		{
			ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(Actor);
			if (!Smokehouse || Smokehouse->IsActorBeingDestroyed()) continue;
			if (Smokehouse->SmokehouseId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 熏肉架 %s SmokehouseId 为空（BeginPlay 未跑？），不进存档"),
					*Smokehouse->GetName());
				continue;
			}
			if (SeenSmokehouseIds.Contains(Smokehouse->SmokehouseId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 熏肉架 SmokehouseId %s 重复（%s），只捕获第一架"),
					*Smokehouse->SmokehouseId.ToString(), *Smokehouse->GetName());
				continue;
			}
			SeenSmokehouseIds.Add(Smokehouse->SmokehouseId);
			World.Smokehouses.Add(Smokehouse->ExportSave());
		}
	}
	// 织布机（v42）：全图织布机按 LoomId 捕获织位/剩余
	// 秒数/成品仓布料（同熏肉架口径，只在存档瞬间查一
	// 次世界）。LoomId 在 BeginPlay 已保证非空（关卡预置
	// 填 Loom_Camp_01、自建件按落点派生），空值/重复守卫
	// 同上；空机同样入档；离线不结算。
	World.Looms.Reset();
	{
		TArray<AActor*> LoomActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDLoom::StaticClass(), LoomActors);
		TSet<FName> SeenLoomIds;
		for (AActor* Actor : LoomActors)
		{
			ALDLoom* Loom = Cast<ALDLoom>(Actor);
			if (!Loom || Loom->IsActorBeingDestroyed()) continue;
			if (Loom->LoomId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 织布机 %s LoomId 为空（BeginPlay 未跑？），不进存档"),
					*Loom->GetName());
				continue;
			}
			if (SeenLoomIds.Contains(Loom->LoomId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 织布机 LoomId %s 重复（%s），只捕获第一台"),
					*Loom->LoomId.ToString(), *Loom->GetName());
				continue;
			}
			SeenLoomIds.Add(Loom->LoomId);
			World.Looms.Add(Loom->ExportState());
		}
	}
	// 捕鱼笼（v43）：全图捕鱼笼按 TrapId 捕获饵料/进度/笼仓鱼数/下笼态（同织布
	// 机口径，只在存档瞬间查一次世界）。TrapId 在
	// BeginPlay 已保证非空（关卡预置填 FishTrap_River_01、自建件按落
	// 点派生），空值/重复守卫同上；空笼同样入档；离线
	// 不结算。
	World.FishTraps.Reset();
	{
		TArray<AActor*> FishTrapActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDFishTrap::StaticClass(), FishTrapActors);
		TSet<FName> SeenTrapIds;
		for (AActor* Actor : FishTrapActors)
		{
			ALDFishTrap* FishTrap = Cast<ALDFishTrap>(Actor);
			if (!FishTrap || FishTrap->IsActorBeingDestroyed()) continue;
			if (FishTrap->TrapId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 捕鱼笼 %s TrapId 为空（BeginPlay 未跑？），不进存档"),
					*FishTrap->GetName());
				continue;
			}
			if (SeenTrapIds.Contains(FishTrap->TrapId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 捕鱼笼 TrapId %s 重复（%s），只捕获第一笼"),
					*FishTrap->TrapId.ToString(), *FishTrap->GetName());
				continue;
			}
			SeenTrapIds.Add(FishTrap->TrapId);
			World.FishTraps.Add(FishTrap->ExportState());
		}
	}
	// 制盐盘（v43）：全图制盐盘按 SaltPanId 捕获水源/晒制进度/成品仓盐（同织布
	// 机口径，只在存档瞬间查一次世界）。SaltPanId 在
	// BeginPlay 已保证非空（关卡预置填 SaltPan_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空盘同样入档；离线
	// 不结算。
	World.SaltPans.Reset();
	{
		TArray<AActor*> SaltPanActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSaltPan::StaticClass(), SaltPanActors);
		TSet<FName> SeenSaltPanIds;
		for (AActor* Actor : SaltPanActors)
		{
			ALDSaltPan* SaltPan = Cast<ALDSaltPan>(Actor);
			if (!SaltPan || SaltPan->IsActorBeingDestroyed()) continue;
			if (SaltPan->SaltPanId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 制盐盘 %s SaltPanId 为空（BeginPlay 未跑？），不进存档"),
					*SaltPan->GetName());
				continue;
			}
			if (SeenSaltPanIds.Contains(SaltPan->SaltPanId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 制盐盘 SaltPanId %s 重复（%s），只捕获第一盘"),
					*SaltPan->SaltPanId.ToString(), *SaltPan->GetName());
				continue;
			}
			SeenSaltPanIds.Add(SaltPan->SaltPanId);
			World.SaltPans.Add(SaltPan->ExportState());
		}
	}
	// 储水罐（v43）：全图储水罐按 TankId 捕获存水小数份/漏水进度（同织布
	// 机口径，只在存档瞬间查一次世界）。TankId 在
	// BeginPlay 已保证非空（关卡预置填 WaterTank_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空罐同样入档；离线
	// 不结算。
	World.WaterTanks.Reset();
	{
		TArray<AActor*> WaterTankActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWaterTank::StaticClass(), WaterTankActors);
		TSet<FName> SeenTankIds;
		for (AActor* Actor : WaterTankActors)
		{
			ALDWaterTank* WaterTank = Cast<ALDWaterTank>(Actor);
			if (!WaterTank || WaterTank->IsActorBeingDestroyed()) continue;
			if (WaterTank->TankId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 储水罐 %s TankId 为空（BeginPlay 未跑？），不进存档"),
					*WaterTank->GetName());
				continue;
			}
			if (SeenTankIds.Contains(WaterTank->TankId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 储水罐 TankId %s 重复（%s），只捕获第一罐"),
					*WaterTank->TankId.ToString(), *WaterTank->GetName());
				continue;
			}
			SeenTankIds.Add(WaterTank->TankId);
			World.WaterTanks.Add(WaterTank->ExportState());
		}
	}
	// 奶酪压制架（v44）：全图奶酪压制架按 CheesePressId 捕获压位进度/成品仓奶酪（同织布
	// 机口径，只在存档瞬间查一次世界）。CheesePressId 在
	// BeginPlay 已保证非空（关卡预置填 CheesePress_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空架同样入档；离线
	// 不结算。
	World.CheesePresses.Reset();
	{
		TArray<AActor*> CheesePressActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCheesePress::StaticClass(), CheesePressActors);
		TSet<FName> SeenCheesePressIds;
		for (AActor* Actor : CheesePressActors)
		{
			ALDCheesePress* CheesePress = Cast<ALDCheesePress>(Actor);
			if (!CheesePress || CheesePress->IsActorBeingDestroyed()) continue;
			if (CheesePress->CheesePressId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 奶酪压制架 %s CheesePressId 为空（BeginPlay 未跑？），不进存档"),
					*CheesePress->GetName());
				continue;
			}
			if (SeenCheesePressIds.Contains(CheesePress->CheesePressId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 奶酪压制架 CheesePressId %s 重复（%s），只捕获第一架"),
					*CheesePress->CheesePressId.ToString(), *CheesePress->GetName());
				continue;
			}
			SeenCheesePressIds.Add(CheesePress->CheesePressId);
			World.CheesePresses.Add(CheesePress->ExportState());
		}
	}
	// 玻璃工坊（v44）：全图玻璃工坊按 GlassworksId 捕获批状态/剩余秒数/成品仓玻璃罐（同织布
	// 机口径，只在存档瞬间查一次世界）。GlassworksId 在
	// BeginPlay 已保证非空（关卡预置填 Glassworks_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空座同样入档；离线
	// 不结算。
	World.Glassworks.Reset();
	{
		TArray<AActor*> GlassworksActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDGlassworks::StaticClass(), GlassworksActors);
		TSet<FName> SeenGlassworksIds;
		for (AActor* Actor : GlassworksActors)
		{
			ALDGlassworks* Glassworks = Cast<ALDGlassworks>(Actor);
			if (!Glassworks || Glassworks->IsActorBeingDestroyed()) continue;
			if (Glassworks->GlassworksId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 玻璃工坊 %s GlassworksId 为空（BeginPlay 未跑？），不进存档"),
					*Glassworks->GetName());
				continue;
			}
			if (SeenGlassworksIds.Contains(Glassworks->GlassworksId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 玻璃工坊 GlassworksId %s 重复（%s），只捕获第一座"),
					*Glassworks->GlassworksId.ToString(), *Glassworks->GetName());
				continue;
			}
			SeenGlassworksIds.Add(Glassworks->GlassworksId);
			World.Glassworks.Add(Glassworks->ExportSave());
		}
	}
	// 稻草人（v44）：全图稻草人按 ScarecrowId 捕获引怪开关（同织布
	// 机口径，只在存档瞬间查一次世界）。ScarecrowId 在
	// BeginPlay 已保证非空（关卡预置填 Scarecrow_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空座同样入档；离线
	// 不结算。
	World.Scarecrows.Reset();
	{
		TArray<AActor*> ScarecrowActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDScarecrow::StaticClass(), ScarecrowActors);
		TSet<FName> SeenScarecrowIds;
		for (AActor* Actor : ScarecrowActors)
		{
			ALDScarecrow* Scarecrow = Cast<ALDScarecrow>(Actor);
			if (!Scarecrow || Scarecrow->IsActorBeingDestroyed()) continue;
			if (Scarecrow->ScarecrowId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 稻草人 %s ScarecrowId 为空（BeginPlay 未跑？），不进存档"),
					*Scarecrow->GetName());
				continue;
			}
			if (SeenScarecrowIds.Contains(Scarecrow->ScarecrowId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 稻草人 ScarecrowId %s 重复（%s），只捕获第一座"),
					*Scarecrow->ScarecrowId.ToString(), *Scarecrow->GetName());
				continue;
			}
			SeenScarecrowIds.Add(Scarecrow->ScarecrowId);
			// 自结算撕扯掉的耐久镜像回建造记录（翻转之间
			// 的逐秒损耗在此对齐；预置座无记录返回 false
			// 忽略。建造导出另写有效耐久、双保险）
			if (ULDBuildingComponent* Building =
				Player->FindComponentByClass<ULDBuildingComponent>())
			{
				Building->MirrorActorHealth(Scarecrow);
			}
			World.Scarecrows.Add(Scarecrow->ExportState());
		}
	}
	// 石磨磨坊（v45）：全图石磨磨坊按 MillId 捕获料斗排队小麦/本批进度/面粉仓面粉（同奶酪压制
	// 架口径，只在存档瞬间查一次世界）。MillId 在
	// BeginPlay 已保证非空（关卡预置填 Mill_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空座同样入档；离线
	// 不结算。
	World.Mills.Reset();
	{
		TArray<AActor*> MillActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDMill::StaticClass(), MillActors);
		TSet<FName> SeenMillIds;
		for (AActor* Actor : MillActors)
		{
			ALDMill* Mill = Cast<ALDMill>(Actor);
			if (!Mill || Mill->IsActorBeingDestroyed()) continue;
			if (Mill->MillId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 石磨磨坊 %s MillId 为空（BeginPlay 未跑？），不进存档"),
					*Mill->GetName());
				continue;
			}
			if (SeenMillIds.Contains(Mill->MillId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 石磨磨坊 MillId %s 重复（%s），只捕获第一座"),
					*Mill->MillId.ToString(), *Mill->GetName());
				continue;
			}
			SeenMillIds.Add(Mill->MillId);
			World.Mills.Add(Mill->ExportState());
		}
	}
	// 榨油坊（v45）：全图榨油坊按 OilPressId 捕获批状态/剩余秒数/成品仓食用油（同奶酪压制
	// 架口径，只在存档瞬间查一次世界）。OilPressId 在
	// BeginPlay 已保证非空（关卡预置填 OilPress_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空座同样入档；离线
	// 不结算。
	World.OilPresses.Reset();
	{
		TArray<AActor*> OilPressActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDOilPress::StaticClass(), OilPressActors);
		TSet<FName> SeenOilPressIds;
		for (AActor* Actor : OilPressActors)
		{
			ALDOilPress* OilPress = Cast<ALDOilPress>(Actor);
			if (!OilPress || OilPress->IsActorBeingDestroyed()) continue;
			if (OilPress->OilPressId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 榨油坊 %s OilPressId 为空（BeginPlay 未跑？），不进存档"),
					*OilPress->GetName());
				continue;
			}
			if (SeenOilPressIds.Contains(OilPress->OilPressId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 榨油坊 OilPressId %s 重复（%s），只捕获第一座"),
					*OilPress->OilPressId.ToString(), *OilPress->GetName());
				continue;
			}
			SeenOilPressIds.Add(OilPress->OilPressId);
			World.OilPresses.Add(OilPress->ExportSave());
		}
	}
	// 陶器坊（字段待集成升版）：全图陶器坊按 PotteryId 捕获批状态/剩余秒数/成品仓陶罐（同榨油
	// 坊口径，只在存档瞬间查一次世界）。PotteryId 在
	// BeginPlay 已保证非空（关卡预置填 Pottery_Camp_01、自建件按落
	// 点派生），空值/重复守卫同上；空窑同样入档；离线
	// 不结算。收集不看版本号照常写字段，恢复守卫见恢复侧。
	World.Potteries.Reset();
	{
		TArray<AActor*> PotteryActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDPottery::StaticClass(), PotteryActors);
		TSet<FName> SeenPotteryIds;
		for (AActor* Actor : PotteryActors)
		{
			ALDPottery* Pottery = Cast<ALDPottery>(Actor);
			if (!Pottery || Pottery->IsActorBeingDestroyed()) continue;
			if (Pottery->PotteryId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 陶器坊 %s PotteryId 为空（BeginPlay 未跑？），不进存档"),
					*Pottery->GetName());
				continue;
			}
			if (SeenPotteryIds.Contains(Pottery->PotteryId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 陶器坊 PotteryId %s 重复（%s），只捕获第一座"),
					*Pottery->PotteryId.ToString(), *Pottery->GetName());
				continue;
			}
			SeenPotteryIds.Add(Pottery->PotteryId);
			World.Potteries.Add(Pottery->ExportSave());
		}
	}

	// 陶罐容器（v47）：全图按 ClayPotId 捕获腌制/待取/存水
	// 三态（同陶器坊口径）；空罐同样入档；离线不结算。
	World.ClayPots.Reset();
	{
		TArray<AActor*> ClayPotActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDClayPot::StaticClass(), ClayPotActors);
		TSet<FName> SeenClayPotIds;
		for (AActor* Actor : ClayPotActors)
		{
			ALDClayPot* ClayPot = Cast<ALDClayPot>(Actor);
			if (!ClayPot || ClayPot->IsActorBeingDestroyed()) continue;
			if (ClayPot->ClayPotId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 陶罐 %s ClayPotId 为空（BeginPlay 未跑？），不进存档"),
					*ClayPot->GetName());
				continue;
			}
			if (SeenClayPotIds.Contains(ClayPot->ClayPotId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 陶罐 ClayPotId %s 重复（%s），只捕获第一罐"),
					*ClayPot->ClayPotId.ToString(), *ClayPot->GetName());
				continue;
			}
			SeenClayPotIds.Add(ClayPot->ClayPotId);
			World.ClayPots.Add(ClayPot->ExportSave());
		}
	}
	// 蚕架（v48）：全图按 RackId 捕获各层/蚕丝仓（同陶罐
	// 口径）；空架同样入档；离线不结算。
	World.SilkwormRacks.Reset();
	{
		TArray<AActor*> SilkwormRackActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSilkwormRack::StaticClass(), SilkwormRackActors);
		TSet<FName> SeenRackIds;
		for (AActor* Actor : SilkwormRackActors)
		{
			ALDSilkwormRack* Rack = Cast<ALDSilkwormRack>(Actor);
			if (!Rack || Rack->IsActorBeingDestroyed()) continue;
			if (Rack->RackId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蚕架 %s RackId 为空（BeginPlay 未跑？），不进存档"),
					*Rack->GetName());
				continue;
			}
			if (SeenRackIds.Contains(Rack->RackId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蚕架 RackId %s 重复（%s），只捕获第一架"),
					*Rack->RackId.ToString(), *Rack->GetName());
				continue;
			}
			SeenRackIds.Add(Rack->RackId);
			World.SilkwormRacks.Add(Rack->ExportState());
		}
	}
	// 染坊（v49）：全图按 DyeVatId 捕获在染/排队/成品仓
	// （同蚕架口径）；空缸同样入档；离线不结算。
	World.DyeVats.Reset();
	{
		TArray<AActor*> DyeVatActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDDyeVat::StaticClass(), DyeVatActors);
		TSet<FName> SeenDyeVatIds;
		for (AActor* Actor : DyeVatActors)
		{
			ALDDyeVat* DyeVat = Cast<ALDDyeVat>(Actor);
			if (!DyeVat || DyeVat->IsActorBeingDestroyed()) continue;
			if (DyeVat->DyeVatId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 染坊 %s DyeVatId 为空（BeginPlay 未跑？），不进存档"),
					*DyeVat->GetName());
				continue;
			}
			if (SeenDyeVatIds.Contains(DyeVat->DyeVatId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 染坊 DyeVatId %s 重复（%s），只捕获第一座"),
					*DyeVat->DyeVatId.ToString(), *DyeVat->GetName());
				continue;
			}
			SeenDyeVatIds.Add(DyeVat->DyeVatId);
			World.DyeVats.Add(DyeVat->ExportSave());
		}
	}
	// 信号塔（v50）：全图按 TowerId 捕获开关（同染坊口径，
	// 至多一座守卫下至多一条）；通电态不入档。
	World.RadioTowers.Reset();
	{
		TArray<AActor*> RadioTowerActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDRadioTower::StaticClass(), RadioTowerActors);
		TSet<FName> SeenTowerIds;
		for (AActor* Actor : RadioTowerActors)
		{
			ALDRadioTower* Tower = Cast<ALDRadioTower>(Actor);
			if (!Tower || Tower->IsActorBeingDestroyed()) continue;
			if (Tower->TowerId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 信号塔 %s TowerId 为空（BeginPlay 未跑？），不进存档"),
					*Tower->GetName());
				continue;
			}
			if (SeenTowerIds.Contains(Tower->TowerId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 信号塔 TowerId %s 重复（%s），只捕获第一座"),
					*Tower->TowerId.ToString(), *Tower->GetName());
				continue;
			}
			SeenTowerIds.Add(Tower->TowerId);
			World.RadioTowers.Add(Tower->ExportState());
		}
	}
	// 蒸馏器（v51）：全图按 StillId 捕获在蒸/排队/成品仓
	// （同信号塔口径）；空器同样入档；离线不结算。
	World.Stills.Reset();
	{
		TArray<AActor*> StillActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDStill::StaticClass(), StillActors);
		TSet<FName> SeenStillIds;
		for (AActor* Actor : StillActors)
		{
			ALDStill* Still = Cast<ALDStill>(Actor);
			if (!Still || Still->IsActorBeingDestroyed()) continue;
			if (Still->StillId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蒸馏器 %s StillId 为空（BeginPlay 未跑？），不进存档"),
					*Still->GetName());
				continue;
			}
			if (SeenStillIds.Contains(Still->StillId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 蒸馏器 StillId %s 重复（%s），只捕获第一座"),
					*Still->StillId.ToString(), *Still->GetName());
				continue;
			}
			SeenStillIds.Add(Still->StillId);
			World.Stills.Add(Still->ExportSave());
		}
	}
	// 搜刮刷新点（v29）：全图按 LootPointId 捕获剩余物资/
	// 搜空冷却（同瞭望塔口径，重复只收第一点；收集前先
	// AdvanceAllToDay(当日) 保证剩余天数快照与 ReadyDay
	// 一致，满包留剩余原样落盘防读档刷稀有）。
	World.LootRefreshPoints.Reset();
	{
		if (ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
			UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
		{
			ALDLootRefreshPoint::AdvanceAllToDay(DayNight->DayCount);
		}
		TArray<AActor*> LootActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDLootRefreshPoint::StaticClass(), LootActors);
		TSet<FName> SeenLootIds;
		for (AActor* Actor : LootActors)
		{
			ALDLootRefreshPoint* Point = Cast<ALDLootRefreshPoint>(Actor);
			if (!Point || Point->IsActorBeingDestroyed()) continue;
			const FLDLootRefreshSaveData Data = Point->ExportState();
			if (Data.LootPointId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 搜刮刷新点 %s LootPointId 为空，不进存档"), *Point->GetName());
				continue;
			}
			if (SeenLootIds.Contains(Data.LootPointId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 搜刮刷新点 LootPointId %s 重复，只捕获第一点"), *Data.LootPointId.ToString());
				continue;
			}
			SeenLootIds.Add(Data.LootPointId);
			World.LootRefreshPoints.Add(Data);
		}
	}
	// 搜刮点（v20）：全图搜刮点按 PointId 捕获剩余物资/冷却
	// 剩余秒数（只在存档瞬间查一次世界，同净水器口径）。
	// PointId 在 BeginPlay 已保证非空（关卡预置填
	// Scavenge_<区>_NN、留空按落点派生），这里仍守空值与
	// 重复：重复只捕获第一点防读档串点。满包留剩余的状态
	// 原样落盘，读档不刷满。
	World.ScavengePoints.Reset();
	{
		TArray<AActor*> ScavengeActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDScavengePoint::StaticClass(), ScavengeActors);
		TSet<FName> SeenScavengeIds;
		for (AActor* Actor : ScavengeActors)
		{
			ALDScavengePoint* Point = Cast<ALDScavengePoint>(Actor);
			if (!Point || Point->IsActorBeingDestroyed()) continue;
			if (Point->PointId.IsNone())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 搜刮点 %s PointId 为空（BeginPlay 未跑？），不进存档"),
					*Point->GetName());
				continue;
			}
			if (SeenScavengeIds.Contains(Point->PointId))
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 搜刮点 PointId %s 重复（%s），只捕获第一点"),
					*Point->PointId.ToString(), *Point->GetName());
				continue;
			}
			SeenScavengeIds.Add(Point->PointId);
			World.ScavengePoints.Add(Point->ExportState());
		}
	}
	// 畜牧围栏（v24）：全图按 PenId 捕获物种/数量/饱腹/产出
	// 进度/已存产出（同探照灯口径，重复只收第一栏；空 PenId
	// 不进存档防读档串栏）。
	World.LivestockPens.Reset();
	{
		TArray<AActor*> PenActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDLivestockPen::StaticClass(), PenActors);
		TSet<FName> SeenPenIds;
		for (AActor* Actor : PenActors)
		{
			ALDLivestockPen* Pen = Cast<ALDLivestockPen>(Actor);
			if (!Pen || Pen->IsActorBeingDestroyed()) continue;
			if (Pen->PenId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 畜牧围栏 %s PenId 为空，不进存档"), *Pen->GetName());
				continue;
			}
			if (SeenPenIds.Contains(Pen->PenId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 畜牧围栏 PenId %s 重复，只捕获第一栏"), *Pen->PenId.ToString());
				continue;
			}
			SeenPenIds.Add(Pen->PenId);
			World.LivestockPens.Add(Pen->ExportState());
		}
	}
	// 携带动物（v25）：主角抓捕组件当前携带物种（一次一只，
	// None=空手）。组件缺失按空手写 None，不留上一档旧值
	//（每次捕获新建 Save 对象，此处显式写满防口径含糊）。
	World.CarriedAnimalSpecies = Player->AnimalCapture
		? Player->AnimalCapture->GetCarriedSpecies()
		: ELDLivestockSpecies::None;
	// 死亡遗物包（v26）：同时只保留 1 个，活包 ExportState
	// 写入（剩余秒数，离线不扣寿命），无包写默认
	// bHasCache=false（显式写满防口径含糊，同携带动物）。
	World.DeathCache = ALDDeathCache::GetActiveCache()
		? ALDDeathCache::GetActiveCache()->ExportState()
		: FLDDeathCacheSaveData();
	// 捕兽陷阱（v26）：全图按 TrapId 捕获状态/耐久/诱饵/
	// 待收获产出（同围栏口径，重复只收第一座；空 TrapId
	// 不进存档防读档串座）。关卡预置与玩家自建同覆盖。
	World.SnareTraps.Reset();
	{
		TArray<AActor*> SnareActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSnareTrap::StaticClass(), SnareActors);
		TSet<FName> SeenSnareIds;
		for (AActor* Actor : SnareActors)
		{
			ALDSnareTrap* Trap = Cast<ALDSnareTrap>(Actor);
			if (!Trap || Trap->IsActorBeingDestroyed()) continue;
			if (Trap->TrapId.IsNone())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 捕兽陷阱 %s TrapId 为空，不进存档"), *Trap->GetName());
				continue;
			}
			if (SeenSnareIds.Contains(Trap->TrapId))
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 捕兽陷阱 TrapId %s 重复，只捕获第一座"), *Trap->TrapId.ToString());
				continue;
			}
			SeenSnareIds.Add(Trap->TrapId);
			World.SnareTraps.Add(Trap->ExportState());
		}
	}
	// 伤势+食物新鲜度（v27）：显式收集（同成就口径，不走
	// ILDSystemSerializable 通用分发防双写/版本守卫问题）。
	// 腐败收集前先扫全图储物箱登记，防未登记箱子漏导出。
	if (Player->Wound)
	{
		Save->WoundData = Player->Wound->ExportState();
	}
	if (Player->FoodSpoilage)
	{
		RegisterAllChestsForSpoilage(Player);
		Save->BackpackFreshnessData = Player->FoodSpoilage->ExportBackpackFreshness();
		Save->ChestFreshnessData = Player->FoodSpoilage->ExportChestFreshness();
	}
	// 游商声望（v28）：显式收集（同繁荣度口径，不走通用分发
	// 防双写/版本守卫问题）；组件缺失保持默认陌生 0 点。
	if (Player->TraderReputation)
	{
		Save->TraderReputationData = Player->TraderReputation->ExportState();
	}
	// 营地居民（v32）：求救救回的运行时居民按 NpcId 收集
	// 位置/Yaw/救回天数（登记簿 ExportResidents，死标记/
	// 已销毁不收）。登记簿挂主角（构造必建），缺失时退回
	// 全局 ActiveRegistry；两者皆无则写空数组并警告——居民
	// 本次不进档，读档人口按实际登记重算（不编造居民）。
	World.CampResidents.Reset();
	if (ULDCampPopulationComponent* Population = Player->CampPopulation
			? Player->CampPopulation
			: ULDCampPopulationComponent::GetActiveRegistry())
	{
		World.CampResidents = Population->ExportResidents();
	}
	else
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][Save] 营地人口登记簿缺失，居民不进存档（读档后居民消失、人口回落）"));
	}
}

void ULDSaveSubsystem::SyncSpikeTrapDurabilityToBuildingData(ULDSaveGameEx* Save)
{
	if (!Save || Save->WorldData.SpikeTraps.IsEmpty()) return;
	// 双写防打架（口径见 Docs/DefenseTraps.md）：尖刺自损只改
	// Actor Health，建造记录 Health 不跟随。若只存 WorldData
	// 数组，存档内建造记录仍是旧耐久——读档虽被 WorldData
	// 覆盖纠正，但拆除返还/修理造价在读档后按记录算会先吃
	// 旧值，且两处不一致迟早出串数据。故写档时把自建件耐久
	// 镜像回存档内记录：记录落点按与 ALDSpikeTrap::BeginPlay
	// 相同的派生公式算 TrapId（SpikeTrap_Built_<X/10>_<Y/10>），
	// 在 WorldData 里查到才写；预置座不在建造记录里、不受
	// 影响；查不到（自建座已被拆除/未捕获）保持记录原值。
	// 活的建造组件记录已由耐久同步口对齐（陷阱自损事件镜像+
	// 导出取有效耐久，见 ULDBuildingComponent 类注释），本函数
	// 是写档时第二道对齐，防任何未走同步口的外部改耐久路径。
	TMap<FName, float> DurabilityByTrapId;
	for (const FLDSpikeTrapSaveData& Data : Save->WorldData.SpikeTraps)
	{
		if (!Data.TrapId.IsNone() && !DurabilityByTrapId.Contains(Data.TrapId))
		{
			DurabilityByTrapId.Add(Data.TrapId, Data.Durability);
		}
	}
	for (FLDPlacedBuildRecord& Record : Save->BuildingData.Pieces)
	{
		if (Record.PieceId != FName(TEXT("SpikeTrap"))) continue;
		const FVector Loc = Record.Transform.GetLocation();
		const FName DerivedTrapId(*FString::Printf(TEXT("SpikeTrap_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
		if (const float* Durability = DurabilityByTrapId.Find(DerivedTrapId))
		{
			Record.Health = *Durability;
		}
	}
}

void ULDSaveSubsystem::SyncSnareTrapDurabilityToBuildingData(ULDSaveGameEx* Save)
{
	if (!Save || Save->WorldData.SnareTraps.IsEmpty()) return;
	// 双写防打架同尖刺（见 SyncSpikeTrapDurabilityToBuildingData
	// 注释）：自建座 TrapId 按落点派生 SnareTrap_Built_<X/10>_
	// <Y/10>，在 WorldData.SnareTraps 查到才写记录 Health。
	TMap<FName, float> DurabilityByTrapId;
	for (const FLDSnareTrapSaveData& Data : Save->WorldData.SnareTraps)
	{
		if (!Data.TrapId.IsNone() && !DurabilityByTrapId.Contains(Data.TrapId))
		{
			DurabilityByTrapId.Add(Data.TrapId, Data.Durability);
		}
	}
	for (FLDPlacedBuildRecord& Record : Save->BuildingData.Pieces)
	{
		if (Record.PieceId != FName(TEXT("SnareTrap"))) continue;
		const FVector Loc = Record.Transform.GetLocation();
		const FName DerivedTrapId(*FString::Printf(TEXT("SnareTrap_Built_%d_%d"),
			FMath::RoundToInt(Loc.X / 10.f), FMath::RoundToInt(Loc.Y / 10.f)));
		if (const float* Durability = DurabilityByTrapId.Find(DerivedTrapId))
		{
			Record.Health = *Durability;
		}
	}
}

void ULDSaveSubsystem::ApplyPlayerAndWorldState(ALDPlayerCharacter* Player, const ULDSaveGameEx* Save,
	int32 LoadedSaveVersion)
{
	if (!Player || !Save) return;
	// 昼夜先恢复再广播 OnLoadFinished：区域据点/营地人口/尸体兜底等
	// 监听方与后续刷怪判定读到的都是恢复后的天数时刻
	if (ALDDayNightCycle* DayNight = Cast<ALDDayNightCycle>(
		UGameplayStatics::GetActorOfClass(this, ALDDayNightCycle::StaticClass())))
	{
		DayNight->DayCount = FMath::Max(1, Save->DayCount);
		DayNight->TimeOfDay = FMath::Clamp(Save->TimeOfDay, 0.f, 24.f);
	}
	const FLDPlayerStateSaveData& State = Save->PlayerStateData;
	// PlayerStateData v4 才引入：更旧的档里它是结构体默认值
	// （体力 100/手电关/武器槽空/当前槽 0），无条件恢复等于
	// 读旧档免费回满体力、强制关手电、强制切回 0 号武器槽。
	// 同伙伴犬/游商口径按迁移前读入版本判定，<4 整段跳过、
	// 保持当前状态（旧档本就没有这些状态可恢复）。
	const bool bHasPlayerState = LoadedSaveVersion >= 4;
	if (bHasPlayerState && Player->Survival)
	{
		Player->Survival->Stamina = FMath::Clamp(State.Stamina, 0.f, Player->Survival->MaxStamina);
		// 旧档（v4 及以前）无体温字段，State.BodyTemperature 为默认
		// 中性 50，clamp 后即中性恢复，不冻不热
		Player->Survival->BodyTemperature = FMath::Clamp(
			State.BodyTemperature, 0.f, Player->Survival->MaxBodyTemperature);
	}
	if (bHasPlayerState) Player->SetFlashlightOn(State.bFlashlightOn);
	// 成就（v12）：整包恢复已解锁集合+累计进度。旧档（v11 及
	// 以前）AchievementData 为默认空，ImportState 恢复为空集
	// 合（成就从零开始）；ImportState 不广播解锁/进度委托，
	// 读档不重播 Toast、也不标脏。
	if (Player->Achievement)
	{
		Player->Achievement->ImportState(Save->AchievementData);
	}
	if (ULDCombatComponent* Combat = bHasPlayerState ? Player->Combat : nullptr)
	{
		const int32 SlotCount = FMath::Min(State.WeaponSlots.Num(), Combat->WeaponSlots.Num());
		for (int32 i = 0; i < SlotCount; ++i)
		{
			ALDWeaponBase* Weapon = Combat->WeaponSlots[i];
			const FLDWeaponSlotSaveData& Slot = State.WeaponSlots[i];
			if (Slot.WeaponId.IsNone()) continue;
			if (!Weapon)
			{
				// 物品装备武器不在关卡里预置：按现有存档字段
				// （WeaponId/耐久/弹匣，不升版）重建 Actor 入槽；
				// 未映射/生成失败返回 false 跳过，口径同下
				Combat->RestoreEquippedWeaponFromSave(i, Slot.WeaponId,
					Slot.Durability, Slot.AmmoInMagazine);
				continue;
			}
			// 只恢复同一把武器的数据，槽内武器已换则跳过防串数据
			if (!Weapon->Data || Weapon->Data->WeaponId != Slot.WeaponId) continue;
			Weapon->RestoreState(Slot.Durability, FMath::Max(0, Slot.AmmoInMagazine));
		}
		if (Combat->WeaponSlots.IsValidIndex(State.CurrentWeaponSlot))
		{
			Combat->EquipSlot(State.CurrentWeaponSlot);
		}
	}
	const FLDWorldSaveData& World = Save->WorldData;
	if (World.bHasCampfire)
	{
		if (ALDCampfire* Campfire = Cast<ALDCampfire>(
			UGameplayStatics::GetActorOfClass(this, ALDCampfire::StaticClass())))
		{
			Campfire->FuelRemaining = FMath::Max(0.f, World.CampfireFuelSeconds);
			if (World.bCampfireFell)
			{
				// 经正规陷落路径同步 FinaleTrigger 的 bCampfireFell
				Campfire->Health = FMath::Max(0.f, World.CampfireHealth);
				if (!Campfire->IsFell()) Campfire->ApplyCampfireDamage(Campfire->MaxHealth + 1.f);
			}
			else
			{
				if (Campfire->IsFell())
				{
					Campfire->RepairCampfire(FMath::Max(1.f, World.CampfireHealth));
				}
				Campfire->Health = FMath::Clamp(World.CampfireHealth, 0.f, Campfire->MaxHealth);
			}
			if (World.bCampfireLit && !World.bCampfireFell) Campfire->Ignite();
			else Campfire->Extinguish();
		}
	}
	if (World.bHasWeather)
	{
		if (ALDWeatherSystem* Weather = Cast<ALDWeatherSystem>(
			UGameplayStatics::GetActorOfClass(this, ALDWeatherSystem::StaticClass())))
		{
			const int32 Clamped = FMath::Clamp(World.Weather, 0, 3);
			Weather->ForceWeather(static_cast<ELDWeather>(Clamped), 180.f);
		}
	}
	// 种植地块（v7）：按 PlotId 对号 ImportState。旧档（v6 及以前）
	// CropPlots 为空数组，整段跳过、地块保持关卡初始状态（兼容
	// 旧档）；存档后新摆的地块不在档里，同样保持初始状态；档里
	// 有、关卡里已删的地块条目忽略并计数警告。ImportState 须在
	// 地块 BeginPlay 后调用——读档时关卡已加载、玩家已存在，满足。
	// 离线生长不结算：进度/湿度原样恢复后继续长（口径见
	// LDCropPlot.h FLDCropPlotSaveData 注释）。
	if (!World.CropPlots.IsEmpty())
	{
		TMap<FName, const FLDCropPlotSaveData*> SavedByPlotId;
		for (const FLDCropPlotSaveData& Data : World.CropPlots)
		{
			if (!Data.PlotId.IsNone() && !SavedByPlotId.Contains(Data.PlotId))
			{
				SavedByPlotId.Add(Data.PlotId, &Data);
			}
		}
		TArray<AActor*> PlotActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCropPlot::StaticClass(), PlotActors);
		int32 Restored = 0;
		for (AActor* Actor : PlotActors)
		{
			ALDCropPlot* Plot = Cast<ALDCropPlot>(Actor);
			if (!Plot || Plot->PlotId.IsNone()) continue;
			if (const FLDCropPlotSaveData* Data = SavedByPlotId.FindRef(Plot->PlotId))
			{
				Plot->ImportState(*Data);
				SavedByPlotId.Remove(Plot->PlotId);
				++Restored;
			}
		}
		if (!SavedByPlotId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 块种植地块在关卡中找不到（已删/改 PlotId？），忽略其状态"),
				SavedByPlotId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 种植地块恢复 %d 块"), Restored);
	}
	// 雨水收集器（v9）：按 CollectorId 对号 ImportState。旧档
	// （v8 及以前）RainCollectors 为空数组，整段跳过、收集器保持
	// 关卡初始蓄水（兼容旧档）。自建件在读档时已由建造组件
	// ImportFromSave 按 BuildingData 同坐标重生并派生同一
	// CollectorId（本函数在组件 ImportFromSave 之后调用），
	// 故自建台蓄水同样对号恢复；档里有、关卡/建造里已无的条目
	// （收集器被拆除）忽略并计数警告。离线蓄水不结算，口径见
	// World/LDRainCollector.h FLDRainCollectorSaveData 注释。
	if (!World.RainCollectors.IsEmpty())
	{
		TMap<FName, const FLDRainCollectorSaveData*> SavedByCollectorId;
		for (const FLDRainCollectorSaveData& Data : World.RainCollectors)
		{
			if (!Data.CollectorId.IsNone() && !SavedByCollectorId.Contains(Data.CollectorId))
			{
				SavedByCollectorId.Add(Data.CollectorId, &Data);
			}
		}
		TArray<AActor*> CollectorActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDRainCollector::StaticClass(), CollectorActors);
		int32 RestoredCollectors = 0;
		for (AActor* Actor : CollectorActors)
		{
			ALDRainCollector* Collector = Cast<ALDRainCollector>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧台，防它先吃掉对号蓄水、新台恢复不到
			if (!Collector || Collector->IsActorBeingDestroyed()
				|| Collector->CollectorId.IsNone()) continue;
			if (const FLDRainCollectorSaveData* Data = SavedByCollectorId.FindRef(Collector->CollectorId))
			{
				Collector->ImportState(*Data);
				SavedByCollectorId.Remove(Collector->CollectorId);
				++RestoredCollectors;
			}
		}
		if (!SavedByCollectorId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 台雨水收集器在关卡中找不到（已拆除/改 CollectorId？），忽略其蓄水"),
				SavedByCollectorId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 雨水收集器恢复 %d 台"), RestoredCollectors);
	}
	// 尖刺陷阱（v11）：按 TrapId 对号 ImportState 恢复耐久。
	// 旧档（v10 及以前）SpikeTraps 为空数组，整段跳过：预置座
	// 保持关卡满耐久、自建座保持建造记录 Health（兼容旧档）。
	// 本函数在建造组件 ImportFromSave 之后调用，自建座已按
	// BuildingData 同坐标重生并派生同一 TrapId，故自建座耐久
	// 同样对号恢复并覆盖记录值（两处写档时已镜像同值，覆盖
	// 不打架，见 SyncSpikeTrapDurabilityToBuildingData）；档里
	// 有、关卡/建造里已无的条目（陷阱被拆除）忽略并计数警告。
	if (!World.SpikeTraps.IsEmpty())
	{
		TMap<FName, const FLDSpikeTrapSaveData*> SavedByTrapId;
		for (const FLDSpikeTrapSaveData& Data : World.SpikeTraps)
		{
			if (!Data.TrapId.IsNone() && !SavedByTrapId.Contains(Data.TrapId))
			{
				SavedByTrapId.Add(Data.TrapId, &Data);
			}
		}
		TArray<AActor*> SpikeActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSpikeTrap::StaticClass(), SpikeActors);
		int32 RestoredTraps = 0;
		for (AActor* Actor : SpikeActors)
		{
			ALDSpikeTrap* Trap = Cast<ALDSpikeTrap>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧座，防它先吃掉对号耐久、新座恢复不到
			if (!Trap || Trap->IsActorBeingDestroyed()
				|| Trap->TrapId.IsNone()) continue;
			if (const FLDSpikeTrapSaveData* Data = SavedByTrapId.FindRef(Trap->TrapId))
			{
				Trap->ImportState(*Data);
				// 读档恢复后镜像一致：自建座把恢复耐久镜像回建造
				// 记录（预置座无记录，MirrorActorHealth 返回 false）
				if (ULDBuildingComponent* Building =
					Player->FindComponentByClass<ULDBuildingComponent>())
				{
					Building->MirrorActorHealth(Trap);
				}
				SavedByTrapId.Remove(Trap->TrapId);
				++RestoredTraps;
			}
		}
		if (!SavedByTrapId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座尖刺陷阱在关卡中找不到（已拆除/改 TrapId？），忽略其耐久"),
				SavedByTrapId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 尖刺陷阱恢复 %d 座"), RestoredTraps);
	}
	// 绊索警报（v11）：按 AlarmId 对号 ImportState 恢复武装
	// 状态。旧档 TripwireAlarms 为空数组整段跳过、保持关卡
	// 初始武装（兼容旧档）；一次性已触发读档不重新武装，须
	// 玩家走近交互重新布置。自建道同尖刺口径在建造重生后
	// 对号恢复；档里有、关卡/建造里已无的条目忽略并警告。
	if (!World.TripwireAlarms.IsEmpty())
	{
		TMap<FName, const FLDTripwireAlarmSaveData*> SavedByAlarmId;
		for (const FLDTripwireAlarmSaveData& Data : World.TripwireAlarms)
		{
			if (!Data.AlarmId.IsNone() && !SavedByAlarmId.Contains(Data.AlarmId))
			{
				SavedByAlarmId.Add(Data.AlarmId, &Data);
			}
		}
		TArray<AActor*> AlarmActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDTripwireAlarm::StaticClass(), AlarmActors);
		int32 RestoredAlarms = 0;
		for (AActor* Actor : AlarmActors)
		{
			ALDTripwireAlarm* Alarm = Cast<ALDTripwireAlarm>(Actor);
			if (!Alarm || Alarm->IsActorBeingDestroyed()
				|| Alarm->AlarmId.IsNone()) continue;
			if (const FLDTripwireAlarmSaveData* Data = SavedByAlarmId.FindRef(Alarm->AlarmId))
			{
				Alarm->ImportState(*Data);
				SavedByAlarmId.Remove(Alarm->AlarmId);
				++RestoredAlarms;
			}
		}
		if (!SavedByAlarmId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 道绊索警报在关卡中找不到（已拆除/改 AlarmId？），忽略其状态"),
				SavedByAlarmId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 绊索警报恢复 %d 道"), RestoredAlarms);
	}
	// 储物箱（v12）：按 ChestId 对号 ImportState 整表覆盖格子
	// （含单件耐久）。旧档（v11 及以前）StorageChests 为空数
	// 组，整段跳过、箱子保持关卡初始内容（兼容旧档）。本函数
	// 在建造组件 ImportFromSave 之后调用，自建箱已按
	// BuildingData 同坐标重生并派生同一 ChestId，故自建箱内容
	// 同样对号恢复；建造 Import 同帧 Destroy 的旧自建箱跳过
	// （延迟销毁），防它先吃掉对号内容、新箱恢复不到。档里
	// 有、关卡/建造里已无的条目（箱子被拆除）忽略并计数警告。
	if (!World.StorageChests.IsEmpty())
	{
		TMap<FName, const FLDStorageChestSaveData*> SavedByChestId;
		for (const FLDStorageChestSaveData& Data : World.StorageChests)
		{
			if (!Data.ChestId.IsNone() && !SavedByChestId.Contains(Data.ChestId))
			{
				SavedByChestId.Add(Data.ChestId, &Data);
			}
		}
		TArray<AActor*> ChestActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDStorageChest::StaticClass(), ChestActors);
		int32 RestoredChests = 0;
		for (AActor* Actor : ChestActors)
		{
			ALDStorageChest* Chest = Cast<ALDStorageChest>(Actor);
			if (!Chest || Chest->IsActorBeingDestroyed()
				|| Chest->ChestId.IsNone()) continue;
			if (const FLDStorageChestSaveData* Data = SavedByChestId.FindRef(Chest->ChestId))
			{
				Chest->ImportState(*Data);
				SavedByChestId.Remove(Chest->ChestId);
				++RestoredChests;
			}
		}
		if (!SavedByChestId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 台储物箱在关卡中找不到（已拆除/改 ChestId？），忽略其内容"),
				SavedByChestId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 储物箱恢复 %d 台"), RestoredChests);
	}
	// 伙伴犬（v13）：仅当读入存档版本 >=13 才对关卡预置犬
	// ImportState。旧档（v12 及以前）CompanionDog 为默认未收服
	// 态，整段跳过、绝不调用——同局已收服犬读旧档保持已收服，
	// 新开局犬保持营地受伤预置态（与旧档语义一致）。判定必须
	// 用迁移前记下的 LoadedSaveVersion（Header.SaveVersion 已被
	// MigrateIfNeeded 抬到当前版，拿它判恒真、旧档会误恢复）。
	// 全图只放一只：多于一只只恢复第一只并警告（同捕获口径）；
	// 档里已收服但关卡找不到犬（关卡未摆/被删）警告不崩，
	// 状态留在档里、下次写档按关卡现状重捕获。
	if (LoadedSaveVersion >= 13)
	{
		TArray<AActor*> DogActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCompanionDog::StaticClass(), DogActors);
		ALDCompanionDog* FoundDog = nullptr;
		int32 DogCount = 0;
		for (AActor* Actor : DogActors)
		{
			ALDCompanionDog* Dog = Cast<ALDCompanionDog>(Actor);
			if (!Dog || Dog->IsActorBeingDestroyed()) continue;
			++DogCount;
			if (!FoundDog) FoundDog = Dog;
		}
		if (DogCount > 1)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 关卡里有 %d 只伙伴犬（应恰好 1 只），只恢复第一只 %s"),
				DogCount, *FoundDog->GetName());
		}
		if (FoundDog)
		{
			FoundDog->ImportState(World.CompanionDog);
			// 犬装备（v29）：仅读入版本 >=29 恢复，旧档整段
			// 跳过不拿默认空槽清活装备（同伙伴犬口径）。
			// 鞍袋新鲜度（v31）：读入版本 <31 时整段剥离
			// StorageFreshness 再导入——旧档无此字段，鞍袋
			// 物品本身照常恢复不重置、易腐物按新鲜计（判定
			// 用迁移前 LoadedSaveVersion，同 v13~v30 口径）。
			if (LoadedSaveVersion >= 29 && FoundDog->Gear)
			{
				FLDDogGearSaveData GearData = World.CompanionDogGear;
				if (!(LoadedSaveVersion >= 31))
				{
					GearData.StorageFreshness.Reset();
				}
				FoundDog->Gear->ImportState(GearData);
			}
			UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 伙伴犬恢复（已收服=%s）"),
				World.CompanionDog.bHasCompanion ? TEXT("是") : TEXT("否"));
		}
		else if (World.CompanionDog.bHasCompanion)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里伙伴犬已收服，但关卡中找不到犬（未摆 LD_CompanionDog？），忽略其状态"));
		}
	}
	// 游商当日库存（v14）：仅当读入存档版本 >=14 且档里确有
	// 库存数据时，才对关卡预置游商 ImportState。旧档（v13 及
	// 以前）WanderingTrader 为默认无数据态，整段跳过、绝不
	// 调用——库存保持当前状态，由游商昼夜定时器的黎明/跨天
	// 刷新逻辑正常生成（同日读旧档不重置满额、跨天落白天按
	// 新一天刷新），不报错。判定必须用迁移前记下的
	// LoadedSaveVersion（Header.SaveVersion 已被 MigrateIfNeeded
	// 抬到当前版，拿它判恒真、旧档会误恢复）。顺序上本段在
	// 昼夜天数/时刻恢复之后（本函数开头已恢复），ImportState
	// 靠落点同步刷新日/昼夜守卫，防读档后 0.5s 定时器误判
	// 跨天把恢复的剩余库存刷满。全图只放一名：多于一名只
	// 恢复第一名并警告（同捕获口径）；档里有库存但关卡找不
	// 到游商（关卡未摆/被删）警告不崩，数据留在档里、下次
	// 写档按关卡现状重捕获。
	if (LoadedSaveVersion >= 14 && World.WanderingTrader.bHasTraderStock)
	{
		TArray<AActor*> TraderActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWanderingTrader::StaticClass(), TraderActors);
		ALDWanderingTrader* FoundTrader = nullptr;
		int32 TraderCount = 0;
		for (AActor* Actor : TraderActors)
		{
			ALDWanderingTrader* Trader = Cast<ALDWanderingTrader>(Actor);
			if (!Trader || Trader->IsActorBeingDestroyed()) continue;
			++TraderCount;
			if (!FoundTrader) FoundTrader = Trader;
		}
		if (TraderCount > 1)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 关卡里有 %d 名游商（应恰好 1 名），只恢复第一名 %s"),
				TraderCount, *FoundTrader->GetName());
		}
		if (FoundTrader)
		{
			FoundTrader->ImportState(World.WanderingTrader);
			UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 游商当日库存恢复（刷新日=%d，%d 行）"),
				World.WanderingTrader.StockDay, World.WanderingTrader.StockCounts.Num());
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里有游商当日库存，但关卡中找不到游商（未摆 Trader_Camp_01？），忽略其库存"));
		}
	}
	// 净水器（v15）：仅当读入存档版本 >=15 才按 PurifierId
	// 对号 ImportState。旧档（v14 及以前）WaterPurifiers 为空
	// 数组且版本不达标，整段跳过、净水器保持关卡初始状态
	// （空仓满滤芯，兼容旧档）；判定必须用迁移前记下的
	// LoadedSaveVersion（Header.SaveVersion 已被
	// MigrateIfNeeded 抬到当前版，拿它判恒真、旧档会误恢复，
	// 同伙伴犬/游商口径）。自建件在读档时已由建造组件
	// ImportFromSave 按 BuildingData 同坐标重生并派生同一
	// PurifierId（本函数在组件 ImportFromSave 之后调用），故
	// 自建台状态同样对号恢复；档里有、关卡/建造里已无的条目
	// （净水器被拆除）忽略并计数警告。离线过滤不结算，口径见
	// World/LDWaterPurifier.h FLDWaterPurifierSaveData 注释。
	if (LoadedSaveVersion >= 15 && !World.WaterPurifiers.IsEmpty())
	{
		TMap<FName, const FLDWaterPurifierSaveData*> SavedByPurifierId;
		for (const FLDWaterPurifierSaveData& Data : World.WaterPurifiers)
		{
			if (!Data.PurifierId.IsNone() && !SavedByPurifierId.Contains(Data.PurifierId))
			{
				SavedByPurifierId.Add(Data.PurifierId, &Data);
			}
		}
		TArray<AActor*> PurifierActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWaterPurifier::StaticClass(), PurifierActors);
		int32 RestoredPurifiers = 0;
		for (AActor* Actor : PurifierActors)
		{
			ALDWaterPurifier* Purifier = Cast<ALDWaterPurifier>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧台，防它先吃掉对号状态、新台恢复不到
			if (!Purifier || Purifier->IsActorBeingDestroyed()
				|| Purifier->PurifierId.IsNone()) continue;
			if (const FLDWaterPurifierSaveData* Data = SavedByPurifierId.FindRef(Purifier->PurifierId))
			{
				Purifier->ImportState(*Data);
				SavedByPurifierId.Remove(Purifier->PurifierId);
				++RestoredPurifiers;
			}
		}
		if (!SavedByPurifierId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 台净水器在关卡中找不到（已拆除/改 PurifierId？），忽略其状态"),
				SavedByPurifierId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 净水器恢复 %d 台"), RestoredPurifiers);
	}
	// 辐射值+摩托车（v16，同一次升版）：仅当读入存档版本
	// >=16 才恢复。旧档（v15 及以前）RadiationData 为默认 0、
	// Motorcycles 为空数组，整段跳过、绝不调用——不清活辐射、
	// 不重置已骑走的车（同伙伴犬口径）。判定必须用迁移前
	// 记下的 LoadedSaveVersion（Header.SaveVersion 已被
	// MigrateIfNeeded 抬到当前版，拿它判恒真、旧档会误恢复）。
	if (LoadedSaveVersion >= 16)
	{
		// 辐射走静态共享口：有区在册转调实例 ImportState 广播
		// 刷新 HUD，无区在册暂存共享状态、首个区 BeginPlay
		// 接管结算/衰减（读档无区暂存问题在此解决）。防护
		// 贡献不入档，读档后装备/药物系统须重报（现无防辐射
		// 装备/药物接线，属后续批次）。
		ALDRadiationZone::ImportSharedState(World.RadiationData, GetWorld());
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 辐射值恢复 %.1f"),
			World.RadiationData.RadiationValue);
		// 摩托按 MotorcycleId 对号 ImportState。档里有、关卡里
		// 无此 Id 的车不自动 Spawn（玩家骑到别处存的档在新关卡
		// 读时由关卡摆放决定，见 LDMotorcycle.h），只计数警告；
		// 关卡里有、档里无的车保持关卡初始状态。
		if (!World.Motorcycles.IsEmpty())
		{
			TMap<FName, const FLDMotorcycleSaveData*> SavedByMotorcycleId;
			for (const FLDMotorcycleSaveData& Data : World.Motorcycles)
			{
				if (!Data.MotorcycleId.IsNone()
					&& !SavedByMotorcycleId.Contains(Data.MotorcycleId))
				{
					SavedByMotorcycleId.Add(Data.MotorcycleId, &Data);
				}
			}
			TArray<AActor*> MotorcycleActors;
			UGameplayStatics::GetAllActorsOfClass(this,
				ALDMotorcycle::StaticClass(), MotorcycleActors);
			int32 RestoredMotorcycles = 0;
			for (AActor* Actor : MotorcycleActors)
			{
				ALDMotorcycle* Motorcycle = Cast<ALDMotorcycle>(Actor);
				if (!Motorcycle || Motorcycle->IsActorBeingDestroyed()
					|| Motorcycle->MotorcycleId.IsNone()) continue;
				if (const FLDMotorcycleSaveData* Data =
					SavedByMotorcycleId.FindRef(Motorcycle->MotorcycleId))
				{
					Motorcycle->ImportState(*Data);
					SavedByMotorcycleId.Remove(Motorcycle->MotorcycleId);
					++RestoredMotorcycles;
				}
			}
			if (!SavedByMotorcycleId.IsEmpty())
			{
				UE_LOG(LogTemp, Warning,
					TEXT("[LastDawn][Save] 存档里 %d 台摩托车在关卡中找不到（未摆/改 MotorcycleId？），忽略其状态、不自动生成"),
					SavedByMotorcycleId.Num());
			}
			UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 摩托车恢复 %d 台"),
				RestoredMotorcycles);
		}
	}

	// 电力+武器改装+营地繁荣度（v17）：仅读入版本 >=17 恢复，
	// 旧档整段跳过不重置活状态（同伙伴犬口径，判定用迁移前
	// LoadedSaveVersion）。顺序：建造组件 Import 已在
	// ApplyLoadedState 先行重生自建件；此处先发电机后围栏
	// （围栏 ImportState 重新注册到已恢复发电机），再武器
	// 改装（广播 OnModsChanged 刷武器缓存并显式全槽刷新），
	// 繁荣度最后（静默复算读到建造/人口/世界恢复后真值）。
	if (LoadedSaveVersion >= 17)
	{
		if (!World.Generators.IsEmpty())
		{
			TMap<FName, const FLDGeneratorState*> SavedByGeneratorId;
			for (const FLDGeneratorState& Data : World.Generators)
			{
				if (!Data.GeneratorId.IsNone() && !SavedByGeneratorId.Contains(Data.GeneratorId))
				{
					SavedByGeneratorId.Add(Data.GeneratorId, &Data);
				}
			}
			TArray<AActor*> GeneratorActors;
			UGameplayStatics::GetAllActorsOfClass(this, ALDGenerator::StaticClass(), GeneratorActors);
			int32 RestoredGenerators = 0;
			for (AActor* Actor : GeneratorActors)
			{
				ALDGenerator* Generator = Cast<ALDGenerator>(Actor);
				if (!Generator || Generator->IsActorBeingDestroyed()
					|| Generator->GeneratorId.IsNone()) continue;
				if (const FLDGeneratorState* Data = SavedByGeneratorId.FindRef(Generator->GeneratorId))
				{
					Generator->ImportState(*Data);
					SavedByGeneratorId.Remove(Generator->GeneratorId);
					++RestoredGenerators;
				}
			}
			if (!SavedByGeneratorId.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 台发电机在关卡中找不到，忽略其状态"), SavedByGeneratorId.Num());
			}
			UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 发电机恢复 %d 台"), RestoredGenerators);
		}
		if (!World.ElectricFences.IsEmpty())
		{
			TMap<FName, const FLDElectricFenceState*> SavedByFenceId;
			for (const FLDElectricFenceState& Data : World.ElectricFences)
			{
				if (!Data.FenceId.IsNone() && !SavedByFenceId.Contains(Data.FenceId))
				{
					SavedByFenceId.Add(Data.FenceId, &Data);
				}
			}
			TArray<AActor*> FenceActors;
			UGameplayStatics::GetAllActorsOfClass(this, ALDElectricFence::StaticClass(), FenceActors);
			int32 RestoredFences = 0;
			for (AActor* Actor : FenceActors)
			{
				ALDElectricFence* Fence = Cast<ALDElectricFence>(Actor);
				if (!Fence || Fence->IsActorBeingDestroyed()
					|| Fence->FenceId.IsNone()) continue;
				if (const FLDElectricFenceState* Data = SavedByFenceId.FindRef(Fence->FenceId))
				{
					Fence->ImportState(*Data);
					if (ULDBuildingComponent* Building = Player->Building)
					{
						Building->MirrorActorHealth(Fence);
					}
					SavedByFenceId.Remove(Fence->FenceId);
					++RestoredFences;
				}
			}
			if (!SavedByFenceId.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 段电网围栏在关卡中找不到，忽略其耐久"), SavedByFenceId.Num());
			}
			UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 电网围栏恢复 %d 段"), RestoredFences);
		}

	// 自动弩塔（v18）：仅读入版本 >=18 恢复，旧档整段跳过不重置
	// 活塔弹仓/耐久（同伙伴犬口径）。顺序在围栏之后：ImportState
	// 按损坏状态重新注册电力，注册到已恢复的发电机；自建塔耐久
	// 镜像回建造记录防双写不一致（同围栏口径）。
	if (LoadedSaveVersion >= 18 && !World.AutoTurrets.IsEmpty())
	{
		TMap<FName, const FLDAutoTurretState*> SavedByTurretId;
		for (const FLDAutoTurretState& Data : World.AutoTurrets)
		{
			if (!Data.TurretId.IsNone() && !SavedByTurretId.Contains(Data.TurretId))
			{
				SavedByTurretId.Add(Data.TurretId, &Data);
			}
		}
		TArray<AActor*> TurretActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDAutoTurret::StaticClass(), TurretActors);
		int32 RestoredTurrets = 0;
		for (AActor* Actor : TurretActors)
		{
			ALDAutoTurret* Turret = Cast<ALDAutoTurret>(Actor);
			if (!Turret || Turret->IsActorBeingDestroyed()
				|| Turret->TurretId.IsNone()) continue;
			if (const FLDAutoTurretState* Data = SavedByTurretId.FindRef(Turret->TurretId))
			{
				Turret->ImportState(*Data);
				if (ULDBuildingComponent* Building = Player->Building)
				{
					Building->MirrorActorHealth(Turret);
				}
				SavedByTurretId.Remove(Turret->TurretId);
				++RestoredTurrets;
			}
		}
		if (!SavedByTurretId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 座自动弩塔在关卡中找不到，忽略其状态"), SavedByTurretId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 自动弩塔恢复 %d 座"), RestoredTurrets);
	}
		if (Player->WeaponMods)
		{
			Player->WeaponMods->ImportState(Save->WeaponModData);
			if (Player->Combat)
			{
				for (ALDWeaponBase* Weapon : Player->Combat->WeaponSlots)
				{
					if (Weapon) Weapon->RefreshWeaponMods();
				}
			}
		}
		if (Player->CampProsperity)
		{
			Player->CampProsperity->ImportState(Save->ProsperityData);
		}
	}

	// 技能熟练度（v18）：仅读入版本 >=18 恢复，旧档整段跳过
	// 不重置当前熟练度（同伙伴犬口径，判定用迁移前
	// LoadedSaveVersion）。ImportState 内部对齐击杀计数器
	// 基准，须在 Story 恢复之后——本函数在组件 ImportFromSave
	// 分发之后调用，顺序已满足；不广播升级、不重播 Toast。
	if (LoadedSaveVersion >= 18 && Player->Skills)
	{
		Player->Skills->ImportState(Save->SkillData);
	}

	// 睡眠记录（v19）：仅读入版本 >=19 恢复，旧档整段跳过不
	// 清当前会话已睡记录（同技能口径，判定用迁移前
	// LoadedSaveVersion）；不广播、不标脏
	if (LoadedSaveVersion >= 19)
	{
		ALDBedroll::ImportSharedState(Save->SleepData);
	}

	// 搜刮点（v20）：仅当读入存档版本 >=20 才按 PointId 对号
	// ImportState。旧档（v19 及以前）ScavengePoints 为空数组
	// 且版本不达标，整段跳过、搜刮点保持关卡初始满物资
	// （兼容旧档）；判定必须用迁移前记下的 LoadedSaveVersion
	// （Header.SaveVersion 已被 MigrateIfNeeded 抬到当前版，
	// 拿它判恒真、旧档会误恢复，同净水器口径）。昼夜天数/
	// 时刻已在本函数前段恢复，ImportState 靠落点同步黎明
	// 守卫，防读档误判跨天把已搜空点刷满；档里有、关卡里
	// 已无的条目（搜刮点被移除）忽略并计数警告。离线冷却
	// 不结算，口径见 World/LDScavengePoint.h 存档结构注释。
	if (LoadedSaveVersion >= 20 && !World.ScavengePoints.IsEmpty())
	{
		TMap<FName, const FLDScavengePointSaveData*> SavedByPointId;
		for (const FLDScavengePointSaveData& Data : World.ScavengePoints)
		{
			if (!Data.PointId.IsNone() && !SavedByPointId.Contains(Data.PointId))
			{
				SavedByPointId.Add(Data.PointId, &Data);
			}
		}
		TArray<AActor*> ScavengeActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDScavengePoint::StaticClass(), ScavengeActors);
		int32 RestoredPoints = 0;
		for (AActor* Actor : ScavengeActors)
		{
			ALDScavengePoint* Point = Cast<ALDScavengePoint>(Actor);
			if (!Point || Point->IsActorBeingDestroyed()
				|| Point->PointId.IsNone()) continue;
			if (const FLDScavengePointSaveData* Data = SavedByPointId.FindRef(Point->PointId))
			{
				Point->ImportState(*Data);
				SavedByPointId.Remove(Point->PointId);
				++RestoredPoints;
			}
		}
		if (!SavedByPointId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 个搜刮点在关卡中找不到（已移除/改 PointId？），忽略其状态"),
				SavedByPointId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 搜刮点恢复 %d 个"), RestoredPoints);
	}

	// 探照灯（v21）：仅读入版本 >=21 恢复，旧档整段跳过不重置
	// 活灯耐久（同弩塔口径，判定用迁移前 LoadedSaveVersion）。
	// 顺序在发电机恢复（v17 段）之后：ImportState 按损坏状态
	// 重新注册电力，注册到已恢复的发电机；自建灯耐久镜像回
	// 建造记录防双写不一致（同围栏/弩塔口径）。
	if (LoadedSaveVersion >= 21 && !World.Searchlights.IsEmpty())
	{
		TMap<FName, const FLDSearchlightState*> SavedBySearchlightId;
		for (const FLDSearchlightState& Data : World.Searchlights)
		{
			if (!Data.SearchlightId.IsNone() && !SavedBySearchlightId.Contains(Data.SearchlightId))
			{
				SavedBySearchlightId.Add(Data.SearchlightId, &Data);
			}
		}
		TArray<AActor*> SearchlightActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSearchlight::StaticClass(), SearchlightActors);
		int32 RestoredSearchlights = 0;
		for (AActor* Actor : SearchlightActors)
		{
			ALDSearchlight* Searchlight = Cast<ALDSearchlight>(Actor);
			if (!Searchlight || Searchlight->IsActorBeingDestroyed()
				|| Searchlight->SearchlightId.IsNone()) continue;
			if (const FLDSearchlightState* Data = SavedBySearchlightId.FindRef(Searchlight->SearchlightId))
			{
				Searchlight->ImportState(*Data);
				if (ULDBuildingComponent* Building = Player->Building)
				{
					Building->MirrorActorHealth(Searchlight);
				}
				SavedBySearchlightId.Remove(Searchlight->SearchlightId);
				++RestoredSearchlights;
			}
		}
		if (!SavedBySearchlightId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 盏探照灯在关卡中找不到，忽略其耐久"), SavedBySearchlightId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 探照灯恢复 %d 盏"), RestoredSearchlights);
	}

	// 瞭望塔（v28）：仅读入版本 >=28 恢复，旧档整段跳过不
	// 重置活塔警戒/驻守（同探照灯口径）。顺序在建造组件
	// ImportFromSave 之后（自建塔包装件已重生塔本体并派生
	// 同一 WatchtowerId），按 Id 对号 ImportState；存档有、
	// 场上无的条目忽略（已拆除），场上有、存档无的塔保持
	// 默认（启用、无驻守）。驻守 NPC 未流式加载时塔内挂起
	// PendingGarrisonNpcId、扫描时自动解析。
	if (LoadedSaveVersion >= 28 && !World.Watchtowers.IsEmpty())
	{
		TMap<FName, const FLDWatchtowerSaveData*> SavedByWatchtowerId;
		for (const FLDWatchtowerSaveData& Data : World.Watchtowers)
		{
			if (!Data.WatchtowerId.IsNone() && !SavedByWatchtowerId.Contains(Data.WatchtowerId))
			{
				SavedByWatchtowerId.Add(Data.WatchtowerId, &Data);
			}
		}
		TArray<AActor*> WatchtowerActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWatchtower::StaticClass(), WatchtowerActors);
		int32 RestoredWatchtowers = 0;
		for (AActor* Actor : WatchtowerActors)
		{
			ALDWatchtower* Tower = Cast<ALDWatchtower>(Actor);
			if (!Tower || Tower->IsActorBeingDestroyed()
				|| Tower->WatchtowerId.IsNone()) continue;
			if (const FLDWatchtowerSaveData* Data = SavedByWatchtowerId.FindRef(Tower->WatchtowerId))
			{
				Tower->ImportState(*Data);
				SavedByWatchtowerId.Remove(Tower->WatchtowerId);
				++RestoredWatchtowers;
			}
		}
		if (!SavedByWatchtowerId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 座瞭望塔在关卡中找不到，忽略其警戒/驻守"), SavedByWatchtowerId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 瞭望塔恢复 %d 座"), RestoredWatchtowers);
	}
	// 发酵桶（v33，与地图迷雾同一次升版）：仅当读入存档版本
	// >=33 才按 BarrelId 对号 ImportState。旧档（v32 及以前）
	// FermentBarrels 为空数组且版本不达标，整段跳过、发酵桶
	// 保持关卡初始空桶（兼容旧档）；判定必须用迁移前记下的
	// LoadedSaveVersion（同净水器口径）。自建桶在读档时已由建造
	// 组件 ImportFromSave 按 BuildingData 同坐标重生并派生同一
	// BarrelId（本函数在组件 ImportFromSave 之后调用），故自建
	// 桶状态同样对号恢复；档里有、关卡/建造里已无的条目（发酵
	// 桶被拆除）忽略并计数警告。离线发酵不结算，口径见
	// Docs/Fermentation.md §6。
	if (LoadedSaveVersion >= 33 && !World.FermentBarrels.IsEmpty())
	{
		TMap<FName, const FLDFermentBarrelSaveData*> SavedByBarrelId;
		for (const FLDFermentBarrelSaveData& Data : World.FermentBarrels)
		{
			if (!Data.BarrelId.IsNone() && !SavedByBarrelId.Contains(Data.BarrelId))
			{
				SavedByBarrelId.Add(Data.BarrelId, &Data);
			}
		}
		TArray<AActor*> BarrelActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDFermentBarrel::StaticClass(), BarrelActors);
		int32 RestoredBarrels = 0;
		for (AActor* Actor : BarrelActors)
		{
			ALDFermentBarrel* Barrel = Cast<ALDFermentBarrel>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧桶，防它先吃掉对号状态、新桶恢复不到
			if (!Barrel || Barrel->IsActorBeingDestroyed()
				|| Barrel->BarrelId.IsNone()) continue;
			if (const FLDFermentBarrelSaveData* Data = SavedByBarrelId.FindRef(Barrel->BarrelId))
			{
				Barrel->ImportState(*Data);
				SavedByBarrelId.Remove(Barrel->BarrelId);
				++RestoredBarrels;
			}
		}
		if (!SavedByBarrelId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 桶发酵桶在关卡中找不到（已拆除/改 BarrelId？），忽略其状态"),
				SavedByBarrelId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 发酵桶恢复 %d 桶"), RestoredBarrels);
	}

	// 温室大棚（v34）：仅当读入存档版本 >=34 才按
	// GreenhouseId 对号 ImportState。旧档（v33 及以前）
	// Greenhouses 为空数组且版本不达标，整段跳过、温室保持
	// 当前通风口状态（兼容旧档）；判定必须用迁移前记下的
	// LoadedSaveVersion（同发酵桶口径）。自建座在读档时已由
	// 建造组件 ImportFromSave 按 BuildingData 同坐标重生并
	// 派生同一 GreenhouseId（本函数在组件 ImportFromSave
	// 之后调用），故自建座通风口同样对号恢复；档里有、关卡/
	// 建造里已无的条目（温室被拆除）忽略并计数警告。
	// ImportState 内复查庇护登记，棚内作物加速/防冻随即恢复。
	if (LoadedSaveVersion >= 34 && !World.Greenhouses.IsEmpty())
	{
		TMap<FName, const FLDGreenhouseSaveData*> SavedByGreenhouseId;
		for (const FLDGreenhouseSaveData& Data : World.Greenhouses)
		{
			if (!Data.GreenhouseId.IsNone() && !SavedByGreenhouseId.Contains(Data.GreenhouseId))
			{
				SavedByGreenhouseId.Add(Data.GreenhouseId, &Data);
			}
		}
		TArray<AActor*> GreenhouseActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDGreenhouse::StaticClass(), GreenhouseActors);
		int32 RestoredGreenhouses = 0;
		for (AActor* Actor : GreenhouseActors)
		{
			ALDGreenhouse* Greenhouse = Cast<ALDGreenhouse>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!Greenhouse || Greenhouse->IsActorBeingDestroyed()
				|| Greenhouse->GreenhouseId.IsNone()) continue;
			if (const FLDGreenhouseSaveData* Data = SavedByGreenhouseId.FindRef(Greenhouse->GreenhouseId))
			{
				Greenhouse->ImportState(*Data);
				SavedByGreenhouseId.Remove(Greenhouse->GreenhouseId);
				++RestoredGreenhouses;
			}
		}
		if (!SavedByGreenhouseId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座温室在关卡中找不到（已拆除/改 GreenhouseId？），忽略其通风口状态"),
				SavedByGreenhouseId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 温室恢复 %d 座"), RestoredGreenhouses);
	}

	// 地窖保鲜储藏（v35）：仅当读入存档版本 >=35 才按
	// CellarId 对号 ImportState。旧档（v34 及以前）
	// RootCellars 为空数组且版本不达标，整段跳过、地窖保持
	// 关卡/当前会话状态（兼容旧档）；判定必须用迁移前记下的
	// LoadedSaveVersion（同温室口径）。自建座在读档时已由
	// 建造组件 ImportFromSave 按 BuildingData 同坐标重生并
	// 派生同一 CellarId（本函数在组件 ImportFromSave 之后
	// 调用），故自建座窖内物品同样对号恢复；档里有、关卡/
	// 建造里已无的条目（地窖被拆除）忽略并计数警告。
	if (LoadedSaveVersion >= 35 && !World.RootCellars.IsEmpty())
	{
		TMap<FName, const FLDRootCellarSaveData*> SavedByCellarId;
		for (const FLDRootCellarSaveData& Data : World.RootCellars)
		{
			if (!Data.CellarId.IsNone() && !SavedByCellarId.Contains(Data.CellarId))
			{
				SavedByCellarId.Add(Data.CellarId, &Data);
			}
		}
		TArray<AActor*> CellarActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDRootCellar::StaticClass(), CellarActors);
		int32 RestoredCellars = 0;
		for (AActor* Actor : CellarActors)
		{
			ALDRootCellar* Cellar = Cast<ALDRootCellar>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!Cellar || Cellar->IsActorBeingDestroyed()
				|| Cellar->CellarId.IsNone()) continue;
			if (const FLDRootCellarSaveData* Data = SavedByCellarId.FindRef(Cellar->CellarId))
			{
				Cellar->ImportState(*Data);
				SavedByCellarId.Remove(Cellar->CellarId);
				++RestoredCellars;
			}
		}
		if (!SavedByCellarId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座地窖在关卡中找不到（已拆除/改 CellarId？），忽略其窖内物品"),
				SavedByCellarId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 地窖恢复 %d 座"), RestoredCellars);
	}

	// 气象站（v36）：仅当读入存档版本 >=36 才按 StationId
	// 对号 ImportState。旧档（v35 及以前）WeatherStations
	// 为空数组且版本不达标，整段跳过、气象站保持关卡/建造
	// 初始状态（开机），不拿默认值覆盖活状态（兼容旧档）；
	// 判定必须用迁移前记下的 LoadedSaveVersion（同地窖
	// 口径）。自建座在读档时已由建造组件 ImportFromSave
	// 按 BuildingData 同坐标重生并派生同一 StationId（本
	// 函数在组件 ImportFromSave 之后调用），故自建座开关
	// 同样对号恢复；档里有、关卡/建造里已无的条目（气象
	// 站被拆除）忽略并计数警告。
	if (LoadedSaveVersion >= 36 && !World.WeatherStations.IsEmpty())
	{
		TMap<FName, const FLDWeatherStationSaveData*> SavedByStationId;
		for (const FLDWeatherStationSaveData& Data : World.WeatherStations)
		{
			if (!Data.StationId.IsNone() && !SavedByStationId.Contains(Data.StationId))
			{
				SavedByStationId.Add(Data.StationId, &Data);
			}
		}
		TArray<AActor*> WeatherStationActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWeatherStation::StaticClass(), WeatherStationActors);
		int32 RestoredStations = 0;
		for (AActor* Actor : WeatherStationActors)
		{
			ALDWeatherStation* Station = Cast<ALDWeatherStation>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!Station || Station->IsActorBeingDestroyed()
				|| Station->StationId.IsNone()) continue;
			if (const FLDWeatherStationSaveData* Data = SavedByStationId.FindRef(Station->StationId))
			{
				Station->ImportState(*Data);
				SavedByStationId.Remove(Station->StationId);
				++RestoredStations;
			}
		}
		if (!SavedByStationId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座气象站在关卡中找不到（已拆除/改 StationId？），忽略其开关状态"),
				SavedByStationId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 气象站恢复 %d 座"), RestoredStations);
	}
	// 太阳能板（v37）：仅当读入存档版本 >=37 才按 SolarId
	// 对号 ImportState。旧档（v36 及以前）SolarPanels 为空
	// 数组且版本不达标，整段跳过、太阳能板保持关卡/建造初
	// 始状态，不拿默认值覆盖活板（兼容旧档）；判定必须用迁
	// 移前记下的 LoadedSaveVersion（同气象站口径）。自建块
	// 在读档时已由建造组件 ImportFromSave 按 BuildingData
	// 同坐标重生并派生同一 SolarId（本函数在组件
	// ImportFromSave 之后调用），故自建块耐久同样对号恢复；
	// 档里有、关卡/建造里已无的条目（太阳能板被拆除）忽略
	// 并计数警告。出力/并网由 ImportState 现算重新进账。
	if (LoadedSaveVersion >= 37 && !World.SolarPanels.IsEmpty())
	{
		TMap<FName, const FLDSolarPanelSaveData*> SavedBySolarId;
		for (const FLDSolarPanelSaveData& Data : World.SolarPanels)
		{
			if (!Data.SolarId.IsNone() && !SavedBySolarId.Contains(Data.SolarId))
			{
				SavedBySolarId.Add(Data.SolarId, &Data);
			}
		}
		TArray<AActor*> SolarPanelActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSolarPanel::StaticClass(), SolarPanelActors);
		int32 RestoredPanels = 0;
		for (AActor* Actor : SolarPanelActors)
		{
			ALDSolarPanel* Panel = Cast<ALDSolarPanel>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧块，防它先吃掉对号状态、新块恢复不到
			if (!Panel || Panel->IsActorBeingDestroyed()
				|| Panel->SolarId.IsNone()) continue;
			if (const FLDSolarPanelSaveData* Data = SavedBySolarId.FindRef(Panel->SolarId))
			{
				Panel->ImportState(*Data);
				SavedBySolarId.Remove(Panel->SolarId);
				++RestoredPanels;
			}
		}
		if (!SavedBySolarId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 块太阳能板在关卡中找不到（已拆除/改 SolarId？），忽略其耐久状态"),
				SavedBySolarId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 太阳能板恢复 %d 块"), RestoredPanels);
	}
	// 蓄电池组（v38）：仅当读入存档版本 >=38 才按
	// BatteryId 对号 ImportState。旧档（v37 及以前）
	// BatteryBanks 为空数组且版本不达标，整段跳过、蓄电池
	// 组保持关卡/建造初始电量，不拿默认值覆盖活电量（兼容
	// 旧档）；判定必须用迁移前记下的 LoadedSaveVersion（同
	// 太阳能板口径）。自建座在读档时已由建造组件
	// ImportFromSave 按 BuildingData 同坐标重生并派生同一
	// BatteryId（本函数在组件 ImportFromSave 之后调用），
	// 故自建座电量同样对号恢复；档里有、关卡/建造里已无
	// 的条目（蓄电池组被拆除）忽略并计数警告。充放/并网
	// 由 ImportState 请发电机结算现算。
	if (LoadedSaveVersion >= 38 && !World.BatteryBanks.IsEmpty())
	{
		TMap<FName, const FLDBatteryBankSaveData*> SavedByBatteryId;
		for (const FLDBatteryBankSaveData& Data : World.BatteryBanks)
		{
			if (!Data.BatteryId.IsNone() && !SavedByBatteryId.Contains(Data.BatteryId))
			{
				SavedByBatteryId.Add(Data.BatteryId, &Data);
			}
		}
		TArray<AActor*> BatteryBankActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDBatteryBank::StaticClass(), BatteryBankActors);
		int32 RestoredBanks = 0;
		for (AActor* Actor : BatteryBankActors)
		{
			ALDBatteryBank* Bank = Cast<ALDBatteryBank>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧座，防它先吃掉对号状态、新座
			// 恢复不到
			if (!Bank || Bank->IsActorBeingDestroyed()
				|| Bank->BatteryId.IsNone()) continue;
			if (const FLDBatteryBankSaveData* Data = SavedByBatteryId.FindRef(Bank->BatteryId))
			{
				Bank->ImportState(*Data);
				SavedByBatteryId.Remove(Bank->BatteryId);
				++RestoredBanks;
			}
		}
		if (!SavedByBatteryId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座蓄电池组在关卡中找不到（已拆除/改 BatteryId？），忽略其电量状态"),
				SavedByBatteryId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 蓄电池组恢复 %d 座"), RestoredBanks);
	}
	// 晾晒架（v38 并入）：仅当读入存档版本 >=38 才按
	// RackId 对号 ImportState。旧档（v37 及以前）DryingRacks
	// 为空数组且版本不达标，整段跳过、晾晒架保持关卡/建造
	// 初始空架，不拿默认值清当前会话架内状态（兼容旧档）；
	// v38 早期档（本字段落盘前写出）数组同样为空、整段跳
	// 过。判定必须用迁移前记下的 LoadedSaveVersion（同蓄电
	// 池组口径）。自建座在读档时已由建造组件 ImportFromSave
	// 按 BuildingData 同坐标重生并派生同一 RackId（本函数在
	// 组件 ImportFromSave 之后调用），故自建座架位/成品仓同
	// 样对号恢复；档里有、关卡/建造里已无的条目（晾晒架被
	// 拆除）忽略并计数警告。离线晾晒不结算，进度从原值继续。
	if (LoadedSaveVersion >= 38 && !World.DryingRacks.IsEmpty())
	{
		TMap<FName, const FLDDryingRackSaveData*> SavedByRackId;
		for (const FLDDryingRackSaveData& Data : World.DryingRacks)
		{
			if (!Data.RackId.IsNone() && !SavedByRackId.Contains(Data.RackId))
			{
				SavedByRackId.Add(Data.RackId, &Data);
			}
		}
		TArray<AActor*> DryingRackActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDDryingRack::StaticClass(), DryingRackActors);
		int32 RestoredRacks = 0;
		for (AActor* Actor : DryingRackActors)
		{
			ALDDryingRack* Rack = Cast<ALDDryingRack>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：跳过
			// 正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!Rack || Rack->IsActorBeingDestroyed()
				|| Rack->RackId.IsNone()) continue;
			if (const FLDDryingRackSaveData* Data = SavedByRackId.FindRef(Rack->RackId))
			{
				Rack->ImportState(*Data);
				SavedByRackId.Remove(Rack->RackId);
				++RestoredRacks;
			}
		}
		if (!SavedByRackId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座晾晒架在关卡中找不到（已拆除/改 RackId？），忽略其架位/成品状态"),
				SavedByRackId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 晾晒架恢复 %d 座"), RestoredRacks);
	}
	// 堆肥箱（v39）：仅当读入存档版本 >=39 才按 BinId
	// 对号 ImportState。旧档（v38 及以前）CompostBins 为空数组
	// 且版本不达标，整段跳过、堆肥箱保持关卡/建造初始状
	// 态，不拿默认值清当前会话料仓/成肥（兼容旧档）；判定必
	// 须用迁移前记下的 LoadedSaveVersion（同晾晒架口径）。
	// 自建座在读档时已由建造组件 ImportFromSave 按
	// BuildingData 同坐标重生并派生同一 BinId（本函数
	// 在组件 ImportFromSave 之后调用），故自建座料仓/成肥同
	// 样对号恢复；档里有、关卡/建造里已无的条目（堆肥箱被
	// 拆除）忽略并计数警告。离线不结算，进度从原值继续。
	if (LoadedSaveVersion >= 39 && !World.CompostBins.IsEmpty())
	{
		TMap<FName, const FLDCompostBinSaveData*> SavedByBinId;
		for (const FLDCompostBinSaveData& Data : World.CompostBins)
		{
			if (!Data.BinId.IsNone() && !SavedByBinId.Contains(Data.BinId))
			{
				SavedByBinId.Add(Data.BinId, &Data);
			}
		}
		TArray<AActor*> CompostBinActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCompostBin::StaticClass(), CompostBinActors);
		int32 RestoredBins = 0;
		for (AActor* Actor : CompostBinActors)
		{
			ALDCompostBin* CompostBin = Cast<ALDCompostBin>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!CompostBin || CompostBin->IsActorBeingDestroyed()
				|| CompostBin->BinId.IsNone()) continue;
			if (const FLDCompostBinSaveData* Data = SavedByBinId.FindRef(CompostBin->BinId))
			{
				CompostBin->ImportState(*Data);
				SavedByBinId.Remove(CompostBin->BinId);
				++RestoredBins;
			}
		}
		if (!SavedByBinId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座堆肥箱在关卡中找不到（已拆除/改 BinId？），忽略其料仓/成肥状态"),
				SavedByBinId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 堆肥箱恢复 %d 座"), RestoredBins);
	}
	// 灌溉塔（v39）：仅当读入存档版本 >=39 才按 IrrigationId
	// 对号 ImportState。旧档（v38 及以前）Irrigations 为空数组
	// 且版本不达标，整段跳过、灌溉塔保持关卡/建造初始状
	// 态，不拿默认值清当前会话开关/水箱（兼容旧档）；判定必
	// 须用迁移前记下的 LoadedSaveVersion（同晾晒架口径）。
	// 自建座在读档时已由建造组件 ImportFromSave 按
	// BuildingData 同坐标重生并派生同一 IrrigationId（本函数
	// 在组件 ImportFromSave 之后调用），故自建座开关/水箱同
	// 样对号恢复；档里有、关卡/建造里已无的条目（灌溉塔被
	// 拆除）忽略并计数警告。离线不结算，进度从原值继续。
	if (LoadedSaveVersion >= 39 && !World.Irrigations.IsEmpty())
	{
		TMap<FName, const FLDIrrigationSaveData*> SavedByIrrigationId;
		for (const FLDIrrigationSaveData& Data : World.Irrigations)
		{
			if (!Data.IrrigationId.IsNone() && !SavedByIrrigationId.Contains(Data.IrrigationId))
			{
				SavedByIrrigationId.Add(Data.IrrigationId, &Data);
			}
		}
		TArray<AActor*> IrrigationActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDIrrigation::StaticClass(), IrrigationActors);
		int32 RestoredIrrigations = 0;
		for (AActor* Actor : IrrigationActors)
		{
			ALDIrrigation* Irrigation = Cast<ALDIrrigation>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!Irrigation || Irrigation->IsActorBeingDestroyed()
				|| Irrigation->IrrigationId.IsNone()) continue;
			if (const FLDIrrigationSaveData* Data = SavedByIrrigationId.FindRef(Irrigation->IrrigationId))
			{
				Irrigation->ImportState(*Data);
				SavedByIrrigationId.Remove(Irrigation->IrrigationId);
				++RestoredIrrigations;
			}
		}
		if (!SavedByIrrigationId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座灌溉塔在关卡中找不到（已拆除/改 IrrigationId？），忽略其开关/水箱状态"),
				SavedByIrrigationId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 灌溉塔恢复 %d 座"), RestoredIrrigations);
	}
	// 蜂箱（v39）：仅当读入存档版本 >=39 才按 HiveId
	// 对号 ImportState。旧档（v38 及以前）Beehives 为空数组
	// 且版本不达标，整段跳过、蜂箱保持关卡/建造初始状
	// 态，不拿默认值清当前会话蜂群/存货（兼容旧档）；判定必
	// 须用迁移前记下的 LoadedSaveVersion（同晾晒架口径）。
	// 自建座在读档时已由建造组件 ImportFromSave 按
	// BuildingData 同坐标重生并派生同一 HiveId（本函数
	// 在组件 ImportFromSave 之后调用），故自建座蜂群/存货同
	// 样对号恢复；档里有、关卡/建造里已无的条目（蜂箱被
	// 拆除）忽略并计数警告。离线不结算，进度从原值继续。
	if (LoadedSaveVersion >= 39 && !World.Beehives.IsEmpty())
	{
		TMap<FName, const FLDBeehiveSaveData*> SavedByHiveId;
		for (const FLDBeehiveSaveData& Data : World.Beehives)
		{
			if (!Data.HiveId.IsNone() && !SavedByHiveId.Contains(Data.HiveId))
			{
				SavedByHiveId.Add(Data.HiveId, &Data);
			}
		}
		TArray<AActor*> BeehiveActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDBeehive::StaticClass(), BeehiveActors);
		int32 RestoredHives = 0;
		for (AActor* Actor : BeehiveActors)
		{
			ALDBeehive* Beehive = Cast<ALDBeehive>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧座，防它先吃掉对号状态、新座恢复不到
			if (!Beehive || Beehive->IsActorBeingDestroyed()
				|| Beehive->HiveId.IsNone()) continue;
			if (const FLDBeehiveSaveData* Data = SavedByHiveId.FindRef(Beehive->HiveId))
			{
				Beehive->ImportState(*Data);
				SavedByHiveId.Remove(Beehive->HiveId);
				++RestoredHives;
			}
		}
		if (!SavedByHiveId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座蜂箱在关卡中找不到（已拆除/改 HiveId？），忽略其蜂群/存货状态"),
				SavedByHiveId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 蜂箱恢复 %d 座"), RestoredHives);
	}
	// 烛台（v40）：仅当读入存档版本 >=40 才按 StandId 对号
	// ApplySave。旧档（v39 及以前）CandleStands 为空数组且
	// 版本不达标，整段跳过、烛台保持关卡/建造初始状态，不
	// 拿默认值清当前会话燃料/点燃态（兼容旧档）；判定必须
	// 用迁移前记下的 LoadedSaveVersion（同蜂箱口径）。自建
	// 台在读档时已由建造组件 ImportFromSave 按 BuildingData
	// 同坐标重生并派生同一 StandId（本函数在组件
	// ImportFromSave 之后调用），故自建台燃料同样对号恢复；
	// 档里有、关卡/建造里已无的条目（烛台被拆除）忽略并计
	// 数警告。离线不结算，当前块余量从原值续烧。
	if (LoadedSaveVersion >= 40 && !World.CandleStands.IsEmpty())
	{
		TMap<FName, const FLDCandleStandSave*> SavedByStandId;
		for (const FLDCandleStandSave& Data : World.CandleStands)
		{
			if (!Data.StandId.IsNone() && !SavedByStandId.Contains(Data.StandId))
			{
				SavedByStandId.Add(Data.StandId, &Data);
			}
		}
		TArray<AActor*> CandleStandActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCandleStand::StaticClass(), CandleStandActors);
		int32 RestoredStands = 0;
		for (AActor* Actor : CandleStandActors)
		{
			ALDCandleStand* CandleStand = Cast<ALDCandleStand>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧台，防它先吃掉对号状态
			if (!CandleStand || CandleStand->IsActorBeingDestroyed()
				|| CandleStand->StandId.IsNone()) continue;
			if (const FLDCandleStandSave* Data = SavedByStandId.FindRef(CandleStand->StandId))
			{
				CandleStand->ApplySave(*Data);
				SavedByStandId.Remove(CandleStand->StandId);
				++RestoredStands;
			}
		}
		if (!SavedByStandId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 台烛台在关卡中找不到（已拆除/改 StandId？），忽略其燃料/点燃状态"),
				SavedByStandId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 烛台恢复 %d 台"), RestoredStands);
	}
	// 鞣皮架（v40）：仅当读入存档版本 >=40 才按 RackId 对号
	// ApplySave，旧档 <40 整段跳过不重置（同烛台口径；恢复
	// 在建造 ImportFromSave 之后，自建架同坐标重生派生同一
	// RackId）。离线不结算，架位从剩余秒数继续。
	if (LoadedSaveVersion >= 40 && !World.TanningRacks.IsEmpty())
	{
		TMap<FName, const FLDTanningRackSave*> SavedByTanningRackId;
		for (const FLDTanningRackSave& Data : World.TanningRacks)
		{
			if (!Data.RackId.IsNone() && !SavedByTanningRackId.Contains(Data.RackId))
			{
				SavedByTanningRackId.Add(Data.RackId, &Data);
			}
		}
		TArray<AActor*> TanningRackActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDTanningRack::StaticClass(), TanningRackActors);
		int32 RestoredTanningRacks = 0;
		for (AActor* Actor : TanningRackActors)
		{
			ALDTanningRack* TanningRack = Cast<ALDTanningRack>(Actor);
			if (!TanningRack || TanningRack->IsActorBeingDestroyed()
				|| TanningRack->RackId.IsNone()) continue;
			if (const FLDTanningRackSave* Data = SavedByTanningRackId.FindRef(TanningRack->RackId))
			{
				TanningRack->ApplySave(*Data);
				SavedByTanningRackId.Remove(TanningRack->RackId);
				++RestoredTanningRacks;
			}
		}
		if (!SavedByTanningRackId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 架鞣皮架在关卡中找不到（已拆除/改 RackId？），忽略其架位/成品状态"),
				SavedByTanningRackId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 鞣皮架恢复 %d 架"), RestoredTanningRacks);
	}
	// 风力发电机（v41）：仅当读入存档版本 >=41 才按 TurbineId 对号
	// ApplySave，旧档 <41 整段跳过不重置（同鞣皮架口径；恢
	// 复在建造 ImportFromSave 之后，自建件同坐标重生派生同
	// 一 TurbineId）。离线不结算，开关/耐久恢复、出力现算重新并网。
	if (LoadedSaveVersion >= 41 && !World.WindTurbines.IsEmpty())
	{
		TMap<FName, const FLDWindTurbineSave*> SavedByWindTurbineId;
		for (const FLDWindTurbineSave& Data : World.WindTurbines)
		{
			if (!Data.TurbineId.IsNone() && !SavedByWindTurbineId.Contains(Data.TurbineId))
			{
				SavedByWindTurbineId.Add(Data.TurbineId, &Data);
			}
		}
		TArray<AActor*> WindTurbineActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWindTurbine::StaticClass(), WindTurbineActors);
		int32 RestoredWindTurbines = 0;
		for (AActor* Actor : WindTurbineActors)
		{
			ALDWindTurbine* WindTurbine = Cast<ALDWindTurbine>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!WindTurbine || WindTurbine->IsActorBeingDestroyed()
				|| WindTurbine->TurbineId.IsNone()) continue;
			if (const FLDWindTurbineSave* Data = SavedByWindTurbineId.FindRef(WindTurbine->TurbineId))
			{
				WindTurbine->ApplySave(*Data);
				SavedByWindTurbineId.Remove(WindTurbine->TurbineId);
				++RestoredWindTurbines;
			}
		}
		if (!SavedByWindTurbineId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 台风力发电机在关卡中找不到（已拆除/改 TurbineId？），忽略其状态"),
				SavedByWindTurbineId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 风力发电机恢复 %d 台"), RestoredWindTurbines);
	}
	// 土窑（v41）：仅当读入存档版本 >=41 才按 KilnId 对号
	// ApplySave，旧档 <41 整段跳过不重置（同鞣皮架口径；恢
	// 复在建造 ImportFromSave 之后，自建件同坐标重生派生同
	// 一 KilnId）。离线不结算，闷烧从剩余秒数继续。
	if (LoadedSaveVersion >= 41 && !World.Kilns.IsEmpty())
	{
		TMap<FName, const FLDKilnSave*> SavedByKilnId;
		for (const FLDKilnSave& Data : World.Kilns)
		{
			if (!Data.KilnId.IsNone() && !SavedByKilnId.Contains(Data.KilnId))
			{
				SavedByKilnId.Add(Data.KilnId, &Data);
			}
		}
		TArray<AActor*> KilnActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDKiln::StaticClass(), KilnActors);
		int32 RestoredKilns = 0;
		for (AActor* Actor : KilnActors)
		{
			ALDKiln* Kiln = Cast<ALDKiln>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Kiln || Kiln->IsActorBeingDestroyed()
				|| Kiln->KilnId.IsNone()) continue;
			if (const FLDKilnSave* Data = SavedByKilnId.FindRef(Kiln->KilnId))
			{
				Kiln->ApplySave(*Data);
				SavedByKilnId.Remove(Kiln->KilnId);
				++RestoredKilns;
			}
		}
		if (!SavedByKilnId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座土窑在关卡中找不到（已拆除/改 KilnId？），忽略其状态"),
				SavedByKilnId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 土窑恢复 %d 座"), RestoredKilns);
	}
	// 熏肉架（v41）：仅当读入存档版本 >=41 才按 SmokehouseId 对号
	// ApplySave，旧档 <41 整段跳过不重置（同鞣皮架口径；恢
	// 复在建造 ImportFromSave 之后，自建件同坐标重生派生同
	// 一 SmokehouseId）。离线不结算，熏制从原进度继续。
	if (LoadedSaveVersion >= 41 && !World.Smokehouses.IsEmpty())
	{
		TMap<FName, const FLDSmokehouseSave*> SavedBySmokehouseId;
		for (const FLDSmokehouseSave& Data : World.Smokehouses)
		{
			if (!Data.SmokehouseId.IsNone() && !SavedBySmokehouseId.Contains(Data.SmokehouseId))
			{
				SavedBySmokehouseId.Add(Data.SmokehouseId, &Data);
			}
		}
		TArray<AActor*> SmokehouseActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSmokehouse::StaticClass(), SmokehouseActors);
		int32 RestoredSmokehouses = 0;
		for (AActor* Actor : SmokehouseActors)
		{
			ALDSmokehouse* Smokehouse = Cast<ALDSmokehouse>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Smokehouse || Smokehouse->IsActorBeingDestroyed()
				|| Smokehouse->SmokehouseId.IsNone()) continue;
			if (const FLDSmokehouseSave* Data = SavedBySmokehouseId.FindRef(Smokehouse->SmokehouseId))
			{
				Smokehouse->ApplySave(*Data);
				SavedBySmokehouseId.Remove(Smokehouse->SmokehouseId);
				++RestoredSmokehouses;
			}
		}
		if (!SavedBySmokehouseId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 架熏肉架在关卡中找不到（已拆除/改 SmokehouseId？），忽略其状态"),
				SavedBySmokehouseId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 熏肉架恢复 %d 架"), RestoredSmokehouses);
	}
	// 织布机（v42）：仅当读入存档版本 >=42 才按 LoomId
	// 对号 ImportState，旧档 <42 整段跳过不重置（同熏肉
	// 架口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 LoomId）。离线不结算，织造从原
	// 进度继续。
	if (LoadedSaveVersion >= 42 && !World.Looms.IsEmpty())
	{
		TMap<FName, const FLDLoomSaveData*> SavedByLoomId;
		for (const FLDLoomSaveData& Data : World.Looms)
		{
			if (!Data.LoomId.IsNone() && !SavedByLoomId.Contains(Data.LoomId))
			{
				SavedByLoomId.Add(Data.LoomId, &Data);
			}
		}
		TArray<AActor*> LoomActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDLoom::StaticClass(), LoomActors);
		int32 RestoredLooms = 0;
		for (AActor* Actor : LoomActors)
		{
			ALDLoom* Loom = Cast<ALDLoom>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Loom || Loom->IsActorBeingDestroyed()
				|| Loom->LoomId.IsNone()) continue;
			if (const FLDLoomSaveData* Data = SavedByLoomId.FindRef(Loom->LoomId))
			{
				Loom->ImportState(*Data);
				SavedByLoomId.Remove(Loom->LoomId);
				++RestoredLooms;
			}
		}
		if (!SavedByLoomId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 台织布机在关卡中找不到（已拆除/改 LoomId？），忽略其状态"),
				SavedByLoomId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 织布机恢复 %d 台"), RestoredLooms);
	}
	// 捕鱼笼（v43）：仅当读入存档版本 >=43 才按 TrapId
	// 对号 ImportState，旧档 <43 整段跳过不重置（同织布
	// 机口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 TrapId）。离线不结算，从原状态继
	// 续；环境注入态不入档，读档后 GameMode 低频节拍
	// 按当刻环境重新注入。
	if (LoadedSaveVersion >= 43 && !World.FishTraps.IsEmpty())
	{
		TMap<FName, const FLDFishTrapSaveData*> SavedByTrapId;
		for (const FLDFishTrapSaveData& Data : World.FishTraps)
		{
			if (!Data.TrapId.IsNone() && !SavedByTrapId.Contains(Data.TrapId))
			{
				SavedByTrapId.Add(Data.TrapId, &Data);
			}
		}
		TArray<AActor*> FishTrapActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDFishTrap::StaticClass(), FishTrapActors);
		int32 RestoredFishTraps = 0;
		for (AActor* Actor : FishTrapActors)
		{
			ALDFishTrap* FishTrap = Cast<ALDFishTrap>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!FishTrap || FishTrap->IsActorBeingDestroyed()
				|| FishTrap->TrapId.IsNone()) continue;
			if (const FLDFishTrapSaveData* Data = SavedByTrapId.FindRef(FishTrap->TrapId))
			{
				FishTrap->ImportState(*Data);
				SavedByTrapId.Remove(FishTrap->TrapId);
				++RestoredFishTraps;
			}
		}
		if (!SavedByTrapId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 笼捕鱼笼在关卡中找不到（已拆除/改 TrapId？），忽略其状态"),
				SavedByTrapId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 捕鱼笼恢复 %d 笼"), RestoredFishTraps);
	}
	// 制盐盘（v43）：仅当读入存档版本 >=43 才按 SaltPanId
	// 对号 ImportState，旧档 <43 整段跳过不重置（同织布
	// 机口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 SaltPanId）。离线不结算，从原状态继
	// 续；环境注入态不入档，读档后 GameMode 低频节拍
	// 按当刻环境重新注入。
	if (LoadedSaveVersion >= 43 && !World.SaltPans.IsEmpty())
	{
		TMap<FName, const FLDSaltPanSaveData*> SavedBySaltPanId;
		for (const FLDSaltPanSaveData& Data : World.SaltPans)
		{
			if (!Data.SaltPanId.IsNone() && !SavedBySaltPanId.Contains(Data.SaltPanId))
			{
				SavedBySaltPanId.Add(Data.SaltPanId, &Data);
			}
		}
		TArray<AActor*> SaltPanActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSaltPan::StaticClass(), SaltPanActors);
		int32 RestoredSaltPans = 0;
		for (AActor* Actor : SaltPanActors)
		{
			ALDSaltPan* SaltPan = Cast<ALDSaltPan>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!SaltPan || SaltPan->IsActorBeingDestroyed()
				|| SaltPan->SaltPanId.IsNone()) continue;
			if (const FLDSaltPanSaveData* Data = SavedBySaltPanId.FindRef(SaltPan->SaltPanId))
			{
				SaltPan->ImportState(*Data);
				SavedBySaltPanId.Remove(SaltPan->SaltPanId);
				++RestoredSaltPans;
			}
		}
		if (!SavedBySaltPanId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 盘制盐盘在关卡中找不到（已拆除/改 SaltPanId？），忽略其状态"),
				SavedBySaltPanId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 制盐盘恢复 %d 盘"), RestoredSaltPans);
	}
	// 储水罐（v43）：仅当读入存档版本 >=43 才按 TankId
	// 对号 ImportState，旧档 <43 整段跳过不重置（同织布
	// 机口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 TankId）。离线不结算，从原状态继
	// 续；环境注入态不入档，读档后 GameMode 低频节拍
	// 按当刻环境重新注入。
	if (LoadedSaveVersion >= 43 && !World.WaterTanks.IsEmpty())
	{
		TMap<FName, const FLDWaterTankSaveData*> SavedByTankId;
		for (const FLDWaterTankSaveData& Data : World.WaterTanks)
		{
			if (!Data.TankId.IsNone() && !SavedByTankId.Contains(Data.TankId))
			{
				SavedByTankId.Add(Data.TankId, &Data);
			}
		}
		TArray<AActor*> WaterTankActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDWaterTank::StaticClass(), WaterTankActors);
		int32 RestoredWaterTanks = 0;
		for (AActor* Actor : WaterTankActors)
		{
			ALDWaterTank* WaterTank = Cast<ALDWaterTank>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!WaterTank || WaterTank->IsActorBeingDestroyed()
				|| WaterTank->TankId.IsNone()) continue;
			if (const FLDWaterTankSaveData* Data = SavedByTankId.FindRef(WaterTank->TankId))
			{
				WaterTank->ImportState(*Data);
				SavedByTankId.Remove(WaterTank->TankId);
				++RestoredWaterTanks;
			}
		}
		if (!SavedByTankId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 罐储水罐在关卡中找不到（已拆除/改 TankId？），忽略其状态"),
				SavedByTankId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 储水罐恢复 %d 罐"), RestoredWaterTanks);
	}
	// 奶酪压制架（v44）：仅当读入存档版本 >=44 才按 CheesePressId
	// 对号 ImportState，旧档 <44 整段跳过不重置（同织布
	// 机口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 CheesePressId）。离线不结算，从原状态继
	// 续；环境注入态不入档，读档后 GameMode 低频节拍
	// 按当刻环境重新注入（玻璃工坊天气自查、稻草人耐久
	// 走建造记录镜像）。
	if (LoadedSaveVersion >= 44 && !World.CheesePresses.IsEmpty())
	{
		TMap<FName, const FLDCheesePressSaveData*> SavedByCheesePressId;
		for (const FLDCheesePressSaveData& Data : World.CheesePresses)
		{
			if (!Data.CheesePressId.IsNone() && !SavedByCheesePressId.Contains(Data.CheesePressId))
			{
				SavedByCheesePressId.Add(Data.CheesePressId, &Data);
			}
		}
		TArray<AActor*> CheesePressActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDCheesePress::StaticClass(), CheesePressActors);
		int32 RestoredCheesePresses = 0;
		for (AActor* Actor : CheesePressActors)
		{
			ALDCheesePress* CheesePress = Cast<ALDCheesePress>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!CheesePress || CheesePress->IsActorBeingDestroyed()
				|| CheesePress->CheesePressId.IsNone()) continue;
			if (const FLDCheesePressSaveData* Data = SavedByCheesePressId.FindRef(CheesePress->CheesePressId))
			{
				CheesePress->ImportState(*Data);
				SavedByCheesePressId.Remove(CheesePress->CheesePressId);
				++RestoredCheesePresses;
			}
		}
		if (!SavedByCheesePressId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 架奶酪压制架在关卡中找不到（已拆除/改 CheesePressId？），忽略其状态"),
				SavedByCheesePressId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 奶酪压制架恢复 %d 架"), RestoredCheesePresses);
	}
	// 玻璃工坊（v44）：仅当读入存档版本 >=44 才按 GlassworksId
	// 对号 ApplySave，旧档 <44 整段跳过不重置（同织布
	// 机口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 GlassworksId）。离线不结算，从原状态继
	// 续；环境注入态不入档，读档后 GameMode 低频节拍
	// 按当刻环境重新注入（玻璃工坊天气自查、稻草人耐久
	// 走建造记录镜像）。
	if (LoadedSaveVersion >= 44 && !World.Glassworks.IsEmpty())
	{
		TMap<FName, const FLDGlassworksSaveData*> SavedByGlassworksId;
		for (const FLDGlassworksSaveData& Data : World.Glassworks)
		{
			if (!Data.GlassworksId.IsNone() && !SavedByGlassworksId.Contains(Data.GlassworksId))
			{
				SavedByGlassworksId.Add(Data.GlassworksId, &Data);
			}
		}
		TArray<AActor*> GlassworksActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDGlassworks::StaticClass(), GlassworksActors);
		int32 RestoredGlassworks = 0;
		for (AActor* Actor : GlassworksActors)
		{
			ALDGlassworks* Glassworks = Cast<ALDGlassworks>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Glassworks || Glassworks->IsActorBeingDestroyed()
				|| Glassworks->GlassworksId.IsNone()) continue;
			if (const FLDGlassworksSaveData* Data = SavedByGlassworksId.FindRef(Glassworks->GlassworksId))
			{
				Glassworks->ApplySave(*Data);
				SavedByGlassworksId.Remove(Glassworks->GlassworksId);
				++RestoredGlassworks;
			}
		}
		if (!SavedByGlassworksId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座玻璃工坊在关卡中找不到（已拆除/改 GlassworksId？），忽略其状态"),
				SavedByGlassworksId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 玻璃工坊恢复 %d 座"), RestoredGlassworks);
	}
	// 稻草人（v44）：仅当读入存档版本 >=44 才按 ScarecrowId
	// 对号 ImportState，旧档 <44 整段跳过不重置（同织布
	// 机口径；恢复在建造 ImportFromSave 之后，自建件同
	// 坐标重生派生同一 ScarecrowId）。离线不结算，从原状态继
	// 续；环境注入态不入档，读档后 GameMode 低频节拍
	// 按当刻环境重新注入（玻璃工坊天气自查、稻草人耐久
	// 走建造记录镜像）。
	if (LoadedSaveVersion >= 44 && !World.Scarecrows.IsEmpty())
	{
		TMap<FName, const FLDScarecrowSaveData*> SavedByScarecrowId;
		for (const FLDScarecrowSaveData& Data : World.Scarecrows)
		{
			if (!Data.ScarecrowId.IsNone() && !SavedByScarecrowId.Contains(Data.ScarecrowId))
			{
				SavedByScarecrowId.Add(Data.ScarecrowId, &Data);
			}
		}
		TArray<AActor*> ScarecrowActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDScarecrow::StaticClass(), ScarecrowActors);
		int32 RestoredScarecrows = 0;
		for (AActor* Actor : ScarecrowActors)
		{
			ALDScarecrow* Scarecrow = Cast<ALDScarecrow>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Scarecrow || Scarecrow->IsActorBeingDestroyed()
				|| Scarecrow->ScarecrowId.IsNone()) continue;
			if (const FLDScarecrowSaveData* Data = SavedByScarecrowId.FindRef(Scarecrow->ScarecrowId))
			{
				Scarecrow->ImportState(*Data);
				SavedByScarecrowId.Remove(Scarecrow->ScarecrowId);
				++RestoredScarecrows;
			}
		}
		if (!SavedByScarecrowId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座稻草人在关卡中找不到（已拆除/改 ScarecrowId？），忽略其状态"),
				SavedByScarecrowId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 稻草人恢复 %d 座"), RestoredScarecrows);
	}
	// 石磨磨坊（v45）：仅当读入存档版本 >=45 才按 MillId
	// 对号 ImportState，旧档 <45 整段跳过不重置（同奶酪压制架
	// 口径；恢复在建造 ImportFromSave 之后，自建件同坐标
	// 重生派生同一 MillId）。离线不结算，从原状态继续；
	// 环境注入态不入档，读档后 GameMode 低频节拍按当刻环
	// 境重新注入（榨油坊酸雨自查）。
	if (LoadedSaveVersion >= 45 && !World.Mills.IsEmpty())
	{
		TMap<FName, const FLDMillSaveData*> SavedByMillId;
		for (const FLDMillSaveData& Data : World.Mills)
		{
			if (!Data.MillId.IsNone() && !SavedByMillId.Contains(Data.MillId))
			{
				SavedByMillId.Add(Data.MillId, &Data);
			}
		}
		TArray<AActor*> MillActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDMill::StaticClass(), MillActors);
		int32 RestoredMills = 0;
		for (AActor* Actor : MillActors)
		{
			ALDMill* Mill = Cast<ALDMill>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Mill || Mill->IsActorBeingDestroyed()
				|| Mill->MillId.IsNone()) continue;
			if (const FLDMillSaveData* Data = SavedByMillId.FindRef(Mill->MillId))
			{
				Mill->ImportState(*Data);
				SavedByMillId.Remove(Mill->MillId);
				++RestoredMills;
			}
		}
		if (!SavedByMillId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座石磨磨坊在关卡中找不到（已拆除/改 MillId？），忽略其状态"),
				SavedByMillId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 石磨磨坊恢复 %d 座"), RestoredMills);
	}
	// 榨油坊（v45）：仅当读入存档版本 >=45 才按 OilPressId
	// 对号 ApplySave，旧档 <45 整段跳过不重置（同奶酪压制架
	// 口径；恢复在建造 ImportFromSave 之后，自建件同坐标
	// 重生派生同一 OilPressId）。离线不结算，从原状态继续；
	// 环境注入态不入档，读档后 GameMode 低频节拍按当刻环
	// 境重新注入（榨油坊酸雨自查）。
	if (LoadedSaveVersion >= 45 && !World.OilPresses.IsEmpty())
	{
		TMap<FName, const FLDOilPressSaveData*> SavedByOilPressId;
		for (const FLDOilPressSaveData& Data : World.OilPresses)
		{
			if (!Data.OilPressId.IsNone() && !SavedByOilPressId.Contains(Data.OilPressId))
			{
				SavedByOilPressId.Add(Data.OilPressId, &Data);
			}
		}
		TArray<AActor*> OilPressActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDOilPress::StaticClass(), OilPressActors);
		int32 RestoredOilPresses = 0;
		for (AActor* Actor : OilPressActors)
		{
			ALDOilPress* OilPress = Cast<ALDOilPress>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!OilPress || OilPress->IsActorBeingDestroyed()
				|| OilPress->OilPressId.IsNone()) continue;
			if (const FLDOilPressSaveData* Data = SavedByOilPressId.FindRef(OilPress->OilPressId))
			{
				OilPress->ApplySave(*Data);
				SavedByOilPressId.Remove(OilPress->OilPressId);
				++RestoredOilPresses;
			}
		}
		if (!SavedByOilPressId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座榨油坊在关卡中找不到（已拆除/改 OilPressId？），忽略其状态"),
				SavedByOilPressId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 榨油坊恢复 %d 座"), RestoredOilPresses);
	}
	// 陶器坊（字段待集成升版）：仅当读入存档版本 >=46 才按
	// PotteryId 对号 ApplySave，旧档整段跳过不重置（同榨油坊
	// 口径；恢复在建造 ImportFromSave 之后，自建件同坐标
	// 重生派生同一 PotteryId）。本批不擅自升版本号，集成线
	// 升到 46 后本守卫才触发；升版前陶器坊保持关卡初始空窑、
	// 不拿默认值覆盖活状态。离线不结算，从原状态继续；陶器
	// 坊天气自查，不入档。
	if (LoadedSaveVersion >= 46 && !World.Potteries.IsEmpty())
	{
		TMap<FName, const FLDPotterySaveData*> SavedByPotteryId;
		for (const FLDPotterySaveData& Data : World.Potteries)
		{
			if (!Data.PotteryId.IsNone() && !SavedByPotteryId.Contains(Data.PotteryId))
			{
				SavedByPotteryId.Add(Data.PotteryId, &Data);
			}
		}
		TArray<AActor*> PotteryActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDPottery::StaticClass(), PotteryActors);
		int32 RestoredPotteries = 0;
		for (AActor* Actor : PotteryActors)
		{
			ALDPottery* Pottery = Cast<ALDPottery>(Actor);
			// 建造 Import 同帧 Destroy 旧自建件（延迟销毁）：
			// 跳过正在销毁的旧件，防它先吃掉对号状态
			if (!Pottery || Pottery->IsActorBeingDestroyed()
				|| Pottery->PotteryId.IsNone()) continue;
			if (const FLDPotterySaveData* Data = SavedByPotteryId.FindRef(Pottery->PotteryId))
			{
				Pottery->ApplySave(*Data);
				SavedByPotteryId.Remove(Pottery->PotteryId);
				++RestoredPotteries;
			}
		}
		if (!SavedByPotteryId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座陶器坊在关卡中找不到（已拆除/改 PotteryId？），忽略其状态"),
				SavedByPotteryId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 陶器坊恢复 %d 座"), RestoredPotteries);
	}

	// 陶罐容器（v47）：仅读入版本 >=47 按 ClayPotId 对号
	// ApplySave，旧档整段跳过不重置（同陶器坊口径，恢复在
	// 建造 ImportFromSave 之后）；离线腌制不结算。
	if (LoadedSaveVersion >= 47 && !World.ClayPots.IsEmpty())
	{
		TMap<FName, const FLDClayPotSaveData*> SavedByClayPotId;
		for (const FLDClayPotSaveData& Data : World.ClayPots)
		{
			if (!Data.ClayPotId.IsNone() && !SavedByClayPotId.Contains(Data.ClayPotId))
			{
				SavedByClayPotId.Add(Data.ClayPotId, &Data);
			}
		}
		TArray<AActor*> ClayPotActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDClayPot::StaticClass(), ClayPotActors);
		int32 RestoredClayPots = 0;
		for (AActor* Actor : ClayPotActors)
		{
			ALDClayPot* ClayPot = Cast<ALDClayPot>(Actor);
			if (!ClayPot || ClayPot->IsActorBeingDestroyed()
				|| ClayPot->ClayPotId.IsNone()) continue;
			if (const FLDClayPotSaveData* Data = SavedByClayPotId.FindRef(ClayPot->ClayPotId))
			{
				ClayPot->ApplySave(*Data);
				SavedByClayPotId.Remove(ClayPot->ClayPotId);
				++RestoredClayPots;
			}
		}
		if (!SavedByClayPotId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 个陶罐在关卡中找不到（已拆除/改 ClayPotId？），忽略其状态"),
				SavedByClayPotId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 陶罐恢复 %d 个"), RestoredClayPots);
	}
	// 蚕架（v48）：仅读入版本 >=48 按 RackId 对号
	// ImportState，旧档整段跳过不重置（同陶罐口径，恢复在
	// 建造 ImportFromSave 之后）；离线结茧不结算。
	if (LoadedSaveVersion >= 48 && !World.SilkwormRacks.IsEmpty())
	{
		TMap<FName, const FLDSilkwormRackSaveData*> SavedByRackId;
		for (const FLDSilkwormRackSaveData& Data : World.SilkwormRacks)
		{
			if (!Data.RackId.IsNone() && !SavedByRackId.Contains(Data.RackId))
			{
				SavedByRackId.Add(Data.RackId, &Data);
			}
		}
		TArray<AActor*> SilkwormRackActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDSilkwormRack::StaticClass(), SilkwormRackActors);
		int32 RestoredSilkwormRacks = 0;
		for (AActor* Actor : SilkwormRackActors)
		{
			ALDSilkwormRack* Rack = Cast<ALDSilkwormRack>(Actor);
			if (!Rack || Rack->IsActorBeingDestroyed()
				|| Rack->RackId.IsNone()) continue;
			if (const FLDSilkwormRackSaveData* Data = SavedByRackId.FindRef(Rack->RackId))
			{
				Rack->ImportState(*Data);
				SavedByRackId.Remove(Rack->RackId);
				++RestoredSilkwormRacks;
			}
		}
		if (!SavedByRackId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座蚕架在关卡中找不到（已拆除/改 RackId？），忽略其状态"),
				SavedByRackId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 蚕架恢复 %d 座"), RestoredSilkwormRacks);
	}
	// 染坊（v49）：仅读入版本 >=49 按 DyeVatId 对号
	// ApplySave，旧档整段跳过不重置（同蚕架口径，恢复在
	// 建造 ImportFromSave 之后）；离线染色不结算。
	if (LoadedSaveVersion >= 49 && !World.DyeVats.IsEmpty())
	{
		TMap<FName, const FLDDyeVatSaveData*> SavedByDyeVatId;
		for (const FLDDyeVatSaveData& Data : World.DyeVats)
		{
			if (!Data.DyeVatId.IsNone() && !SavedByDyeVatId.Contains(Data.DyeVatId))
			{
				SavedByDyeVatId.Add(Data.DyeVatId, &Data);
			}
		}
		TArray<AActor*> DyeVatActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDDyeVat::StaticClass(), DyeVatActors);
		int32 RestoredDyeVats = 0;
		for (AActor* Actor : DyeVatActors)
		{
			ALDDyeVat* DyeVat = Cast<ALDDyeVat>(Actor);
			if (!DyeVat || DyeVat->IsActorBeingDestroyed()
				|| DyeVat->DyeVatId.IsNone()) continue;
			if (const FLDDyeVatSaveData* Data = SavedByDyeVatId.FindRef(DyeVat->DyeVatId))
			{
				DyeVat->ApplySave(*Data);
				SavedByDyeVatId.Remove(DyeVat->DyeVatId);
				++RestoredDyeVats;
			}
		}
		if (!SavedByDyeVatId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座染坊在关卡中找不到（已拆除/改 DyeVatId？），忽略其状态"),
				SavedByDyeVatId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 染坊恢复 %d 座"), RestoredDyeVats);
	}
	// 信号塔（v50）：仅读入版本 >=50 按 TowerId 对号
	// ImportState，旧档整段跳过不重置（同染坊口径，恢复在
	// 建造 ImportFromSave 之后）；ImportState 内同步电力
	// 注册，通电态按发电机账面现算。
	if (LoadedSaveVersion >= 50 && !World.RadioTowers.IsEmpty())
	{
		TMap<FName, const FLDRadioTowerSaveData*> SavedByTowerId;
		for (const FLDRadioTowerSaveData& Data : World.RadioTowers)
		{
			if (!Data.TowerId.IsNone() && !SavedByTowerId.Contains(Data.TowerId))
			{
				SavedByTowerId.Add(Data.TowerId, &Data);
			}
		}
		TArray<AActor*> RadioTowerActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDRadioTower::StaticClass(), RadioTowerActors);
		int32 RestoredRadioTowers = 0;
		for (AActor* Actor : RadioTowerActors)
		{
			ALDRadioTower* Tower = Cast<ALDRadioTower>(Actor);
			if (!Tower || Tower->IsActorBeingDestroyed()
				|| Tower->TowerId.IsNone()) continue;
			if (const FLDRadioTowerSaveData* Data = SavedByTowerId.FindRef(Tower->TowerId))
			{
				Tower->ImportState(*Data);
				SavedByTowerId.Remove(Tower->TowerId);
				++RestoredRadioTowers;
			}
		}
		if (!SavedByTowerId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座信号塔在关卡中找不到（已拆除/改 TowerId？），忽略其状态"),
				SavedByTowerId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 信号塔恢复 %d 座"), RestoredRadioTowers);
	}
	// 蒸馏器（v51）：仅读入版本 >=51 按 StillId 对号
	// ApplySave，旧档整段跳过不重置（同信号塔口径，恢复在
	// 建造 ImportFromSave 之后）；离线蒸馏不结算。
	if (LoadedSaveVersion >= 51 && !World.Stills.IsEmpty())
	{
		TMap<FName, const FLDStillSaveData*> SavedByStillId;
		for (const FLDStillSaveData& Data : World.Stills)
		{
			if (!Data.StillId.IsNone() && !SavedByStillId.Contains(Data.StillId))
			{
				SavedByStillId.Add(Data.StillId, &Data);
			}
		}
		TArray<AActor*> StillActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDStill::StaticClass(), StillActors);
		int32 RestoredStills = 0;
		for (AActor* Actor : StillActors)
		{
			ALDStill* Still = Cast<ALDStill>(Actor);
			if (!Still || Still->IsActorBeingDestroyed()
				|| Still->StillId.IsNone()) continue;
			if (const FLDStillSaveData* Data = SavedByStillId.FindRef(Still->StillId))
			{
				Still->ApplySave(*Data);
				SavedByStillId.Remove(Still->StillId);
				++RestoredStills;
			}
		}
		if (!SavedByStillId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 存档里 %d 座蒸馏器在关卡中找不到（已拆除/改 StillId？），忽略其状态"),
				SavedByStillId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 蒸馏器恢复 %d 座"), RestoredStills);
	}
	// 读档后统一注入预报档位（不分版本）：v36 恢复开关后
	// 按活站状态对齐；旧档跳过恢复时同样按当前活站注入
	// （预置完好座标准精度、档里已拆座退回粗略），防预报
	// 组件缓存停在读档前会话的档位。注入同值无副作用。
	if (Player && Player->WeatherForecast)
	{
		// 双完好判定归信号塔静态口（Precise/Standard/Rough）
		Player->WeatherForecast->SetForecastAccuracyTier(
			ALDRadioTower::ResolveCampAccuracyTier(this));
	}

	// 搜刮刷新点（v29）：仅读入版本 >=29 恢复，旧档整段
	// 跳过、搜刮点保持关卡初始满物资（同搜刮点 v20 口径）。
	// 顺序在昼夜天数恢复之后，按 LootPointId 对号
	// ImportState；档里有、关卡无的 Id 跳过警告，关卡有、
	// 档里无的点保持初始满物资。
	if (LoadedSaveVersion >= 29 && !World.LootRefreshPoints.IsEmpty())
	{
		TMap<FName, const FLDLootRefreshSaveData*> SavedByLootId;
		for (const FLDLootRefreshSaveData& Data : World.LootRefreshPoints)
		{
			if (!Data.LootPointId.IsNone() && !SavedByLootId.Contains(Data.LootPointId))
			{
				SavedByLootId.Add(Data.LootPointId, &Data);
			}
		}
		TArray<AActor*> LootActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDLootRefreshPoint::StaticClass(), LootActors);
		int32 RestoredLootPoints = 0;
		for (AActor* Actor : LootActors)
		{
			ALDLootRefreshPoint* Point = Cast<ALDLootRefreshPoint>(Actor);
			if (!Point || Point->IsActorBeingDestroyed()) continue;
			const FName PointId = Point->LootPointId; // BeginPlay 已派生非空
			if (const FLDLootRefreshSaveData* Data = SavedByLootId.FindRef(PointId))
			{
				Point->ImportState(*Data);
				SavedByLootId.Remove(PointId);
				++RestoredLootPoints;
			}
		}
		if (!SavedByLootId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 个搜刮刷新点在关卡中找不到，忽略其剩余/冷却"), SavedByLootId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 搜刮刷新点恢复 %d 点"), RestoredLootPoints);
	}

	// 图鉴+血月+路牌（v22）：仅读入版本 >=22 恢复，旧档整段
	// 跳过（判定用迁移前 LoadedSaveVersion，同睡眠口径）——
	// 旧档三字段是反序列化默认值（空集合/0 锚点），无条件
	// Import 等于清掉当前会话已解锁图鉴/路牌、清血月锚点致
	// 重复预警与重复发奖。图鉴/路牌 Import 不广播、不标脏
	// （读档不重播解锁 Toast）；血月 Import 后调 EvaluateNow
	// 同步边沿：落血月夜中途补发 Started 让刷怪加压跟上，
	// 已结算轮次靠锚点不重复结算。顺序在昼夜恢复（本函数
	// 前段）之后，EvaluateNow 读到的天数/时刻已是读入值。
	if (LoadedSaveVersion >= 22)
	{
		if (Player->Codex)
		{
			Player->Codex->ImportState(Save->CodexData);
		}
		ALDFastTravelSign::ImportUnlockedState(Save->FastTravelData);
		if (ALDBloodMoonManager* BloodMoon = Cast<ALDBloodMoonManager>(
			UGameplayStatics::GetActorOfClass(this, ALDBloodMoonManager::StaticClass())))
		{
			BloodMoon->ImportState(Save->BloodMoonData);
			BloodMoon->EvaluateNow();
		}
	}

	// 畜牧围栏（v24）：仅读入版本 >=24 恢复，旧档整段跳过
	// 不重置活围栏（判定用迁移前 LoadedSaveVersion，同探照
	// 灯口径）；按 PenId 对号 ImportState，档里有而关卡无此
	// Id 的围栏不自动 Spawn、只警告忽略。
	if (LoadedSaveVersion >= 24 && !World.LivestockPens.IsEmpty())
	{
		TMap<FName, const FLDLivestockPenSaveData*> SavedByPenId;
		for (const FLDLivestockPenSaveData& Data : World.LivestockPens)
		{
			if (!Data.PenId.IsNone() && !SavedByPenId.Contains(Data.PenId))
			{
				SavedByPenId.Add(Data.PenId, &Data);
			}
		}
		TArray<AActor*> PenActors;
		UGameplayStatics::GetAllActorsOfClass(this, ALDLivestockPen::StaticClass(), PenActors);
		int32 RestoredPens = 0;
		for (AActor* Actor : PenActors)
		{
			ALDLivestockPen* Pen = Cast<ALDLivestockPen>(Actor);
			if (!Pen || Pen->IsActorBeingDestroyed() || Pen->PenId.IsNone()) continue;
			if (const FLDLivestockPenSaveData* Data = SavedByPenId.FindRef(Pen->PenId))
			{
				Pen->ImportState(*Data);
				SavedByPenId.Remove(Pen->PenId);
				++RestoredPens;
			}
		}
		if (!SavedByPenId.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 栏畜牧围栏在关卡中找不到，忽略其状态"), SavedByPenId.Num());
		}
		UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 畜牧围栏恢复 %d 栏"), RestoredPens);
	}

	// 携带动物（v25）：仅读入版本 >=25 恢复，旧档整段跳过
	// 不重置当前携带（判定用迁移前 LoadedSaveVersion，同围
	// 栏口径——旧档该字段是反序列化默认 None，无条件恢复等
	// 于清掉手里动物）。只恢复携带状态本身、不刷野生实体：
	// 携带就是携带，入栏/放生走既有抓捕组件路径。
	// RestoreCarriedSpecies 只广播携带变化供 HUD 刷新，不
	// 广播抓捕事件、不标脏（读档不触发自动存回写）。
	if (LoadedSaveVersion >= 25 && Player->AnimalCapture)
	{
		Player->AnimalCapture->RestoreCarriedSpecies(World.CarriedAnimalSpecies);
	}

	// 死亡遗物包+捕兽陷阱（v26）：仅读入版本 >=26 恢复，
	// 旧档整段跳过不重置活包/活陷阱（判定用迁移前
	// LoadedSaveVersion，同围栏口径）。
	if (LoadedSaveVersion >= 26)
	{
		// 遗物包：先清当前会话活包（防恢复时合并进读档包
		// 复制），再按存档恢复；存档无包则保持无包，与存档
		// 状态一致。恢复走对象池（主角 ObjectPool 优先、无
		// 池直 Spawn），ImportState 返回 false 销毁该 Actor。
		// 剩余秒数续计时，离线不扣寿命。
		ALDDeathCache::ClearActiveCacheForLoadOrNewGame();
		if (World.DeathCache.bHasCache)
		{
			ALDObjectPool* Pool = Player->ObjectPool;
			ALDDeathCache* Cache = nullptr;
			if (Pool)
			{
				Cache = Cast<ALDDeathCache>(Pool->Acquire(
					ALDDeathCache::StaticClass(),
					FTransform(FRotator(0.f, World.DeathCache.YawDegrees, 0.f),
						World.DeathCache.Location)));
			}
			if (!Cache && GetWorld())
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride =
					ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Cache = GetWorld()->SpawnActor<ALDDeathCache>(
					ALDDeathCache::StaticClass(), World.DeathCache.Location,
					FRotator(0.f, World.DeathCache.YawDegrees, 0.f), Params);
			}
			if (Cache && !Cache->ImportState(World.DeathCache, Pool))
			{
				if (Pool) Pool->Release(Cache);
				else Cache->Destroy();
			}
		}
		// 捕兽陷阱：按 TrapId 对号 ImportState（本函数在建造
		// 组件 Import 之后，自建座已重生并派生同一 TrapId）；
		// 档里有而关卡无此 Id 的不自动 Spawn、只警告忽略。
		// Armed 状态从原状态继续低频检查，离线不结算捕获。
		if (!World.SnareTraps.IsEmpty())
		{
			TMap<FName, const FLDSnareTrapSaveData*> SavedByTrapId;
			for (const FLDSnareTrapSaveData& Data : World.SnareTraps)
			{
				if (!Data.TrapId.IsNone() && !SavedByTrapId.Contains(Data.TrapId))
				{
					SavedByTrapId.Add(Data.TrapId, &Data);
				}
			}
			TArray<AActor*> SnareActors;
			UGameplayStatics::GetAllActorsOfClass(this, ALDSnareTrap::StaticClass(), SnareActors);
			int32 RestoredSnares = 0;
			for (AActor* Actor : SnareActors)
			{
				ALDSnareTrap* Trap = Cast<ALDSnareTrap>(Actor);
				if (!Trap || Trap->IsActorBeingDestroyed() || Trap->TrapId.IsNone()) continue;
				if (const FLDSnareTrapSaveData* Data = SavedByTrapId.FindRef(Trap->TrapId))
				{
					Trap->ImportState(*Data);
					if (ULDBuildingComponent* Building =
						Player->FindComponentByClass<ULDBuildingComponent>())
					{
						Building->MirrorActorHealth(Trap);
					}
					SavedByTrapId.Remove(Trap->TrapId);
					++RestoredSnares;
				}
			}
			if (!SavedByTrapId.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("[LastDawn][Save] 存档里 %d 座捕兽陷阱在关卡中找不到，忽略其状态"), SavedByTrapId.Num());
			}
			UE_LOG(LogTemp, Log, TEXT("[LastDawn][Save] 捕兽陷阱恢复 %d 座"), RestoredSnares);
		}
	}
	// 伤势+食物新鲜度（v27）：背包与储物箱内容已在上方恢复，
	// 此处最后导入新鲜度平行数组才对得上格。读入版本 <27
	// 整段跳过（旧档无此三字段，不拿默认无伤清活伤势、不清
	// 活新鲜度）；鞍袋新鲜度（v31）已随上方犬装备导入同格
	// 恢复、此处 RegisterAllChestsForSpoilage 补登记鞍袋后
	// NotifyLoaded 只归一化；无论版本最后 NotifyLoaded 重置
	// 腐败时钟锚点，离线/读档不补算。
	RegisterAllChestsForSpoilage(Player);
	if (LoadedSaveVersion >= 27)
	{
		if (Player->Wound)
		{
			Player->Wound->ImportState(Save->WoundData);
		}
		if (Player->FoodSpoilage)
		{
			Player->FoodSpoilage->ImportBackpackFreshness(Save->BackpackFreshnessData);
			Player->FoodSpoilage->ImportChestFreshness(Save->ChestFreshnessData);
		}
	}
	if (Player->FoodSpoilage)
	{
		Player->FoodSpoilage->NotifyLoaded();
	}
	// 游商声望（v28）：仅读入版本 >=28 恢复，旧档整段跳过不
	// 重置活声望（判定用迁移前 LoadedSaveVersion，同伙伴犬
	// 口径）；ImportState 不广播不标脏，读档不重播升档 Toast。
	if (LoadedSaveVersion >= 28 && Player->TraderReputation)
	{
		Player->TraderReputation->ImportState(Save->TraderReputationData);
	}
	// 营地居民（v32）：仅读入版本 >=32 重建，旧档整段跳过
	// （判定用迁移前 LoadedSaveVersion，同围栏口径）——旧档
	// CampResidents 是反序列化空数组，无条件对齐等于把当前
	// 会话已有居民全移除、人口清零式回落。>=32 时即使数组
	// 为空也对齐（该档确实无居民，同会话多余居民移除防串
	// 档）。顺序在 Story Import（ApplyLoadedState 前段）之后：
	// 死标记已是读入值，RestoreResidents 据此不复活已死
	// 居民；重建后登记簿重算人口，OnLoadFinished 的
	// RefreshFromStory 再覆盖一次同值。登记簿缺失时跳过并
	// 警告，居民不重建、人口按实际登记重算（如实日志）。
	if (LoadedSaveVersion >= 32)
	{
		if (ULDCampPopulationComponent* Population = Player->CampPopulation
				? Player->CampPopulation
				: ULDCampPopulationComponent::GetActiveRegistry())
		{
			const int32 Spawned = Population->RestoreResidents(World.CampResidents);
			UE_LOG(LogTemp, Log,
				TEXT("[LastDawn][Save] 营地居民对齐存档 %d 名（新生成 %d 名）"),
				World.CampResidents.Num(), Spawned);
		}
		else
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[LastDawn][Save] 营地人口登记簿缺失，存档居民 %d 名未重建"),
				World.CampResidents.Num());
		}
	}
	// 地图迷雾探索（v33）：仅读入版本 >=33 恢复，旧档整段
	// 跳过（判定用迁移前 LoadedSaveVersion，同营地居民口径）
	// ——旧档 MapExplorationData 是反序列化默认空位图，无条件
	// Import 等于把当前会话已探索全清、里程碑掩码清零后重播。
	// ImportState 静默恢复（不广播里程碑、不标脏、掩码与探索
	// 率对齐），读档不误弹 Toast/电台日志；坏档几何非法时
	// 组件内部整段忽略保留当前探索。
	if (LoadedSaveVersion >= 33 && Player->MapExploration)
	{
		Player->MapExploration->ImportState(Save->MapExplorationData);
	}
}

void ULDSaveSubsystem::ScheduleAutoSave()
{
	if (!bAutoSaveEnabled) return;
	UWorld* World = GetWorld();
	if (!World) return;
	// 节流合并：首次标脏起计时，后续标脏不延长——连续采集/战斗时
	// 若每次重置计时，自动存会被无限推迟、进程被杀丢整段进度
	if (World->GetTimerManager().IsTimerActive(AutoSaveTimer)) return;
	World->GetTimerManager().SetTimer(AutoSaveTimer, this,
		&ULDSaveSubsystem::SaveAutoAsync, AutoSaveDelaySeconds, false);
}

void ULDSaveSubsystem::SaveToSlotAsync(int32 SlotIndex)
{
	SaveToNamedSlotAsync(SlotNameForIndex(SlotIndex));
}

void ULDSaveSubsystem::SaveAutoAsync()
{
	SaveToNamedSlotAsync(AutoSaveSlotName());
}

void ULDSaveSubsystem::SaveToNamedSlotAsync(const FString& SlotName)
{
	if (bSaveInProgress)
	{
		PendingSaveSlotName = SlotName; // 写完后按原目标槽补写，不并发
		return;
	}
	ULDSaveGameEx* Save = CaptureCurrentState(SlotName);
	if (!Save)
	{
		OnSaveFinished.Broadcast(SlotName, false);
		return;
	}
	bSaveInProgress = true;
	InProgressSaveSlotName = SlotName;
	bDirty = false;
	FAsyncSaveGameToSlotDelegate Delegate;
	Delegate.BindUObject(this, &ULDSaveSubsystem::OnAsyncSaveDone);
	UGameplayStatics::AsyncSaveGameToSlot(Save, SlotName, LDSettings::SaveUserIndex, Delegate);
}

void ULDSaveSubsystem::OnAsyncSaveDone(const FString& SlotName, int32 UserIndex, bool bSuccess)
{
	bSaveInProgress = false;
	InProgressSaveSlotName.Reset();
	OnSaveFinished.Broadcast(SlotName, bSuccess);
	if (bResaveAutoAfterAsync)
	{
		bResaveAutoAfterAsync = false;
		SaveAutoAsync();
		return;
	}
	if (!PendingSaveSlotName.IsEmpty())
	{
		const FString Pending = PendingSaveSlotName;
		PendingSaveSlotName.Reset();
		SaveToNamedSlotAsync(Pending);
	}
	else if (bDirty)
	{
		SaveAutoAsync();
	}
	else if (!bSuccess)
	{
		// 写失败（磁盘满/IO 错误）且无后续补写：bDirty 在发起
		// 异步写时已清掉，不恢复的话这批状态永远不会再落盘、
		// 退出兜底也不会触发，静默丢档。恢复脏标记并延迟重试
		// （走标脏合并计时，不立即重试防失败时忙循环写盘）。
		bDirty = true;
		ScheduleAutoSave();
	}
}

bool ULDSaveSubsystem::SaveAutoSync()
{
	if (bSaveInProgress && InProgressSaveSlotName == AutoSaveSlotName())
	{
		bResaveAutoAfterAsync = true; // 见头文件竞态说明
	}
	ULDSaveGameEx* Save = CaptureCurrentState(AutoSaveSlotName());
	if (!Save) return false;
	const bool bOk = UGameplayStatics::SaveGameToSlot(
		Save, AutoSaveSlotName(), LDSettings::SaveUserIndex);
	if (bOk) bDirty = false;
	return bOk;
}

void ULDSaveSubsystem::LoadFromSlotAsync(int32 SlotIndex)
{
	LoadFromNamedSlotAsync(SlotNameForIndex(SlotIndex));
}

void ULDSaveSubsystem::LoadAutoAsync()
{
	LoadFromNamedSlotAsync(AutoSaveSlotName());
}

void ULDSaveSubsystem::LoadFromNamedSlotAsync(const FString& SlotName)
{
	if (!UGameplayStatics::DoesSaveGameExist(SlotName, LDSettings::SaveUserIndex))
	{
		OnLoadFinished.Broadcast(SlotName, false);
		return;
	}
	FAsyncLoadGameFromSlotDelegate Delegate;
	Delegate.BindUObject(this, &ULDSaveSubsystem::OnAsyncLoadDone);
	UGameplayStatics::AsyncLoadGameFromSlot(SlotName, LDSettings::SaveUserIndex, Delegate);
}

void ULDSaveSubsystem::OnAsyncLoadDone(const FString& SlotName, int32 UserIndex, USaveGame* Loaded)
{
	// 旧版 ULDSaveGame 存档也能读：包一层 Ex 走迁移
	ULDSaveGameEx* Ex = Cast<ULDSaveGameEx>(Loaded);
	if (!Ex && Loaded)
	{
		if (ULDSaveGame* Legacy = Cast<ULDSaveGame>(Loaded))
		{
			Ex = Cast<ULDSaveGameEx>(
				UGameplayStatics::CreateSaveGameObject(ULDSaveGameEx::StaticClass()));
			if (Ex)
			{
				Ex->PlayerLocation = Legacy->PlayerLocation;
				Ex->PlayerRotation = Legacy->PlayerRotation;
				Ex->Health = Legacy->Health;
				Ex->Food = Legacy->Food;
				Ex->Water = Legacy->Water;
				Ex->DayCount = Legacy->DayCount;
				Ex->TimeOfDay = Legacy->TimeOfDay;
				Ex->Inventory = Legacy->Inventory;
				Ex->Header.SaveVersion = 1;
			}
		}
	}
	if (!Ex)
	{
		OnLoadFinished.Broadcast(SlotName, false);
		return;
	}
	ApplyLoadedState(Ex);
	OnLoadFinished.Broadcast(SlotName, true);
}
