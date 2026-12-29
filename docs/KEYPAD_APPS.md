# Argon 功能机键盘应用（引用 `android_dumb_apps`）

为了避免在不同设备项目间重复维护应用源码，功能机应用套件与独立 SystemUI 已抽离至独立共享仓库：

```text
~/project/android_dumb_apps
```

本仓库（`lineageos_argon`）不再保留 `apps/` 副本，仅保存轻量的构建与集成桥接文件：

- [device/nokia/argon/keypad/Android.mk](../device/nokia/argon/keypad/Android.mk)：当 `ANDROID_DUMB_APPS_DIR` 与 `ANDROID_DUMB_APPS_APK_DIR` 已设置时，直接 `include $(ANDROID_DUMB_APPS_DIR)/lineageos/Android.mk`
- [device/nokia/argon/argon_go.mk](../device/nokia/argon/argon_go.mk)：`include $(ANDROID_DUMB_APPS_DIR)/lineageos/dumb_apps.mk` 引入 `PRODUCT_PACKAGES`
- [scripts/build-keypad-apps.sh](../scripts/build-keypad-apps.sh)：转发至 `$(ANDROID_DUMB_APPS_DIR)/scripts/build-apks.sh`
- [scripts/build-argon-los15.sh](../scripts/build-argon-los15.sh)：自动定位兄弟目录 `../android_dumb_apps`（也可通过环境变量 `ANDROID_DUMB_APPS_DIR` 覆盖）

## 构建方式

```bash
export ANDROID_HOME="$HOME/Android/Sdk"
export ANDROID_DUMB_APPS_DIR="$HOME/project/android_dumb_apps" # 可选，默认为 ../android_dumb_apps

# 单独编译未签名 APK 至 out/keypad-apks/
./scripts/build-keypad-apps.sh --offline

# 构建集成键盘应用的 boot.img 和 system.img
./scripts/build-argon-los15.sh

# 跳过 Gradle 重编，直接打包已有 APK
ARGON_KEYPAD_SKIP_BUILD=1 ./scripts/build-argon-los15.sh

# 使用原 SystemUI 和 TrebuchetGo 构建对照镜像
ARGON_KEYPAD_APPS=0 ./scripts/build-argon-los15.sh
```

## UI 设计与操作规范

采用 **OrangeOS** 扁平深色主题（参考 `~/project/oos`：主橙 `#FF7A00`、底色 `#0D1016` → `#141317` → `#29190E` 垂直渐变、纯背景色变表示选中态、无多余线框），针对 240×320 (`ldpi`) 屏深度优化：

- **全透明沉浸式状态栏**：`StatusBar` 窗口采用 `PixelFormat.TRANSLUCENT` 与透明背景（通知展开时恢复 `#0D1016`），主题 `android:statusBarColor` 透明；原生安卓布局（左通知铃铛+角标，右 Wi-Fi / 电池 / % / `h:mm`），禁用 Android 8.1 按键设备的 `defaultFocusHighlightEnabled` 防止叠加 10% 白色灰罩。
- **底部软键栏融入主体**：待机与锁屏透明悬浮于底部暖橙渐变之上，内页采用扁平 `#11141B` 与主色高亮。
- **待机 / 锁屏**：居中橙片标志、大时钟、日期、事件入口及 4 槽矢量箭头快捷条（`▲ 事件`、`◄ 短信`、`► 时钟`、`▼ 通讯录`）；锁屏支持 `ro.keypad.form_factor=slider|flip|candybar`（且自动识别 `lineageos.intent.action.LID_STATE_CHANGED`）：
  - **滑盖 / 翻盖**：合盖即锁屏休眠，滑开/翻开无密码自动解锁（有密码直达输入）；按键 `Unlock` 直接解锁。
  - **直板按键机**：保留「`Unlock` → 按 `*` 解锁」两段式防误触逻辑。
- **九宫格菜单**：彩色圆角应用图标与右上角 `1–9` 槽位提示，按 `1–9` 直接启动对应应用。
- **设置**：主菜单显示 Wi-Fi/蓝牙/亮度/音量内联摘要，支持蓝牙快捷开关，关于页展示 `OrangeOS` 版本、内核版本与 Wi-Fi IP 地址。
- **电话 / 计算器 / 时钟 / 日历 / 联系人**：电话 `0` 键长按 `+` 与绿色呼叫键；计算器运算列与 `=` 键分色高亮、`#` 切换正负号；时钟胶囊分段标签；日历今日环 + 选中实心填充；联系人扁平圆章首字母头像；事件列表 `DEL`/`*` 单条删除；电源菜单支持「重启到 Recovery」。

## 形态与物理盖子配置

在设备树中设置以下属性即可启用滑盖/翻盖硬件联动：

- `device/.../overlay/frameworks/base/core/res/res/values/config.xml`：
  - `config_lidControlsSleep=true`
  - `config_lidControlsScreenLock=true`
  - `config_lidKeyboardAccessibility=1`
- `PRODUCT_PROPERTY_OVERRIDES`：`ro.keypad.form_factor=slider`（可选 `slider` / `flip` / `candybar`）

## Argon 图形修复（关键）

原厂 Adreno 304 驱动存在两个叠加问题：
1. GMEM 分块路径在窗口缓冲区产生重复图块 → 通过 `frameworks_native_argon_gpu.patch` + `ro.argon.gpu.direct_rendering=true` 启用 `GL_RENDER_DIRECT_TO_FRAMEBUFFER_QCOM`。
2. 在直接渲染模式下，HWUI 的 `bufferAge` / `partial_updates` 仅重绘脏矩形（例如 `Phone` 闪烁光标或 `Settings` 滚动条渐隐），导致未重绘区域变黑（表现为界面局部消失/切屏黑闪） → 在 `argon_go.mk` 固化：
   ```makefile
   debug.hwui.use_buffer_age=false
   debug.hwui.use_partial_updates=false
   ```
   实测彻底消除局部黑屏与切屏黑闪。
