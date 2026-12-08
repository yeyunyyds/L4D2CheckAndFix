# L4D2CheckAndFix 框架 v2 — 设计定案

状态：框架规范已确认；BoneCacheGuard、StudioModel、WeaponTeleport、IVPHullGuard 与 Decal 已迁入 `experimental/framework-v2`。v0.6.1 统一构建通过 Windows x86 CI，并取得初步实机运行记录；完整回归尚未完成。

## 目标与边界

交付单个 x86 L4N v2 插件 `L4D2CheckAndFix.dll`、同目录 INI 和日志。独立于 LDB 运行，允许在验证互不覆盖的目标后共存。优先保证引擎行为不变、最小补丁、可诊断、失败关闭。不是通用 Hook 平台，也不做每帧扫描、独立动态插件加载、热卸载或远程更新。

## 目录职责

| 路径 | 职责 |
| --- | --- |
| `src/plugin.cpp` | 仅 L4N ABI 入口，转发模块加载及游戏启动通知 |
| `src/core/` | 静态分发与状态机、启动配置、限量日志、DLL 身份缓存、补丁目标登记与冲突检查 |
| `src/modules/` | 每个崩溃簇/问题独立模块；自己实现原始 Hook / VTable 替换 / 原生回退 |
| `docs/research/` | 崩溃证据、未知项、验证结果、模块支持边界 |
| `tests/` | 原有单元测试、迁移不变量测试、可选实机验证 |

## 静态模块与生命周期

- 静态注册 BoneCacheGuard、WeaponTeleport、IVPHullGuard、StudioModel 与 Decal。Decal 默认禁用；统一构建的实机日志已记录 174,593 顶点规模的堆分配及渲染路径活动，尚未证明长期稳定性及视觉正确性。
- 状态：`disabled`、`waiting_module`、`installing`、`active`、`rejected`、`failed`。状态与命中计数分离；`active` 仅表示 Hook 安装，不等于修复已命中或已验证有效。
- 严格按模块相关事件分发：server -> Bone/Weapon；vphysics -> IVP；studiorender -> Studio/Decal（后者由一次性后台工作项验证并安装，不在模块回调中暂停线程）。禁用模块不进入版本检查或 Hook。
- 同一模块重复回调不重复安装；拒绝或失败后本进程不重试。server/vphysics 仅按既有 module-loaded 回调安装，不在 OnGameLaunch 强行晚装。Studio 保留已有的 OnGameLaunch 一次检查。
- 运行期无轮询。模块启停需重启游戏进程。不存在卸载回调，已装 Hook 的插件代码必须持续驻留；不得热换补丁。

## 身份、补丁所有权及失败语义

- PE/目标完整性严格验证。共享 DLL 身份/磁盘 SHA256 缓存只按已加载的 DLL 实例复用，仍对各自的原始机器码、RVA、vtable 状态独立验证。StudioModel 继续使用既有重定位完整 .text 校验；Decal 对精确识别的同一游戏二进制，验证完整 AddDecal、22 个直接调用目标的前 32 字节，并对其余改动仅接受最多八个结构合法的入口 E9 跳转。二者的判定各自独立。
- Hook 写入前必须登记精确字节区间（含 CAS 覆盖的相邻字节）；区域重叠即冲突。登记只识别 CheckAndFix 自身的所有权，不代表可探测其他插件所有 Hook。外部修改仍靠目标指令/指针校验与 CAS 拒绝。
- 每个模块先做全部校验与资源准备，再尝试原有原子补丁。对单模块的多位置写入，失败时只在可证明恢复成功时释放保留区间；无法回滚时标记不可恢复错误，绝不能宣称成功。
- Core 管理声明、生命周期、登记、状态和记录，不重写模块的机器码注入算法。不把多模块打包成跨 DLL 原子事务。Decal 子功能存在部分安装可能；模块 rejected 不保证所有子功能均未安装，须查看各子功能状态并完整退出进程。

## 日志、异常处理与性能

- 统一日志入口和格式：模块、status=...、reason=...、hit=...；记录启动安装结果、异常与有上限的命中，正常路径保持最小额外成本。
- 详细 StudioModel 的 begin/end 模型事件作为显式启用的诊断特性，不作为所有模块的默认运行日志；迁移应兼容其现有测试。
- VEH 仅观察并返回 `EXCEPTION_CONTINUE_SEARCH`，不吞异常、不试图在异常回调中做修复。复用单一分发器仅在已证明 ABI / 线程语义相容且测试覆盖时进行，否则保留模块自己的观察器。
- 性能优化目标是减少重复初始化/验证、消除正常路径无关操作，并非承诺 FPS 增益。

## 迁移顺序与验收

1. 建立 Core 和单一入口；骨骼缓存模块搬迁，保留 RVA、stub 字节、锁和解锁路径。
2. 迁入 StudioModel，保留可选配置、完整二进制校验、原 TLS/SEH、原 vtable/生命周期语义。
3. 迁入 WeaponTeleport A、IVPHullGuard B+C，保留原版本白名单、3+1 个补丁点、阈值/边界判断与异常收集机制。
4. 验证原有单元测试、x86 编译、导出 ABI、独立/共同启停、重复通知、冲突与失败状态。CI 通过不等于游戏实机验证通过。
5. Decal 已迁入但默认关闭，沿用既有独立实验堆迁移/一次入口 Hook；统一构建已有 CI 与初步高面数运行证据，默认开启前仍须完成视觉正确性、性能及长期稳定性验证。合并不等于修复有效性或 VAC 认证。

禁止未经验证的全局异常屏蔽、清空 IVP 列表、禁用武器物理、隐式热装、替换游戏 DLL，亦不保证 VAC 安全；仅进行离线实验。
