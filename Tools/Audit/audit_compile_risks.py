#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
LastDawn UE5 编译风险静态审计（无 UE 环境也能跑，可重复执行）。

目的：本机编不了 UE5，靠静态检查把首次在 UE5.5 电脑编译的报错降到最少。
只做保守判断：宁可多报“疑似缺 include”，不臆测玩法逻辑对错。
它不能替代真编译：API 签名、UHT 语义、链接符号仍须首次编译确认。

用法：
    python3 Tools/Audit/audit_compile_risks.py [工程根目录]
    python3 Tools/Audit/audit_compile_risks.py --json   # 机器可读输出

退出码：0 = 无 ERROR；1 = 有 ERROR（WARN 不影响退出码）。

检查项：
  H1 每个 .h 有 #pragma once（或 include guard）
  H2 含 UCLASS/USTRUCT/UENUM/UINTERFACE 的 .h 必须 include 对应
     "<文件名>.generated.h"，且它是最后一个 #include（UHT 硬性要求）
  H3 UCLASS/USTRUCT/UINTERFACE 数量与 GENERATED_BODY 数量匹配（粗查）
  C1 .cpp 首个 #include 是自身头文件（同名 .h 存在时）
  M1 用了某模块的类型（如 Niagara/OnlineSubsystem/EnhancedInput）
     但 LastDawn.Build.cs 未链接该模块（注释/字符串里的提及不算）
  I1 用了引擎类型却没 include 对应头、且未被已知传递 include 覆盖
     （保守覆盖表：见 SYMBOL_HEADERS 的 covered_by）
  I2 基类头文件缺失（如 : public ACharacter 却没 include Character.h）
  P1 项目内 quoted include 路径无法按“相对本文件目录 / 模块根目录”
     解析（同名头在别的子目录时，跨目录裸文件名 include 会找不到）
  D1 重复类/结构体/枚举名（跨文件同名定义）
  J1 .uproject 插件与 Build.cs 模块一致性（用了插件模块须启用插件；
     启用了带运行时模块的插件却没链接 -> WARN，AndroidFileServer 除外）
  T1 Target.cs 基本项（Type / ExtraModuleNames / IncludeOrderVersion）
