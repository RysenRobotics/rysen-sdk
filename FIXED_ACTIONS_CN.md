<div align="right">
  <strong>中文</strong> | <a href="FIXED_ACTIONS.md">English</a>
</div>

# ApexHand 固定动作示例

本 SDK 提供五组 ApexHand 固定动作案例，分别有独立 C++ 和 Python 文件，适用于**左手**，使用公开 SDK 接口。
动作角度和轨迹已包含在文件内，无需另外的动作 JSON 或私有头文件。

| 文件名 | 动作 |
| --- | --- |
| `ok` | 初始姿态 → OK 手势，保持 3 秒 → 初始姿态 |
| `grasp` | 五指抓取姿态，保持 3 秒，再展开 |
| `grip` | 五指握合姿态，保持 3 秒，再展开 |
| `pinch` | 拇指、食指、中指捏合，保持 3 秒，再展开 |
| `twist` | 三指连续旋盖示意，默认 3 轮，松开回程，再展开 |

这些案例演示固定手形，不包含物体识别、接触检测或抓取力闭环，不能保证操作任意物品。
位置运动采用速度 4 rad/s、加速度 8 rad/s²；旋盖使用这些上限内的连续轨迹，正常速度播放。

## 获取 SDK 和依赖

```bash
git clone https://github.com/RysenRobotics/rysen-sdk.git
cd rysen-sdk
```

**以下命令均在 `rysen-sdk/` 目录执行。** 本仓库目录结构如下：

```text
rysen-sdk/
├── cpp/                 # ok.cpp、grasp.cpp、grip.cpp、pinch.cpp、twist.cpp
├── python/              # 对应的五个 .py 文件及 Python SDK
├── rysen_sdk/
│   ├── include/         # 公开头文件
│   └── lib/             # x86_64/ 或 aarch64/ 预编译库和 Python 绑定
├── requirements-simulation.txt
├── FIXED_ACTIONS.md
└── FIXED_ACTIONS_CN.md
```

按 [SDK 安装说明](README_CN.md) 准备 Linux 运行库和开发环境。
C++ 案例需要支持 C++17 的编译器、CMake ≥ 3.10 和 pthread；直接链接包内预编译 SDK，无需构建 SDK 源码。
Python 真机案例需要与解释器版本、CPU 架构匹配的官方绑定。推荐使用交付包支持的 Python 3.10；
使用 Python 3.12 时需确认包内提供对应绑定。先在匹配的 Python 虚拟环境中运行下面的安装命令。

## C++：编译与真机运行

```bash
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build -j
cpp/build/bin/ok --preview
```

CMake 自动从 `rysen_sdk/include/` 和 `rysen_sdk/lib/<架构>/` 查找 SDK。
`--preview` 只打印动作参数，不连接设备。确认左手已固定、活动范围内无人和物品后，执行：

```bash
cpp/build/bin/ok --ip 192.168.0.102
cpp/build/bin/twist --ip 192.168.0.102 --cycles 3
```

其余案例将 `ok` 替换为 `grasp`、`grip` 或 `pinch`。**C++ 程序默认连接真机。**
Ctrl+C 请求停止；退出时程序停使能并断开连接。

## Python：安装与真机运行

```bash
python3 -m pip install -e ./python
python3 python/ok.py --check-sdk
python3 python/ok.py --real --ip 192.168.0.102
python3 python/twist.py --real --ip 192.168.0.102 --cycles 3
```

`--check-sdk` 只导入、检查接口，不创建设备连接。Python 程序默认使用 MuJoCo，
显式传入 `--real` 才通过 SDK 控制设备。若使用另一个官方绑定目录，可增加 `--sdk-path /path/to/bindings`。

## MuJoCo：无真机预览

预览需要 Python、MuJoCo 3.10.0、NumPy，以及**另行获取的 Rysen MuJoCo Runtime 模型包**。
Runtime 模型不包含在 `rysen-sdk` 中。请使用 Rysen 提供的 Runtime 1.1.0，或在有访问权限时从
[Runtime 仓库](https://github.com/RysenRobotics/Rysen_mujoco_runtime) 获取。
保留 `models/` 内 XML 与网格的相对目录。设置变量时，指向直接含有 `models/` 的目录：

```bash
export RYSEN_MUJOCO_RUNTIME="/absolute/path/to/Rysen_mujoco_runtime"
python3 -m pip install -r requirements-simulation.txt
cmake -S cpp -B cpp/build-sim -DRYSEN_DEMO_SIMULATION_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build-sim -j
cpp/build-sim/bin/ok --simulate --runtime "$RYSEN_MUJOCO_RUNTIME" --python "$(command -v python3)"
python3 python/ok.py --simulate --runtime "$RYSEN_MUJOCO_RUNTIME"
```

仿真专用 C++ 构建不查找或链接 SDK；Python 仿真也不导入 SDK。
`--runtime` 指向独立 Runtime 模型包。
两种语言都以正常速度播放。替换案例名即可预览其余动作；旋盖可加 `--cycles 3`。
无桌面时增加 `--headless`，需要截图和记录时增加 `--snapshot /tmp/ok.png --report /tmp/ok.json`。

该模式在 MuJoCo 中加载模型、驱动位置执行器并进行物理步进，不经过 SDK 网络链路。
旋盖场景使用固定转轴圆柱，便于观察接触旋转，不代表自由物体的夹持稳定性验证。
单独分发某个 `.cpp` 或 `.py` 文件时，仍须提供相应的 SDK 或仿真依赖及 Runtime 模型。

## 使用 SDK 连接虚拟手

如果还需要验证 SDK 的连接、指令及反馈链路，可另行获取 Rysen 的
**ApexHand SDK 1.6.0 MuJoCo 兼容包**。该可选服务单独交付，不是克隆 `rysen-sdk` 后就有的目录。
启动服务后，在另一个终端将案例的设备 IP 改成 `127.0.0.1`：

```bash
cpp/build/bin/ok --ip 127.0.0.1
python3 python/ok.py --real --ip 127.0.0.1
```

这里 Python 的 `--real` 表示选择 SDK 通信后端；连接回环 IP 时控制的是虚拟手。
服务启动、模型依赖与接口适用范围见兼容包自带的中英文 README。
