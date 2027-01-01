#include "Systems/LDSaveGameEx.h"
#include "Systems/LDItemTypes.h"

bool ULDSaveGameEx::MigrateIfNeeded()
{
	const int32 From = Header.SaveVersion;
	if (From > CurrentSaveVersion)
	{
		// 高版本存档（更新的构建写出）被本构建读到：已知字段照常
		// 恢复，但本构建不认识的新字段反序列化时已被丢弃，下次
		// 写档还会把版本号降回 CurrentSaveVersion——新字段数据
		// 将永久丢失。此前这里静默 return，丢数据无任何痕迹；
		// 至少明确警告，方便定位「回退旧构建读新档」的数据丢失。
		UE_LOG(LogTemp, Warning,
			TEXT("[LastDawn][Save] 存档版本 v%d 高于本构建支持的 v%d：超出部分字段已被丢弃，再次存档后不可恢复"),
			From, CurrentSaveVersion);
		return false;
	}
	if (From == CurrentSaveVersion) return false;

	// v0/v1 -> v2：旧 TMap 背包展开成格子（按堆叠上限拆格）
	if (From < 2 && InventoryData.Slots.IsEmpty() && !Inventory.IsEmpty())
	{
		for (const auto& Pair : Inventory)
		{
			// 坏条目（空 Id / 非正数量）跳过：此前空 Id 会展开成
			// 占格的无效堆叠，挤掉后面正常物品的格子
			if (Pair.Key.IsNone() || Pair.Value <= 0) continue;
			int32 Remaining = Pair.Value;
			const FLDItemDef* Def = LDItems::FindDef(Pair.Key, nullptr);
			const int32 MaxStack = Def ? FMath::Max(1, Def->MaxStack) : 99;
			while (Remaining > 0)
			{
				FLDItemStack Stack;
				Stack.ItemId = Pair.Key;
				Stack.Count = FMath::Min(Remaining, MaxStack);
				InventoryData.Slots.Add(Stack);
				Remaining -= Stack.Count;
			}
		}
	}
	// v2 -> v3：制作/建造/任务为新增结构，默认空即合法，无需搬数据；
	// 曙光一日未开始状态由任务组件在跨天时初始化。
	// v3 -> v4：新增结构默认空/默认值即合法（无篝火标记不恢复世界块、
	// 武器槽空不恢复战斗块）；旧档 DayCount/TimeOfDay 此前从未真捕获
	// （恒为 1/9.5），迁移后首次读档仍按该值恢复，之后写档开始真值。
	// v4 -> v5：PlayerStateData 新增 BodyTemperature，旧档反序列化
	// 保留结构体默认值 50（中性体温），无需搬数据，读档不冻不热。
	// v5 -> v6：新增 EquipmentData 护甲三槽，旧档反序列化保留默认
	// 空 Slots，护甲组件 ImportState 对空/短数组逐槽跳过，读档后
	// 无护甲（与旧档实际状态一致），无需搬数据。
	// v6 -> v7：WorldData 新增 CropPlots 数组，旧档反序列化为空
	// 数组，读档不恢复任何地块（保持关卡初始状态），无需搬数据；
	// 之后写档开始按 PlotId 捕获地块状态。
	// v7 -> v8：FLDItemStack 新增 Durability，旧档反序列化保留
	// 默认 -1（无耐久概念，背包护甲穿戴按满耐久，同旧行为）；
	// InventoryData 新增 PendingOverflowStacks 旧档为空数组。
	// 均无需搬数据，之后卸下护甲开始真保留耐久落盘。
	// v8 -> v9：WorldData 新增 RainCollectors 数组，旧档反序列化
	// 为空数组，读档不恢复任何收集器（保持关卡初始蓄水），无需
	// 搬数据；之后写档开始按 CollectorId 捕获蓄水。
	// v9 -> v10：新增 InfectionData 感染值，旧档反序列化保留
	// 默认 0（无症状），无需搬数据。
	// v10 -> v11：WorldData 新增 SpikeTraps/TripwireAlarms 数组，
	// 旧档反序列化为空数组，读档不恢复任何陷阱（预置保持关卡
	// 初始满耐久/武装、自建尖刺按建造记录 Health 恢复），无需
	// 搬数据；之后写档开始按 TrapId/AlarmId 捕获陷阱状态，并把
	// 自建尖刺耐久镜像回存档内建造记录 Health（防双写打架，
	// 口径见 Docs/DefenseTraps.md）。
	// v11 -> v12：WorldData 新增 StorageChests 数组 + 新增
	// AchievementData 成就字段，旧档反序列化分别为空数组与
	// 默认空集合/空计数：读档不恢复任何储物箱（保持关卡初始
	// 内容 InitialContents）、成就从零开始且不重播解锁
	// Toast，均无需搬数据；之后写档开始按 ChestId 捕获箱内
	// 全部格子（含单件耐久）并落盘成就解锁/累计进度。
	// v12 -> v13：WorldData 新增 CompanionDog 伙伴犬结构体，
	// 旧档反序列化为默认未收服态。注意本函数末尾会把
	// Header.SaveVersion 抬到当前版，故恢复侧必须用迁移前
	// 读入的版本号判定（<13 跳过犬 ImportState，防默认未收服
	// 态覆盖已收服犬，见 ULDSaveSubsystem::ApplyLoadedState）；
	// 之后写档开始捕获犬状态落盘。无需搬数据。
	// v13 -> v14：WorldData 新增 WanderingTrader 游商当日库存
	// 结构体，旧档反序列化为默认无库存数据
	// （bHasTraderStock=false）。恢复侧同样必须用迁移前读入
	// 的版本号判定（<14 跳过游商 ImportState，库存保持当前
	// 状态、由昼夜定时器的黎明/跨天刷新逻辑正常生成，不
	// 报错）；之后写档开始捕获当日剩余量 + 刷新日落盘，
	// 同日读档不再重置满额刷货。无需搬数据。
	// v14 -> v15：WorldData 新增 WaterPurifiers 数组，旧档反
	// 序列化为空数组。恢复侧必须用迁移前读入的版本号判定
	// （<15 跳过净水器恢复，净水器保持关卡初始空仓满滤芯，
	// 见 ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写
	// 档开始按 PurifierId 捕获队列/内仓/滤芯/进度落盘。无需
	// 搬数据。
	// v15 -> v16：WorldData 新增 RadiationData/Motorcycles，
	// 旧档反序列化为默认 0/空数组。恢复侧用迁移前版本号判定
	// （<16 跳过，不清活辐射、不重置已骑走的车）；之后写档开始
	// 捕获辐射值与摩托位置/燃料/耐久。无需搬数据。
	// v16 -> v17：WorldData 新增 Generators/ElectricFences
	// 数组 + 新增 WeaponModData/ProsperityData，旧档反序列化为
	// 空数组/默认空方案/历史最高 1。恢复侧用迁移前版本号判定
	// （<17 整段跳过，不重置发电机燃料运转/围栏耐久/当前改装/
	// 繁荣度历史）；之后写档开始捕获四者。无需搬数据。
	// v17 -> v18：新增 SkillData 技能熟练度，旧档反序列化为
	// 默认空数组。恢复侧用迁移前版本号判定（<18 整段跳过，
	// 不拿空数据重置当前熟练度，见 ULDSaveSubsystem::
	// ApplyPlayerAndWorldState）；之后写档开始捕获 5 项技能
	// 累计经验。无需搬数据。
	// v18 -> v19：新增 SleepData 睡眠记录，旧档反序列化为默认
	// LastSleptDay=0。恢复侧用迁移前版本号判定（<19 整段跳过，
	// 不清当前会话已睡记录，见 ULDSaveSubsystem::
	// ApplyPlayerAndWorldState）；之后写档开始捕获睡眠记录。
	// 无需搬数据。
	// v19 -> v20：WorldData 新增 ScavengePoints 数组，旧档反
	// 序列化为空数组。恢复侧用迁移前版本号判定（<20 整段跳
	// 过，搜刮点保持关卡初始满物资）；之后写档开始按 PointId
	// 捕获剩余物资/冷却。无需搬数据。
	// v20 -> v21：WorldData 新增 Searchlights 数组，旧档反序
	// 列化为空数组。恢复侧用迁移前版本号判定（<21 整段跳过，
	// 不重置活灯耐久）；之后写档开始按 SearchlightId 捕获耐
	// 久。无需搬数据。
	// v21 -> v22：新增 CodexData/BloodMoonData/FastTravelData
	// 三字段，旧档反序列化为默认空集合/0 锚点。恢复侧用迁移
	// 前版本号判定（<22 整段跳过，不拿默认空覆盖当前会话图
	// 鉴与路牌解锁、不清血月防重复锚点，见 ULDSaveSubsystem::
	// ApplyPlayerAndWorldState）；之后写档开始捕获三者。无需
	// 搬数据。
	// v22 -> v23：QuestData 新增 DailyCommissionDay 每日委托
	// 刷新锚点，旧档反序列化为默认 0。恢复侧用迁移前版本号
	// 判定（<23 保留当前会话锚点不被默认 0 覆盖，见
	// ULDSaveSubsystem::ApplyLoadedState）；之后写档开始捕获
	// 锚点落盘。无需搬数据。
	// v23 -> v24：WorldData 新增 LivestockPens 数组，旧档反
	// 序列化为空数组。恢复侧用迁移前版本号判定（<24 整段跳
	// 过，围栏保持关卡预置/当前状态不重置，见
	// ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始按 PenId 捕获畜牧状态。无需搬数据。
	// v24 -> v25：WorldData 新增 CarriedAnimalSpecies 携带
	// 物种，旧档反序列化为 None。恢复侧用迁移前版本号判定
	// （<25 整段跳过，不拿默认 None 清掉当前携带，见
	// ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始捕获主角携带物种。无需搬数据。
	// v25 -> v26：WorldData 新增 DeathCache 单字段 +
	// SnareTraps 数组，旧档反序列化为默认（bHasCache=false/
	// 空数组）。恢复侧用迁移前版本号判定（<26 整段跳过，
	// 不拿默认无包清掉活遗物包、不重置活陷阱，见
	// ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始捕获遗物包与捕兽陷阱。无需搬数据。
	// v26 -> v27：新增 WoundData 伤势 + BackpackFreshnessData/
	// ChestFreshnessData 食物新鲜度，旧档反序列化为默认无伤/
	// 空数组。恢复侧用迁移前版本号判定（<27 整段跳过，不拿
	// 默认无伤清掉活伤势、不清活新鲜度，见
	// ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始捕获伤势与背包/储物箱新鲜度。无需搬数据。
	// v27 -> v28：新增 TraderReputationData 游商声望，旧档反
	// 序列化为默认陌生 0 点。恢复侧用迁移前版本号判定（<28
	// 整段跳过，不拿默认 0 点重置活声望，见 ULDSaveSubsystem::
	// ApplyPlayerAndWorldState）；之后写档开始捕获声望点数/
	// 历史最高档/天数锚点/累计计数；同版新增 WorldData.
	// Watchtowers 瞭望塔数组，旧档空数组、恢复侧 <28 整段
	// 跳过不重置活塔。无需搬数据。
	// v28 -> v29：新增 WorldData.LootRefreshPoints 搜刮刷新点
	// 数组 + WorldData.CompanionDogGear 伙伴犬装备，旧档反
	// 序列化为默认（空数组/空槽）。恢复侧用迁移前版本号判定
	// （<29 整段跳过，不拿默认空槽清活装备、不重置活搜刮点，
	// 见 ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始捕获搜刮点剩余/冷却与犬装备/鞍袋储物。无需搬数据。
	// v29 -> v30：BuildingData.Pieces 新增 UpgradeTier 档位，
	// 旧档反序列化为木质（与旧档实际状态一致）。恢复侧用迁移
	// 前版本号判定（<30 把档位整段归木质、建筑照常恢复，见
	// ULDSaveSubsystem::ApplyLoadedState）；之后写档开始捕获
	// 结构件升级档位。无需搬数据。
	// v30 -> v31：WorldData.CompanionDogGear 新增
	// StorageFreshness 鞍袋新鲜度平行数组，旧档反序列化为空
	// 数组。恢复侧用迁移前版本号判定（<31 整段剥离新鲜度
	// 后恢复犬装备，鞍袋物品照常恢复不重置、易腐物按新鲜
	// 计，见 ULDSaveSubsystem::ApplyPlayerAndWorldState）；
	// 之后写档开始捕获鞍袋格新鲜度。无需搬数据。
	// v31 -> v32：WorldData 新增 CampResidents 营地居民数组，
	// 旧档反序列化为空数组。恢复侧用迁移前版本号判定（<32
	// 整段跳过居民重建，不拿空数组移除/重置当前会话已有
	// 居民、不动 camp_population，见 ULDSaveSubsystem::
	// ApplyPlayerAndWorldState）；旧档里求救涨的人口无居民
	// 实体可重建、仍按登记簿重算回落（历史缺口不追溯
	// 补人，distress_rescued_total 只是累计计数、补生成会
	// 与死标记/实际存活对不上）。之后写档开始捕获居民
	// NpcId/位置/Yaw/救回天数，读档重建对齐。无需搬数据。
	// v32 -> v33：新增 MapExplorationData 地图迷雾探索位图，
	// 旧档反序列化为默认空位图/零几何。恢复侧用迁移前版本号
	// 判定（<33 整段跳过，不拿空位图清当前会话已探索、不误弹
	// 里程碑，见 ULDSaveSubsystem::ApplyPlayerAndWorldState）；
	// 之后写档开始捕获已探索格位图+里程碑掩码。无需搬数据。
	// v33 -> v34：WorldData 新增 Greenhouses 温室数组 +
	// FLDCropPlotSaveData 新增 FrostSeconds 冻害累计，旧档
	// 分别反序列化为空数组与 0。恢复侧用迁移前版本号判定
	// （<34 整段跳过温室恢复，不拿默认关棚覆盖活温室通风口；
	// 地块冻害 0 与旧档无冻害系统状态一致照常恢复，见
	// ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始按 GreenhouseId 捕获通风口开关与作物冻害累计。
	// 无需搬数据。
	// v34 -> v35：WorldData 新增 RootCellars 地窖数组，旧档
	// 反序列化为空数组。恢复侧用迁移前版本号判定（<35 整段
	// 跳过地窖恢复，不拿空数组清当前会话窖内物品，见
	// ULDSaveSubsystem::ApplyPlayerAndWorldState）；之后写档
	// 开始按 CellarId 捕获窖内格子+新鲜度（空窖同样入档）。
	// 无需搬数据。
	Header.SaveVersion = CurrentSaveVersion;
	Header.DayCount = DayCount;
	return true;
}

