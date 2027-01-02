#include "LDInfectedCharacter.h"
#include "LDSurvivalComponent.h"
#include "LDInfectedAIController.h"
#include "LDPlayerCharacter.h"
#include "Combat/LDDamageReceiverComponent.h"
#include "Combat/LDInfectedSpeciesComponent.h"
#include "Combat/LDBossCharacter.h"
#include "Systems/LDQuestComponent.h"
#include "Systems/LDDifficultySettings.h"
#include "Systems/LDDogGearComponent.h" // 犬背心减伤（普攻直扣路径）
#include "Systems/LDAchievementComponent.h"
#include "Systems/LDCodexComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h" // Interact 传空时取玩家 Pawn 算距离

DEFINE_LOG_CATEGORY_STATIC(LogLDInfected, Log, All);

ALDInfectedCharacter::ALDInfectedCharacter()
{
	Survival = CreateDefaultSubobject<ULDSurvivalComponent>(TEXT("Survival"));
	Survival->MaxHealth = 80.f;
	Survival->Health = 80.f;
	// 受击组件挂 C++（理由见头文件）：武器/投射物命中走受击结算，
	// 不再落到生存组件直扣兜底；掉落表默认空，种类灌入时填。
	DamageReceiver = CreateDefaultSubobject<ULDDamageReceiverComponent>(TEXT("DamageReceiver"));
	AIControllerClass = ALDInfectedAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	GetCharacterMovement()->MaxWalkSpeed = 380.f;
}

void ALDInfectedCharacter::BeginPlay()
{
	Super::BeginPlay();
	// 防重复受击组件守卫：C++ 构造已挂 DamageReceiver（见构造函数），
	// 蓝图子类若再手动 Add Component 同类组件（或装配脚本误加），
	// 会出现两个 ULDDamageReceiverComponent。危害：FindComponentByClass
	// 取到哪一个不确定，种类灌入的弱点/抗性/掉落可能写进 A、武器命中
	// 结算走 B，配置像没生效；若蓝图事件/技能对两个组件都调
	// ApplyDamageInfo，还会双倍扣血、双份掉落与死亡广播，任务击杀
	// 虽有 bKillReported 兜底只报一次，伤害与掉落没有这层保护。
	// 处理：只保留 C++ 成员 DamageReceiver 指向的那一个（成员为空时
	// 保留找到的第一个并回填成员），其余直接 DestroyComponent 并
	// 打 Error 日志——只 Deactivate/SetActive(false) 不够，禁用后
	// FindComponentByClass 仍能找到、ApplyDamageInfo 仍可被直调。
	// 被销毁组件上的蓝图配置（掉落表/抗性等）会丢失，须按
	// Docs/InfectedBlueprints.md 把配置迁到原生 DamageReceiver 上
	// 并删掉蓝图里多余的组件，本守卫只是运行时兜底、不替代修蓝图。
	{
		TArray<ULDDamageReceiverComponent*> Receivers;
		GetComponents<ULDDamageReceiverComponent>(Receivers);
		if (Receivers.Num() > 1)
		{
			ULDDamageReceiverComponent* Keep =
				(DamageReceiver && Receivers.Contains(DamageReceiver))
					? DamageReceiver
					: Receivers[0];
			DamageReceiver = Keep;
			for (ULDDamageReceiverComponent* Extra : Receivers)
			{
				if (Extra && Extra != Keep)
				{
					UE_LOG(LogLDInfected, Error,
						TEXT("感染者 %s 有重复 DamageReceiver 组件 %s，已销毁多余组件，只保留原生 %s；请在蓝图子类删除手动添加的同类组件（见 Docs/InfectedBlueprints.md）"),
						*GetName(), *Extra->GetName(), *Keep->GetName());
					Extra->DestroyComponent();
				}
			}
		}
		else if (!DamageReceiver && Receivers.Num() == 1)
		{
			// 成员指针异常为空但组件在：回填，保证 SpawnDirector 等
			// 走成员指针的路径与 FindComponentByClass 路径指向同一个。
			DamageReceiver = Receivers[0];
		}
	}
	// 死亡事件只绑生存组件一条路：受击组件扣血转发到生存组件，
	// 空手/环境直扣也走它，OnDeath 一条命只广播一次（bDeathFired），
	// 不再叠绑受击组件 OnCombatDeath，防两条路重复报任务击杀。
	// bDeathBound 防池复用时 BeginPlay 不重跑也无妨、重跑不重复绑。
	if (Survival && !bDeathBound)
	{
		Survival->OnDeath.AddDynamic(this, &ALDInfectedCharacter::HandleSurvivalDeath);
		bDeathBound = true;
	}
	// 精英只认血月夜新刷出：关卡预置怪 BeginPlay 恒非精英
	// （蓝图默认值误填 bIsElite 也在此清掉）。池复用不重跑
	// BeginPlay，复用路径靠刷怪方每条命调 SetEliteForNewLife
	// + 健康重置的残留清理（见头文件契约）
	if (bIsElite)
	{
		bIsElite = false;
		ClearElitePresentation();
	}
	bEliteDecisionPending = false;
	// 关卡预置怪恒存活开局：清尸体搜刮状态并确保胶囊/移动为
	// 存活口径（蓝图默认值误改碰撞时在此拉回）
	ResetCorpseLootForNewLife();
	// 难度血量倍率：预置怪/新刷怪在 BeginPlay 按基准缩放（保
	// 血量比例不回满，见头文件）。池复用不重跑 BeginPlay，
	// 复用路径由刷怪方调 ResetHealthForNewLife 按当时难度重定；
	// Boss 随后 ResetForRaid 以数据表基准覆盖此处结果，种类
	// 灌入同理，均是绝对赋值不叠乘。
	ApplyDifficultyHealthScaling(/*bRestoreFullHealth=*/false);
}

