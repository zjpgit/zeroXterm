# zeroXterm

Windows x64 多标签 SSH 客户端。启动 `srcs/bin/x64/Release/zeroXterm.exe`，点击「新建连接」并输入主机、端口、用户名、密码。首次连接需通过可信渠道核对服务器提供的 SHA-256 主机指纹。已记录的指纹发生变化时会阻止登录。

## 使用

- 在右上角「设置 → 界面语言」选择「简体中文」或「English」，点击「确定」立即生效。首次使用默认为简体中文，下次启动会恢复上次选择。切换语言会保留已打开的 SSH 会话、当前目录和下载任务。连接名称、文件名和终端输出保持原文。
- 按住顶部标题或空白区域可拖动主窗口，双击可最大化或还原。设置右侧竖线后的三个按钮依次为最小化、最大化或还原、关闭。拖动窗口边缘或四角可调整大小。标签栏的「最大化终端」只改变工作区布局。
- 可拖动弹窗顶部的标题区域来移动弹窗。鼠标移到右上角关闭按钮时显示手形指针。点击关闭或按 Esc 可取消本次操作。下载时用 Qt 目录选择器选择本地保存位置。
- 「首页」固定在第一个标签，按时间从新到旧列出最近 20 个成功连接。连接名称可选，留空时显示服务器 IP。使用同一主机、端口和用户名再次连接会更新原记录。升级时会沿用旧版最后填写的一条记录，旧记录未保存 IP 时先显示原主机地址。
- 点击最近连接可预填连接名称、主机、端口和用户名，输入密码后打开新标签。右键可移除记录，不会断开当前会话或删除主机信任记录。
- 点击「新建连接」或右侧标签栏的「+」打开新会话。每个标签有独立的终端、远程目录和下载队列。切换标签时，左侧文件列表和底部任务随之切换，后台连接和下载继续运行。「断开」和「重新连接」仅操作当前标签。
- 首页始终位于左侧。连接较多时，在连接标签上滚动鼠标滚轮，或点击左右箭头横向浏览，不会切换当前会话。拖动标签可调整顺序。悬停可查看完整连接地址。
- 点击标签栏右侧的下拉箭头，或按 Ctrl+Shift+L 打开「所有连接」。输入连接名称、IP、主机、用户名或端口即可筛选。点击一项或用上下方向键和回车切换，按 Esc 收起。
- 点击标签上的 ×、按 Ctrl+Shift+W 或从右键菜单关闭连接时，都会弹窗确认。默认选中「取消」，按 Esc 或点击弹窗右上角 × 也会保留连接。右键菜单支持关闭当前、其他、右侧或全部连接，范围以右键点击的位置和排列顺序为准。批量关闭只确认一次，若有未完成的下载会在同一弹窗提示数量。
- Ctrl+Shift+T 新建连接，Ctrl+Tab 和 Ctrl+Shift+Tab 前后切换，Ctrl+Shift+W 关闭当前连接标签。关闭最后一个连接后回到首页。
- 在终端执行 `cd` 后，左侧跟随当前标签的实际工作目录。路径无效或工作目录未变化时，左侧保持原位置。可在左侧双击目录或输入绝对路径独立浏览，右键复制完整路径或下载。左侧操作不会向终端发送命令。
- 自动跟随需要 SFTP。Linux 下客户端通过带 PTY 的 SSH exec 启动交互式登录 Shell，通过 SFTP 读取 `/proc/<Shell PID>/cwd`。也支持 Shell 发出的 OSC 7 目录通知。若服务器禁用 exec，客户端会尝试普通 Shell。若两种目录来源都不可用，仍可手动浏览。
- 选中文件或目录后点击「下载」并选择本地父目录。同一标签内的任务串行执行，支持暂停、继续、取消和重试。暂停正在传输的任务也会让同一标签内的后续任务等待。右侧详情按钮可查看成功、跳过和失败的数量及路径。
- 目录包含隐藏文件、空目录。跳过符号链接、特殊文件、不支持的文件名和无权限项目。下载到同目录临时文件，核对大小并写入成功后改名。取消会保留已完成的文件，重试从头传输。
- 终端支持方向键、Tab、Ctrl+C、Ctrl+Shift+C 复制、Ctrl+Shift+V 粘贴、Ctrl+Shift+F 查找。粘贴多行文本前可先预览。齿轮按钮设置字号，拖动中间分隔条调整面板宽度。
- 远程服务器须允许密码认证和 PTY。文件功能需要同一 SSH 连接上的 SFTP 子系统。SFTP 不可用时可继续使用 Shell，点击左侧刷新重试。仅提供 Ed25519 主机密钥的服务器与本次 WinCNG 构建不兼容。
- 客户端使用 Qt 的 QSettings 记录最近连接的名称、主机、IP、用户名、端口和连接时间，以及界面设置、下载位置和已信任指纹，不保存密码。错误日志位于 Qt 的 AppLocalDataLocation 下的 `errors.log`。日志不记录终端内容。

