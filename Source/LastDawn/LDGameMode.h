#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "LDSurvivalComponent.h" // ELDDamageSource（辐射掉血委托签名）
#include "LDGameMode.generated.h"

class ULDSurvivalComponent;
class ALDDayNightCycle;
class ALDWeatherSystem;
class ALDRadiationZone;

// 游戏模式：出生、死亡重生（营地）、昼夜推进、存档读写入口。
// 手机生命周期：切后台自动存档（安卓被系统杀进程前落盘），
// 回前台静默不弹窗（锁帧/热提示默认关口径）。
UCLASS()
class LASTDAWN_API ALDGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ALDGameMode();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	// 营地重生点口径（与关卡生成脚本 ld_generate_camp01.py /
	// create_main_level.py 的 PLAYER_START_LOCATION 同一坐标，另加校验脚本期望值共四处，改一处须同步其余三处）：
	// 默认值 = LD_Camp01 营地 PlayerStart（南门内侧、面朝篝火，篝火在原点）。
	// Z=130：主角胶囊半高 96cm（LDPlayerCharacter InitCapsuleSize(42,96)），
	// 重生传送直接 SetActorLocation 不做 Z 修正，故 Z 必须 >= 半高，
	// 130 时脚底离地约 34cm、落地小坠，不埋地里。
	// 若蓝图子类/关卡把本值设为 ZeroVector（表示「跟随关卡 PlayerStart」），
	// 运行时兜底查找带 LD_PlayerStart tag 的 PlayerStart 位置，
	// 找不到再退回原点（篝火）上方 130cm。注意：默认值非零时移动
	// PlayerStart 不会改变重生点，要跟随 PlayerStart 须显式设 ZeroVector。
	UPROPERTY(EditAnywhere, Category="Spawn") FVector CampRespawnLocation = FVector(-1250.f, 0.f, 130.f);
	UPROPERTY(EditAnywhere, Category="World") float DayLengthSeconds = 1200.f; // 一天 20 分钟（骨架）

	UFUNCTION(BlueprintCallable, Category="Save") bool SaveGameNow();
	UFUNCTION(BlueprintCallable, Category="Save") bool LoadGameNow();
	UFUNCTION(BlueprintCallable, Category="Spawn") void RespawnAtCamp(APlayerController* PC);
	// 解析实际重生坐标（口径见 CampRespawnLocation 注释）：
	// CampRespawnLocation 非零直接用；为 ZeroVector 时找带
	// LD_PlayerStart tag 的 PlayerStart；再找不到退回原点上方。
	// 公开给死亡界面遗物包提示行作参照点（玩家点「在营地重生」
	// 后从这里出发找包，方向/距离以此为准），与 RespawnAtCamp
	// 同一解析口径，不在 UI 侧另写一套兜底查找。
	FVector ResolveCampRespawnLocation() const;

private:
	// 生命周期委托（BeginPlay 绑定、EndPlay 解绑，防野指针）
	void OnApplicationWillEnterBackground();
	void OnApplicationHasEnteredForeground();
	FDelegateHandle BackgroundDelegateHandle;
	FDelegateHandle ForegroundDelegateHandle;
	double LastBackgroundSaveSeconds = -1.0;

	// 死亡 -> 延迟 -> 营地重生闭环（ResolveCampRespawnLocation
	// 在 public 区，死亡界面提示行与重生共用同一参照点）
	void BindPlayerDeath();
	UFUNCTION() void OnPlayerDeath();
	void RespawnPlayerAfterDeath();
	// 读档完成兜底：存档里是尸体（死亡瞬间切后台被杀）则直接营地重生，
	// 否则 Health=0 读入后 OnDeath 永不触发、软锁
	UFUNCTION() void OnLoadFinishedForRespawn(FString SlotName, bool bSuccess);
	TWeakObjectPtr<ULDSurvivalComponent> BoundSurvival;
	FTimerHandle RespawnTimer;

	// 辐射掉血落地（集成批）：扫描全部 ALDRadiationZone 绑定
	// OnRadiationDamage（只由驱动区广播、驱动区会移交，故必须
	// 全绑，AddUnique 防重复绑定、同一拍不会重复扣血）；流式
	// 加载后生成的区靠既有 1s SyncAudioAmbient 节拍顺带补绑，
	// 不新增 Tick/定时器。回调落到主角生存组件
	// ApplyDamageFromSource（来源 Radiation、非冲击扣血不播
	// 受伤音不震屏）。EndPlay 解绑防野指针回调。
	void BindRadiationZones();
	UFUNCTION() void HandleRadiationDamage(AActor* Player,
		float DamageAmount, ELDDamageSource SuggestedSource);
	// 盖革咔哒：OnGeigerTick 在所有在册区同步广播（与掉血只驱动区
	// 广播不同），故全绑后靠 LDAudioManager 的 LD_Geiger 50ms 节流
	// 去重——同拍多区回调只响一声；频率由辐射区定时器按强度定
	// （1/2/4 声每秒），离区停表即停，切后台管理器静音。
	UFUNCTION() void HandleGeigerTick(int32 IntensityLevel,
		float ClickIntervalSeconds);
	TArray<TWeakObjectPtr<ALDRadiationZone>> BoundRadiationZones;

	// 音频接线（Audio/LDAudioManager 子系统）：BeginPlay 预加载约定路径
	// 资产 + StartAmbient（昼夜初始值同步）；之后 1s 低频轮询昼夜/天气/
	// 主角酸雨/寒潮状态变化调 SetAmbientNight/SetWeatherAmbient/
	// SetAcidRainAmbient/SetWindIntensity（酸雨/寒潮视觉由
	// LDWeatherVisuals 自查主角组件，不经此处；风强仲裁见
	// SyncAudioAmbient 寒潮段）。不开 Tick；无资产管理器静默。
	void SyncAudioAmbient();
	// 设施环境注入（v43）：捕鱼笼酸雨开关、制盐盘雨天
	// 暂停/昼夜倍率。复用既有 1s SyncAudioAmbient 节拍
	// 低频比对注入（与音频边沿同步同口径，不新增
	// Tick/定时器、不每帧轮询）：逐台比对当前注入态与
	// 当刻环境、不同才调 Setter，故生成/读档/状态边沿
	// 后至多 1 秒内自动对齐，新建/流式晚加载设施无需
	// 额外接线。酸雨读主角 ULDAcidRainComponent（同音
	// 频酸雨层口径），主角/组件缺失时跳过酸雨相关注
	// 入不误关（下一拍再同步）；普通雨读天气系统
	// CurrentWeather、昼夜读 ALDDayNightCycle::IsNight
	// （白天倍率 1.0/夜 0.5）。注入态不进存档，读档后
	// 本节拍按当刻环境重新注入。
	void SyncFacilityEnvironment();
	FTimerHandle AudioSyncTimer;
	TWeakObjectPtr<ALDDayNightCycle> CachedDayNight;
	TWeakObjectPtr<ALDWeatherSystem> CachedWeather;
	bool bAudioAmbientStarted = false;
	bool bAudioNightInit = false;
	bool bLastAudioNight = false;
	int32 LastAudioWeather = -1; // ELDWeather 的 int 值，-1=未同步过
	bool bLastAcidRainAudio = false; // 上次同步的酸雨音效开关（变化才调）
	bool bLastColdSnapWindAudio = false; // 上次同步的寒潮风强开关（变化才调）
};
