# Rysen ApexHand SDK C++ Examples

This directory provides C++ usage examples for the Rysen ApexHand SDK.

## Directory Structure

```
cpp/
├── CMakeLists.txt
├── README.md
└── rysen_example.cpp
```

## Prerequisites

1. **C++ Compiler**: GCC 9+ or Clang 10+ (supports C++17)
2. **CMake**: 3.10 or higher
3. **System Dependencies**:

   **Quick Installation (Recommended)**:
   ```bash
   # In the root directory of the repository
   chmod +x install_rysen_deps.sh
   ./install_rysen_deps.sh
   ```

   **Manual Installation**:
   ```bash
   sudo apt-get update
   sudo apt-get install -y \
     build-essential \
     cmake \
     libboost-all-dev \
     libserialport-dev \
     libspdlog-dev \
     libfmt-dev \
     libyaml-cpp-dev
   ```

## Building

### Build Independently

```bash
cd cpp/
mkdir build && cd build
cmake ..
make
```

The executable file is located at `cpp/build/bin/rysen_example`.

## Running

```bash
cd cpp/build
./bin/rysen_example
```

## Example Code Explanation

`rysen_example.cpp` demonstrates the following features:

1. **Connection and Initialization**
   - Ethernet connection
   - Version verification

2. **Finger Control**
   - Enable/disable fingers
   - Set maximum finger torque

3. **Motion Parameter Configuration**
   - Set maximum joint velocity
   - Set maximum joint acceleration

4. **Callback Functions**
   - Joint state callback
   - Motor state callback
   - Hand tactile image callback

5. **Control Commands**
   - MoveJposition control (blocking)
   - GetJointStates, GetMotorStates, GetHandTactileImage

6. **Position Following Control**
   - MoveJPositionFollow (non-blocking)

## API Usage Examples

### Basic Usage Flow

```cpp
#include <rysen_apexhand_sdk.hpp>

rysen::Rysen hand;
if (hand.Connect("192.168.0.102") == rysen::ErrorCode::ERROR_CODE_OK) {
    hand.SetAllFingersEnabled();

    rysen::JointControlParam command{};
    command.joint_id = rysen::JointId::JOINT_ID_INDEX_J2;
    command.position = 0.4;      // rad
    command.velocity = 1.0;      // rad/s
    command.acceleration = 2.0;  // rad/s²
    hand.MoveJoint({command});

    hand.Disconnect();
}
```

### Position Following Control

```cpp
// Non-blocking position following control
rysen::MoveJPositionFollowParam target{};
target.id = rysen::JointId::JOINT_ID_INDEX_J2;
target.position = 0.4;  // rad
hand.MoveJPositionFollow({target});
```

### Get States

```cpp
// Get joint states
rysen::JointStates joint_states;
if (hand.GetJointStates(joint_states) == rysen::ErrorCode::ERROR_CODE_OK) {
    // Process joint states
}

// Get motor states
rysen::MotorStates motor_states;
if (hand.GetMotorStates(motor_states) == rysen::ErrorCode::ERROR_CODE_OK) {
    // Process motor states
}

// Get the recommended tactile image. Fingertip tangential-force magnitude is in N.
rysen::HandTactileImage tactile_image;
if (hand.GetHandTactileImage(tactile_image) == rysen::ErrorCode::ERROR_CODE_OK) {
    // Process tactile image
}
```

### Firmware Update

Firmware update is separate from normal control: create a `Rysen` instance,
but do **not** call `Connect()` and ensure no other application is connected to
the hand. Use the official package matching the hand laterality and DVT
hardware variant.

```cpp
rysen::Rysen hand;
const auto result = hand.FirmwareUpdate(
    "192.168.0.103",
    "/path/to/HD101OTAPackage_Right_DVT1_4_Vx.y.z_<commit>.bin");
if (result != rysen::ErrorCode::ERROR_CODE_OK) {
    // Read the SDK log before retrying.
}
```

`Connect()` checks whether the feedback protocol can be decoded safely. It
returns `ERROR_CODE_OTHER_ERROR` when the handshake-selected feedback layout
cannot be validated (read the SDK log; the device may be an older unsupported
model), and `ERROR_CODE_SDK_UPDATE_REQUIRED`
when a newer firmware generation is explicitly detected. Refer to the
[SDK API Guide](../docs/API_GUIDE.md#4-firmware-update) for complete
compatibility and firmware-update behavior.

## Connection Configuration

- **Connection Type**: Ethernet (`ConnectionType::CONNECTION_TYPE_ETHERNET`)
- **Default IP Address**: 192.168.0.102 (modifiable in code)

## Notes

1. **Real-time Kernel**: It is recommended to use a real-time kernel (PREEMPT_RT) for better control performance.

2. **Network Configuration**:
   - Ensure the robot and host are on the same network
   - Firewall allows communication on relevant ports
   - Correct robot IP address

3. **Error Handling**: All API functions return `ErrorCode`; it is recommended to check the return values.

## Troubleshooting

### Compilation Errors

1. Check CMake version: `cmake --version`
2. Check compiler version: `g++ --version`
3. Ensure all dependent libraries are installed

### Runtime Errors

1. **Connection Failed**:
   - Check the robot IP address
   - Check network connection: `ping <Robot IP>`
   - Check if the port is occupied

2. **Permission Issues**:
   - Ensure network access permissions
   - Some operations may require root privileges (related to real-time kernel)

## More Information

- Complete example code: Refer to `rysen_example.cpp`
- Python API: Refer to `../python/README.md`
- ROS2 Interface: Refer to `../ros2/rysen_apexhand/README.md`
- Main example directory: Refer to `../README.md`
## Fixed-action demonstrations

`ok.cpp`, `grasp.cpp`, `grip.cpp`, `pinch.cpp`, and `twist.cpp` are standalone
left-hand demonstrations with public SDK and MuJoCo backends.
See [build, hardware, and simulation instructions](../FIXED_ACTIONS.md).
