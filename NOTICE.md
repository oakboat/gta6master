# NOTICE

## 上游项目

本仓库是 GTAVI Master 的衍生分支，原始项目与大部分代码来自：

- **oakboat/gta6master** — <https://github.com/oakboat/gta6master>
- 上游许可证：MIT，`Copyright (c) 2026 gta6master contributors`
- 本分支基于上游提交 `c003f0b`（2026-12-09）

按 MIT 许可证要求，仓库保留上游 `LICENSE` 原文与版权声明；本分支新增/修改的文件同样以 MIT 发布。

## 第三方依赖

依赖由 CMake `FetchContent` 在编译时拉取，不随仓库分发，各自的许可证文件会随安装产物一起复制：

| 依赖 | 版本 | 许可证 |
| --- | --- | --- |
| Dear ImGui | v1.92.6 | MIT（`LICENSE-Dear-ImGui.txt`） |
| MinHook | v1.3.4 | BSD 2-Clause（`LICENSE-MinHook.txt`） |
| Lua | 5.4.8 | MIT（`LICENSE-Lua-5.4.txt`） |

## 主题壁纸（themes/）

`themes/` 里的 5 张示例壁纸仅用于演示界面效果，**不在 MIT 许可证覆盖范围内**，请勿将其视为可自由再分发的素材。

公开发布前建议二选一：

1. **换成自己的图**：把 `themes/*.png` 替换为自绘、自制或明确可商用的壁纸（CC0 / 已购买授权），并在本文件里注明来源与许可证；
2. **从仓库移除**：`git rm -r themes` 后提交，只保留 `themes/README.md` 说明放置方式，让用户自备壁纸。

## 商标与游戏内容

GTA、Grand Theft Auto 及相关名称、素材为 Rockstar Games / Take-Two 的商标或版权财产。本仓库不包含任何游戏原始资源文件，仅为单机模式下的外部工具代码；使用者需自行拥有正版游戏与相应运行环境。
