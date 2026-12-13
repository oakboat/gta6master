# 上传到 GitHub 的完整步骤

已按你的账号 **ikun35719** 写好。仓库沿用你已经 Fork 出来的 `ikun35719/gta6master`——这样能保留 fork 关系，以后可以直接给上游提 PR，别人也能看到它来自 oakboat/gta6master。

第一次做建议照 A 路线走完，每一步都写了「怎么确认成功」。

## 0. 先装 Git

本机现在还没有 git（`git --version` 会报 not recognized）。

- 命令行：<https://git-scm.com/download/win>，一路默认下一步
- 图形界面：GitHub Desktop <https://desktop.github.com>

装完确认：

```powershell
git --version
```

顺手把中文文件名显示修好（否则 `git status` 里中文会变成 `\344\270\255`）：

```powershell
git config --global core.quotepath false
```

---

## A 路线：推到你已经 Fork 的仓库（推荐）

### A1. 克隆你的 fork

```powershell
cd E:\GTA6Build\v3
git clone https://github.com/ikun35719/gta6master.git repo
cd repo
git remote add upstream https://github.com/oakboat/gta6master.git
git fetch upstream
git log --oneline -3
```

确认最新提交对得上上游基线（`c003f0b` 附近）。如果落后了，先 `git merge upstream/main` 再继续。

### A2. 把打包好的文件覆盖进去

把 `GTA6Master_开源仓库_可直接上传_2026-12-13.zip` 解压出的 `gta6master-glass-zh` 里的内容，整个覆盖到 `E:\GTA6Build\v3\repo`（覆盖不会动 `.git` 目录）。

命令行做法：

```powershell
robocopy "解压目录\gta6master-glass-zh" "E:\GTA6Build\v3\repo" /E /NFL /NDL /NJH /NJS
```

覆盖完 `git status` 应该是一堆 modified + 一堆 new file，**并且不该出现** `build/`、`out/`、`.vs/`、`*.dll`、`*.exe`。`.gitignore` 已经挡掉了。

### A3. 提交

```powershell
git add -A
git status
git commit -m "毛玻璃 UI + 329 款载具中文名（基于上游 c003f0b）"
```

提示没配置身份时：

```powershell
git config --global user.name "kylin"
git config --global user.email "你的邮箱"
```

### A4. 推送

```powershell
git push origin main
```

推完刷新 <https://github.com/ikun35719/gta6master>，README 里应该能看到两张界面截图和「这是 glass-zh 分支」那段说明。

> 想保留 `main` 与上游一模一样、把改动放单独分支，就改成 `git checkout -b glass-zh` 再提交、`git push -u origin glass-zh`，然后在 Settings 里把默认分支切到 `glass-zh`。

### A5. 打标签，自动发版

仓库里已经带了 `.github/workflows/build.yml`：推 `v*` 标签时自动用 MSVC 编译、跑 ctest、打包 zip、算 SHA256 并创建 Release。

```powershell
git tag -a v1.1 -m "载具汉化 + 毛玻璃 UI"
git push origin v1.1
```

到 **Actions** 页看进度；成功后 **Releases** 里会出现 `gta6master-v1.1-windows-x64.zip` 和同名 `.sha256`。

Actions 报权限错误：**Settings → Actions → General → Workflow permissions** 选 **Read and write permissions**，再重跑。

---

## B 路线：不想要 fork 标签，新建独立仓库

1. 网页 <https://github.com/new>：名字 `gta6master-glass-zh`，**Public**，**不要**勾 README / .gitignore / license（本地已有，会冲突）。
2. 在本地项目目录里：

```powershell
cd E:\GTA6Build\v3\gta6master-glass-ui-v3
git init -b main
git add .
git status                 # 同样不该出现构建产物
git commit -m "毛玻璃 UI + 载具汉化：基于上游 c003f0b"
git remote add origin https://github.com/ikun35719/gta6master-glass-zh.git
git push -u origin main
```

这条路线只有一条提交历史，没有上游的 commit 记录，不能直接给上游提 PR，但 `NOTICE.md` 写清了归属，MIT 的署名要求是满足的。

---

## 门面设置（五分钟，两条路线都要做）

仓库首页右侧齿轮 **About**：

- Description：`GTA VI 修改器 · 毛玻璃 UI + 329 款载具中文名（基于 oakboat/gta6master）`
- Topics：`gta6` `gta6-trainer` `imgui` `d3d11` `frosted-glass` `chinese` `windows-x64`

**Settings → General**：确认 Issues 开启。issue 模板的 `config.yml` 已经指向 `ikun35719/gta6master`，如果走 B 路线记得把里面的仓库名一起改掉。

## 以后同步上游

```powershell
git fetch upstream
git merge upstream/main
```

冲突基本只会出现在 `src/app.cpp`（外观层改动最多）、`CMakeLists.txt`、`translations.inc`。原则是「保留上游的功能代码，保留我们的绘制代码」，合并后重新编译 + ctest。

## 发布前检查清单

- [ ] `themes/` 里的示例壁纸有授权，或已换成自己的图 / 已从仓库删除（见 `NOTICE.md`）
- [ ] 没提交 `dist/`、`build/`、`out/`、`.vs/`、任何 `*.dll` / `*.exe` / `*.pdb`
- [ ] `README.md` / `README.zh-CN.md` 顶部截图是最新界面
- [ ] `LICENSE` 保留了上游 `Copyright (c) 2026 gta6master contributors`
- [ ] `CHANGELOG.md` 有本次版本条目
- [ ] 源码与文档里没有本机绝对路径（`E:\GTA6Build\...` 这类）
- [ ] 没有提交任何密钥、token、`.env`

## 常见坑

| 现象 | 原因 / 处理 |
| --- | --- |
| `git status` 全是 build 文件 | `.gitignore` 没生效或被覆盖；`git rm -r --cached build out .vs` 后重新 add |
| 中文文件名显示成 `\344\270\255` | `git config --global core.quotepath false` |
| 推送被拒，提示文件超过 100MB | 别提交 4K 抓帧/原始 BMP，文档图用 `docs/images/` 里压过的 jpg |
| `push` 报 `non-fast-forward` | fork 上已有别的提交，先 `git pull --rebase origin main` 再推，别直接 `--force` |
| Actions 里 ctest 失败 | 少 `-C Release`；workflow 已带，检查是否改了构建参数 |
| Release 里没有 zip | tag 必须 `v` 开头，且要先 push 完 main 再 push tag |
| 网页上看不到截图 | 图片必须是相对仓库根的路径，并且已 `git add` |
