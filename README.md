# LAVFilters + AV3A (Audio Vivid / 菁彩声) 云端编译工程

本工程通过 GitHub Actions (`windows-2022`) 自动编译集成 **[MOLAN-AV3A](https://github.com/baiji6/MOLAN-AV3A)** 的 **x64 Release 版 LAV Filters**，免除在本机安装数 GB 的 Visual Studio 与 MSYS2。

## 目录说明

- `.github/workflows/build-lavfilters-av3a.yml`：云端编译工作流
- `ffmpeg-av3a/libavcodec/libmolan_av3a.c`：FFmpeg `av3a` 音频解码器封装（调用 `molan_av3a` C API）
- `scripts/patch_ffmpeg.py`：幂等锚点补丁脚本（注册 `AV_CODEC_ID_AV3A`、`av3a` 解码器、MP4 `'av3a'` 标签、MPEG-TS `'AV3A'` descriptor）
- `scripts/patch_lavfilters.py`：幂等锚点补丁脚本（新增 `MEDIASUBTYPE_AV3A` / `Codec_AV3A`，并在 `build_ffmpeg_msvc.sh` 链接 `molan_av3a.lib`）
- `register-lav-av3a.bat`：解压编译产物后的一键注册/卸载脚本

## 使用步骤

### 1. 推送到你的 GitHub 仓库
```powershell
git init
git add .github ffmpeg-av3a scripts register-lav-av3a.bat README.md
git commit -m "Add LAVFilters AV3A cloud build workflow"
git branch -M main
git remote add origin https://github.com/<你的用户名>/<你的仓库名>.git
git push -u origin main
```

### 2. 下载编译产物
1. 打开 GitHub 仓库的 **Actions** 页，等待 `Build LAVFilters with AV3A (MOLAN-AV3A)` 运行完成（也可手动点 **Run workflow**）。
2. 在运行结果底部下载 **`LAVFilters-x64-AV3A`** 压缩包并解压到固定目录（例如 `D:\Tools\LAVFilters-AV3A\`）。

### 3. 注册到 Windows 并配置 PotPlayer
1. **右键以管理员身份运行** `register-lav-av3a.bat`（注册 `LAVSplitter.ax`、`LAVAudio.ax`、`LAVVideo.ax`）。
2. 打开 **PotPlayer** → 按 `F5` → **滤镜** → **全局滤镜优先权** → **添加已注册的滤镜...**：
   - 添加 `LAV Splitter Source`、`LAV Audio Decoder`，均设为 **优先使用 (Prefer)**。
3. 重新打开含 AV3A 音轨的 MP4/M4A/TS 文件，确认声音解码器显示为 `LAV Audio Decoder (av3a)`。

## 卸载
以管理员身份运行：
```cmd
register-lav-av3a.bat uninstall
```

## 已知说明
- 仅构建 **x64 Release**；请确认你的 PotPlayer 为 64 位版本（`PotPlayerMini64.exe`）。
- 上游 `LAV/FFmpeg` 仓库托管在 `gitea.1f0.de`，若 Actions 中子模块克隆失败，可在 `.gitmodules` 将 `ffmpeg` 指向 `https://github.com/Nevcairiel/FFmpeg.git`。
- `MOLAN-AV3A` 基于 UWA 发布的 AVS3-P3 参考解码器（RMv3.3.1），输出交织 16-bit PCM；其许可证遵循 [UWA Code Sharing Policy](http://www.theuwa.com/UWA_Code_Sharing_Policy.pdf)。
