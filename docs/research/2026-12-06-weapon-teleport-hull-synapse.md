# Weapon Teleport Hull Synapse Fix — 研究归档

- 日期：2026-12-06（Pacific）；异常时间 2026-12-07 05:43:09.594 UTC
- 项目：L4D2CheckAndFix
- 状态：静态分析完成；根因链待实机验证；尚未实现修复
- 适用环境：L4D2 x86，LDB v1.3.6；仅用于本地离线稳定性研究
- 研究目的：解决近期偶发的原生物理引擎崩溃，而非修改渲染功能。

## 1. 原始证据与版本基线

本次日志会话：`1afb0470-99fa-4196-a285-26dfd8f6db10`。用户报告同类物理报错近期偶发；目前没有足够历史证据证明所有报错均属于同一签名。

| 文件 | SHA-256 |
| --- | --- |
| vphysics.dll | `45aa54cd8907b62ba1e7798ed3b3a27575ba761b500968338dcdfbf3ee93327d` |
| server.dll（上传名 server(3).dll） | `6c543884961f87b8a86cebfc980eabc8501b63387397f1ee583d9e32cecc9950` |

上述 DLL 仅在本地用于分析，不随仓库分发。RVA 仅适用于相应二进制；不得直接复用于其他版本。

- 异常：0xC0000005，读访问违规。
- EIP：vphysics.dll + 0x10EEDF；实际读地址：0x8929386B。
- 寄存器：EAX=EBX=EDI=0xFA，ECX=0x8929386B，EDX=0x0899CA00，ESI=0x66521428。
- 故障线程没有活动 Bridge 指令；该线程没有收发历史记录。
- 本次没有内存 dump；LDB 异常处理结束后 TerminateProcess。
- 运行约 2 分 57 秒。此前的 1×1 DXT1 纹理创建失败相距约 92 秒，尚无证据证明与此次物理崩溃相关。
- 不应仅凭模块名排除其他插件导致的上游内存破坏，也不应将此归因为 LDB、DXVK、高面数模型或布娃娃。

原始调用栈（RVA，frame-pointer best effort）：

```text
vphysics 10EEDF 10F805 E9F78 96181
server   6696B 66ABA 310A9 248011 2FB27B 31D424
         311866 29E51E 29E65A 29DF97 53477 60C04
```

## 2. 二进制与源码对应

静态分析得到以下主要路径，函数名为源码对应推定而非官方 PDB 符号：

```text
武器拾取/给予/替换（CWeaponSpawn 相关上层路径，具体函数待复核）
  CTerrorPlayer::ThrowWeapon             server + 0x247850
  CBaseAnimating::Teleport               server + 0x31090
  CBaseEntity::Teleport                  server + 0x669E0
  TeleportEntity                         server + 0x66800（附近）
  CPhysicsObject::SetPosition            vphysics + 0x960C0
  IVP_Real_Object::beam_object_to_new_position
  IVP_Calc_Next_PSI_Solver::set_transformation（源码对应）
  IVP_Hull_Manager::check_hull_synapses   vphysics + 0x10EEA0
  -> 0x10EEDF 访问非法监听器指针
```

ThrowWeapon 对应依据包括手骨骼名称 ValveBiped.Bip01_R_Hand、骨骼查找及矩阵变换、Teleport 调用。触发者可能是玩家或 BOT；具体实体和武器尚未获取。

关键反汇编（RVA）：

```asm
10EED0  mov ecx,[esi+30h]
10EED3  fld dword ptr [ebp-4]
10EED6  mov edx,[esi+24h]
10EED9  add ecx,ecx
10EEDB  mov ecx,[edx+ecx*8+0Ch]
10EEDF  mov eax,[ecx]             ; AV
10EEE1  mov edx,[eax+4]
```

即从 16 字节步长的事件数组中获取监听器并读取其虚表。250 与源码的碰撞检查预算吻合；本次很可能在首次回调前失败，而非预算耗尽。非法 ECX 不证明一定是 use-after-free，索引越界也会产生同样结果。

