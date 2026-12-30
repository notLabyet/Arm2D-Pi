# Arm2D-Pi 演示工程

[06 苏-27 海岛拦截](06_RP2040_Keil_arm2d_su27/) · [07 掌心黑洞](07_RP2040_Keil_arm2d_blackhole/) · [其他工程](#其他工程)

以下动图来自桌面回放，播放速度不代表 RP2040 实机帧率。

**06 和 07 各有一份通用固件。** 运行中按住 POWER 满 5 秒开始关机倒计时，8 秒前松手取消。看到 `RELEASE` 后松开即可关机。接着 USB 时设备仍可运行。

## 06 苏-27 海岛拦截

倾斜设备控制苏-27，在海岛上空拦截 F-15 和 F-16。按住 GP9 连射机炮，双击发射导弹，单击切换加力。

[操作说明与源码](06_RP2040_Keil_arm2d_su27/) · [双核固件](06_RP2040_Keil_arm2d_su27/firmware/su27_250.uf2)

| 海岛拦截 | 躲避追尾锁定 | 中弹与损伤 |
| :---: | :---: | :---: |
| ![苏-27 越过海岛，开火拦截敌机](06_RP2040_Keil_arm2d_su27/preview/intercept.gif) | ![后视窗出现追兵，苏-27 急转规避](06_RP2040_Keil_arm2d_su27/preview/counterattack.gif) | ![分别遭导弹和机炮命中时的爆闪、震动和血量变化](06_RP2040_Keil_arm2d_su27/preview/damage.gif) |

| 迎光爬升与镜头光晕 | F-15（左）与 F-16（右） | 红外干扰弹 |
| :---: | :---: | :---: |
| ![苏-27 爬升转弯，太阳掠过镜头中心，光环随视角移动](06_RP2040_Keil_arm2d_su27/preview/sunlight.gif) | ![固定视角下旋转展示两架敌机](06_RP2040_Keil_arm2d_su27/preview/fighters.gif) | ![第一枚导弹被诱偏，再次锁定后击落敌机](06_RP2040_Keil_arm2d_su27/preview/flares.gif) |

**苏-27 可动舵面**

![机尾近景展示襟副翼、全动平尾和方向舵的偏转](06_RP2040_Keil_arm2d_su27/preview/surfaces.gif)

## 07 掌心黑洞

倾斜设备改变吸积盘的视角，按住 GP9 发射光束，观察光束经过黑洞时的弯曲轨迹。

[操作说明与源码](07_RP2040_Keil_arm2d_blackhole/) · [双核固件](07_RP2040_Keil_arm2d_blackhole/firmware/blackhole.uf2)

![掌心黑洞的吸积盘、光环和引力透镜效果](07_RP2040_Keil_arm2d_blackhole/preview/blackhole.gif)

## 其他工程

[00 基础模板](00_RP2040_Keil_arm2d_basic/) · [01 Flip](01_RP2040_Keil-arm2d_flip/) · [02 3D](02_RP2040_Keil-arm2d_3d/) · [03 LDGUI](03_RP2040_Keil_ldgui/) · [04 Cook Clock](04_RP2040_Keil_arm2d_cook_clock/) · [05 Gugugaga Jump](05_RP2040_Keil_arm2d_Gugugaga_jump/)