## VS2022 构建

使用 Desktop development with C++、v143、Windows 10/11 SDK 和 Qt 5.13.0 的 msvc2017_64 套件。解决方案直接调用 moc、rcc 和 windeployqt，无需 Qt VS Tools。用 VS2022 打开 `srcs/projects/zeroXterm.sln`，选择 x64 的 Debug 或 Release 后构建。默认通过 QTDIR 定位 Qt，未设置时使用本机路径。也可在 VS2022 x64 开发者命令提示符中从本目录运行以下命令。

```bat
msbuild srcs\projects\zeroXterm.sln /m /p:Configuration=Release /p:Platform=x64 /p:QtDir=C:\Qt\Qt5.13.0\5.13.0\msvc2017_64
```

输出在 `srcs/bin/x64/<配置>`。复制给其他机器时请保留整个 Release 目录及插件子目录，并确保安装 x64 Microsoft Visual C++ 2015–2022 运行库。另提供 `srcs/projects/zeroXterm.pro` 供 qmake 使用。自动部署 Qt 的步骤在 VS 工程中。

## 语言包

VS2022 和 qmake 构建时会使用 Qt 5.13 的 `lrelease` 生成语言包。发布时请保留程序旁的 `translations` 目录，包括 `zeroXterm_zh_CN.qm`、`zeroXterm_en_US.qm` 和 Qt 内置控件使用的 `qt_zh_CN.qm`。Qt 控件的英文使用内置原文。更新语言包时，退出客户端后将压缩包里的 `translations` 目录解压到 `zeroXterm.exe` 所在目录。

应用译文保存在 `srcs/resources/translations`。新增文字时使用 `I18n::tr`，需要随设置即时更新的控件使用 `I18n::bind` 和 `QT_TRANSLATE_NOOP("I18n", "...")`。在已配置 Qt 环境的 `srcs` 目录执行以下命令，使用 Qt Linguist 补齐两份 TS 的译文后再编译。

```powershell
lupdate sources -no-obsolete -locations none -ts resources/translations/zeroXterm_zh_CN.ts resources/translations/zeroXterm_en_US.ts
linguist resources/translations/zeroXterm_zh_CN.ts resources/translations/zeroXterm_en_US.ts
lrelease resources/translations/zeroXterm_zh_CN.ts resources/translations/zeroXterm_en_US.ts
```

## 目录与依赖

| 目录 | 用途 |
| --- | --- |
| srcs/projects | VS2022 和 qmake 工程、依赖重建脚本 |
| srcs/sources/common、login、workbench | 错误日志、公共控件、登录与主界面 |
| srcs/sources/net | 独占 SSH 会话的工作线程、SFTP 浏览、下载和路径检查 |
| srcs/sources/widgets | 基于 libvterm 的终端渲染、键盘、选择、查找及滚动历史 |
| srcs/resources | SVG、QSS、Qt 资源清单、第三方许可 |
| srcs/tests | QtTest 与本机测试服务器 |
| srcs/build、bin | 中间构建文件及运行目录 |
| thirdparty/include、lib、bin | 预编译 x64 依赖 |

项目已经包含以下库的编译产物，正常编译客户端无需联网。

- [libssh2 1.11.1](https://github.com/libssh2/libssh2/tree/libssh2-1.11.1) 使用 Windows CNG 和 ECDSA，动态链接。Debug、Release 共用导入库和 DLL。
- [libvterm 0.3.3](https://github.com/neovim/libvterm/tree/v0.3.3) 使用 MSVC C11 静态编译，分别生成 vterm.lib 和 vtermd.lib。

重建第三方库时，在 VS2022 的 x64 开发者环境中运行 `pwsh -File srcs/projects/build-deps.ps1`。需要 PowerShell 7、CMake、Perl、curl 和 tar。脚本从 GitHub 获取固定版本的源码并校验摘要，在 `srcs/build/deps` 编译，向 thirdparty 仅复制头文件、库及 DLL。

## 回归测试

从 VS2022 x64 开发者环境运行 `pwsh -File srcs/tests/run-tests.ps1`。需要 Python 3.12 及 pip。脚本把测试专用 AsyncSSH 安装到 `srcs/build/testpython`。测试服务器仅监听 127.0.0.1 随机端口，临时生成主机密钥和文件，使用独立测试配置。它提供真实 SSH/SFTP 通道和受控的命令回显，不调用本机系统 Shell。

QtTest 覆盖双标签切换、后台目录同步、相对路径和含空格路径、失败的 cd、连续 OSC 7 通知、单独断开与重连、禁用 exec 和 SFTP、终端中文和快捷键、主机指纹拒绝与变更、密码失败、递归和单文件字节比对、重名保护、权限错误、取消及断网清理。测试服务器模拟 Shell 工作目录和 proc 链接。上线前还应在目标 Linux 服务器核验登录环境、目录跟随、交互式程序、网络延迟和大目录性能。
