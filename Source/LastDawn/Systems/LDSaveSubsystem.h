#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Systems/LDSaveGameEx.h"
#include "TimerManager.h"
#include "LDSaveSubsystem.generated.h"

class ALDPlayerCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDSaveFinished, FString, SlotName, bool, bSuccess);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDLoadFinished, FString, SlotName, bool, bSuccess);

// ============================================================================
// 存档子系统（GameInstance 级，跨关卡存活）：
// - 多槽位：0 号槽 = LDSettings::SaveSlotName（与现有单槽口径兼容），
//   1/2 号手动槽，另有 Autosave 槽。全部与网页版/v58 隔离。
// - 异步写：AsyncSaveGameToSlot 在后台线程落盘，不卡帧；
//   写进行中再标脏只合并为一次补写，不并发写同一槽。
// - 标脏合并：各系统状态变化调 MarkDirty，子系统延迟 AutoSaveDelaySeconds
//   后统一写自动槽，避免采集连点时高频写盘（手机闪存与功耗）。
// - 收集/分发：遍历玩家身上实现 ILDSystemSerializable 的组件统一 Export/Import，
//   新增系统零改动接入。
// ============================================================================
UCLASS()
class LASTDAWN_API ULDSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	static constexpr int32 ManualSlotCount = 3; // 槽 0/1/2

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save")
	float AutoSaveDelaySeconds = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Save")
	bool bAutoSaveEnabled = true;

	UPROPERTY(BlueprintAssignable, Category = "Save") FOnLDSaveFinished OnSaveFinished;
	UPROPERTY(BlueprintAssignable, Category = "Save") FOnLDLoadFinished OnLoadFinished;

	static ULDSaveSubsystem* Get(const UObject* WorldContext);
	// 各系统状态变化时调用（静态入口，组件无需持有子系统引用）
	static void MarkDirty(const UObject* WorldContext);

	UFUNCTION(BlueprintPure, Category = "Save")
	static FString SlotNameForIndex(int32 SlotIndex);
	UFUNCTION(BlueprintPure, Category = "Save")
	static FString AutoSaveSlotName();
	UFUNCTION(BlueprintPure, Category = "Save")
	bool DoesSlotExist(int32 SlotIndex) const;
	// 读槽位头（同步小读，仅槽位列表 UI 打开时调用，不在战斗帧里用）
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool GetSlotHeader(int32 SlotIndex, FLDSaveHeader& OutHeader) const;

	// 异步保存当前玩家状态到槽位；完成走 OnSaveFinished。
	UFUNCTION(BlueprintCallable, Category = "Save")
	void SaveToSlotAsync(int32 SlotIndex);
	UFUNCTION(BlueprintCallable, Category = "Save")
	void SaveAutoAsync();
	// 异步读档并应用到玩家（含版本迁移）；完成走 OnLoadFinished。
	UFUNCTION(BlueprintCallable, Category = "Save")
	void LoadFromSlotAsync(int32 SlotIndex);
	UFUNCTION(BlueprintCallable, Category = "Save")
	void LoadAutoAsync();
	// 同步版（退出游戏/切后台前兜底，确保落盘；平时不要用，会卡一帧）
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool SaveAutoSync();

	UFUNCTION(BlueprintPure, Category = "Save")
	bool IsSaveInProgress() const { return bSaveInProgress; }
	UFUNCTION(BlueprintPure, Category = "Save")
	double GetPlaySeconds() const { return PlaySeconds; }

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool bDirty = false;
	bool bSaveInProgress = false;
	// 写进行中又来的保存请求合并为一次补写，记住目标槽（手动槽请求
	// 不能被补写成自动槽）；空 = 无待补写
	FString PendingSaveSlotName;
	FString InProgressSaveSlotName;
	// 同步存（切后台）时同槽异步写还在飞：异步完成后再补写一次最新，
	// 防旧捕获后落盘覆盖同步写的新状态
	bool bResaveAutoAfterAsync = false;
	double PlaySeconds = 0.0;
	double SessionStartSeconds = 0.0;
	FTimerHandle AutoSaveTimer;

	ALDPlayerCharacter* GetPlayer() const;
	ULDSaveGameEx* CaptureCurrentState(const FString& SlotName);
	void ApplyLoadedState(ULDSaveGameEx* Save);
	// 非组件状态统一捕获/恢复：昼夜天数时刻（旧字段）、战斗槽/武器
	// 耐久弹匣/体力/手电（PlayerStateData）、篝火/天气/种植地块/
	// 雨水收集器/防御陷阱/储物箱/伙伴犬/游商当日库存/净水器/
	// 辐射值/摩托车/畜牧围栏/携带动物/营地居民（WorldData，
	// 分别按 PlotId/CollectorId/TrapId/AlarmId/ChestId/
	// PurifierId/MotorcycleId/PenId/居民 NpcId 对号、犬全图
	// 一只、游商全图一名按 ItemId 对号、辐射为全局单值走
	// 静态共享口、携带为单物种枚举，旧档空数组不恢复）。
	// 这些系统不在主角组件序列化接口上，漏捕获即读档回
	// 默认值（居民漏捕获即读档消失、人口回落）。
	// LoadedSaveVersion = 迁移前读入的存档版本（MigrateIfNeeded
	// 会把 Header.SaveVersion 抬到当前版）：伙伴犬/游商/净水器/
	// 辐射/摩托/围栏/携带/居民恢复只认它，<13 旧档跳过犬
	// ImportState 防重置已收服犬，<14 旧档跳过游商
	// ImportState、库存按黎明刷新逻辑正常生成，<15 旧档跳过
	// 净水器恢复、保持关卡初始空仓满滤芯，<16 旧档跳过辐射+
	// 摩托恢复、不清活辐射不重置车，<24 跳过围栏、<25 跳过
	// 携带、<32 跳过居民重建（不移除当前会话居民），均不
	// 重置活状态。
	void CapturePlayerAndWorldState(ALDPlayerCharacter* Player, ULDSaveGameEx* Save);
	void ApplyPlayerAndWorldState(ALDPlayerCharacter* Player, const ULDSaveGameEx* Save,
		int32 LoadedSaveVersion);
	// 自建尖刺耐久镜像回存档内建造记录（v11，防双写打架）：组件
	// ExportToSave 之后调用，按记录落点派生的 TrapId 在
	// WorldData.SpikeTraps 里查耐久写回 BuildingData 对应记录
	// Health，使存档内两处同值。只改存档对象、不改活的建造组件
	// 记录（无公开可写口，本线不改建造组件）；读档后活记录即
	// 镜像值。口径详见 Docs/DefenseTraps.md。
	void SyncSpikeTrapDurabilityToBuildingData(ULDSaveGameEx* Save);
	// 捕兽陷阱同尖刺双写镜像（v26）：写档时把自建座耐久
	// 镜像回存档内 BuildingData 记录，两处同值。
	void SyncSnareTrapDurabilityToBuildingData(ULDSaveGameEx* Save);
	void SaveToNamedSlotAsync(const FString& SlotName);
	void LoadFromNamedSlotAsync(const FString& SlotName);
	void OnAsyncSaveDone(const FString& SlotName, int32 UserIndex, bool bSuccess);
	void OnAsyncLoadDone(const FString& SlotName, int32 UserIndex, USaveGame* Loaded);
	void ScheduleAutoSave();
};
