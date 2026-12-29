# Rysen ApexHand SDK API Guide

This guide is for SDK users and covers the public C++ API declared in `sdk/include/rysen_apexhand_sdk.hpp`. Refer to `rysen_apexhand_data.hpp` for complete data-structure and enum definitions.

## 1. General conventions

### Connection and return values

Unless an API explicitly returns an object or `bool`, public command APIs return `ErrorCode`. The only success condition is:

```cpp
if (result == rysen::ErrorCode::ERROR_CODE_OK) {
  // success
}
```

Typical control-session sequence: `Connect` → read state / configure limits → enable or start a control mode → `Disconnect`.

```cpp
rysen::Rysen hand;
if (hand.Connect("192.168.0.102") != rysen::ErrorCode::ERROR_CODE_OK) {
  return;
}
hand.SetAllFingersEnabled();       // enter position control
// ... control ...
hand.Disconnect();
```

The currently supported connection type is `ConnectionType::CONNECTION_TYPE_ETHERNET`.

### Units and ordering

| Data | Unit / ordering |
|---|---|
| Joint position, velocity, acceleration | rad, rad/s, rad/s² |
| Motor feedback current | mA |
| Fingertip force | N, expressed in each fingertip's local coordinate frame |
| Tactile normal-force image | Pa |
| Finger order | Thumb, Index, Middle, Ring, Little |
| Regular joints | The 21-joint space of `JointId`; `JOINT_ID_INDEX_J3`, `JOINT_ID_MIDDLE_J3`, `JOINT_ID_RING_J3`, and `JOINT_ID_PINKY_J3` are coupled with the corresponding `JOINT_ID_*_J2`. |
| MIT | The 16-axis joint space of `MITDof`, not `MotorId` or protocol-slot order |

## 2. Error codes

| `ErrorCode` | Meaning and recommended action |
|---|---|
| `OK` | The call succeeded. |
| `COMM_ERROR` | Not connected, connection lost, or send/receive failure; check the network and `IsConnected()`. |
| `TIMEOUT` | Timed out while waiting for a firmware response, motion completion, or calibration result. |
| `OUT_OF_RANGE` | A position, velocity, acceleration, or other value is outside its allowed range. |
| `OVER_SPEED` | Velocity or acceleration exceeds the follow/planning limit. |
| `OTHER_ERROR` | An unspecified failure; inspect the SDK log. |
| `INVALID_ARGUMENT` | Invalid call input, such as a null parameter, mismatched count, or invalid enum/frequency. |
| `CONFIG_ERROR` | The SDK or runtime environment does not meet a required configuration. |
| `NOT_IMPLEMENTED` | This capability is not implemented in the current version. |
| `URDF_ERROR` | The URDF path does not exist or the URDF could not be parsed. |
| `HARDWARE_ERROR` | A blocking finger hardware fault is present. Register the hardware-error callback for runtime error details. |
| `NETWORK_LATENCY_HIGH` | TCP latency check before `Connect` exceeded the threshold. |
| `FIRMWARE_UNSUPPORTED` | The connected firmware does not implement the requested API feature. |
| `SDK_UPDATE_REQUIRED` | The hand explicitly declares a newer generation protocol than this SDK supports. Upgrade the SDK before controlling the device. |

## 3. Connection, enablement, and configuration

| API | Arguments | Return / behavior |
|---|---|---|
| `Connect(address, type)` | IP address; Ethernet by default | Establishes control and feedback connections. |
| `Disconnect()` | None | Safely exits control and disconnects. |
| `IsConnected()` | None | `bool`; indicates only the SDK communication-connection state. |
| `GetVersionInfo()` | None | `VersionInfo`: SDK, hand, and tactile firmware versions. |
| `GetHardwareUid()` | None | 96-bit UID string; empty when disconnected. |
| `SetDeviceIPAddress(ip)` | IPv4 string | Must be connected; waits for device confirmation. |
| `SetAllFingersEnabled()` | None | Enables every finger and enters position control. |
| `SetAllFingersDisabled()` | None | Disables every finger. |
| `SetFingerEnabled(fingers)` / `SetFingerDisabled(fingers)` | `std::vector<FingerId>` | Operates only on the specified fingers. |
| `IsFingerEnabled(finger)` | `FingerId` | `bool`; reads the latest DD feedback's actual active-control state: `0x07` (position) or `0xCC` (current) is `true`. A successful `Set*FingersEnabled/Disabled` has waited for its corresponding feedback state. |
| `CleanFaults()` | None | Requests firmware fault clearing. |
| `SetLogPath(path)` / `EnableLogging(enable)` | Log directory / switch | Configures SDK logging. |
| `SetRobotModelFromURDF(path)` | URDF path | Can be called before or after connection; failure returns `URDF_ERROR`. |