void ALDInfectedCharacter::ApplyBaseMaxHealthForNewLife(float InBaseMaxHealth)
{
	BaseMaxHealth = FMath::Max(InBaseMaxHealth, 1.f);
	ApplyDifficultyHealthScaling(/*bRestoreFullHealth=*/true);
}

void ALDInfectedCharacter::ResetHealthForNewLife()
{
	ApplyDifficultyHealthScaling(/*bRestoreFullHealth=*/true);
}

void ALDInfectedCharacter::SetEliteForNewLife(bool bElite)
{
	// Boss 永不精英：Boss 血量/技能自有阶段表，叠精英倍率会
	// 破坏阶段阈值口径；刷怪类误填 Boss 蓝图时在此兜底
	const bool bNewElite = bElite && !IsA<ALDBossCharacter>();
	const bool bWasElite = bIsElite;
	bIsElite = bNewElite;
	bEliteDecisionPending = true; // 本条命已决定，健康重置消费
	if (bNewElite)
	{
		// 从非精英转入时当前体型/掉落表即基准；已是精英（池
		// 中精英再次被选为精英）沿用旧快照，不叠乘
		ApplyElitePresentation(/*bBaseIsFresh=*/!bWasElite);
	}
	else if (bWasElite)
	{
		ClearElitePresentation();
	}
	// 非精英->非精英：体型/掉落归种类/BP 权威，不触碰
}

void ALDInfectedCharacter::ReapplyEliteAfterSpeciesData()
{
	if (bIsElite)
	{
		// 种类刚覆写体型/掉落表为新基准：重拍快照后重挂精英
		// 表现，并续上精英决定（种类灌入内的健康重置可能已
		// 消费决定，刷怪方随后的 ResetHealthForNewLife 不应
		// 把本条命的精英误清为池残留）
		ApplyElitePresentation(/*bBaseIsFresh=*/true);
		bEliteDecisionPending = true;
	}
	else
	{
		// 非精英：只刷新基准快照（供日后转精英/还原对齐新
		// 种类），不改当前表现
		BaseActorScale = GetActorScale3D();
		bBaseActorScaleCaptured = true;
		if (DamageReceiver)
		{
			BaseLootTable = DamageReceiver->LootTable;
			bBaseLootTableCaptured = true;
		}
	}
}