void ULDSaveGameEx::PrepareForSave(const FString& SlotName, double PlaySeconds)
{
	Header.SaveVersion = CurrentSaveVersion;
	Header.SavedAtUnixSeconds = FDateTime::UtcNow().ToUnixTimestamp();
	Header.DayCount = DayCount;
	Header.PlaySeconds = static_cast<float>(PlaySeconds);
	Header.SlotName = SlotName;
	// 同步旧字段：格子背包汇总回 TMap，旧构建/旧工具仍可读。
	// 溢出暂存（PendingOverflow/PendingOverflowStacks）是玩家已
	// 拥有的物品、只是还没进格子，同样计入镜像——此前只汇总
	// Slots，回退旧构建读档会整批丢掉暂存物品且无从找回。
	// 本构建读档以 InventoryData 为准、TMap 仅迁移时用，不会
	// 因镜像含暂存而重复计数。
	Inventory.Reset();
	for (const FLDItemStack& S : InventoryData.Slots)
	{
		if (!S.IsEmpty()) Inventory.FindOrAdd(S.ItemId) += S.Count;
	}
	for (const FLDItemAmount& A : InventoryData.PendingOverflow)
	{
		if (!A.ItemId.IsNone() && A.Count > 0) Inventory.FindOrAdd(A.ItemId) += A.Count;
	}
	for (const FLDItemStack& S : InventoryData.PendingOverflowStacks)
	{
		if (!S.IsEmpty()) Inventory.FindOrAdd(S.ItemId) += S.Count;
	}
}