`Connect(address, type)` keeps the compatible, permissive behavior: a module problem is reported in the SDK log but
does not prevent connection. A `Rysen` instance already connected to one address must be disconnected before it is
used to connect another address.

### Firmware compatibility at connection time

`Connect()` is intentionally strict about the feedback layout, preventing a
protocol-layout mismatch from being used for motion control. Historical
firmware profiles remain supported when their known layout can be selected and
validated.

When `Connect()` returns `OTHER_ERROR`, do not send control commands. Read the
SDK log for the selected and received layout: the device
may be an older unsupported model. When it returns `SDK_UPDATE_REQUIRED`, the device explicitly declares a
newer generation protocol; upgrade the SDK before controlling the device.

## 4. Firmware update

`FirmwareUpdate(ip_address, file_path)` upgrades an official full-hand OTA
package. It opens an independent TCP/5857 OTA session: it does **not** call or
require `Connect()`.

Before writing, the SDK validates the OTA package and connected hand. A
mismatch returns `CONFIG_ERROR` before the hand enters its bootloader. The SDK
updates the applicable modules and verifies the result after reboot.

> **Safety requirements:** Do not call `Connect()` first, and ensure no other
> SDK instance, ROS node, or application is connected to the hand during an
> update. The hand restarts during the operation. Use only an official `.bin`
> package matching the DVT hardware variant. The SDK reads hand direction from
> the connected Hub and uses it to select the safe module order; filename
> `Left`/`Right` text is not an upgrade constraint.

Minimal C++ example:

```cpp
#include <rysen_apexhand_sdk.hpp>

int main() {
  rysen::Rysen hand;
  const auto result = hand.FirmwareUpdate(
      "192.168.0.103",
      "/path/to/HD101OTAPackage_Right_DVT1_4_Vx.y.z_<commit>.bin");
  return result == rysen::ErrorCode::ERROR_CODE_OK ? 0 : 1;
}
```

| Result | Recommended action |
|---|---|
| `OK` | The modules selected for upgrade rebooted and passed version verification. |
| `INVALID_ARGUMENT` | Check the IPv4 address, `.bin` package path, required DVT filename marker, and package integrity. |
| `CONFIG_ERROR` | Disconnect first, then use an OTA package matching the device DVT variant. |
| `TIMEOUT` / `COMM_ERROR` | Keep power and Ethernet connected; inspect the SDK log before retrying. |
| `HARDWARE_ERROR` | A module rejected an upgrade stage or did not report the expected version after reboot. Contact support with the SDK log. |

## 5. Position control and limits

Optionally configure SDK command limits with `SetMax*`, then send position-control commands.

| API | Input structure / fields | Behavior |
|---|---|---|
| `SetMaxJointSpeed(items)` | `MaxJointSpeed{joint_id, speed}` | Maximum velocity per joint, in rad/s. |
| `SetMaxJointAccel(items)` | `MaxJointAccel{joint_id, accel}` | Maximum acceleration per joint, in rad/s². |
| `SetMaxFingerTorque(items)` | `MaxFingerTorque{finger_id, torque}` | Maximum torque ratio per finger, 0–100%. |
| `GetParameters()` | None | Returns the current SDK limit parameters as `ParamInfo`. |
| `MoveJoint(commands)` | `JointControlParam{joint_id, position, velocity, acceleration}` | Blocking position motion until completion or failure. |
| `MoveJPositionFollow(params)` | `MoveJPositionFollowParam{id, position, torque}` | Non-blocking position follow; the SDK interpolates adjacent targets. Positions beyond mechanical or thumb coupling limits are clamped, reported with a rate-limited INFO log, executed safely, and still return `OK`. `torque` is retained only for compatibility, has no effect, and cannot be used for torque control. |
| `MoveJControlFollow(commands)` | List of `JointControlParam` | Non-blocking direct follow; position / velocity / acceleration are sent without tracker smoothing. Positions beyond mechanical or thumb coupling limits are clamped, reported with a rate-limited INFO log, executed safely, and still return `OK`. |