void ALDInfectedCharacter::ApplyElitePresentation(bool bBaseIsFresh)
{
	if (bBaseIsFresh || !bBaseActorScaleCaptured)
	{
		BaseActorScale = GetActorScale3D();
		bBaseActorScaleCaptured = true;
	}
	// 体型略大：基准 ×1.15 绝对赋值，重复挂不叠乘。胶囊随
	// Actor 缩放一并变大（攻击距离按中心距判定，精英贴身
	// 距离略增属预期）
	SetActorScale3D(BaseActorScale * FMath::Max(EliteScaleMultiplier, 1.f));

	// 掉落更丰厚：基准表每条数量向上取整 ×1.5、概率 +25
	// 个百分点（封顶 100%），再加两条精英保底/加奖。基准表
	// 为空（导演刷的普通怪默认无掉落表）时只剩加奖两条，
	// 精英仍比普通怪多掉。LootDropClass 未配时受击组件
	// SpawnLoot 整体跳过，属蓝图装配口径、非此处能补
	if (DamageReceiver)
	{
		if (bBaseIsFresh || !bBaseLootTableCaptured)
		{
			BaseLootTable = DamageReceiver->LootTable;
			bBaseLootTableCaptured = true;
		}
		TArray<FLDLootEntry> EliteLoot = BaseLootTable;
		for (FLDLootEntry& Entry : EliteLoot)
		{
			Entry.MinAmount = FMath::Max(Entry.MinAmount,
				FMath::CeilToInt(Entry.MinAmount * 1.5f));
			Entry.MaxAmount = FMath::Max(Entry.MinAmount,
				FMath::CeilToInt(Entry.MaxAmount * 1.5f));
			Entry.Chance = FMath::Clamp(Entry.Chance + 0.25f, 0.f, 1.f);
		}
		FLDLootEntry ScrapBonus;
		ScrapBonus.ResourceName = TEXT("Scrap");
		ScrapBonus.MinAmount = 3;
		ScrapBonus.MaxAmount = 5;
		ScrapBonus.Chance = 1.f;
		EliteLoot.Add(ScrapBonus);
		FLDLootEntry CoinBonus;
		CoinBonus.ResourceName = TEXT("OldCoin");
		CoinBonus.MinAmount = 1;
		CoinBonus.MaxAmount = 2;
		CoinBonus.Chance = 0.6f;
		EliteLoot.Add(CoinBonus);
		DamageReceiver->LootTable = EliteLoot;
	}

	// 锈红染色：逐材质槽建 MID 写颜色参数（Color/BaseColor/
	// Tint 三名同写，与掉落物/动物染色同口径；母材质无同名
	// 参数时写入无副作用，染色不生效——此时靠体型+发光眼
	// 辨识，编辑器换带 Tint 参数的末世母材质后自动生效）。
	// 原材质逐槽快照，卸精英时精确恢复，不猜参数原值
	if (USkeletalMeshComponent* Mesh = GetMesh())
	{
		if (!bEliteTintApplied)
		{
			EliteOriginalMaterials.Reset();
			const int32 NumMaterials = Mesh->GetNumMaterials();
			for (int32 i = 0; i < NumMaterials; ++i)
			{
				EliteOriginalMaterials.Add(Mesh->GetMaterial(i));
				if (UMaterialInstanceDynamic* Mid =
					Mesh->CreateDynamicMaterialInstance(i))
				{
					const FLinearColor RustRed(0.42f, 0.10f, 0.06f, 1.f);
					Mid->SetVectorParameterValue(TEXT("Color"), RustRed);
					Mid->SetVectorParameterValue(TEXT("BaseColor"), RustRed);
					Mid->SetVectorParameterValue(TEXT("Tint"), RustRed);
					Mid->SetVectorParameterValue(TEXT("EmissiveColor"),
						FLinearColor(0.35f, 0.03f, 0.02f, 1.f));
				}
			}
			bEliteTintApplied = true;
		}
	}

	EnsureEliteEyeComponents();
	if (EliteEyeLeft) EliteEyeLeft->SetVisibility(true);
	if (EliteEyeRight) EliteEyeRight->SetVisibility(true);
}

void ALDInfectedCharacter::ClearElitePresentation()
{
	// 逐项恢复快照原值（池复用下一条命与普通怪无异）
	if (bBaseActorScaleCaptured)
	{
		SetActorScale3D(BaseActorScale);
	}
	if (DamageReceiver && bBaseLootTableCaptured)
	{
		DamageReceiver->LootTable = BaseLootTable;
	}
	if (bEliteTintApplied)
	{
		if (USkeletalMeshComponent* Mesh = GetMesh())
		{
			const int32 NumMaterials = FMath::Min(
				Mesh->GetNumMaterials(), EliteOriginalMaterials.Num());
			for (int32 i = 0; i < NumMaterials; ++i)
			{
				Mesh->SetMaterial(i, EliteOriginalMaterials[i]);
			}
		}
		EliteOriginalMaterials.Reset();
		bEliteTintApplied = false;
	}
	if (EliteEyeLeft) EliteEyeLeft->SetVisibility(false);
	if (EliteEyeRight) EliteEyeRight->SetVisibility(false);
}

void ALDInfectedCharacter::EnsureEliteEyeComponents()
{
	if (EliteEyeLeft && EliteEyeRight)
	{
		return; // 已建过：池复用只切显隐，不重复建件
	}
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!Capsule)
	{
		return;
	}
	// 引擎 Sphere（100cm 直径）缩到约 4.5cm + BasicShapeMaterial
	// HDR 红（与激光指示器同口径，靠后期 Bloom 发光，不加
	// 光源）；资产缺失静默跳过，精英仍靠体型/染色辨识
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(
		nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Sphere || !BaseMaterial)
	{
		return;
	}
	// 眼位按胶囊估：头部近胶囊顶、面部朝 +X（Character 前向）。
	// 不挂头骨（骨骼名随模型包不一），动画摆动时眼位与头有
	// 小幅相对漂移，编辑器实测后可按正式模型微调此处偏移
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	auto MakeEye = [this, Capsule, Sphere, BaseMaterial, HalfHeight](
		const TCHAR* Name, float SideY) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Eye = NewObject<UStaticMeshComponent>(
			this, MakeUniqueObjectName(this,
				UStaticMeshComponent::StaticClass(), Name));
		Eye->SetMobility(EComponentMobility::Movable);
		Eye->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Eye->SetGenerateOverlapEvents(false);
		Eye->SetCastShadow(false);
		Eye->bReceivesDecals = false;
		Eye->SetStaticMesh(Sphere);
		Eye->RegisterComponent();
		Eye->AttachToComponent(Capsule,
			FAttachmentTransformRules::KeepRelativeTransform);
		Eye->SetRelativeLocation(FVector(14.f, SideY, HalfHeight - 16.f));
		Eye->SetRelativeScale3D(FVector(0.045f));
		if (UMaterialInstanceDynamic* Mid =
			Eye->CreateDynamicMaterialInstance(0, BaseMaterial))
		{
			const FLinearColor GlowRed(4.f, 0.15f, 0.10f, 1.f);
			Mid->SetVectorParameterValue(TEXT("Color"), GlowRed);
			Mid->SetVectorParameterValue(TEXT("BaseColor"), GlowRed);
			Mid->SetVectorParameterValue(TEXT("EmissiveColor"), GlowRed);
		}
		Eye->SetVisibility(false);
		return Eye;
	};
	if (!EliteEyeLeft) EliteEyeLeft = MakeEye(TEXT("EliteEyeLeft"), -8.f);
	if (!EliteEyeRight) EliteEyeRight = MakeEye(TEXT("EliteEyeRight"), 8.f);
}