## 3. 已定位的执行阶段：碰撞关闭后瞬移

| vphysics RVA | 含义 |
| --- | --- |
| 0x96155 附近 | 检查碰撞状态 |
| 0x9615E | 检查瞬移参数 |
| 0x9616D | 虚调用关闭碰撞 |
| 0x9617C | 调用 IVP 瞬移 |
| 0x96181 | 瞬移返回后准备恢复碰撞 |
| 0x9618A | 虚调用重新开启碰撞 |

栈中 0x96181 是该瞬移调用的返回地址；因此当时处于关闭碰撞之后、恢复之前的分支。这不证明列表已经清空，也不证明关闭碰撞操作本身有 bug。

## 4. IVP 最小事件列表的独立边界缺陷

构造函数可证实空列表初始状态为 counter=0、first_element=0xFFFF、min_value=1e10f。常量在文件首选 VA 0x1016F374（RVA 0x16F374），字节 f9 02 15 50。构造容量上限 0xFFFC。

check_hull_synapses 的初始及循环判断均比较 `min_value - hull_threshold < 0`，没有空列表/索引上限判断。有限哨兵不是真正的无穷大；当空列表的 hull_threshold > 1e10f 时，按静态控制流会进入循环并读取 elems[65535]。此索引超过合法容量上限。按本次 EDX 假设索引为 0xFFFF，计算读取地址为 0x08A9C9FC；这只是条件推演，日志没有记录实际索引及该地址内容。

### 数据布局（以最新反汇编为准）

| Hull Manager 偏移 | 字段 |
| --- | --- |
| +0x18 | hull 阈值 float |
| +0x20 | 容量 uint16 |
| +0x22 | 空闲索引 uint16 |
| +0x24 | 元素数组指针 |
| +0x28 | min_value float |
| +0x2C | first_long uint32 |
| +0x30 | first_element uint32 |
| +0x34 | counter uint32 |

元素步长 0x10，监听器指针位于元素 +0xC。

| 函数 | vphysics RVA |
| --- | --- |
| SetPosition | 0x960C0 |
| check_hull_synapses | 0x10EEA0 |
| reset_times | 0x10EDC0 |
| IVP_U_Min_List 构造 | 0x118160 |
| add | 0x118210 |
| remove_minlist_elem | 0x1184E0（实施前复核入口） |

## 5. 上游骨骼矩阵候选缺陷

ThrowWeapon 将武器分离、设置世界模型，查找玩家与武器骨骼，计算武器位置和旋转，再 Teleport。源码及 server 二进制（0x247DF0 附近）存在武器骨骼索引初始为 -1、查找失败回退、随后继续矩阵运算的路径。

GetBoneTransform 在 studio header 不存在或骨骼索引无效时直接返回，不保证写入输出矩阵，也没有返回失败状态。如果调用方未初始化输出，则可能使用未初始化数据进行矩阵求逆/组合并生成异常传送坐标。IVP set_transformation 源码亦对异常巨大的瞬移距离有警告/断言。

候选因果链（未实机证实）：

无效武器骨骼或模型 -> GetBoneTransform 未写入输出 -> 非法矩阵/位置 -> 异常大瞬移 -> 碰撞已关闭且列表为空 -> hull 阈值超过有限哨兵 -> 索引 0xFFFF 越界 -> 任意字节被当作监听器指针 -> AV。

其他候选：有效索引内的监听器悬空、非空列表的首索引损坏、上游内存破坏。高面数本身并不等于骨骼或物理模型数据异常。

## 6. 修复设计（A+B+C）

### A. 武器传送源头防护

- 检查模型/骨骼有效性，确保输出矩阵确实初始化，再检查 finite、合理坐标范围及旋转合法性。
- 优先回退到原有有效武器位置或正常的玩家手部/抛出位置；保留拾取、换枪、丢弃和物理行为。
- 不得仅凭坐标绝对值误拦截正常地图或传送，阈值需实测；不要修改模型文件。