Use `MoveJoint` for discrete point-to-point motions. Use `MoveJPositionFollow` or `MoveJControlFollow` when targets must be updated continuously. Applications should keep targets within mechanical limits; out-of-limit Follow targets are clamped by the SDK.

## 6. MIT (joint-space compliant / impedance control)

MIT has an asynchronous control lifecycle. After `StartMITControl`, the SDK starts from the current measured pose and ramps gains from zero over `gain_ramp_duration_ms`; reference and gain updates are non-blocking.

```cpp
rysen::MITConfig config = rysen::mit_presets::RecommendedConfig();
config.friction_compensation = rysen::FrictionCompensationMode::CALIBRATED_MLP;

if (hand.StartMITControl(config) == rysen::ErrorCode::ERROR_CODE_OK) {
  rysen::MITReference reference{};
  reference.position_rad[static_cast<size_t>(rysen::MITDof::JOINT_ID_INDEX_J2)] = 0.4;
  hand.UpdateMITReference(reference);
}
```

| API | Arguments | Description |
|---|---|---|
| `StartMITControl(config)` | `MITConfig` | Starts MIT. `gains` is the initial `MITGains`; `mit_presets::RecommendedConfig()` is available. |
| `UpdateMITReference(reference)` | `MITReference` | Atomically updates the 16-axis `position_rad`, `velocity_rad_s`, and `feedforward_torque_nm`. Each velocity magnitude must not exceed its current `GetParameters().max_speed` limit. |
| `UpdateMITGains(gains)` | `MITGains` | Atomically updates the 16-axis `stiffness_nm_per_rad` and `damping_nm_s_per_rad`. |
| `StopMITControl(mode)` | `DISABLE` or `HOLD_POSITION` | `DISABLE` disables the hand; `HOLD_POSITION` transitions to position control at the current pose. |
| `GetMITControlState(state)` | Output `MITControlState` | Reads SDK-side state, reference/gain sequence numbers, and recent mode information. Returns `COMM_ERROR` and clears the output while disconnected. |

`MITConfig` fields:

- `reference.position_rad`, `reference.velocity_rad_s`, `reference.feedforward_torque_nm`: target position (rad), target velocity (rad/s), and user feedforward joint torque (N·m), respectively; all are 16-element arrays. Each target-velocity magnitude is limited by the corresponding current 21-joint entry returned by `GetParameters().max_speed`; exceeding it rejects the complete update with `OUT_OF_RANGE`. Feedforward torque is added directly to the PD output, followed by optional friction compensation. It is not scaled by the startup Kp/Kd ramp; applications must smooth feedforward-torque discontinuities themselves.
- `gains`: stiffness (N·m/rad) and damping (N·m·s/rad), both 16-element arrays.
- `friction_compensation`: `DISABLED` or `CALIBRATED_MLP` (default).
- `friction_gain`: scaling factor for friction feedforward.
- `gain_ramp_duration_ms`: gain-ramp duration at startup; 200 ms by default.

MIT arrays are indexed strictly by the `MITDof` enum: first `JOINT_ID_THUMB_J0` through `JOINT_ID_THUMB_J3`, then `JOINT_ID_INDEX_J0` through `JOINT_ID_INDEX_J2`, `JOINT_ID_MIDDLE_J0` through `JOINT_ID_MIDDLE_J2`, `JOINT_ID_RING_J0` through `JOINT_ID_RING_J2`, and `JOINT_ID_PINKY_J0` through `JOINT_ID_PINKY_J2`. `JOINT_ID_THUMB_J4`, `JOINT_ID_INDEX_J3`, `JOINT_ID_MIDDLE_J3`, `JOINT_ID_RING_J3`, and `JOINT_ID_PINKY_J3` cannot be controlled independently.

## 7. Feedback access and callbacks