void ALDInfectedCharacter::ApplyDifficultyHealthScaling(bool bRestoreFullHealth)
{
	if (bRestoreFullHealth)
	{
		// 新一条命的精英决定结算（防池残留，契约见头文件）：
		// 刷怪方本条命调过 SetEliteForNewLife 则消费决定、保留
		// 其结果；没调过（如未来新增刷怪路径漏调）且上一条
		// 命是精英，则在此清掉标记与表现，本条命按普通怪打，
		// 不让精英残留进非血月夜/未选种路径
		if (bEliteDecisionPending)
		{
			bEliteDecisionPending = false;
		}
		else if (bIsElite)
		{
			bIsElite = false;
			ClearElitePresentation();
		}
	}
	if (bRestoreFullHealth)
	{
		// 新一条命：上一条命的尸体战利品/窗口/尸体碰撞必须清掉，
		// 否则池复用的活怪带着可搜刮窗口、胶囊还是 QueryOnly
		ResetCorpseLootForNewLife();
	}
	if (!Survival)
	{
		return;
	}
	if (BaseMaxHealth <= 0.f)
	{
		// 首次捕获基准：此刻 MaxHealth 是构造/BP 默认值、尚未
		// 经任何缩放（缩放只经本函数且必先有基准），捕获即
		// 未缩放真值；钳下限防 BP 误填 0 把怪刷成一碰就死。
		BaseMaxHealth = FMath::Max(Survival->MaxHealth, 1.f);
	}
	const float OldMaxHealth = Survival->MaxHealth;
	const float DifficultyMultiplier =
		FMath::Max(ULDDifficultySettings::GetInfectedHealthMultiplier(), 0.01f);
	const float EliteMultiplier = bIsElite
		? FMath::Max(EliteHealthMultiplier, 1.f) : 1.f;
	// 绝对赋值，乘序写死：种类/构造基准 × 难度倍率 × 精英
	// 倍率（×2.2）。不乘当前 MaxHealth：重复调用、池复用、
	// 切难度后复用都只按基准重算，永不叠乘。非精英且标准档
	// 时两倍率皆 1.0，MaxHealth 与接入前逐值相等。
	Survival->MaxHealth = BaseMaxHealth * DifficultyMultiplier * EliteMultiplier;
	if (bRestoreFullHealth)
	{
		Survival->RestoreFull();
	}
	else if (OldMaxHealth > 0.f)
	{
		// 保比例：预置残血怪缩放后仍是同等残血，不被回满。
		Survival->Health = FMath::Clamp(
			Survival->Health * Survival->MaxHealth / OldMaxHealth,
			0.f, Survival->MaxHealth);
	}
}

void ALDInfectedCharacter::TryAttack(AActor* Target)
{
	// 池中隐藏/已死不攻击（防回收漏关 AI 时隐形伤害）。
	if (!Target || IsHidden()
		|| (Survival && !Survival->IsAlive())) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastAttackTime < AttackCooldown) return;
	if (FVector::Dist(GetActorLocation(), Target->GetActorLocation()) > AttackRange) return;
	LastAttackTime = Now;
	if (ULDSurvivalComponent* TargetSurvival = Target->FindComponentByClass<ULDSurvivalComponent>())
	{
		// 带来源直扣：玩家被普攻打死时死因写感染者种类（Boss 普攻
		// 同走此处，InfectedDisplayName 对 Boss 返回首领级感染者）。
		// 路由不变（仍不经受击组件），玩家受伤声由生存组件播。
		const bool bIsBoss = IsA<ALDBossCharacter>();
		// 乘序：种类基础伤害 × 精英倍率（×1.4，非精英 1.0）
		// × 难度倍率。难度只认玩家目标（打 NPC/同伴不吃难度，
		// 精英倍率对所有目标生效）；普攻直扣不经受击组件，在此
		// 补齐两倍率，与受击组件路径口径一致。标准档非精英
		// 时恒等，数值与接入前逐值相等。
		float FinalDamage = AttackDamage * GetEliteDamageMultiplier()
			* (Cast<ALDPlayerCharacter>(Target)
				? ULDDifficultySettings::GetInfectedDamageMultiplier()
				: 1.f);
		// 犬背心减伤：普攻直扣 Survival 不经受击组件，目标带
		// 犬装备组件（伙伴犬）时在此折算+损耗耐久，与受击
		// 组件路径同口径，否则背心挡不住感染者普攻
		ULDDogGearComponent* DogGear =
			Target->FindComponentByClass<ULDDogGearComponent>();
		const float PreVestDamage = FinalDamage;
		if (DogGear)
		{
			FinalDamage = DogGear->MitigateDogDamage(FinalDamage);
		}
		// 死因来源：Boss/血月精英/普通感染者三档区分（Boss 永不
		// 精英，互斥）；明细由 InfectedDisplayName 带精英前缀。
		TargetSurvival->ApplyDamageFromSource(FinalDamage,
			/*bAudibleHurt=*/true,
			bIsBoss ? ELDDamageSource::Boss
				: (bIsElite ? ELDDamageSource::EliteInfected
					: ELDDamageSource::Infected),
			ULDDamageReceiverComponent::InfectedDisplayName(this));
		if (DogGear)
		{
			DogGear->ApplyHitDurabilityLoss(PreVestDamage);
		}
	}
}