### B. 空列表边界修复

- 在每次取首元素之前检查列表非空（包括每次事件回调之后，而不仅是函数入口）。
- 等价逻辑：仅当列表非空且最小事件值小于 hull 阈值时进入原有事件处理。
- 对 counter==0 且 first_element==0xFFFF 的合法空列表正常结束处理；如二者矛盾，记录为结构异常，不视为合法空列表。
- 不直接清空或跳过非空损坏列表；原有对象关联、事件预算和回调语义必须保留。

### C. 结构一致性诊断

- 检查数组指针、容量、counter、first_element、min_value、hull 阈值及当前元素；分别分类空表、越界、非法/失效监听器、异常变换。
- 首元素有效不代表监听器存活；生命周期问题需要进一步追踪 add/remove 或获得 dump。
- 记录异常才落盘，避免每帧输出；正常路径尽量使用已有字段，不全表扫描。
- 可选：在 LDB 终止进程前按需保存 minidump；完整日志和内存现场仅本地保存，避免公开用户路径等信息。

## 7. 验证与发布门槛

1. 按 DLL SHA-256 和指令签名匹配目标版本，未知版本拒绝启用；复核 ABI、函数边界、寄存器及所有循环入口。
2. 诊断捕获武器 classname、实体索引、骨骼索引、变换输出、传送前后位置及 hull 字段；不记录不必要的个人信息。
3. 本地离线分别验证 A、B、C；测试原版与替换模型、玩家/BOT 换枪、拾取与掉落，正常和异常骨骼，正常传送与受控边界输入。
4. 验证合法空表、非空表、回调删除最后元素、索引异常、异常阈值，以及碰撞恢复与武器行为；对比原版正常游戏与性能。
5. 若捕获 counter=0、first_element=0xFFFF 且阈值 > 1e10f，并与异常矩阵相连，则支持完整候选链；若索引合法而监听器无效，转向生命周期调查。没有复现或捕获不等于已修复。
6. 在独立实验分支推进，不提前合并运行代码或发布正式版本。不使用 SEH 吞掉异常、强制禁用武器碰撞、暴力清空 Hull 列表或全局无条件绕过事件。没有 VAC 安全保证；只建议离线验证。

## 8. 源码参考与证据边界

- L4D2 服务端：terrorplayer.cpp / ThrowWeapon、baseanimating.cpp、baseentity.cpp
- 物理接口参考：[physics_object.cpp](https://github.com/nillerusr/source-engine/blob/master/vphysics/physics_object.cpp)
- IVP 参考：[ivp_hull_manager_macros.hxx](https://github.com/theivpdocs/ivp-source1/blob/main/ivp_intern/ivp_hull_manager_macros.hxx)、[ivu_min_list.hxx](https://github.com/theivpdocs/ivp-source1/blob/main/ivp_utility/ivu_min_list.hxx)、[ivu_min_list.cxx](https://github.com/theivpdocs/ivp-source1/blob/main/ivp_utility/ivu_min_list.cxx)、[ivp_calc_next_psi_solver.cxx](https://github.com/theivpdocs/ivp-source1/blob/main/ivp_intern/ivp_calc_next_psi_solver.cxx)
- 初期排查：physics_shared.cpp、physics.cpp、ragdoll_shared.cpp；这些路径尚未证明与本次直接相关。

参考源码不是当前 Steam 版本的官方调试符号，不声明完全同版本。以实际上传 DLL 的反汇编和日志为主要证据。文档仅收录自主分析及简化逻辑，不分发游戏 DLL、完整日志或第三方源码。

**结论：** 已确认故障指令、瞬移分支及可达的空列表越界条件，武器丢弃路径具有强静态证据；骨骼矩阵缺陷和本次具体根因仍需验证。A+B+C 是实验计划，不是已经实现或验证的修复。

**Provenance:** This research consulted a potentially unauthorized L4D2 engine source mirror.
