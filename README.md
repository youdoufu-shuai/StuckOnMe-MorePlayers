# Stuck On Me - More Players Mod (多人人数上限突破 Mod)

![Stuck On Me - More Players Mod Cover](assets/cover.png)

突破 **Stuck On Me**（Unreal Engine 5.8）原版 **8 人联机上限**，支持自定义 **8 ~ 32 人**（默认 16 人）在线 Steam 房间、局域网联机以及电脑玩家（Bot）测试。

采用 **零外部依赖原生 64 位 `version.dll` 代理 + AOB 特征码内存补丁**，无需安装 UE4SS 或任何第三方 Mod 加载器，直接放入游戏目录即可生效，且对后续小版本更新具备良好兼容性。

---

## 核心特性

1. **Steam / 局域网大厅扩容与引擎防拦截**：修改 `USOMGameInstance::CreateTableSession` 的 `NumPublicConnections`，Steam 大厅与房间浏览器自动显示实际人数上限（如 `10/16`）；同时始终解除 UE5 `AGameSession::ApproveLogin` (`AtCapacity`) 引擎连接拦截，确保第 9+ 位玩家进房不会被服务器拒绝。
2. **动态座位分配、换座与断线重连**：突破 `ASOMGameMode` 中的空位分配（`FindFreeSeat`）、桌位同步（`SyncSeats`）、换座校验（`Server_RequestSeat`）、断线重连原座恢复（`Rejoin`）与 Bot 添加上限（`AddBots`）。
3. **3D 餐桌与椅子自动缩放**：突破 `ASOMTable::SetNumSeats` 与 `ASOMDealIntro` 上限，复用游戏自带的参数化圆桌半径公式，自动扩大桌面并按圆周动态生成全部椅子、杯垫、饮品、毛毡人偶与胡桃木卡牌板；支持在配置中通过 `SeatSpacingScale` 微调座位弧距。
4. **大厅列表与结算账单适配**：动态扩展大厅左侧玩家列表（`SOMHUDBand`）、回合/全局结算账单（`SOMHUD`）、旁观“满座”提示及添加 Bot 按钮状态。
5. **全座位悬浮气泡扩容（8 → 32）**：动态扩容 `ASOMHUD` 对象大小（`0xEB0 -> 0x1DC0`）并安全重定位 `SeatBubbles[32]` 结构体数组与构造/析构钩子，第 9 ~ 32 位玩家同样拥有完整的头顶名字牌、语音说话图标、打字气泡、表情气泡、额头卡牌文字和「是/否」状态勾叉，且采用原子级校验（未来游戏更新如不匹配会自动安全回退，绝不崩溃）。
6. **主菜单游戏内生效提示（v1.2.0）**：启动游戏后，主界面右下角状态栏会直接显示 `[多人Mod v1.2.0 已生效 | 上限16人]`（不影响联机版本校验），一眼即可确认 Mod 是否成功加载。

---

## 安装与使用

> **已自动帮你安装到本机游戏目录**：`D:\SteamLibrary\steamapps\common\Stuck On Me\StuckOnMe\Binaries\Win64\`

如需分享给联机好友，只需将 `dist\` 文件夹中的以下两个文件发给好友，放入他们各自游戏的 `StuckOnMe\Binaries\Win64\` 目录（与 `StuckOnMe-Win64-Shipping.exe` 同级）：

- `version.dll`
- `StuckOnMeMorePlayers.ini`

> **联机注意**：房主和所有加入的客户端都**必须安装本 Mod**，并且建议将 `StuckOnMeMorePlayers.ini` 中的 `MaxPlayers` 设为相同数值（例如均为 `16`）。

---

## 配置说明 (`StuckOnMeMorePlayers.ini`)

```ini
[MorePlayers]
; 是否启用 Mod (1=启用, 0=关闭并恢复原版)
Enabled=1

; 最大玩家人数 (范围: 8 ~ 32，推荐 12 或 16)
MaxPlayers=16

; 自动解除 UE5 引擎层 AGameSession 人数上限拦截 (1=启用，强烈建议保持开启)
BypassEngineCap=1

; 座位间距缩放 (默认 1.00，范围 0.60 ~ 1.40)
; 人数 >= 16 时如觉得桌子太大靠近墙壁，可调为 0.80 ~ 0.90
SeatSpacingScale=1.00

; 是否生成诊断日志 StuckOnMeMorePlayers.log
EnableLog=1
```

修改配置后**重启游戏**即可生效。

---

## 快速自测方法（单人即可验证）

1. 正常从 Steam 启动 **Stuck On Me**，在主界面右下角看到 **`[多人Mod v1.2.0 已生效 | 上限16人]`** 即代表已加载成功。
2. 也可查看 `StuckOnMe\Binaries\Win64\StuckOnMeMorePlayers.log`，确认显示 `Summary: 18 applied, 0 skipped, 0 failed.`。
3. 如需单人预览 9~16 人圆桌与头顶显示，可从主菜单进入离线练习模式连续添加 Bot。

---

## 已知说明与建议

- **推荐人数**：卡牌板每轮共有 **24 张卡牌**，建议将人数控制在 **12 ~ 16 人**（最多不超过 24 人）以获得最佳房间空间和卡牌体验。
- **房主必须建新房**：Steam 大厅人数上限是在**房主创建房间时**写入 Steam 服务器的。如果房主没装 Mod，或是在装 Mod 前建的 8 人房间，第 9 人进房会被 Steam 拦截并提示“无法加入该牌桌”。请确保房主安装 v1.1.0 并重启游戏后**重新开房**。
- **卸载**：运行 `uninstall.ps1`，或直接删除游戏 `Binaries\Win64\` 下的 `version.dll`、`StuckOnMeMorePlayers.ini` 与 `StuckOnMeMorePlayers.log` 即可无痕恢复原版。

---

## 从源码重新编译

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
powershell -ExecutionPolicy Bypass -File .\install.ps1
```