void ALDInfectedCharacter::NoteDamageInstigator(AActor* Instigator)
{
	ALDPlayerCharacter* Player = Cast<ALDPlayerCharacter>(Instigator);
	if (!Player) return; // NPC/环境伤害不更新也不清除玩家参与记录
	// 存活状态下挨玩家打 = 正在进行的一条命：重新武装已报标记。
	// 池复用路径若漏调 ResetKillTrackingForPool，上一条命的
	// bKillReported 也会在新命第一次挨玩家打时清掉；尸体状态
	// （血量归零）挨打不武装，防对尸体补刀把死亡再报一次。
	if (Survival && Survival->IsAlive())
	{
		bKillReported = false;
		// 同理清上一条命尸体状态（漏重置的池复用兜底）：存活
		// 个体不该带可搜刮窗口/尸体碰撞
		if (bCorpseLootRolledForLife || bCorpseLootWindowOpen)
		{
			ResetCorpseLootForNewLife();
		}
	}
	ParticipatingPlayer = Player;
	LastPlayerDamageTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

void ALDInfectedCharacter::ResetKillTrackingForPool()
{
	ParticipatingPlayer.Reset();
	LastPlayerDamageTime = -100000.f;
	bKillReported = false;
	ResetCorpseLootForNewLife();
}

void ALDInfectedCharacter::HandleSurvivalDeath()
{
	// 尸体搜刮开窗与玩家参与判定无关：NPC/环境击杀的尸体也
	// 可搜，故在 bKillReported/参与窗口判定之前先开窗（内部
	// bCorpseLootRolledForLife 保证一条命只掷一次）
	BeginCorpseLootWindow();
	if (bKillReported) return;
	// 先置位再判定：无论这次算不算玩家击杀，这条命的死亡只处理一次，
	// 池回收/尸体超时/读档恢复都不会再触发本函数重复计数。
	bKillReported = true;
	ALDPlayerCharacter* Player = ParticipatingPlayer.Get();
	if (!Player) return; // 纯 NPC/环境击杀
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Now - LastPlayerDamageTime > ParticipationWindowSeconds) return;
	if (Player->Quest) Player->Quest->NotifyKilled(GetQuestTypeName());
	// 成就「首杀/累计 50 杀」与任务击杀同调用点并列（参与窗口
	// 与防重复口径完全一致，不另判）
	if (Player->Achievement) Player->Achievement->NotifyKilled(GetQuestTypeName());
	// 图鉴感染者条目与任务/成就击杀同调用点并列：按物种组件
	// 枚举显式映射 SourceId（不拿 GetQuestTypeName 直接映射——
	// 那是任务口径名，Boss 时返回 "Boss"、无物种组件时回退
	// "Common"，与图鉴条目来源不是同一套口径）。无物种组件
	// 按普通感染者；Boss 本体跳过此处（其物种组件多为 Common
	// 会误解锁普通条目），首领条目走 OnBossDefeated（HUD 绑，
	// 见 LDTouchHUDWidget::RefreshBossHealthBinding）。
	if (Player->Codex && !IsA<ALDBossCharacter>())
	{
		FName CodexSourceId = TEXT("Common");
		if (const ULDInfectedSpeciesComponent* Species =
			FindComponentByClass<ULDInfectedSpeciesComponent>())
		{
			switch (Species->GetSpecies())
			{
			case ELDInfectedSpecies::Runner:       CodexSourceId = TEXT("Runner"); break;
			case ELDInfectedSpecies::Tank:         CodexSourceId = TEXT("Tank"); break;
			case ELDInfectedSpecies::Spitter:      CodexSourceId = TEXT("Spitter"); break;
			case ELDInfectedSpecies::NightStalker: CodexSourceId = TEXT("NightStalker"); break;
			case ELDInfectedSpecies::Common:
			default:                              CodexSourceId = TEXT("Common"); break;
			}
		}
		Player->Codex->UnlockBySource(ELDCodexCategory::Infected, CodexSourceId);
	}
}

