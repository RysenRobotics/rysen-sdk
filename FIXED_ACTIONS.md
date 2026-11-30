<div align="right">
  <a href="FIXED_ACTIONS_CN.md">中文</a> | <strong>English</strong>
</div>

# ApexHand fixed-action examples

This SDK provides five fixed-action examples as standalone C++ and Python files for the **left** ApexHand,
using the public SDK. Poses and trajectories are embedded; no separate motion JSON or private headers are needed.

| File name | Action |
| --- | --- |
| `ok` | Initial pose → OK gesture, hold for 3 seconds → initial pose |
| `grasp` | Five-finger grasp pose, hold for 3 seconds, then open |
| `grip` | Five-finger grip pose, hold for 3 seconds, then open |
| `pinch` | Thumb/index/middle pinch, hold for 3 seconds, then open |
| `twist` | Continuous three-finger cap-turning gesture, 3 cycles by default, release to return, then open |

These are fixed-pose demonstrations without object recognition, contact detection, or grip-force feedback control.
They do not guarantee manipulation of arbitrary objects. Position moves use 4 rad/s velocity and 8 rad/s²
acceleration; the continuous turning trajectory stays within these limits. Playback runs at normal speed.

## Get the SDK and dependencies

```bash
git clone https://github.com/RysenRobotics/rysen-sdk.git
cd rysen-sdk
```

**Run all commands below from `rysen-sdk/`.** The repository contains:

```text
rysen-sdk/
├── cpp/                 # ok.cpp, grasp.cpp, grip.cpp, pinch.cpp, twist.cpp
├── python/              # The five .py files and the Python SDK
├── rysen_sdk/
│   ├── include/         # Public headers
│   └── lib/             # x86_64/ or aarch64/ prebuilt libraries and Python bindings
├── requirements-simulation.txt
├── FIXED_ACTIONS.md
└── FIXED_ACTIONS_CN.md
```

Prepare Linux runtime dependencies and a development environment as described in the
[SDK installation guide](README.md). C++ examples require a C++17 compiler, CMake ≥ 3.10,
and pthread. They link the supplied prebuilt SDK; building SDK source is unnecessary.
Hardware Python examples require official bindings matching the interpreter version and CPU architecture.
Python 3.10 is recommended when supported by your delivery; Python 3.12 requires matching bindings in that package.
Use a virtual environment with a supported Python version for the installation commands below.

## C++: build and run on hardware

```bash
cmake -S cpp -B cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build -j
cpp/build/bin/ok --preview
```

CMake finds the SDK in `rysen_sdk/include/` and `rysen_sdk/lib/<architecture>/`.
`--preview` prints parameters without connecting. Secure the left hand and clear its motion area before running:

```bash
cpp/build/bin/ok --ip 192.168.0.102
cpp/build/bin/twist --ip 192.168.0.102 --cycles 3
```

Replace `ok` with `grasp`, `grip`, or `pinch` for the other examples.
**C++ executables select hardware by default.** Ctrl+C requests a stop;
the program disables the fingers and disconnects on exit.

## Python: install and run on hardware

```bash
python3 -m pip install -e ./python
python3 python/ok.py --check-sdk
python3 python/ok.py --real --ip 192.168.0.102
python3 python/twist.py --real --ip 192.168.0.102 --cycles 3
```

`--check-sdk` imports and checks the interface without creating a device connection.
Python examples default to MuJoCo; pass `--real` explicitly to use the SDK backend.
For bindings in another official installation, add `--sdk-path /path/to/bindings`.

## MuJoCo: preview without hardware

Preview requires Python, MuJoCo 3.10.0, NumPy, and a **separately obtained Rysen MuJoCo Runtime model package**.
The Runtime models are not bundled with `rysen-sdk`. Use Runtime 1.1.0 supplied by Rysen,
or obtain it from the [Runtime repository](https://github.com/RysenRobotics/Rysen_mujoco_runtime) if you have access.
Keep the XML files and meshes in their original relative locations under `models/`.
Set the variable to the directory directly containing `models/`:

```bash
export RYSEN_MUJOCO_RUNTIME="/absolute/path/to/Rysen_mujoco_runtime"
python3 -m pip install -r requirements-simulation.txt
cmake -S cpp -B cpp/build-sim -DRYSEN_DEMO_SIMULATION_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build cpp/build-sim -j
cpp/build-sim/bin/ok --simulate --runtime "$RYSEN_MUJOCO_RUNTIME" --python "$(command -v python3)"
python3 python/ok.py --simulate --runtime "$RYSEN_MUJOCO_RUNTIME"
```

The simulation-only C++ build neither discovers nor links the SDK; Python simulation does not import the SDK either.
`--runtime` accepts a standalone Runtime model directory.
Both languages play at normal speed. Change the example name to preview other actions; turning accepts `--cycles 3`.
For a machine without a desktop, add `--headless`. Add `--snapshot /tmp/ok.png --report /tmp/ok.json`
for a screenshot and a completion report.

This mode loads the model into MuJoCo, commands position actuators, and steps the physics without SDK networking.
The turning scene uses a cylinder on a fixed hinge to show contact-driven rotation; it does not validate free-object
holding stability. Distributing a single `.cpp` or `.py` still requires the applicable SDK or simulation dependencies
and the Runtime model assets.

## Connect the SDK to a virtual hand

To exercise SDK connection, command, and feedback paths, obtain the optional
**ApexHand SDK 1.6.0 MuJoCo compatibility package** from Rysen.
It is distributed separately and is not a directory supplied by cloning `rysen-sdk`.
After starting its server, use a second terminal and change the example's device IP to `127.0.0.1`:

```bash
cpp/build/bin/ok --ip 127.0.0.1
python3 python/ok.py --real --ip 127.0.0.1
```

Here Python's `--real` selects SDK communication; a loopback address controls the virtual hand.
See the compatibility package's English or Chinese README for startup, model dependencies, and interface coverage.
