# 06 苏-27 海岛拦截

[下载双核固件](firmware/su27_250.uf2) · [Keil 工程](project/mdk/su27.uvprojx) · [操作说明](#操作) · [追击与反击](#追击与反击)

| 海岛拦截 | 躲避追尾锁定 | 中弹与损伤 |
| :---: | :---: | :---: |
| ![苏-27 越过海岛，开火拦截敌机](preview/intercept.gif) | ![后视窗出现追兵，苏-27 急转规避](preview/counterattack.gif) | ![分别遭导弹和机炮命中时的爆闪、震动和血量变化](preview/damage.gif) |

| 迎光爬升与镜头光晕 | F-15（左）与 F-16（右） | 红外干扰弹 |
| :---: | :---: | :---: |
| ![苏-27 爬升转弯，太阳掠过镜头中心，光环随视角移动](preview/sunlight.gif) | ![固定视角下旋转展示两架敌机](preview/fighters.gif) | ![第一枚导弹被诱偏，再次锁定后击落敌机](preview/flares.gif) |

动图来自桌面回放，播放速度不代表 RP2040 实机帧率。

## 操作

**关机**　开机后先松开 POWER。运行中连续按住 5 秒，屏幕显示 `PWR OFF` 和 3、2、1 倒计时。满 8 秒前松开可取消。看到 `RELEASE` 后松开，电池供电的板子就会关机。

电池和 USB 供电使用同一份固件。满 8 秒时，固件将 GP2 拉低，解除电源自保持。接着 USB 时设备仍会运行，松手后可继续操作。本次上电期间不会再次显示倒计时，拔掉 USB 后才能断电。

适配 Arm2D-Pi / Crystal Mouse 的 RP2040、ST7789 并口屏、QMI8658、GP9 和 BOOTSEL。按住 BOOTSEL 接入 USB，把 [su27_250.uf2](firmware/su27_250.uf2) 复制到 RPI-RP2 盘会替换原固件。默认直视，中央 240 × 240 像素显示游戏。开机先松开电源键，用舒适握姿静置约一秒，等左下角 CAL 消失。

| 操作 | 效果 |
| --- | --- |
| 左右倾斜 | 控制坡度和转向。横滚与扭转修正的输入方向已反转，回中后保持新航向 |
| 前后倾斜 | 拉起或俯冲，接近高度边界时自动减小俯仰 |
| 按住 GP9 电源键 | 约 160 毫秒后机炮连射，松手停火。每 60 毫秒一发，命中 5 发击落 |
| 双击 GP9 | 发射一枚导弹。黄色 LOCK 表示可以跟踪，未锁定时沿机头方向直飞。MSL 条显示 1.16 秒装填进度 |
| 游戏中单击 BOOTSEL | 切换加力，松手后保持，再点一次关闭。机炮连射时也可切换 |
| 单击 GP9 | 备用的加力切换操作，等 320 毫秒双击判定期结束后生效 |
| 短按 GP9 再按住 320 至 999 毫秒，松开 | 切换棱镜镜像与直视，重启恢复直视 |
| 短按 GP9 再按住 1 秒至不足 8 秒，松开 | 重新校准 IMU，显示 15 秒的核心数、FPS、帧准备和绘制平均耗时 |
| 持续按住 GP9 满 8 秒 | 解除电源自保持。5 秒开始提示，8 秒后松手关机 |

双击和组合操作的第一下短于 160 毫秒，松开后在 320 毫秒内按下第二次。双击的第二下短于 320 毫秒。飞行中持续按住 GP9 不会进入下载模式。另有开机专用的下载手势，开机前按住 GP9，画面亮起后继续按满 5 秒，松开后在 1 秒内再按住 5 秒。

## 追击与反击

开局正前方的 F-16 会直飞约 1.5 秒。把它保持在准星附近，约 0.46 秒后 TRACK 变为黄色 LOCK，双击发射。SHOT 表示已经发射跟踪导弹。机炮命中时出现白叉、爆闪和敌机剩余耐久。没有自动射击。体感失联时进入 AUTO 巡航。

场上有一架 F-15 和两架 F-16，轮流从侧翼绕后。攻击机脱离时会尝试从侧面超越，迎头飞过机翼附近时可用机炮还击。飞机离开战区再返回时保留损伤和弹药。弹药用尽后停止攻击，击落约两秒后由一架新机补位。

| 每架的初始载荷 | 导弹 | 机炮 | 红外干扰弹 |
| --- | ---: | ---: | ---: |
| F-15 | 2 枚 | 18 发 | 2 组 |
| F-16 | 1 枚 | 12 发 | 1 组 |

- **TAIL LOCK** 表示后方敌机正在锁定，雷达和后视小窗会标出追兵。约 1.8 秒内持续大幅侧倾可以破坏锁定。
- **MISSILE** 显示来袭倒计时。尽快大幅侧倾，或快速大幅改变俯仰并保持。加力可以缩短规避时间。成功后显示 BREAK OK。
- **GUN AIM / GUN FIRE** 表示敌机正瞄准或点射。急转或改变俯仰可以躲避。每轮 6 发，最多损失一格 HP。
- **FLARE** 表示导弹被引向诱饵，机型旁的小点标明剩余组数。每组四个亮点，同机冷却 8 秒。开局前两秒发射、近射、目标刚被机炮击中等情况会压制干扰。一次诱偏后，下一枚锁定导弹不再受干扰，换目标也有效。
- **MISSILE HIT / GUN HIT** 分别表示导弹和机炮命中。机身附近出现爆闪、火星和烟，镜头短暂震动，红色边缘和损伤条约持续一秒。三次中弹后显示击落数，约 2.1 秒后重开。

## 实现

**逆光飞行**

朝航向 019° 附近爬升，太阳会接近镜头中心。六道星芒随太阳移动，淡蓝光环出现在画面中心的另一侧。转离太阳或机身遮住日面时，光晕减弱。准星、告警和后视窗最后绘制，保持清晰。

[主相机](3d/su27.c)按全景贴图中的太阳方向投影，在日面中心复用深度缓冲检查 8 × 8 像素的遮挡。[光晕绘制](3d/hud.c)用定点查表叠加亮度，双核只处理当前分块内的光斑和星芒。

**苏-27 可动舵面**

![机尾近景展示襟副翼、全动平尾和方向舵的偏转](preview/surfaces.gif)

沿用 Arm-2D 3D 工程的 [场景](application/arm_2d_scene_su27.c)、[generic loader](3d/user_generic_loader_3d.c) 和 [深度光栅化](3d/thd_raster.c)。核 0 更新输入、20 毫秒固定步长的[飞行和武器](3d/flight_sim.c)、[敌机决策](3d/opposition.c)和投影。两核分别绘制 240 × 16 分块的左右 120 列，核 0 等待后交给显示适配器。核 1 超时后退回单核。BOOTSEL 与 Flash 片选复用，仅读取绘图间隙的按键状态。[采样函数与核 1 等待循环](3d/flight_worker.c)在 SRAM 中执行，核 1 未就绪、忙碌或退回单核时，双核版跳过 BOOTSEL 采样。

[苏-27](3d/su27.c) 由 1,253 个顶点、1,716 个三角形构成。左右襟副翼、平尾和方向舵按铰链偏转，同时旋转法线。近处 [F-15](tools/f15.py) 为 286 顶点、402 三角形，[F-16](tools/f16.py) 为 253 顶点、346 三角形。远景分别切换为 76 和 72 个三角形。两架 F-16 共用几何资源。敌机不做局部关节动画。后视镜使用 76 × 26 像素的跟踪视图，复用主画面的采样缓冲。

[天空与海岛](3d/airspace.c) 使用全景天空、灰蓝海面和两级缩图。飞机保留两点采样。三角形引用按行分组，带左右半屏标记，避免两核重复加载只占一侧的面。海天背景对整段 8 像素走快速路径，保留边界与地平线的逐像素处理。常用光栅化和背景代码放入 SRAM。

## 构建与验证

用 Keil MDK 打开 [su27.uvprojx](project/mdk/su27.uvprojx)，选择 **AC6-250MHz**。Arm Compiler 6.19，开启 LTO 和 `-Ofast`。主要软件包为 RP2xxx_DFP 0.9.5、Arm-2D 1.2.6-dev317+g40b2a62、CMSIS 6.1.0 和 perf_counter 2.5.5-dev10+gb32a99a。模型和贴图已经生成，编译不依赖 Python。默认双核 250 MHz 超频。另保留 AC6-flash 单核目标供调试。

全量构建通过，0 错误、0 警告。Code 126,988，RO-data 1,841,868，RW-data 636，ZI-data 113,552 字节。SRAM 静态水位以上剩余 8,280 字节。UF2 共 7,693 块。

- 桌面 C 程序对照整屏、逆序半屏、非对齐切块和带额外行距的结果，共 3,994 帧，索引引用峰值为 3,212 / 4,608。逆光回放用连续转弯和爬升输入飞越太阳方向，另测日面部分遮挡、完全遮挡和离开视野。近景演示固定相机并旋转敌机以便检查模型。中弹演示截取两个受击片段。动图帧间隔 40 毫秒，仅供预览。
- 测试涵盖开机按住、5 秒提示、7,999 毫秒松手取消、8 秒释放 GP2、USB 供电下继续操作、GP9 的 240 组第二次按压时序、BOOTSEL 去抖、传感器回绕和失联、武器装填、规避、受损重生、弹药耗尽和 10 万步随机操控。
- [ARM 模拟记录](verification.txt) 使用 Unicorn 顺序调度两个 Cortex-M0 上下文，40 帧共 600 个分块与桌面 RGB565 输出逐像素一致。使用模拟寄存器核对直视默认值、BOOTSEL 的有效电平、中断和片选恢复。
- [指令统计](performance.txt) 对同一段回放抽取六帧，每个分块取较忙一核的绘制指令数，再计入串行准备和分派。加入光晕和关机提示后估算总量由 35,859,797 增至 36,552,089，增加约 1.9%。统计不包含真实双核争用、Flash 等待和 LCD 传输时间。未在实板上验证帧率、超频稳定性、按键关机和 IMU 手感。

### 桌面复现

需要 GCC、Python、NumPy、Pillow、pyelftools 和 Unicorn 2.1.4。最后两条命令需要先用 Keil 生成同一版本的 AXF 与 UF2。若需修改飞机和海天资源，可运行 `python tools/model.py` 和 `python tools/sky.py`，后者还需 SciPy。

```powershell
New-Item -ItemType Directory -Force build
gcc -std=c11 -Wall -Wextra -Werror -O3 -Itools/key_stubs tools/test_key.c -o build/test_key.exe
if ($LASTEXITCODE -ne 0) {throw "Test or build failed"}
build/test_key.exe
if ($LASTEXITCODE -ne 0) {throw "Test or build failed"}
foreach ($test in 'test_opposition','test_weapons','test_flares','test_enemy_gun') {
  gcc -std=c11 -Wall -Wextra -Werror -O3 -ftrapv "tools/$test.c" 3d/flight_sim.c 3d/opposition.c -o "build/$test.exe"
  if ($LASTEXITCODE -ne 0) {throw "Test or build failed"}
  & "build/$test.exe"
  if ($LASTEXITCODE -ne 0) {throw "Test or build failed"}
}
gcc -std=c11 -Wall -Wextra -Werror -O3 -ftrapv tools/host.c 3d/thd_raster.c 3d/flight_sim.c 3d/opposition.c 3d/airspace.c 3d/hud.c application/flight_motion.c -o build/host.exe
python tools/preview.py
python tools/preview.py --sunlight
build/host.exe 1600 60 2 2
build/host.exe 800 60 3 2
python tools/verify_firmware.py --emulate
python tools/verify_firmware.py --profile
```