FName ALDInfectedCharacter::GetQuestTypeName() const
{
	if (IsA<ALDBossCharacter>()) return TEXT("Boss");
	if (const ULDInfectedSpeciesComponent* Species =
			FindComponentByClass<ULDInfectedSpeciesComponent>())
	{
		switch (Species->GetSpecies())
		{
		case ELDInfectedSpecies::Runner:       return TEXT("Runner");
		case ELDInfectedSpecies::Tank:         return TEXT("Tank");
		case ELDInfectedSpecies::Spitter:      return TEXT("Spitter");
		case ELDInfectedSpecies::NightStalker: return TEXT("NightStalker");
		case ELDInfectedSpecies::Common:
		default:                               return TEXT("Common");
		}
	}
	return TEXT("Common");
}

// ============================================================================
// 尸体搜刮（口径见头文件）：无 Tick，窗口超时走一次性定时器；
// 死亡时胶囊切 QueryOnly 只挡 Visibility（Interact 射线仍命中、
// 玩家可走过尸体不被挡路），新一条命恢复 Pawn 配置。
// ============================================================================

void ALDInfectedCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CorpseLootTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void ALDInfectedCharacter::BeginCorpseLootWindow()
{
	if (bCorpseLootRolledForLife) return; // 一条命只掷一次
	bCorpseLootRolledForLife = true;
	bCorpseLootTaken = false;
	bCorpseLootExpired = false;
	RemainingCorpseLoot = RollCorpseLoot();
	// 尸体不挡路、不再移动；发光眼熄灭（死了还亮眼像活的）
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
		Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->DisableMovement();
	}
	if (EliteEyeLeft) EliteEyeLeft->SetVisibility(false);
	if (EliteEyeRight) EliteEyeRight->SetVisibility(false);
	if (RemainingCorpseLoot.IsEmpty())
	{
		// 全掷空：不开窗（提示走「没什么可搜刮的」），回收方
		// 无需为这具尸体延长停留
		bCorpseLootWindowOpen = false;
		OnCorpseLootChanged.Broadcast(this);
		return;
	}
	bCorpseLootWindowOpen = true;
	const float Window = FMath::Max(CorpseLootWindowSeconds, 1.f);
	if (UWorld* World = GetWorld())
	{
		CorpseLootWindowEndTime = World->GetTimeSeconds() + Window;
		World->GetTimerManager().SetTimer(CorpseLootTimer, this,
			&ALDInfectedCharacter::ExpireCorpseLootWindow, Window,
			/*bLoop=*/false);
	}
	OnCorpseLootChanged.Broadcast(this);
}

