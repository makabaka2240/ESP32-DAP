# 从本地工程发布到 GitHub

以下示例适合 Linux、Git 和 GitHub CLI（`gh`）。首次发布包含两步。先把源代码推送到仓库，再把已验证的固件放到 GitHub Releases。无需把 build 目录提交到仓库。

## 1. 选择发布目录

在只含待公开文件的**项目根目录**打开终端。这里应该能看到 `README.md`、`CMakeLists.txt`、`main/` 和 `.github/`。保留原开发目录作为备份，后续尽量在同一个 Git 工作目录维护。

```bash
pwd
ls -a
git status
```

只有在全新的源码目录、`git status` 提示还不是 Git 仓库时，才执行以下初始化。

```bash
git init -b main
```

如已经是仓库，请先检查 `git log --oneline -5`、`git branch --show-current` 和 `git remote -v`，确认历史可公开、远程地址正确。已有仓库不需要重新初始化或重复创建远程仓库。不要强制推送覆盖旧历史。

## 2. 审查首次提交

```bash
git add .
git diff --cached --stat
git diff --cached --name-only
git diff --cached -- sdkconfig.defaults main/Kconfig.projbuild
git config user.name
git config user.email
```

- 确认包含 `.github/`、`.gitignore`、`version.txt`、`sdkconfig.defaults`、`dependencies.lock`、源码和许可文件。
- 排除 `sdkconfig`、`build*/`、`managed_components/`、`dist/`、`.env`、私钥、Wi-Fi 密码、个人路径、固件回读和 PC-DAP。用 `git rm --cached -- 文件路径` 可从暂存区移除误加的新文件并保留磁盘副本。忽略规则无法清理既有提交历史。
- 提交姓名和邮箱会公开。如果未设置或想保护私人邮箱，可在 GitHub **Settings → Emails** 复制自己的 noreply 地址，再用 `git config user.name "你的显示名"` 和 `git config user.email "你的 noreply 地址"` 设置当前仓库的身份。

确认后创建本地提交。

```bash
git commit -m "Initial ESP32-DAP v0.1.0 test release"
git status --short
```

## 3. 登录并上传源码

先检查登录账号。尚未登录时执行 `gh auth login`，选择 GitHub.com、HTTPS、浏览器登录，并同意配置 Git 凭据。只在 GitHub 页面完成授权，不向他人提供验证码或令牌。

```bash
gh auth status
```

**新建公开仓库时，下面的命令会立即公开提交内容。** 如果想先私下检查，改用 `--private`。仓库已存在时跳过创建。

```bash
gh repo create ESP32-DAP --public --source=. --remote=origin --push \
  --description "ESP32-S3 CMSIS-DAP debug probe with USB, optional Wi-Fi programming, SWD and UART bridging"
gh repo view --web
```

**如果已在网页新建空仓库**，首次创建时不要勾选 README、.gitignore 或 License。改用以下两行，替换 GitHub 用户名，已有正确 origin 则只执行第二行。

```bash
git remote add origin https://github.com/你的用户名/ESP32-DAP.git
git push -u origin main
```

如提示缺少 workflow 权限，使用 `gh auth refresh -h github.com -s workflow` 完成授权，检查 `git remote -v` 后重试 `git push -u origin main`。如果远程已有独立提交，先拉取并检查历史，不要直接覆盖。

## 4. 检查仓库和自动构建

- 打开 **Actions → ESP32-S3 firmware**，确认 USB 和 Wi-Fi 两项均成功。USB 构建运行主机测试并上传固件 ZIP 和校验文件。Wi-Fi 构建使用临时随机密码，只编译，不上传。工作流不会自动创建 Release。
- 检查首页、图片和许可证。建议在仓库 Settings 的安全设置中开启 **Private vulnerability reporting**。
- 在仓库首页 **About** 旁点击齿轮，可添加 `esp32s3`、`cmsis-dap`、`swd`、`debug-probe`、`esp-idf`、`tinyusb`、`pyocd`、`openocd`、`rfc2217` 等 Topics。
- [PC-DAP](https://github.com/makabaka2240/PC-DAP) 单独维护。接口变化时请更新双方 README、[兼容说明](PC_DAP.md)和发布说明。

## 5. 发布 v0.1.0 测试固件

1. 在同一提交的 Actions 页面下载 `ESP32-DAP-usb`，解开外层压缩包，找到 `ESP32-DAP-v0.1.0-usb.zip` 和 `ESP32-DAP-v0.1.0-usb.zip.sha256`。也可选用同一份源码本地构建的这两个文件。**不要混用不同构建的压缩包与校验文件。**
2. 按[烧录说明](FLASH.md)校验，尽量先在匹配板型上试刷，检查 USB 枚举、UART 回环、SWD 下载及读回。按[验证记录](TESTING.md)注明未完成的项目。发布前复核第三方许可和 USB 标识使用权。
3. 打开仓库 **Releases → Draft a new release**，选择 **Choose a tag**，新建 `v0.1.0`。Target 选择构建通过的提交，标题填 `ESP32-DAP v0.1.0 (USB test build)`。
4. 参考[更新日志](../CHANGELOG.md)写明板型、默认关闭 Wi-Fi、合并镜像覆盖 NVS、已测和未测项。把上述 ZIP 和 `.sha256` 都拖入附件区。GitHub 会自动提供源码归档。
5. 勾选 **Set as a pre-release**。先用 **Save draft** 检查附件和说明，确认后点击 **Publish release**。打开发布页下载并再次验证校验值。

## 6. 后续迭代

更新 `version.txt`、更新日志、烧录文档中的文件名和测试记录。确认本地改动已提交，标签对应的版本号一致。激活 ESP-IDF v5.5.4 后可以在仓库根目录重建发布包。

```bash
python -m unittest discover -s tests -v
python scripts/release.py
cd dist
sha256sum -c *.zip.sha256
```

脚本使用临时源码目录和默认配置。二进制包只包含 USB 版，合并镜像来自本次构建。每个版本请使用独立标签，不要替换已发布标签下的固件。
