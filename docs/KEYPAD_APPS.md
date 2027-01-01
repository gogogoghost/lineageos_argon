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

全部 15 个模块（原生 `SystemUI`、`TrebuchetGo`、`Settings`、`Camera2`、`PackageInstaller` 已 **100% 移除**）：

- **`/system/priv-app/`（`platform` 签名特权模块）**：
  - `KeypadSystemUI`：透明沉浸式状态栏（`28dp` / `240×21px`，含实时橙色输入法模式胶囊）、事件通知与快捷控制面板（Wi-Fi/蓝牙/手电筒/静音/设置/清通知）、形态感知物理锁屏（`ro.keypad.form_factor=slider|flip|candybar`）、统一电源菜单
  - `KeypadSettings`：无 AOSP 原生跳转的完整设置套件（含 `directBootAware` `FallbackHome`、Wi-Fi 隐藏网络、蓝牙扫描配对/重命名、飞行模式、电池/存储、日期时间/时区/手动设时、「语言与输入法」含多语言 T9 键盘开关、连点 7 次版本号解锁开发者选项、独立 `AppDetailsActivity` 清缓存/清数据与实时权限开关）
  - `KeypadPush` 提供按需启用的 FCM 和 UnifiedPush 服务。
  - `KeypadInstaller`：基于 `PackageInstaller.Session` 的功能机安装/卸载器，并内置 `GrantPermissionsActivity` 完全接管系统运行时权限弹窗
- **`/system/app/`**：`KeypadLauncher`、`KeypadBrowser`、`KeypadIME`、`KeypadPhone`、`KeypadContacts`、`KeypadMessages`、`KeypadCalendar`、`KeypadClock`、`KeypadCalculator`、`KeypadFiles`、`KeypadCamera`
  - `KeypadBrowser`（`cc.jaxy.oos.browser`）：双模式功能机浏览器（`99 KB` APK），基于系统内置单进程 **Chromium WebView `138.0.7204.63`** + 虚拟指针/滚屏双模式（`*` 切换、`2/8` 翻页、`1/3` 缩放、`0` 地址栏、内置广告拦截与无图省流）及一键（`5`）极速纯文本阅读模式。
  - `KeypadIME`（`cc.jaxy.oos.ime`）：自研轻量多语言 T9/拼音输入法（`1.1 MB` APK、实测约 `14 MB` PSS），内置中/英/法/德/西/俄/日 7 种离线二进制词典（`ime/scripts/build_dicts.py`）与词频自学习；支持 `#` 短按切语言/长按弹窗选模式、`1` 智能标点、`*` 3×3 标点/符号/彩色 Emoji 面板（配合 `NotoColorEmoji.ttf`）、`BACK` 智能退格，并与状态栏实时同步输入法徽章。

## 保留数据的签名更新

先核对系统、应用和已安装更新的包名、证书和版本号。同签名时令内置版本号高于已有覆盖包，更新后用 `pm path` 核对实际路径。旧测试密钥与正式密钥不一致时先制定数据迁移方案，避免直接删除应用目录。

~~~sh
export ARGON_RELEASE_OUT="$PWD/out/argon-los15.1/release-keypad16"
./scripts/build-argon-release.sh
./scripts/build-argon-system-ota.sh
~~~

第一个脚本生成含启动镜像的完整发布包。第二个脚本从同一次发布生成 `orangeos-argon-system-*-signed.zip`，仅适用于启动镜像兼容、system 为 800 MiB 且对应 mmcblk0p29 的 Argon。用自编译 Recovery 安装，等待 `System verified` 和状态 0。校验包含写入数据与置零的块，擦除区的内容不固定。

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
