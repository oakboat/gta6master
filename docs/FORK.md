# 分支说明 · 毛玻璃界面 + 载具汉化

本仓库是 [oakboat/gta6master](https://github.com/oakboat/gta6master) 的衍生分支，基于上游提交 `c003f0b`（2026-12-09）继续开发。
上游功能逻辑一律保持原样，本分支只做两件事：**换外观**、**加中文名**。

## 一、毛玻璃界面（外观层）

- 新增 `src/ui/ui_theme.hpp` / `ui_theme.cpp`：用 WIC 解码壁纸，降采样后做高斯模糊生成模糊副本，再叠加清晰底图，形成「透光不透视」的玻璃质感；提供圆角卡片、边框、主题色。
- `src/app.cpp`：窗口 840×780 → 900×820；自绘圆角面板 + 半透明底 + 主题背景 + 描边；标题栏显示「当前主题：xxx」；**菜单内按 F2 循环切换主题**。
- 设置页顶部新增「外观参数」区：背景选择、重新识别 themes、打开 themes 文件夹、恢复默认、背景/卡片/整体不透明度、毛玻璃强度 Lv0–3、圆角、主题色、铺满/适应、浅色/深色/无色调。
- 配置保存在 `%LOCALAPPDATA%\gta6master\ui_theme.ini`，删除即恢复默认。

## 二、载具汉化

- `data/vehicles.tsv` 新增 `display_zh` 列，`src/vehicle_catalog.inc` 由 `tools/import_vehicle_catalog.py` 重新生成（`Preset` 增加第 5 个字段）。
- 中文界面下车型下拉显示中文名，英文界面自动回到英文名；搜索框同时匹配中文名、英文名、内部名；悬停显示「英文名 · 内部模型名」。
- `spawn_vehicle` 等 Lua 接口的 model 参数额外接受中文名，旧的英文名/内部名调用不受影响。
- 329 款载具全部汉化，完整对照表见 [载具中文名对照表.md](../载具中文名对照表.md)。

## 三、没有改动的东西

焦点锁、故障保护、Lua 脚本系统、载具生成、玩家进度、武器目录、会话/日志等模块全部保持上游实现。测试覆盖与上游一致：`ctest` 5/5 通过。

## 四、编译

```bat
cmake -S . -B build-release -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=OFF
cmake --build build-release --config Release --target gta6master_module gta6master_app gta6master_cli
cmake --install build-release --config Release --prefix dist
```

更详细的步骤、抓图钩子（`GTA6_PREVIEW_TAB/DPI/CAPTURE`，仅 `BUILD_TESTING=ON` 构建启用）见 [源码编译说明.md](../源码编译说明.md)。

## 五、已知坑

- `ui_theme.cpp` 里的局部变量不要改回 `small`，会和 Windows SDK 的 `small` 宏冲突。
- 主题壁纸按「安装目录 `themes\` → `%LOCALAPPDATA%\gta6master\themes\`」顺序查找。
