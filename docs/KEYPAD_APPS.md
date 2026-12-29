# Argon 功能机键盘应用（引用 `android_dumb_apps`）

为了避免在不同设备项目间重复维护应用源码，功能机应用套件与独立 SystemUI 已抽离至独立共享仓库：

```text
~/project/android_dumb_apps
```

远端地址：`git@github.com:gogogoghost/android_dump_apps.git`

本仓库（`lineageos_argon`）不再保留 `apps/` 副本，仅保存轻量的构建与集成桥接文件：

- [device/nokia/argon/keypad/Android.mk](../device/nokia/argon/keypad/Android.mk)：当 `ANDROID_DUMB_APPS_DIR` 与 `ANDROID_DUMB_APPS_APK_DIR` 已设置时，直接 `include $(ANDROID_DUMB_APPS_DIR)/lineageos/Android.mk`
- [device/nokia/argon/argon_go.mk](../device/nokia/argon/argon_go.mk)：`include $(ANDROID_DUMB_APPS_DIR)/lineageos/dumb_apps.mk` 引入 `PRODUCT_PACKAGES`
- [scripts/build-keypad-apps.sh](../scripts/build-keypad-apps.sh)：转发至 `$(ANDROID_DUMB_APPS_DIR)/scripts/build-apks.sh`
- [scripts/build-argon-los15.sh](../scripts/build-argon-los15.sh)：自动定位兄弟目录 `../android_dumb_apps`（也可通过环境变量 `ANDROID_DUMB_APPS_DIR` 覆盖），同步 `overlay/` 与 `keylayout/`，并清理旧版 `system/app/KeypadSettings`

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

## 应用与特权配置

全部 12 个模块：

- **`/system/priv-app/`（`platform` 签名特权模块）**：
  - `KeypadSystemUI`：透明沉浸式状态栏（`28dp` / `240×21px`）、事件通知面板、形态感知物理锁屏（`ro.keypad.form_factor=slider|flip|candybar`）、统一电源菜单
  - `KeypadSettings`：无 AOSP 原生跳转的完整设置套件（Wi-Fi 隐藏网络、蓝牙扫描配对、移动网络、日期时间/时区/手动设时、语言切换、`ADB debugging` 开关、独立 `AppDetailsActivity` 与实时权限开关）
  - `KeypadInstaller`：基于 `PackageInstaller.Session` 的功能机安装/卸载器（`ACTION_INSTALL_PACKAGE` 仅声明 `content://` 以避免与 `com.android.packageinstaller` 冲突导致 `getRequiredInstallerLPr()` 启动异常；保留 `com.android.packageinstaller` 用于运行时权限弹窗）
- **`/system/app/`**：`KeypadLauncher`、`KeypadPhone`、`KeypadContacts`、`KeypadMessages`、`KeypadCalendar`、`KeypadClock`、`KeypadCalculator`、`KeypadFiles`、`KeypadCamera`

> 从早期 `testkey` 版本的 `KeypadSettings` 升级到 `platform` 签名版本时，需先清除 `/data/app/org.argon.keypad.*` 与 `/data/app/com.android.systemui-*` 并刷入完整 `system.img`，不能直接 `adb install -r` 覆盖。

## UI 设计与操作规范

采用 **OrangeOS** 扁平深色主题（参考 `~/project/oos`：主橙 `#FF7A00`、底色 `#0D1016` → `#141317` → `#29190E` 垂直渐变、纯背景色变表示选中态、无多余线框），针对 240×320 (`ldpi`) 屏深度优化：

- **全透明沉浸式状态栏**：`StatusBar` 窗口 `PixelFormat.TRANSLUCENT`（通知展开恢复 `#0D1016`），禁用 Android 8.1 `-touch` 的 `defaultFocusHighlightEnabled` 消除 10% 白色灰罩。
- **统一底部弹窗与控件**：`KeypadDialogs`（选项带 `1–9` 快选、确认、输入、实时滑块）、`MenuActivity.Item.toggle` Switch 开关组件。
- **待机 / 锁屏**：居中橙片标志、大时钟、日期、事件入口与 4 槽矢量箭头快捷条；滑盖/翻盖形态下合盖锁屏休眠、开盖自动解锁。
- **九宫格菜单**：`1–9` 快启、移动排序持久化、非系统应用卸载、`App info` 跳转至 `KeypadSettings` 的独立 `AppDetailsActivity`。
- **按键语义与防抖**：`gpio-keys.kl` 映射 `key 116 ENDCALL`，配合 `end_button_behavior=3`（`HOME | SLEEP`）；DTS `matrix-keypad` 与 `gpio-keys` 防抖为 `35ms` / `20us`。

## 形态与物理盖子配置

- `device/.../overlay/frameworks/base/core/res/res/values/config.xml`：`config_lidControlsSleep=true`、`config_lidControlsScreenLock=true`、`config_lidKeyboardAccessibility=1`
- `device/.../overlay/frameworks/base/core/res/res/values/dimens.xml`：`status_bar_height=28dp`
- `PRODUCT_PROPERTY_OVERRIDES`：`ro.keypad.form_factor=slider`（可选 `slider` / `flip` / `candybar`）

## Argon 图形修复（关键）

1. `frameworks_native_argon_gpu.patch` + `ro.argon.gpu.direct_rendering=true`：启用 `GL_RENDER_DIRECT_TO_FRAMEBUFFER_QCOM`。
2. `debug.hwui.use_buffer_age=false`、`debug.hwui.use_partial_updates=false`：彻底消除直接渲染模式下 HWUI 局部重绘导致的黑屏与切屏黑闪。