"""

import json
import os
import re
import sys
from collections import defaultdict

# ---------------------------------------------------------------- 基础工具

INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def strip_comments_and_strings(text):
    """去掉注释与字符串/字符字面量，避免注释里提 Niagara 被误判为使用。
    保留换行以便行号大致对应。"""
    out = []
    i, n = 0, len(text)
    state = None  # None | 'line' | 'block' | 'str' | 'chr'
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ''
        if state is None:
            if c == '/' and nxt == '/':
                state = 'line'; out.append('  '); i += 2; continue
            if c == '/' and nxt == '*':
                state = 'block'; out.append('  '); i += 2; continue
            if c == '"':
                state = 'str'; out.append(' '); i += 1; continue
            if c == "'":
                # 数字分隔符 1'000 不算字符字面量起点（粗判：前一位是数字）
                if out and out[-1].isdigit():
                    out.append(c); i += 1; continue
                state = 'chr'; out.append(' '); i += 1; continue
            out.append(c); i += 1; continue
        if state == 'line':
            if c == '\n':
                state = None; out.append('\n')
            else:
                out.append(' ')
            i += 1; continue
        if state == 'block':
            if c == '*' and nxt == '/':
                state = None; out.append('  '); i += 2; continue
            out.append('\n' if c == '\n' else ' '); i += 1; continue
        if state in ('str', 'chr'):
            quote = '"' if state == 'str' else "'"
            if c == '\\':
                out.append('  '); i += 2; continue
            if c == quote or c == '\n':
                state = None; out.append(' ' if c == quote else '\n'); i += 1; continue
            out.append(' '); i += 1; continue
    return ''.join(out)


def read(path):
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        return f.read()


# ------------------------------------------------------- 符号 -> 头/模块 表
# covered_by：已知会传递 include 该头的常见头（保守：只写确有把握的）。
# 符号在 .h 里仅作指针/引用成员且有前向声明时，I1 不报（见 has_forward_decl）。

SYMBOL_HEADERS = {
    # symbol: (建议头文件, [可接受的等价头], [传递覆盖头])
    'FTimerHandle': ('TimerManager.h', ['Engine/TimerHandle.h'], []),
    'UMaterialInterface': ('Materials/MaterialInterface.h', [], []),
    'UMaterialInstanceDynamic': ('Materials/MaterialInstanceDynamic.h', [], []),
    'UMaterial': ('Materials/Material.h', [], ['Materials/MaterialInterface.h']),
    'UStaticMesh': ('Engine/StaticMesh.h', [], ['Components/StaticMeshComponent.h']),
    'USkeletalMesh': ('Engine/SkeletalMesh.h', [], ['Components/SkeletalMeshComponent.h']),
    'UAnimMontage': ('Animation/AnimMontage.h', [], []),
    'UAnimSequence': ('Animation/AnimSequence.h', [], []),
    'UAnimInstance': ('Animation/AnimInstance.h', [], []),
    'USoundBase': ('Sound/SoundBase.h', [], []),
    'USoundCue': ('Sound/SoundCue.h', [], []),
    'UTexture2D': ('Engine/Texture2D.h', [], []),
    'UCurveFloat': ('Curves/CurveFloat.h', [], []),
    'UCurveVector': ('Curves/CurveVector.h', [], []),
    'UParticleSystem': ('Particles/ParticleSystem.h', [], []),
    'UParticleSystemComponent': ('Components/ParticleSystemComponent.h', [], []),
    'UDataTable': ('Engine/DataTable.h', [], []),
    'FTableRowBase': ('Engine/DataTable.h', [], []),
    'UDataAsset': ('Engine/DataAsset.h', [], []),
    'UPrimaryDataAsset': ('Engine/DataAsset.h', [], []),
    'UCameraComponent': ('Camera/CameraComponent.h', [], []),
    'USpringArmComponent': ('GameFramework/SpringArmComponent.h', [], []),
    'UBoxComponent': ('Components/BoxComponent.h', [], []),
    'USphereComponent': ('Components/SphereComponent.h', [], []),
    'UCapsuleComponent': ('Components/CapsuleComponent.h', [], ['GameFramework/Character.h']),
    'UStaticMeshComponent': ('Components/StaticMeshComponent.h', [], []),
    'UInstancedStaticMeshComponent': ('Components/InstancedStaticMeshComponent.h', [], []),
    'USkeletalMeshComponent': ('Components/SkeletalMeshComponent.h', [], ['GameFramework/Character.h']),
    'UWidgetComponent': ('Components/WidgetComponent.h', [], []),
    'UPointLightComponent': ('Components/PointLightComponent.h', [], []),
    'USpotLightComponent': ('Components/SpotLightComponent.h', [], []),
    'UDirectionalLightComponent': ('Components/DirectionalLightComponent.h', [], []),
    'UExponentialHeightFogComponent': ('Components/ExponentialHeightFogComponent.h', [], []),
    'USkyAtmosphereComponent': ('Components/SkyAtmosphereComponent.h', [], []),
    'USkyLightComponent': ('Components/SkyLightComponent.h', [], []),
    'UArrowComponent': ('Components/ArrowComponent.h', [], []),
    'USceneComponent': ('Components/SceneComponent.h', [], ['GameFramework/Actor.h']),
    'UActorComponent': ('Components/ActorComponent.h', [], ['GameFramework/Actor.h']),
    'UGameplayStatics': ('Kismet/GameplayStatics.h', [], []),
    'UKismetMathLibrary': ('Kismet/KismetMathLibrary.h', [], []),
    'UKismetSystemLibrary': ('Kismet/KismetSystemLibrary.h', [], []),
    'FHitResult': ('Engine/EngineTypes.h', [], ['GameFramework/Actor.h', 'Engine/World.h']),
    'FCollisionQueryParams': ('CollisionQueryParams.h', [], ['Engine/World.h']),
    'FActorSpawnParameters': ('Engine/World.h', [], []),
    'TActorIterator': ('EngineUtils.h', [], []),
    'TActorRange': ('EngineUtils.h', [], []),
    'APlayerController': ('GameFramework/PlayerController.h', [], []),
    'APlayerStart': ('GameFramework/PlayerStart.h', [], []),
    'APawn': ('GameFramework/Pawn.h', [], ['GameFramework/Character.h']),
    'ACharacter': ('GameFramework/Character.h', [], []),
    'UCharacterMovementComponent': ('GameFramework/CharacterMovementComponent.h', [], []),
    'UPawnMovementComponent': ('GameFramework/PawnMovementComponent.h', [], ['GameFramework/CharacterMovementComponent.h']),
    'AGameModeBase': ('GameFramework/GameModeBase.h', [], []),
    'AGameStateBase': ('GameFramework/GameStateBase.h', [], []),
    'APlayerState': ('GameFramework/PlayerState.h', [], []),
    'AHUD': ('GameFramework/HUD.h', [], []),
    'USaveGame': ('GameFramework/SaveGame.h', [], []),
    'UGameInstance': ('Engine/GameInstance.h', [], []),
    'ULocalPlayer': ('Engine/LocalPlayer.h', [], []),
    'UWorld': ('Engine/World.h', [], []),
    'ACameraActor': ('Camera/CameraActor.h', [], []),
    'ADirectionalLight': ('Engine/DirectionalLight.h', [], []),
    'ASkyLight': ('Engine/SkyLight.h', [], []),
    'AExponentialHeightFog': ('Engine/ExponentialHeightFog.h', [], []),
    'UInputAction': ('InputAction.h', [], ['EnhancedInputComponent.h']),
    'UInputMappingContext': ('InputMappingContext.h', [], ['EnhancedInputSubsystems.h']),
    'UEnhancedInputComponent': ('EnhancedInputComponent.h', [], []),
    'UEnhancedInputLocalPlayerSubsystem': ('EnhancedInputSubsystems.h', [], []),
    'FInputActionValue': ('InputActionValue.h', [], ['InputAction.h', 'EnhancedInputComponent.h']),
    'UUserWidget': ('Blueprint/UserWidget.h', [], []),
    'UButton': ('Components/Button.h', [], []),
    'UTextBlock': ('Components/TextBlock.h', [], []),
    'UImage': ('Components/Image.h', [], []),
    'UProgressBar': ('Components/ProgressBar.h', [], []),
    'USlider': ('Components/Slider.h', [], []),
    'UScrollBox': ('Components/ScrollBox.h', [], []),
    'UCanvasPanel': ('Components/CanvasPanel.h', [], []),
    'UCanvasPanelSlot': ('Components/CanvasPanelSlot.h', [], []),
    'UBorder': ('Components/Border.h', [], []),
    'UOverlay': ('Components/Overlay.h', [], []),
    'USizeBox': ('Components/SizeBox.h', [], []),
    'USpacer': ('Components/Spacer.h', [], []),
    'UWidgetTree': ('Blueprint/WidgetTree.h', [], ['Blueprint/UserWidget.h']),
    'FSlateBrush': ('Styling/SlateTypes.h', [], ['Components/Image.h', 'Components/Border.h', 'Components/Button.h']),
    'FSlateColor': ('Styling/SlateColor.h', [], ['Styling/SlateTypes.h']),
    'FKey': ('InputCoreTypes.h', [], []),
    'EKeys': ('InputCoreTypes.h', [], []),
    'UGameInstanceSubsystem': ('Subsystems/GameInstanceSubsystem.h', [], []),
    'ULocalPlayerSubsystem': ('Subsystems/LocalPlayerSubsystem.h', [], []),
    'UWorldSubsystem': ('Subsystems/WorldSubsystem.h', [], []),
    'UEngineSubsystem': ('Subsystems/EngineSubsystem.h', [], []),
    'AAIController': ('AIController.h', [], []),
    'UAIPerceptionComponent': ('Perception/AIPerceptionComponent.h', [], []),
    'UBlackboardComponent': ('BehaviorTree/BlackboardComponent.h', [], []),
    'UBehaviorTree': ('BehaviorTree/BehaviorTree.h', [], []),
    'UPathFollowingComponent': ('Navigation/PathFollowingComponent.h', [], ['AIController.h']),
    'UNavigationSystemV1': ('NavigationSystem.h', [], []),
    'FNavLocation': ('NavigationData.h', [], ['NavigationSystem.h']),
    'UCanvas': ('Engine/Canvas.h', [], []),
    'FCanvasTileItem': ('CanvasItem.h', [], []),  # Engine/Public/CanvasItem.h 标准头
    'SWidget': ('Widgets/SWidget.h', [], []),  # SlateCore/Public/Widgets/SWidget.h 标准头，含 EInvalidateWidgetReason
    'FCanvas': ('CanvasTypes.h', [], ['Engine/Canvas.h']),
    'AActor': ('GameFramework/Actor.h', [], ['GameFramework/Character.h', 'GameFramework/Pawn.h',
        'GameFramework/GameModeBase.h', 'GameFramework/HUD.h',
        'GameFramework/PlayerController.h', 'AIController.h']),
    'UObject': ('UObject/Object.h', [], ['CoreMinimal.h']),
    'UBlueprintFunctionLibrary': ('Kismet/BlueprintFunctionLibrary.h', [], []),
    'UEngine': ('Engine/Engine.h', [], []),
    'FPlatformTime': ('HAL/PlatformTime.h', [], []),
    'FSubsystemCollectionBase': ('Subsystems/Subsystem.h', [],
        ['Subsystems/GameInstanceSubsystem.h', 'Subsystems/WorldSubsystem.h',
         'Subsystems/LocalPlayerSubsystem.h', 'Subsystems/EngineSubsystem.h']),
}

# 符号模式 -> 所属模块（Build.cs 必须链接）。只列非默认模块与易漏模块。
MODULE_SYMBOLS = [
    (r'\bU?Niagara\w*', 'Niagara'),
    (r'\bIOnline\w*|\bFOnline\w*|\bEOnline\w*', 'OnlineSubsystem'),
    (r'\bUAbilitySystemComponent\b|\bFGameplayAbility\w*|\bUGameplayAbility\b', 'GameplayAbilities'),
    (r'\bFGameplayTag\w*', 'GameplayTags'),
    (r'\bUProceduralMeshComponent\b', 'ProceduralMeshComponent'),
    (r'\bALandscape\w*|\bULandscape\w*', 'Landscape'),
    (r'\bUFoliage\w*|\bAInstancedFoliageActor\b', 'Foliage'),
    (r'\bUGeometryCollection\w*|\bAGeometryCollectionActor\b', 'GeometryCollectionEngine'),
    (r'\bUMovieScene\w*', 'MovieScene'),
    (r'\bULevelSequence\w*|\bALevelSequenceActor\b', 'LevelSequence'),
    (r'\bUMediaPlayer\b|\bUMediaSource\b', 'MediaAssets'),
    (r'\bUEnhancedInput\w*|\bUInputAction\b|\bUInputMappingContext\b|\bFInputActionValue\b', 'EnhancedInput'),
    (r'\bAAIController\b|\bUAIPerception\w*|\bUBehaviorTree\b|\bUBlackboard\w*', 'AIModule'),
    (r'\bUNavigationSystemV1\b|\bFNavigationSystem\b', 'NavigationSystem'),
    (r'\bUUserWidget\b|\bUWidgetTree\b', 'UMG'),
    (r'\bFSlate\w*|\bSWidget\b', 'SlateCore'),
    (r'\bFKey\b|\bEKeys\b', 'InputCore'),
]

# Build.cs 模块 -> 需要在 .uproject 启用的插件（无条目 = 引擎内置模块，无需插件）
MODULE_PLUGIN = {
    'Niagara': 'Niagara',
    'EnhancedInput': 'EnhancedInput',
    'GameplayAbilities': 'GameplayAbilities',
    'ProceduralMeshComponent': 'ProceduralMeshComponent',
    'OnlineSubsystem': 'OnlineSubsystem',
    'LevelSequence': 'LevelSequenceEditor',  # 运行时模块随插件启用（粗判）
}
# 启用了也不要求 Build.cs 链接的插件（编辑器/打包工具类）
PLUGIN_NO_LINK_OK = {'AndroidFileServer', 'ModelingToolsEditorMode'}


def main():
    args = [a for a in sys.argv[1:] if a != '--json']
    as_json = '--json' in sys.argv
    root = os.path.abspath(args[0]) if args else os.path.abspath(
        os.path.join(os.path.dirname(__file__), '..', '..'))
    src_root = os.path.join(root, 'Source', 'LastDawn')
    issues = []  # (level, code, relpath, message)

    def add(level, code, path, msg):
        rel = os.path.relpath(path, root) if path else '-'
        issues.append({'level': level, 'code': code, 'file': rel, 'message': msg})

    if not os.path.isdir(src_root):
        print(f'ERROR: 找不到 Source/LastDawn: {src_root}')
        return 2

    headers, cpps = [], []
    for dirpath, _dirs, files in os.walk(src_root):
        for fn in sorted(files):
            p = os.path.join(dirpath, fn)
            if fn.endswith('.h'):
                headers.append(p)
            elif fn.endswith('.cpp'):
                cpps.append(p)
    header_by_basename = defaultdict(list)
    for h in headers:
        header_by_basename[os.path.basename(h)].append(h)

    # ---- Build.cs / uproject / Target.cs 解析
    build_cs = os.path.join(src_root, 'LastDawn.Build.cs')
    linked = set()
    if os.path.isfile(build_cs):
        txt = strip_comments_and_strings(read(build_cs))
        # 字符串已被 strip 掉，改用原文提取模块名（限定依赖数组附近，粗提取全部引号词）
        raw = read(build_cs)
        linked = set(re.findall(r'"([A-Za-z0-9_]+)"', raw))
        # Unity Build 必须关（2027-01-02 深查）：大量 .cpp 匿名命名空间
        # 同名助手（ColorForPart×19 等），Unity 合并后 CI 必重定义。
        if not re.search(r'bUseUnityBuild\s*=\s*false', txt):
            add('ERROR', 'M2', build_cs,
                '未设 bUseUnityBuild = false：匿名命名空间同名助手在 Unity Build 下必重定义')
    else:
        add('ERROR', 'M0', build_cs, 'LastDawn.Build.cs 不存在')

    plugins_enabled = {}
    uproject = os.path.join(root, 'LastDawn.uproject')
    if os.path.isfile(uproject):
        try:
            proj = json.loads(read(uproject))
            for pl in proj.get('Plugins', []):
                plugins_enabled[pl.get('Name')] = bool(pl.get('Enabled', True))
        except Exception as e:  # noqa
            add('ERROR', 'J0', uproject, f'.uproject JSON 解析失败: {e}')
    else:
        add('ERROR', 'J0', uproject, 'LastDawn.uproject 不存在')

    # ---- 逐文件检查
    class_defs = defaultdict(list)  # name -> [relpath]
    DEF_RE = re.compile(
        r'^\s*(?:class|struct)\s+(?:LASTDAWN_API\s+)?([A-Za-z_]\w*)\s*(?::|{|final\b)', re.M)
    ENUM_DEF_RE = re.compile(r'^\s*enum\s+(?:class\s+)?([A-Za-z_]\w*)\s*(?::|{)', re.M)
    FWD_RE = re.compile(r'^\s*(?:class|struct)\s+([A-Za-z_]\w*)\s*;', re.M)

    # 项目头 include 图（用于传递覆盖判断）
    header_includes = {}
    for h in headers:
        header_includes[h] = INCLUDE_RE.findall(read(h))

    def resolve_project_include(from_path, inc):
        for cand in (os.path.normpath(os.path.join(os.path.dirname(from_path), inc)),
                     os.path.normpath(os.path.join(src_root, inc))):
            if cand in header_includes:
                return cand
        return None

    def effective_includes(path, includes):
        """直接 include + 经项目头传递的全部 include（保守覆盖判断）。"""
        seen_files, result, stack = set(), set(includes), [(path, i) for i in includes]
        while stack:
            from_path, inc = stack.pop()
            target = resolve_project_include(from_path, inc)
            if target and target not in seen_files:
                seen_files.add(target)
                for sub in header_includes[target]:
                    result.add(sub)
                    stack.append((target, sub))
        return result

    KNOWN_ENGINE_INCLUDES = {
        'CoreMinimal.h', 'TimerManager.h', 'EngineUtils.h', 'DrawDebugHelpers.h',
        'AIController.h', 'NavigationSystem.h', 'InputCoreTypes.h',
        'Android/AndroidApplication.h', 'Android/AndroidJNI.h',
        'Blueprint/DragDropOperation.h', 'Blueprint/WidgetLayoutLibrary.h',
        'Components/HorizontalBox.h', 'Components/HorizontalBoxSlot.h',
        'Components/VerticalBox.h', 'Components/VerticalBoxSlot.h',
        'Misc/CoreDelegates.h', 'Modules/ModuleManager.h',
        'EnhancedInputComponent.h', 'EnhancedInputSubsystems.h',
        'InputAction.h', 'InputMappingContext.h', 'InputModifiers.h',
        'InputTriggers.h', 'InputActionValue.h',
        'HAL/IConsoleManager.h', 'HAL/PlatformTime.h', 'Misc/ConfigCacheIni.h',
        'UObject/Interface.h', 'Rendering/DrawElements.h', 'CanvasTypes.h',
        'Components/AudioComponent.h', 'Engine/AssetManager.h',
        'Engine/StreamableManager.h',
        # 以下为 UE5.5 标准头（UMG/Engine Public 下真实路径，
        # 2026-12-31 收纳盒三面板批逐一核对后补入）：
        'Components/ScrollBoxSlot.h',      # UMG UScrollBoxSlot
        'Components/UniformGridPanel.h',   # UMG UUniformGridPanel
        'Components/UniformGridSlot.h',    # UMG UUniformGridSlot
        'Components/OverlaySlot.h',        # UMG UOverlaySlot
        'Components/PanelWidget.h',        # UMG UPanelWidget
        'Camera/PlayerCameraManager.h',    # Engine APlayerCameraManager
        'Shakes/LegacyCameraShake.h',      # Engine ULegacyCameraShake
        'Math/NumericLimits.h',            # Core TNumericLimits（野生动物批）
        'Math/RotationMatrix.h',           # Core FRotationMatrix（2027-01-02 深查补 include）
        'UObject/ConstructorHelpers.h',    # CoreUObject FObjectFinder（同上）
        'UObject/SoftObjectPtr.h',         # CoreUObject TSoftObjectPtr（2027-01-02 深查补 include）
    } | {v[0] for v in SYMBOL_HEADERS.values()} | {
        e for v in SYMBOL_HEADERS.values() for e in v[1]}

    def check_common(path, raw, code, includes):
        """M1 模块依赖 + I1 缺头 + I3 未知引擎头 + P1 项目 include 解析。"""
        inc_set = effective_includes(path, includes)
        for inc in includes:
            base = os.path.basename(inc)
            if base.endswith('.generated.h') or base in header_by_basename:
                continue
            if inc not in KNOWN_ENGINE_INCLUDES:
                add('WARN', 'I3', path,
                    f'include "{inc}" 不在已知引擎头白名单内，请核对 UE5.5 路径是否成立')
        # M1
        for pattern, module in MODULE_SYMBOLS:
            if re.search(pattern, code) and module not in linked:
                add('ERROR', 'M1', path,
                    f'用了 {module} 模块的类型（{pattern}）但 Build.cs 未链接 "{module}"')
        # I1
        fwd = set(FWD_RE.findall(code))
        is_header = path.endswith('.h')
        for sym, (hdr, equiv, covered) in SYMBOL_HEADERS.items():
            if not re.search(r'\b' + sym + r'\b', code):
                continue
            if hdr in inc_set or any(e in inc_set for e in equiv):
                continue
            if any(c in inc_set for c in covered):
                continue
            # 头文件里仅前向声明 + 指针/引用成员：不需要完整定义，放行。
            # 但若出现继承/值成员/模板实参/静态调用，则仍需完整定义。
            if is_header and sym in fwd:
                risky = re.search(
                    r':\s*(?:public|private|protected)\s+' + sym + r'\b'
                    r'|\b' + sym + r'\s+\w+\s*(?:;|=|\[)'
                    r'|\b' + sym + r'::', code)
                if not risky:
                    continue
            add('WARN', 'I1', path,
                f'用了 {sym} 但未 include "{hdr}"（且无已知传递覆盖），'
                f'若靠其他头传递 include 侥幸能编，IWYU 下仍是风险')
        # W1 CreateWidget 无 UObject* 重载（UE5.5 只有 World/PC/
        # GameInstance/LocalPlayer）：把 OwningPlayer 降格存进
        # UObject* 再传 CreateWidget 必爆 no matching function
        for m in re.finditer(r'\bUObject\s*\*\s*(\w+)\s*=', code):
            var = m.group(1)
            if re.search(r'CreateWidget\s*<[^>]+>\s*\(\s*' + var + r'\b', code):
                add('ERROR', 'W1', path,
                    f'CreateWidget 传了 UObject* 变量 {var}，UE5.5 无此重载，'
                    '保留 APlayerController*/UWorld* 具体类型走对应重载')
        # P1 项目 include 路径解析（quoted 且同名项目头存在）
        for inc in includes:
            base = os.path.basename(inc)
            if base.endswith('.generated.h'):
                continue
            if base not in header_by_basename:
                continue
            rel_to_file = os.path.normpath(os.path.join(os.path.dirname(path), inc))
            rel_to_module = os.path.normpath(os.path.join(src_root, inc))
            if os.path.isfile(rel_to_file) or os.path.isfile(rel_to_module):
                continue
            add('ERROR', 'P1', path,
                f'include "{inc}" 无法解析：相对本文件目录与模块根目录都不存在'
                f'（同名头在 {", ".join(os.path.relpath(h, root) for h in header_by_basename[base])}），'
                f'应写带子目录的路径')

    for h in headers:
        raw = read(h)
        code = strip_comments_and_strings(raw)
        includes = INCLUDE_RE.findall(raw)
        # H1
        if '#pragma once' not in raw and not re.search(r'#\s*ifndef\s+\w+_H\b', raw):
            add('ERROR', 'H1', h, '缺少 #pragma once')
        # H2/H3
        n_reflected = len(re.findall(r'\b(?:UCLASS|USTRUCT|UENUM|UINTERFACE)\s*\(', code))
        if n_reflected:
            gen = os.path.splitext(os.path.basename(h))[0] + '.generated.h'
            if gen not in includes:
                add('ERROR', 'H2', h, f'含反射宏但未 include "{gen}"')
            elif includes[-1] != gen:
                add('ERROR', 'H2', h,
                    f'"{gen}" 不是最后一个 include（最后是 "{includes[-1]}"），UHT 会报错')
            n_body = len(re.findall(r'\bGENERATED_(?:USTRUCT_)?BODY\s*\(', code))
            n_enum = len(re.findall(r'\bUENUM\s*\(', code))
            if n_body < n_reflected - n_enum:
                add('WARN', 'H3', h,
                    f'反射类型 {n_reflected} 个（含 UENUM {n_enum}）但 GENERATED_BODY 只有 {n_body} 个，'
                    f'可能漏写（UINTERFACE 需两个类各一份，粗查仅供参考）')
        # I2 基类头
        for m in re.finditer(r':\s*(?:public|private|protected)\s+([A-Za-z_]\w*)', code):
            base = m.group(1)
            if base in SYMBOL_HEADERS:
                hdr, equiv, covered = SYMBOL_HEADERS[base]
                inc_set = effective_includes(h, includes)
                if hdr not in inc_set and not any(e in inc_set for e in equiv) \
                        and not any(c in inc_set for c in covered):
                    add('ERROR', 'I2', h, f'继承 {base} 但未 include "{hdr}"')
        check_common(h, raw, code, includes)
        for name in DEF_RE.findall(code) + ENUM_DEF_RE.findall(code):
            class_defs[name].append(os.path.relpath(h, root))

    for c in cpps:
        raw = read(c)
        code = strip_comments_and_strings(raw)
        includes = INCLUDE_RE.findall(raw)
        stem = os.path.splitext(os.path.basename(c))[0]
        own = stem + '.h'
        if own in header_by_basename:
            if not includes:
                add('ERROR', 'C1', c, f'无任何 include，应首行 include 自身头 "{own}"')
            elif os.path.basename(includes[0]) != own:
                add('WARN', 'C1', c,
                    f'首个 include 是 "{includes[0]}" 而非自身头 "{own}"'
                    f'（UE 惯例：自身头必须第一，否则头文件自包含性问题会被掩盖）')
        check_common(c, raw, code, includes)
        for name in DEF_RE.findall(code):
            # .cpp 里的匿名命名空间 struct 等也登记，重复才报
            class_defs[name].append(os.path.relpath(c, root))

    # D1 重复类名（同一文件内多次出现可能是嵌套/同名局部类型，只报跨文件）
    for name, files in sorted(class_defs.items()):
        uniq = sorted(set(files))
        if len(uniq) > 1:
            add('ERROR', 'D1', os.path.join(root, uniq[0]),
                f'类型名 {name} 在多个文件重复定义: {", ".join(uniq)}')

    # J1 插件 <-> 模块
    for module, plugin in MODULE_PLUGIN.items():
        if module in linked and not plugins_enabled.get(plugin, False):
            # Niagara 等引擎插件默认启用与否不一；未在 uproject 声明时只 WARN
            if plugin in plugins_enabled:
                add('ERROR', 'J1', uproject,
                    f'Build.cs 链接了 "{module}" 但 .uproject 里插件 {plugin} 被禁用')
            else:
                add('WARN', 'J1', uproject,
                    f'Build.cs 链接了 "{module}"，.uproject 未声明插件 {plugin}'
                    f'（若该插件默认不启用，打包时会缺模块，建议显式声明）')
    for plugin, enabled in plugins_enabled.items():
        if enabled and plugin not in PLUGIN_NO_LINK_OK \
                and plugin in MODULE_PLUGIN.values() and plugin not in linked:
            add('WARN', 'J1', uproject,
                f'插件 {plugin} 已启用但 Build.cs 未链接同名模块（若代码不用可忽略）')

    # T1 Target.cs
    for tname, expect_type in [('LastDawn.Target.cs', 'Game'),
                               ('LastDawnEditor.Target.cs', 'Editor')]:
        tpath = os.path.join(root, 'Source', tname)
        if not os.path.isfile(tpath):
            add('ERROR', 'T1', tpath, 'Target.cs 不存在')
            continue
        traw = read(tpath)
        if f'TargetType.{expect_type}' not in traw:
            add('ERROR', 'T1', tpath, f'未设置 Type = TargetType.{expect_type}')
        if '"LastDawn"' not in traw:
            add('ERROR', 'T1', tpath, 'ExtraModuleNames 未包含 "LastDawn"')
        if 'IncludeOrderVersion' not in traw:
            add('WARN', 'T1', tpath, '未设置 IncludeOrderVersion（建议 Latest，IWYU 顺序更严）')

    errors = [i for i in issues if i['level'] == 'ERROR']
    warns = [i for i in issues if i['level'] == 'WARN']
    summary = {
        'root': root,
        'headers': len(headers), 'cpps': len(cpps),
        'linked_modules': sorted(linked),
        'plugins_enabled': plugins_enabled,
        'errors': len(errors), 'warnings': len(warns),
        'issues': issues,
    }
    if as_json:
        print(json.dumps(summary, ensure_ascii=False, indent=2))
    else:
        print(f'审计工程: {root}')
        print(f'头文件 {len(headers)} 个, cpp {len(cpps)} 个')
        print(f'Build.cs 链接模块: {", ".join(sorted(linked)) or "(无)"}')
        print(f'.uproject 插件: {plugins_enabled or "(无)"}')
        print('-' * 60)
        for i in sorted(issues, key=lambda x: (x['level'] != 'ERROR', x['file'], x['code'])):
            print(f"[{i['level']}][{i['code']}] {i['file']}: {i['message']}")
        print('-' * 60)
        print(f'结果: ERROR {len(errors)} 个, WARN {len(warns)} 个')
        print('注: 静态审计不能替代真编译；API 签名/UHT/链接问题仍须首次编译确认。')
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
