# 参与开发

先谢谢愿意一起折腾。这个分支的原则很简单：**功能逻辑不动，只改外观和本地化**。

## 什么改动会被接受

- 外观层：`src/ui/ui_theme.*` 的配色、圆角、绘制顺序、新主题；设置页「外观参数」区的新选项
- 本地化：`src/translations.inc` 新增文案、`data/vehicles.tsv` 的 `display_zh` 修正
- 编译与文档：CMake、README、使用说明、示例脚本
- 上游功能的 bug 修复：请先向上游提，或在本仓库单独说明「与外观无关」

## 什么改动不会被接受

- 重写注入/内存读写/焦点锁等核心逻辑而不说明原因
- 提交编译产物（`*.dll`、`*.exe`、`build/`、`out/`、`.vs/`）——`.gitignore` 已覆盖
- 提交无授权来源的壁纸、字体、游戏原始资源
- 把 UI 改成「自绘整窗 + 每秒重建纹理」这类会闪烁或掉帧的写法

## 提交流程

1. Fork 本仓库，新建分支：`feat/xxx` 或 `fix/xxx`
2. 本地编译并跑测试：

   ```bat
   cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
   cmake --build build --config Release
   ctest --test-dir build -C Release --output-on-failure
   ```

3. 确认 `ctest` 5/5 通过；外观改动附截图（可用 `GTA6_PREVIEW_*` 钩子抓 4K 图）
4. 提交信息用一句话说清「改了什么、为什么」，例如：
   `ui: 降低 Lv3 模糊半径，避免 4K 下边缘发糊`
5. 发起 Pull Request，描述里写复现步骤与截图

## 代码风格

- C++20，跟随现有文件风格（4 空格缩进、`snake_case`、`constexpr` 优于宏）
- 新增文案走 `translations.inc`，不要在代码里写死中文
- 新增载具名只改 `data/vehicles.tsv`，然后运行 `python tools/import_vehicle_catalog.py` 重新生成 `.inc`

## 许可证

提交即表示同意以本仓库的 MIT 许可证发布你的贡献。