TArray<FLDItemAmount> ALDInfectedCharacter::RollCorpseLoot() const
{
	// 按种类默认表（ItemId 均已在 LDItemTypes 默认表登记）：
	// 普通给杂料、疾跑者偏食物/手枪弹、坦克偏废铁/霰弹、
	// 喷吐者偏草药/抗感染、夜行者偏旧世币/步枪弹，Boss 大额。
	struct FCorpseLootRow { const TCHAR* ItemId; float Chance; int32 Min; int32 Max; };
	static const FCorpseLootRow CommonRows[] = {
		{TEXT("Fiber"), 0.55f, 1, 2}, {TEXT("Scrap"), 0.35f, 1, 2},
		{TEXT("OldCoin"), 0.25f, 1, 2}, {TEXT("Bandage"), 0.12f, 1, 1}};
	static const FCorpseLootRow RunnerRows[] = {
		{TEXT("Fiber"), 0.50f, 1, 3}, {TEXT("Food"), 0.30f, 1, 1},
		{TEXT("Ammo_9mm"), 0.20f, 2, 5}, {TEXT("OldCoin"), 0.30f, 1, 3}};
	static const FCorpseLootRow TankRows[] = {
		{TEXT("Scrap"), 0.80f, 2, 5}, {TEXT("Bone"), 0.50f, 1, 2},
		{TEXT("Ammo_12g"), 0.30f, 2, 4}, {TEXT("Bandage"), 0.25f, 1, 1},
		{TEXT("OldCoin"), 0.40f, 2, 4}};
	static const FCorpseLootRow SpitterRows[] = {
		{TEXT("Herb"), 0.60f, 1, 3}, {TEXT("AntiInfectionSerum"), 0.15f, 1, 1},
		{TEXT("Fiber"), 0.40f, 1, 2}};
	static const FCorpseLootRow NightStalkerRows[] = {
		{TEXT("OldCoin"), 0.55f, 2, 5}, {TEXT("Ammo_556"), 0.30f, 3, 6},
		{TEXT("Herb"), 0.35f, 1, 2}, {TEXT("Bandage"), 0.20f, 1, 1}};
	static const FCorpseLootRow BossRows[] = {
		{TEXT("Scrap"), 1.f, 6, 10}, {TEXT("OldCoin"), 1.f, 5, 10},
		{TEXT("Ammo_556"), 0.80f, 8, 15}, {TEXT("AntiInfectionSerum"), 0.60f, 1, 1},
		{TEXT("Bandage"), 0.80f, 2, 3}};
	const FCorpseLootRow* Rows = CommonRows;
	int32 RowCount = UE_ARRAY_COUNT(CommonRows);
	// 涂层剂额外掷骰（见下方）要按种类/Boss 分档，先记下
	bool bIsBoss = false;
	ELDInfectedSpecies SpeciesKind = ELDInfectedSpecies::Common;
	if (IsA<ALDBossCharacter>())
	{
		Rows = BossRows; RowCount = UE_ARRAY_COUNT(BossRows);
		bIsBoss = true;
	}
	else if (const ULDInfectedSpeciesComponent* Species =
		FindComponentByClass<ULDInfectedSpeciesComponent>())
	{
		SpeciesKind = Species->GetSpecies();
		switch (SpeciesKind)
		{
		case ELDInfectedSpecies::Runner:
			Rows = RunnerRows; RowCount = UE_ARRAY_COUNT(RunnerRows); break;
		case ELDInfectedSpecies::Tank:
			Rows = TankRows; RowCount = UE_ARRAY_COUNT(TankRows); break;
		case ELDInfectedSpecies::Spitter:
			Rows = SpitterRows; RowCount = UE_ARRAY_COUNT(SpitterRows); break;
		case ELDInfectedSpecies::NightStalker:
			Rows = NightStalkerRows; RowCount = UE_ARRAY_COUNT(NightStalkerRows); break;
		case ELDInfectedSpecies::Common:
		default: break;
		}
	}
	TArray<FLDItemAmount> Loot;
	for (int32 i = 0; i < RowCount; ++i)
	{
		// 精英加成：概率 +20 个百分点（封顶 100%）、数量
		// 向上取整 ×1.5（Boss 永不精英，此处自动不叠）
		const float Chance = bIsElite
			? FMath::Min(Rows[i].Chance + 0.20f, 1.f) : Rows[i].Chance;
		if (FMath::FRand() > Chance) continue;
		int32 Amount = FMath::RandRange(Rows[i].Min, Rows[i].Max);
		if (bIsElite)
		{
			Amount = FMath::CeilToInt(Amount * 1.5f);
		}
		// 难度产量倍率与地面掉落同口径：四舍五入、原量 >0
		// 保底 1；标准档 1.0 恒等
		Amount = FMath::Max(1, FMath::RoundToInt(
			Amount * ULDDifficultySettings::GetYieldMultiplier()));
		Loot.Add(FLDItemAmount(FName(Rows[i].ItemId), Amount));
	}
	// 涂层剂野外来源（2027-01-01 涂层掉落批，Docs/AmmoCoating.md
	// §7）：走尸体搜刮既有路径（满包剩余留尸体、不吞），不进
	// 上方种类表——种类表行吃精英 +20 个百分点/数量 ×1.5 与
	// 难度产量倍率，涂层剂是备战消耗品，须恒单件、低概率，
	// 故独立掷骰且不叠任何加成（精英也不加）：
	// 毒涂层剂偏普通感染者（普通 5%、喷吐者毒液腺体 12%、
	// 其余种类 2%、Boss 不出）；燃烧涂层剂偏精英/Boss
	// （精英 18%、Boss 50%，普通个体不出）；麻痹涂层剂不走
	// 尸体（优质/军用搜刮点稀有池 + 游商老友货架，见文档）。
	// 两掷独立，精英喷吐者极小概率同出两件，量级可接受。
	if (!bIsBoss)
	{
		const float VenomChance =
			SpeciesKind == ELDInfectedSpecies::Spitter ? 0.12f
			: SpeciesKind == ELDInfectedSpecies::Common ? 0.05f
			: 0.02f;
		if (FMath::FRand() < VenomChance)
		{
			Loot.Add(FLDItemAmount(TEXT("VenomCoating"), 1));
		}
	}
	const float IncendiaryChance = bIsBoss ? 0.50f
		: bIsElite ? 0.18f : 0.f;
	if (IncendiaryChance > 0.f && FMath::FRand() < IncendiaryChance)
	{
		Loot.Add(FLDItemAmount(TEXT("IncendiaryCoating"), 1));
	}
	if (Loot.IsEmpty() && FMath::FRand() <= 0.60f)
	{
		// 保底：全掷空时六成给一点纤维，免得大半尸体搜了个寂寞
		// 劝退搜刮习惯；其余四成真空，提示明说
		Loot.Add(FLDItemAmount(TEXT("Fiber"), FMath::RandRange(1, 2)));
	}
	return Loot;
}

