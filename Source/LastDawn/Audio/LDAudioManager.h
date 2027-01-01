#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "LDAudioManager.generated.h"

class AActor;
class UAudioComponent;

// 音量分组（设置界面三条滑杆）：主音量乘到所有声音上，环境/音效再各乘一层。
// UI 音归音效组，不单开一组（手机上设置项越少越好，与任务口径一致）。
UENUM(BlueprintType)
enum class ELDAudioVolumeGroup : uint8 { Master, Ambient, SFX };

// 一次性音效类别：决定节流间隔、并发上限、距离裁剪与抢占优先级（见 cpp 表）。
UENUM(BlueprintType)
enum class ELDOneShotKind : uint8 { Combat, Gather, Hurt, UI, Generic, Geiger, Explosion, Water, Alarm, Scarecrow }; // Geiger/Explosion/Water/Alarm/Scarecrow 尾部追加

// 天气氛围层（与 World/LDWeatherSystem 的 ELDWeather 一一对应但不直接依赖它，
// 避免音频线反向耦合天气线；接线时做一次 switch 映射即可）。
UENUM(BlueprintType)
enum class ELDAudioWeather : uint8 { Clear, Rain, Fog, DustStorm };

// ============================================================================
// 音效目录：全部软引用，资产没到位时静默不崩。
// 构造函数里预填约定路径（/Game/Audio/...，清单见同目录 README.md），
// 素材按约定名导入即自动生效、零接线；想换资产调 SetCatalog 整体替换。
// 循环类资产（Wind/Night/Rain/DustStorm/Campfire/Generator/
// MolotovBurnLoop/NoiseDecoyRingLoop/AcidRainLoop/ColdSnapWindLoop）
// 须在资产里开 Loop
// （SoundWave 勾 Looping 或 SoundCue 接 Looping 节点），管理器不强制改资产；
// 没开 Loop 也不会崩，0.5s 看门狗发现播完会重播（中间有小间隔，属兜底）。
// 一次性资产不要自带衰减（Attenuation）：距离衰减由管理器按距离算倍率，
// 两边都衰减会叠加过头；确需资产衰减时把 bManualDistanceFalloff 关掉。
// ============================================================================
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDAudioCatalog
{
	GENERATED_BODY()

	// 环境循环（2D 播放，不做空间定位）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> WindDayLoop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> WindNightLoop; // 夜风+虫鸣，可与白天同资产
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> RainLoop;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> DustStormLoop;
	// 篝火近距循环（3D 定位在篝火处，距离裁剪+最近两堆上限）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> CampfireLoop;
	// 发电机运转循环（3D 定位在机身处，距离裁剪+最近两台上限，
	// 音量/音高随负载，见 RegisterGeneratorLoop）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> GeneratorLoop;
	// 燃烧瓶火焰区持续燃烧循环（3D 定位在火焰区中心，距离裁剪+
	// 最近两处上限，见 RegisterBurnLoop）。与篝火/发电机同为循环
	// 资产故放 Ambient/ 目录（导入表外兜底对 Ambient/ 默认开
	// Looping、SFX/ 默认关，放 SFX 会被导成不循环），归环境音量组。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> MolotovBurnLoop;
	// 锈铃罐落地持续铃声循环（3D 定位在罐子处）：与照明弹燃烧
	// 循环同理放 Ambient/（导入默认开 Looping），但播放不走管理
	// 器循环预算——ALDNoiseDecoy 自带 UAudioComponent 在其 10Hz
	// 拍内管最近 2 罐/距离衰减/发条渐弱/切后台暂停，归音效音量
	// 组（玩家扔的工具声）；本槽供预加载与统一登记，罐子经
	// ResolveSoundAsync 取已载资产（不 LoadSynchronous 卡帧）。
	// 自制程序化，见 Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> NoiseDecoyRingLoop;
	// 酸雨环境循环（2D 播放，雨声+腐蚀滋滋，自制程序化见
	// Content/Audio/LICENSES/SC_AcidRainLoop_SelfMade.txt）：
	// SetAcidRainAmbient 驱动，酸雨期间顶替普通雨/沙尘天气层
	// （不双层叠雨声），归环境音量组，切后台暂停同天气层口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> AcidRainLoop;
	// 寒潮专属风声循环（2D 播放，低频轰鸣+呼啸哨音+深阵风，
	// 自制程序化见 Content/Audio/LICENSES/
	// SC_ColdSnapWindLoop_SelfMade.txt）：SetColdSnapAmbient
	// 驱动，寒潮进行中在同一 WindLoop 声道顶替普通昼/夜风声
	// 资产交叉淡变（不双叠两层风声、不另占声道），归环境
	// 音量组，切后台暂停/回前台恢复同风声口径
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Ambient")
	TSoftObjectPtr<USoundBase> ColdSnapWindLoop;

	// 一次性音效
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> CombatHit;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> Gather;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> PlayerHurt;
	// 盖革计数器单声咔哒（2D，辐射区内按强度间隔重复触发，见 PlayGeigerClick）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> GeigerClick;
	// 投掷出手破空声（燃烧瓶/手雷共用，3D 定位在出手点）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> ThrowWhoosh;
	// 燃烧瓶碎瓶+起火呼啸（3D 定位在落点；持续燃烧走上方
	// MolotovBurnLoop 循环槽，本资产尾部约 1s 火床与循环淡入
	// 重叠衔接，见 Content/Audio/LICENSES）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> MolotovBreak;
	// 土制手雷爆炸（3D 定位在爆点，Explosion 类别：70m 可闻、
	// 高优先级可抢占，见 PlayPipeBombExplosion）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> PipeBombExplosion;
	// 照明弹发射（3D 定位在发射点；自制程序化，见
	// Content/Audio/LICENSES/SC_FlareSFX_SelfMade.txt）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> FlareLaunch;
	// 照明弹开伞点燃（3D 定位在开伞点，高空距离衰减后偏轻，
	// 音量倍率已上调补偿，见 PlayFlareDeploy）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> FlareDeploy;
	// 照明弹熄灭（3D 定位在熄灭点，嘶嘶衰减+余烬噼啪，与燃烧
	// 循环 0.8s 淡出叠播；自制程序化，见
	// Content/Audio/LICENSES/SC_WaterFlareSFX_SelfMade.txt）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> FlareExtinguish;
	// 入水/出水水花（3D 定位在玩家脚下；Water 类别预算，
	// 见 PlayWaterSplash）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> WaterSplash;
	// 涉水划水短声（移动中约 0.45s 一声连播，峰值 -6 dBFS
	// 低电平资产，见 PlayWaterWade）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> WaterWade;
	// 锈铃罐落地哐啷（3D 定位在落点；自制程序化，见
	// Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> NoiseDecoyClatter;
	// 瞭望塔警报警钟三声（3D 定位在塔上警钟处；Alarm 类别：
	// 90m 可闻、每塔节流键 4s、并发 2、高优先级可抢占，见
	// PlayWatchtowerAlarmBell；自制程序化，同上授权文件）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> WatchtowerAlarmBell;
	// 稻草人被撕扯（3D 定位在假人处；Scarecrow 类别：40m 裁剪、
	// 全局节流键 0.9s、并发 2，见 PlayScarecrowTearing）。
	// ⚠️ 资产待配（2027-01-01 稻草人音效批只落槽位+接线，
	// 清单/检索词见同目录 README.md「稻草人三件待配资产」），
	// 未配时静默跳过、不崩不刷日志。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> ScarecrowTearing;
	// 稻草人被撕烂失效（3D 定位在假人处，稻草/布料撕裂+木架
	// 倒塌声；资产待配同上，未配静默）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> ScarecrowTornDown;
	// 稻草人修好恢复引怪（3D 定位在假人处，玩家修理时就在
	// 旁边，位置声足够作确认反馈；资产待配同上，未配静默）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|SFX")
	TSoftObjectPtr<USoundBase> ScarecrowRepaired;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|UI")
	TSoftObjectPtr<USoundBase> UIClick;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|UI")
	TSoftObjectPtr<USoundBase> UIConfirm;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|UI")
	TSoftObjectPtr<USoundBase> UIError;
};

