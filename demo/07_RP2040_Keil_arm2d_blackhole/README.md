# 07 掌心黑洞

[下载双核固件](firmware/blackhole.uf2) · [Keil 工程](project/mdk/template.uvprojx)

![吸积盘和引力透镜效果](preview/blackhole.gif)

在 Arm2D-Pi 的 320 × 240 屏幕上实时绘制吸积盘、贴边光环和弯曲的光束。中央 240 × 240 像素对应 40 × 40 mm 棱镜，左右各留 40 像素黑边。

## 操作

- 按电源键开机后先松开。用 USB 直接供电时，先按下再松开一次电源键，让按键进入交互状态。
- 轻轻倾斜设备，观察盘面视角、遮挡和亮度的变化。
- 按住电源键（GP9）约 180 毫秒引入光束。松手后已有光束沿轨道逐渐消散。演示默认静音，长按不会关机。

## 运行与编译

1. 使用现成固件时，按住 BOOTSEL 并连接 USB，将 [blackhole.uf2](firmware/blackhole.uf2) 复制到出现的 `RPI-RP2` 盘。设备会自动重启。
2. 修改源码时，用 Keil MDK 5 打开 `project/mdk/template.uvprojx`，选择 `AC6-flash` 并执行 Rebuild。构建完成后在工程文件旁生成 `template.uf2`。无需其他演示工程或 SD 卡。

使用 Arm Compiler 6.19 全量构建，0 错误、0 警告。已核对 UF2 的 830 个块、启动 CRC 和 AXF 载荷。预览取自原黑洞场景的桌面回放，独立版的超频稳定性、帧率和体感操作尚未在实板验证。

对应 CMSIS-Pack 版本已记录在工程中。

| 软件包 | 版本 |
| --- | --- |
| RaspberryPi.RP2xxx_DFP | 0.9.5 |
| ARM.Arm-2D | 1.2.6-dev317+g40b2a62 |
| ARM.CMSIS | 6.1.0 |
| ARM.CMSIS-DSP | 1.14.2 |
| ARM.CMSIS-Compiler | 2.1.0 |
| ARM.CMSIS-View | 1.2.0 |
| GorgonMeducer.perf_counter | 2.5.5-dev10+gb32a99a |

默认启用双核、250 MHz 超频及原版屏幕方向。若板卡在超频下不稳定，可在工程的 C/C++ 预处理宏中添加 `RP2040_RUNTIME_OVERCLOCK_KHZ=0` 后重新编译。需要调整体感坐标时，修改 `application/flip_config.h` 中的 `FLIP_MOTION_USE_PRISM`，默认值为 0。

## 可选的纹理生成

场景源码和三份查表文件都在 `blackhole/`。普通编译无需 Python。修改纹理或光学参数后，在安装了 NumPy 的 Python 3 环境中从工程根目录执行以下命令并重新编译。

```powershell
python blackhole/generate_filaments.py
python blackhole/generate_optics.py
python blackhole/generate_radial_map.py
```

独立版只保留黑洞场景和原 FLIP 工程的双核行调度，不会在启动时写入实时时钟。许可见 [LICENSE](LICENSE)。