bool ALDInfectedCharacter::IsCorpseLootable() const
{
	return bCorpseLootWindowOpen && !RemainingCorpseLoot.IsEmpty()
		&& !IsHidden()
		&& (!Survival || !Survival->IsAlive());
}

float ALDInfectedCharacter::GetCorpseLootWindowRemainingSeconds() const
{
	if (!bCorpseLootWindowOpen || !GetWorld()) return 0.f;
	return FMath::Max(static_cast<float>(
		CorpseLootWindowEndTime - GetWorld()->GetTimeSeconds()), 0.f);
}

bool ALDInfectedCharacter::Interact(AActor* Interactor)
{
	if (!IsCorpseLootable()) return false;
	AActor* Who = Interactor;
	if (!Who)
	{
		Who = UGameplayStatics::GetPlayerPawn(this, 0);
	}
	if (!Who) return false;
	if (FVector::Dist(GetActorLocation(), Who->GetActorLocation())
		> CorpseLootInteractRange)
	{
		return false;
	}
	if (!OnCorpseLootRequested.IsBound()) return false; // 未集成：不假装搜过
	OnCorpseLootRequested.Broadcast(this, Who);
	return true;
}

int32 ALDInfectedCharacter::ConsumeCorpseLoot(FName ItemId, int32 Count)
{
	if (Count <= 0 || ItemId.IsNone()) return 0;
	int32 Consumed = 0;
	for (int32 i = RemainingCorpseLoot.Num() - 1; i >= 0 && Consumed < Count; --i)
	{
		if (RemainingCorpseLoot[i].ItemId != ItemId) continue;
		const int32 Take = FMath::Min(RemainingCorpseLoot[i].Count, Count - Consumed);
		RemainingCorpseLoot[i].Count -= Take;
		Consumed += Take;
		if (RemainingCorpseLoot[i].Count <= 0)
		{
			RemainingCorpseLoot.RemoveAt(i);
		}
	}
	if (Consumed > 0)
	{
		if (RemainingCorpseLoot.IsEmpty())
		{
			CloseCorpseLootWindow(/*bExpired=*/false); // 搜空关窗，不可重复
		}
		OnCorpseLootChanged.Broadcast(this);
	}
	return Consumed;
}

void ALDInfectedCharacter::ExpireCorpseLootWindow()
{
	if (!bCorpseLootWindowOpen) return;
	RemainingCorpseLoot.Reset(); // 超时自动清理，剩余物资随尸体腐烂消失
	CloseCorpseLootWindow(/*bExpired=*/true);
	OnCorpseLootChanged.Broadcast(this);
}

void ALDInfectedCharacter::CloseCorpseLootWindow(bool bExpired)
{
	bCorpseLootWindowOpen = false;
	bCorpseLootExpired = bExpired;
	if (!bExpired)
	{
		bCorpseLootTaken = true;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CorpseLootTimer);
	}
	// 关窗不自行回池/隐藏：尸体回收归刷怪方（见头文件），
	// 本类只清战利品状态，防与对象池双重 Release
}

void ALDInfectedCharacter::ResetCorpseLootForNewLife()
{
	RemainingCorpseLoot.Reset();
	bCorpseLootRolledForLife = false;
	bCorpseLootWindowOpen = false;
	bCorpseLootTaken = false;
	bCorpseLootExpired = false;
	CorpseLootWindowEndTime = 0.0;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CorpseLootTimer);
	}
	// 恢复存活口径：胶囊回 Pawn 配置（ACharacter 默认）、
	// 移动回 Walking。池 Acquire 只 SetActorEnableCollision(true)
	// 不还原通道响应，漏恢复活怪会穿墙/打不中，故在此兜底。
	// 仅当确实切过尸体碰撞（本条命死过）才动，避免覆盖蓝图
	// 子类在构造/BeginPlay 里的自定义胶囊配置——判断靠
	// QueryOnly：存活感染者胶囊恒 QueryAndPhysics。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		if (Capsule->GetCollisionEnabled() == ECollisionEnabled::QueryOnly)
		{
			Capsule->SetCollisionProfileName(TEXT("Pawn"));
		}
	}
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (Movement->MovementMode == MOVE_None)
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
}

FText ALDInfectedCharacter::GetCorpseLootPrompt() const
{
	if (Survival && Survival->IsAlive()) return FText::GetEmpty();
	if (IsCorpseLootable())
	{
		if (IsA<ALDBossCharacter>())
		{
			return FText::FromString(TEXT("搜刮首领尸体"));
		}
		return FText::FromString(bIsElite
			? TEXT("搜刮精英感染者尸体") : TEXT("搜刮感染者尸体"));
	}
	if (bCorpseLootTaken)
	{
		return FText::FromString(TEXT("尸体已被搜刮"));
	}
	if (bCorpseLootExpired)
	{
		return FText::FromString(TEXT("尸体已腐烂，无法搜刮"));
	}
	if (bCorpseLootRolledForLife)
	{
		return FText::FromString(TEXT("尸体上没什么可搜刮的"));
	}
	return FText::GetEmpty();
}