// ============================================================================
// 音频管理器（GameInstanceSubsystem，跨关卡存活）
// 选子系统而非 Actor 的理由：
// - 不用往每个关卡摆 Actor、不用 GameMode 负责生成，任何系统
//   ULDAudioManager::Get(this) 即拿到（与 ULDSaveSubsystem 同口径）；
// - 切后台静音/音量持久化是进程级状态，关卡卸载不该丢；
// - 环境循环跨关卡不重启（回营地/进副本不重新淡入一遍风声）。
// 代价：子系统本身没有 Transform，3D 声音靠 SpawnSoundAtLocation 的
// 坐标参数定位（篝火/战斗都传世界坐标），不需要 Actor 载体。
//
// 手机预算（默认均衡档不烫口径，音频侧同样收紧）：
// - 不开 Tick：只有 0.5s 低频看门狗，且仅在环境循环开着或有篝火/
//   发电机/火焰区登记时才运行（查循环是否播完需重播、近距循环距离
//   裁剪、清理声道表）。
// - 并发声道上限：一次性总上限 12（战斗 6/采集 3/受伤 2/UI 2/盖革 1/爆炸 2/水声 2/警钟 2/稻草人 2），
//   满了丢新声；受伤/UI 这类高优先级可抢占最旧的低优先级声道。
//   循环声道固定最多 8（风+天气/酸雨层+篝火×2+发电机×2+火焰区×2，
//   酸雨层顶替天气层、寒潮风声顶替普通风声资产，均不另占、
//   交叉淡变时短暂 +1）；火焰区循环只在
//   燃烧的约 6s 内占声道。
//   锈铃罐铃声循环由罐子自带组件播（最近 2 罐、热降级时只出
//   声 1 罐），不占此预算，同照明弹燃烧循环口径。
// - 距离裁剪：超 MaxAudibleDistance 直接不播（不占声道、不解码），
//   距离内按距离算音量倍率；篝火只播最近 2 堆、22m 外停。
// - 同类节流：同 ThrottleKey 最小间隔（战斗 80ms/采集 150ms/
//   受伤 350ms/UI 50ms/盖革 50ms/爆炸 150ms/水声 200ms/警钟 4s 每塔/
//   稻草人 0.9s，撕扯全局键、撕烂/修好每座键），连点/多怪同帧命中不叠成爆音
//   也不刷声道；盖革节流兼作多区同拍广播去重（见 GameMode 接线）。
// - 异步加载：软引用一律 StreamableManager 异步加载，绝不
//   LoadSynchronous 卡帧；首次触发资产未载完时一次性音效排队等
//   0.5s 内载完补播、超时丢弃（开局调 PreloadCatalogAsync 可避免）。
//   载完的资产进硬引用缓存防 GC 卸载后反复重载（目录有界，内存可控）。
// - 切后台：停一次性、暂停循环；回前台恢复循环。静默执行不弹窗
//   （与锁帧/热提示默认关口径一致）。武器音效（Combat/LDWeaponBase
//   开火/换弹/空仓）已改走 PlayOneShotAtLocation，统一受预算/静音管辖。
// - 音量分组持久化：主/环境/音效三组写 GameUserSettings.ini
//   [LastDawn] 节（与画质档同文件同节），重启保留；滑杆拖动时
//   传 bPersist=false 只改内存、松手调 SaveVolumes 写一次盘，
//   不高频写闪存。
// ⚠️ 未编译验证（本机无 UE 环境），API 按 UE5.5 写，数值待真机调。
// ============================================================================
UCLASS()
class LASTDAWN_API ULDAudioManager : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	ULDAudioManager();

	static ULDAudioManager* Get(const UObject* WorldContext);

	// ---- 目录与预加载 -----------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	FLDAudioCatalog Catalog;

	// 整体替换目录：停现有循环、清加载缓存，环境开着则按新目录重启
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetCatalog(const FLDAudioCatalog& NewCatalog);
	// 异步预加载整个目录（建议关卡 BeginPlay 后调一次，战斗首声不延迟）；
	// 资产不存在时静默跳过。重复调用无副作用（已载/在载的跳过）。
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void PreloadCatalogAsync();
	// 切后台静音中（自带循环组件的系统如锈铃罐在既有低频拍内
	// 读此值暂停/恢复自己的组件，静默不弹窗；一次性声已由
	// PlayOneShotInternal 内部拦截，不必调用方判）
	UFUNCTION(BlueprintPure, Category = "Audio")
	bool IsSuspended() const { return bSuspended; }
	// 软引用异步解析：已载返回资产指针；未载发起异步加载并返回
	// nullptr（调用方在既有低频拍内重试，载完下一拍即可用），
	// 绝不 LoadSynchronous 卡帧。供自带音频组件的系统取 Catalog
	// 资产（锈铃罐铃声循环）；资产不存在时恒返回 nullptr 静默。
	USoundBase* ResolveSoundAsync(const TSoftObjectPtr<USoundBase>& Sound);

	// ---- 环境氛围（风声昼夜 + 天气层，2D 循环、淡入淡出交叉） ------------
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void StartAmbient(bool bNight);
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void StopAmbient();
	// 昼夜切换（LDDayNightCycle 入夜/天亮时调）：风声交叉淡变，不停播
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void SetAmbientNight(bool bNight);
	// 天气层叠加在风声之上（雨声/沙尘呼啸）；雾无专属层（等同晴）
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void SetWeatherAmbient(ELDAudioWeather Weather);
	// 酸雨层（2027-01-01 酸雨视觉/音效批）：true=酸雨开始，酸雨
	// 循环 2s 淡入并顶替普通雨/沙尘天气层（两层都是雨声，双叠
	// 会糊且多占声道）；false=雨停淡出、天气层按当前天气恢复。
	// 2D 播放不做距离裁剪（同普通雨层口径：酸雨是全图事件、
	// 避雨室内也应听见闷雨声），基准音量 0.85 归环境音量组，
	// 切后台暂停/回前台恢复同天气层。驱动方 GameMode 1s 节拍
	// 同步主角酸雨状态（变化才调，重复调同值无副作用）。
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void SetAcidRainAmbient(bool bActive);
	UFUNCTION(BlueprintPure, Category = "Audio|Ambient")
	bool IsAcidRainAmbientActive() const { return bAcidRainDesired; }
	// 寒潮风声层（2027-01-01 寒潮专属风声批）：true=寒潮开场，
	// 在同一 WindLoop 声道把普通昼/夜风声资产交叉淡变为寒潮
	// 专属风声（低频轰鸣+呼啸哨音+深阵风，见 Catalog 注释）；
	// false=寒潮结束切回昼/夜风声。不双叠两层风声、不另占
	// 声道，基准音量仍走风声口径（寒潮期 GameMode 节拍
	// SetWindIntensity(1.0) 拉满、结束恢复 0.7，与本开关正交：
	// 本开关只换资产、风强只调音量）。2D 播放不做距离裁剪
	// （同普通风声口径），归环境音量组，切后台暂停/回前台
	// 恢复同风声。驱动方寒潮组件开场/结束边沿调用（变化才调，
	// 重复调同值无副作用）；预告期不开（与风强拉满同时机）。
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void SetColdSnapAmbient(bool bActive);
	UFUNCTION(BlueprintPure, Category = "Audio|Ambient")
	bool IsColdSnapAmbientActive() const { return bColdSnapDesired; }
	// 风强 0~1（沙尘暴/高处调大）：只调风声循环音量倍率
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void SetWindIntensity(float Intensity01);
	UFUNCTION(BlueprintPure, Category = "Audio|Ambient")
	bool IsAmbientPlaying() const { return bAmbientDesired; }

	// ---- 篝火近距循环 -----------------------------------------------------
	// 篝火点燃时登记、熄灭/陷落/销毁时注销（ALDCampfire 已接线）。
	// 登记后由 0.5s 看门狗按玩家距离启停：18m 内淡入、22m 外淡出停，
	// 同时最多播最近 2 堆。Actor 销毁会自动清理登记。
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void RegisterCampfireLoop(AActor* CampfireActor);
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void UnregisterCampfireLoop(AActor* CampfireActor);

	// ---- 发电机运转循环 ---------------------------------------------------
	// 发电机开机时登记、停机/没油/销毁时注销（ALDGenerator 已接线，
	// 没油走 SetRunning(false) 同一路径）。登记后由 0.5s 看门狗按
	// 玩家距离启停：28m 内淡入、32m 外淡出停（略超 25m 噪音半径，
	// 听得见才躲得开），同时最多播最近 2 台。Load01=已分配功率/
	// 容量，调音量（0.85~1.2 倍）与音高（0.92~1.08 倍）；负载变化
	// 调 SetGeneratorLoopLoad 更新（未登记时静默忽略）。
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void RegisterGeneratorLoop(AActor* GeneratorActor, float Load01);
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void UnregisterGeneratorLoop(AActor* GeneratorActor);
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void SetGeneratorLoopLoad(AActor* GeneratorActor, float Load01);

	// ---- 燃烧瓶火焰区持续燃烧循环 ---------------------------------------
	// 火焰区点燃时登记、熄火/回池/销毁时注销（ALDThrowable 已接线：
	// IgniteBurnZone 登记，BurnTick 熄火、FinishToPool、EndPlay
	// 注销）。登记后由 0.5s 看门狗按玩家距离启停：20m 内淡入、
	// 24m 外淡出停（迟滞防边界抖动），同时最多播最近 2 处火焰区
	// （多瓶同烧时最近两处足够定位，其余只结算伤害不占声道）。
	// 每处登记时随机音高 0.94~1.06，防两处同循环同相位叠成
	// 机械合唱；归环境音量组，切后台暂停/回前台恢复同发电机口径。
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void RegisterBurnLoop(AActor* BurnActor);
	UFUNCTION(BlueprintCallable, Category = "Audio|Ambient")
	void UnregisterBurnLoop(AActor* BurnActor);

	// ---- 一次性音效 -------------------------------------------------------
	// 通用入口：Sound 为空/资产不存在/超距/被节流/声道满时静默返回 false。
	// ThrottleKey 同类节流键（NAME_None 则用类别默认键）；Volume/Pitch
	// 为调用方倍率，最终音量 = 主×组×Volume×距离衰减。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayOneShotAtLocation(const TSoftObjectPtr<USoundBase>& Sound,
		FVector Location, ELDOneShotKind Kind = ELDOneShotKind::Generic,
		FName ThrottleKey = NAME_None, float VolumeMultiplier = 1.f,
		float PitchMultiplier = 1.f);
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayOneShot2D(const TSoftObjectPtr<USoundBase>& Sound,
		ELDOneShotKind Kind = ELDOneShotKind::Generic,
		FName ThrottleKey = NAME_None, float VolumeMultiplier = 1.f,
		float PitchMultiplier = 1.f);

	// 目录快捷入口（调用方不用碰 Catalog 字段）
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayCombatHit(FVector Location);
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayGather(FVector Location);
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayPlayerHurt();
	// 盖革咔哒一声：IntensityLevel 1~3 只调音量（0.55/0.75/0.95），
	// 频率由辐射区定时器间隔决定（1.0/0.5/0.25s = 1/2/4 声每秒，
	// ALDRadiationZone::GeigerIntervalLevel*）；离区辐射区停表即停声，
	// 切后台走 PlayOneShot2D 的 bSuspended 静音。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayGeigerClick(int32 IntensityLevel);
	// 投掷出手破空（ALDThrowable::Launch 调，定位出手点）：
	// Combat 类别预算、独立节流键 LD_ThrowWhoosh 不与命中声互吃，
	// 音量 0.4（出手反馈不盖战斗声）。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayThrowWhoosh(FVector Location);
	// 燃烧瓶碎瓶起火（ALDThrowable::IgniteBurnZone 调，定位落点）：
	// Combat 类别、独立节流键 LD_MolotovBreak、音量 0.95。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayMolotovBreak(FVector Location);
	// 土制手雷爆炸（ALDThrowable::Explode 调，定位爆点）：
	// Explosion 类别单开的理由——噪音引怪半径 35m，爆炸声须在
	// 战斗声 40m 裁剪外仍可闻（70m），且是玩家关键反馈、声道满
	// 时可抢占低优先级声（同受伤/UI 优先级）；并发上限 2 防叠爆，
	// 节流键 LD_PipeBombExplosion。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayPipeBombExplosion(FVector Location);
	// 照明弹发射（ALDFlare::OnFlareLaunched 调，定位发射点）：
	// Combat 类别、独立节流键 LD_FlareLaunch、音量 0.9。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayFlareLaunch(FVector Location);
	// 照明弹开伞点燃（ALDFlare::OnFlareDeployed 调，定位开伞点）：
	// Combat 类别、独立节流键 LD_FlareDeploy、音量 0.8（开伞点
	// 在约 26m 高空，距离衰减后仍须可闻作反馈）。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayFlareDeploy(FVector Location);
	// 照明弹熄灭（ALDFlare::OnFlareExtinguished 调，定位熄灭点，
	// 接线点见 Docs/WaterFlareAudio.md）：Combat 类别、独立节流键
	// LD_FlareExtinguish、音量 0.7（熄灭是收尾反馈，不盖战斗声；
	// 落地续烧熄灭多在近处，40m 裁剪足够）。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayFlareExtinguish(FVector Location);
	// 入水/出水水花（ALDWaterVolume::OnWaterSplash 入水/出水拍调，
	// 定位玩家位置）：Water 类别（20m 裁剪、并发 2、节流 200ms、
	// 低优先级可被抢占）、独立节流键 LD_WaterSplash。bDeep 深水
	// 音量 0.85、浅水 0.6；出水复用本声传 VolumeScale=0.7 打折
	// （出水水花小于入水）。入水/移动拍的区分靠集成层记状态，
	// 见 Docs/WaterFlareAudio.md。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayWaterSplash(FVector Location, bool bDeep = false,
		float VolumeScale = 1.f);
	// 涉水划水（OnWaterSplash 移动节流拍调，约 0.45s 一声连播）：
	// Water 类别、独立节流键 LD_WaterWade 不与水花互吃；音量
	// 浅 0.35/深 0.5，深水音高 0.92 更闷，另有 Water 类别
	// ±6% 随机音高防连播机械感。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayWaterWade(FVector Location, bool bDeep = false);
	// 锈铃罐落地哐啷（ALDNoiseDecoy::OnLanded 调，定位落点）：
	// Generic 类别（30m 裁剪，罐子在投掷距离内必可闻）、独立
	// 节流键 LD_NoiseDecoyClatter 不与铃声循环互吃、音量 0.9。
	// 持续铃声走 Catalog.NoiseDecoyRingLoop 循环槽+罐子自带
	// 组件，不经一次性预算。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayNoiseDecoyClatter(FVector Location);
	// 瞭望塔警钟（ALDWatchtower::RaiseAlert 调，定位警钟处）：
	// Alarm 类别单开的理由——警戒半径最大 60m，玩家在营地外
	// 也须听见（90m 裁剪、平方衰减），且是营地防御关键反馈、
	// 声道满时可抢占低优先级声（同受伤/UI/爆炸优先级）；
	// TowerKey 按塔传 WatchtowerId 做节流键：同塔 4s 内不重敲
	// （威胁数逐秒递增只刷 Toast 不刷钟声，资产本身三声一轮），
	// 多塔互不吞声、Alarm 并发上限 2 防多塔齐鸣糊成一片。
	// 只在 RaiseAlert 边沿/重播节流内调用（塔内 1Hz 扫描管
	// 边沿判定，本函数不再叠加常驻检查）。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayWatchtowerAlarmBell(FVector Location, FName TowerKey);
	// 稻草人被撕扯（ALDScarecrow 1Hz 扫描在撕扯数>0 时节流
	// 调用，定位假人处）：Scarecrow 类别单开的理由——稻草人
	// 放在营地外围、玩家多在营地内，撕扯声须在通用声 30m
	// 裁剪外仍可闻（40m 同战斗声、平方衰减），且是防御设施
	// 正在承伤的关键反馈、优先级 2 可抢占战斗/水声（低于
	// 受伤/UI/爆炸/警钟，不盖玩家自身反馈）。节流双层：
	// 调用方单座 2.5s 一声（见 ALDScarecrow::
	// TearingSoundIntervalSeconds），本函数用全局节流键
	// LD_ScarecrowTearing + 类别 0.9s 节流，多座同时被撕时
	// 全图至多约每 0.9s 一声撕扯、不叠成合唱（先到先播，
	// 距离衰减让近座自然更响）。TearingCount 只调音量
	// （1 只 0.55、每多 1 只 +0.08、封顶 0.79），音高随机
	// 0.92~1.08 防同一采样连播机械感。资产待配、缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayScarecrowTearing(FVector Location, int32 TearingCount = 1);
	// 稻草人被撕烂失效（ALDScarecrow 破损翻转时调，定位假人
	// 处，与撕烂 Toast 同事件）：Scarecrow 类别、音量 0.95。
	// ScarecrowKey 按座传 ScarecrowId 做节流键：同座 0.9s 内
	// 不重播（防翻转重复触发），多座互不吞声、类别并发
	// 上限 2 防多座同刻撕烂糊成一片。资产待配、缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayScarecrowTornDown(FVector Location, FName ScarecrowKey);
	// 稻草人修好恢复引怪（ALDScarecrow 破损翻转回完好时调，
	// 定位假人处；玩家修理时就在旁边，位置声即确认反馈，
	// 不另走 2D UI 声）：Scarecrow 类别、音量 0.8、音高
	// 不随机（确认音要稳）。节流键同撕烂口径按座传。
	// 资产待配、缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|SFX")
	bool PlayScarecrowRepaired(FVector Location, FName ScarecrowKey);
	UFUNCTION(BlueprintCallable, Category = "Audio|UI")
	bool PlayUIClick();
	UFUNCTION(BlueprintCallable, Category = "Audio|UI")
	bool PlayUIConfirm();
	// UI 错误反馈：只在「玩家刚执行的操作明确失败」处调（空槽点选/
	// 空槽拖拽/无效拖放落点、已选当前画质档、不可逆抉择重复点击、
	// 设置面板创建失败），替代该操作的成功音、不与之叠播；不要接进
	// CanCraft/CanPlace 等查询函数（为刷显示状态而调用会误报），
	// 制作/建造 UI 落地后在点击失败提示处调本函数。资产缺失静默。
	UFUNCTION(BlueprintCallable, Category = "Audio|UI")
	bool PlayUIError();

	// ---- 音量分组 ---------------------------------------------------------
	// Value 钳 0~1 立即生效（含正在播的循环）；bPersist=true 时顺带写盘。
	UFUNCTION(BlueprintCallable, Category = "Audio|Volume")
	void SetGroupVolume(ELDAudioVolumeGroup Group, float Value, bool bPersist = true);
	UFUNCTION(BlueprintPure, Category = "Audio|Volume")
	float GetGroupVolume(ELDAudioVolumeGroup Group) const;
	// 把当前三组音量写 GameUserSettings.ini（滑杆松手时调；值没变不写盘）
	UFUNCTION(BlueprintCallable, Category = "Audio|Volume")
	void SaveVolumes();
	UFUNCTION(BlueprintCallable, Category = "Audio|Volume")
	void ResetVolumesToDefault();

	// ---- 预算参数（编辑器可调，默认值即手机预算口径） ---------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "1", ClampMax = "32"))
	int32 MaxConcurrentOneShots = 12;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float CombatMaxAudibleDistance = 4000.f; // cm，40m 外战斗声不播
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float GatherMaxAudibleDistance = 2500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float GenericMaxAudibleDistance = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float ExplosionMaxAudibleDistance = 7000.f; // cm，爆炸 70m 外不播
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float WaterMaxAudibleDistance = 2000.f; // cm，水花/涉水 20m 外不播（只播玩家自身，定位近听者）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float AlarmMaxAudibleDistance = 9000.f; // cm，警钟 90m 外不播（警戒半径最大 60m，玩家在营地外也须听见）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float ScarecrowMaxAudibleDistance = 4000.f; // cm，稻草人撕扯/撕烂/修好 40m 外不播（同战斗声；假人在营地外围、玩家在营地内须可闻，再远纯耗声道）
	// true=管理器按距离算衰减倍率（资产别再带 Attenuation，见目录注释）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget")
	bool bManualDistanceFalloff = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float AmbientFadeSeconds = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float CampfireFadeSeconds = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float GeneratorFadeSeconds = 0.8f;
	// 火焰区循环淡入/淡出：0.5s（碎瓶声盖住淡入攻击，熄火不硬切）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio|Budget",
		meta = (ClampMin = "0.0"))
	float BurnLoopFadeSeconds = 0.5f;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	// 循环声道状态（风/天气/篝火共用）：Desired=想要它响，
	// Component 弱引用防野指针，BaseVolume=不含分组倍率的基准音量。
	struct FLoopState
	{
		TWeakObjectPtr<UAudioComponent> Component;
		FString CurrentPathKey; // 当前在播资产（昼夜换资产靠它判定）
		float BaseVolume = 1.f;
		double StartSeconds = 0.0;
	};
	struct FCampfireLoopState
	{
		TWeakObjectPtr<AActor> Actor;
		FLoopState Loop;
	};
	struct FGeneratorLoopState
	{
		TWeakObjectPtr<AActor> Actor;
		FLoopState Loop;
		float Load01 = 0.f;
	};
	struct FBurnLoopState
	{
		TWeakObjectPtr<AActor> Actor;
		FLoopState Loop;
		float Pitch = 1.f; // 登记时随机，见 RegisterBurnLoop
	};
	struct FActiveOneShot
	{
		TWeakObjectPtr<UAudioComponent> Component;
		ELDOneShotKind Kind = ELDOneShotKind::Generic;
		double StartSeconds = 0.0;
	};
	// 资产未载完时排队的一次性音效（载完且未过期才补播）
	struct FPendingOneShot
	{
		FString PathKey;
		bool bIs2D = false;
		FVector Location = FVector::ZeroVector;
		ELDOneShotKind Kind = ELDOneShotKind::Generic;
		float VolumeMultiplier = 1.f;
		float PitchMultiplier = 1.f;
		double RequestSeconds = 0.0;
	};

	// 音量（Initialize 时从 ini 读，默认值见 cpp）
	float MasterVolume = 1.f;
	float AmbientVolume = 0.8f;
	float SFXVolume = 1.f;

	bool bAmbientDesired = false;
	bool bAmbientNight = false;
	bool bAcidRainDesired = false; // 酸雨层期望状态（顶替天气层）
	bool bColdSnapDesired = false; // 寒潮风声期望状态（顶替普通风声资产）
	ELDAudioWeather CurrentWeather = ELDAudioWeather::Clear;
	float WindIntensity = 0.7f;
	bool bSuspended = false; // 切后台静音中

	FLoopState WindLoop;
	FLoopState WeatherLoop;
	FLoopState AcidRainLoopState;
	TMap<FName, FCampfireLoopState> CampfireLoops;
	TMap<FName, FGeneratorLoopState> GeneratorLoops;
	TMap<FName, FBurnLoopState> BurnLoops;
	TArray<FActiveOneShot> ActiveOneShots;
	TArray<FPendingOneShot> PendingOneShots;
	TMap<FName, double> LastPlaySecondsByKey;

	// 已加载资产硬引用缓存（键=软路径字符串）+ 在载路径集合；
	// UPROPERTY 保证 GC 看得见，不会被卸载后反复异步重载。
	UPROPERTY()
	TMap<FString, TObjectPtr<USoundBase>> LoadedSoundCache;
	TSet<FString> LoadingPaths;
	// 已确认不存在的资产路径：不再反复发起加载（换目录时清空重判）
	TSet<FString> FailedPaths;
	TArray<TSharedPtr<struct FStreamableHandle>> ActiveLoadHandles;

	FTimerHandle WatchdogTimer;
	FDelegateHandle BackgroundDelegateHandle;
	FDelegateHandle ForegroundDelegateHandle;

	// 资产解析：已载返回指针；未载发起异步加载并返回 nullptr（静默）。
	// 空软引用直接返回 nullptr，不发起加载。
	USoundBase* ResolveOrRequestLoad(const TSoftObjectPtr<USoundBase>& Sound);
	void RequestLoad(const FSoftObjectPath& Path);
	void OnSoundLoaded(FString PathKey);

	bool PlayOneShotInternal(const TSoftObjectPtr<USoundBase>& Sound, bool bIs2D,
		FVector Location, ELDOneShotKind Kind, FName ThrottleKey,
		float VolumeMultiplier, float PitchMultiplier);
	bool PlayResolvedOneShot(USoundBase* Sound, bool bIs2D, FVector Location,
		ELDOneShotKind Kind, float VolumeMultiplier, float PitchMultiplier);
	// 声道预算：类别上限+总上限，高优先级可抢占最旧低优先级（见 cpp）
	bool AcquireVoiceSlot(ELDOneShotKind Kind);
	void PruneActiveOneShots();
	float EffectiveVolume(ELDAudioVolumeGroup Group, float BaseVolume) const;
	float MaxAudibleDistanceFor(ELDOneShotKind Kind) const;
	bool GetListenerLocation(FVector& OutLocation) const;

	void RefreshAmbientLoops();
	void StartLoop2D(FLoopState& Loop, const TSoftObjectPtr<USoundBase>& Sound,
		float BaseVolume);
	void StopLoop(FLoopState& Loop, float FadeSeconds);
	void ApplyLoopVolumes();
	void UpdateCampfireLoops();
	void UpdateGeneratorLoops();
	void UpdateBurnLoops();
	void EnsureWatchdog();
	void StopWatchdogIfIdle();
	void OnWatchdog();

	void LoadVolumes();
	void OnApplicationWillEnterBackground();
	void OnApplicationHasEnteredForeground();
};