| API | Successful output | Description |
|---|---|---|
| `GetJointStates(states)` | `JointStates` | Latest joint position, velocity, acceleration, and torque feedback. |
| `GetMotorStates(states)` | `MotorStates` | Latest feedback for 16 motor temperatures and currents (mA). |
| `GetHandRuntimeLimits(limits)` | `HandRuntimeLimits` | Per-finger torque-ratio and velocity limits actually applied by firmware. Check the API return value: `FIRMWARE_UNSUPPORTED` means the firmware does not provide these fields. |
| `GetFingerTipForces(forces)` | `FingerTipForces` | On-demand estimate of five 3D fingertip forces from current feedback, torque mapping, and kinematics; this is not a direct force-sensor measurement. |
| `GetHandSensorImage(image)` | `HandSensorImage` | Tactile image for devices before firmware 3.3.6. Fingertip `TangentialForce.magnitude` is a 0-255 relative intensity. For firmware 3.3.6 and later, use `GetHandTactileImage()`; this API is planned for deprecation. |
| `GetHandTactileImage(image)` | `HandTactileImage` | Tactile image whose fingertip `TangentialForceVector.force_n` is expressed in N. Available whenever all online fingertips support this view; otherwise returns `FIRMWARE_UNSUPPORTED`. |

State-callback example:

```cpp
hand.RegisterGetJointStatesCallback(
    [](const rysen::JointStates& states) { /* keep callback short */ }, 100);
```

| Registration / unregistration | Default frequency | Callback argument |
|---|---:|---|
| `RegisterGetJointStatesCallback` / `UnregisterGetJointStatesCallback` | 100 Hz | `const JointStates&` |
| `RegisterGetMotorStatesCallback` / `UnregisterGetMotorStatesCallback` | 100 Hz | `const MotorStates&` |
| `RegisterGetHandSensorImageCallback` / `UnregisterGetHandSensorImageCallback` | 100 Hz | `const HandSensorImage&` |

Callbacks read the SDK's latest cache. A callback is not guaranteed to correspond to exactly one new feedback frame. Callbacks run in a thread context; avoid blocking, lengthy computation, or calling SDK APIs that may block from within a callback.

## 8. Hardware errors and tactile calibration

| API | Usage |
|---|---|
| `GetHardwareErrorCode()` | Returns `OK` when no finger has a blocking fault. Returns `HARDWARE_ERROR` if any finger code contains a bit other than bit55 (line-length status) or bit56 (thermal derating status). |
| `RegisterHardwareErrorEventCallback(cb)` | Receives raw error-code snapshots for nonzero finger-error changes after registration. |
| `UnregisterHardwareErrorEventCallback()` | Unregisters the preceding callback. |
| `StartTactileCalibration()` | Keeps tactile regions free of external contact and calibrates every module that reports. Do not call this from a data callback or high-frequency control loop. |
| `ClearTactileCalibration()` | Clears the current tactile calibration. |
| `GetHandSensorImage()` | Returns the tactile view for devices before firmware 3.3.6. Fingertip `TangentialForce.magnitude` is a 0-255 relative intensity. For firmware 3.3.6 and later, migrate to `GetHandTactileImage()`; this API is planned for deprecation. |
| `GetHandTactileImage()` | Returns `HandTactileImage`, whose fingertip `TangentialForceVector.force_n` is expressed in N. It is available whenever all online fingertips support this view; otherwise returns `FIRMWARE_UNSUPPORTED`. |
| `GetHandDir()` | Returns `HandDir::LEFT` or `HandDir::RIGHT`. |

The detailed meanings of hardware-error bits are defined by the firmware protocol. Applications should retain the raw `HardwareErrorCodes` values and interpret them against the corresponding firmware-protocol version.

The two image APIs intentionally keep their units and types separate. `GetHandTactileImage()` has fingertip tangential-force magnitude in N. `GetHandSensorImage()` retains the 0-255 view and is planned for deprecation. Calling `StartTactileCalibration()` is not a precondition for `GetHandTactileImage()`; when it is called, it refreshes that view's current zero point.

## 9. Python mapping

The Python package exposes the same capabilities and data structures, with method names converted to `snake_case`: for example, `FirmwareUpdate` maps to `firmware_update`, `StartMITControl` maps to `start_mit_control`, and `GetFingerTipForces` maps to `get_finger_tip_forces`. Python state-read APIs return `None` on failure instead of the C++ `ErrorCode + output parameter` form.
