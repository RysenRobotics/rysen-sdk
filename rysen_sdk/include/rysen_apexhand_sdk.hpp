/**
 * @file    rysen_apexhand_sdk.hpp
 * @brief   Public SDK interface for the rysen_apexhand_sdk.
 *
 * Copyright (c) 2024-2026, Rysen Robotics (Shenzhen) Co. Ltd.
 * All rights reserved.
 *
 * Use of this source code is governed by a BSD 3-Clause license that can be
 * found in the LICENSE file.
 */

#ifndef RYSEN_APEXHAND_SDK_INCLUDE_RYSEN_APEXHAND_SDK_H_
#define RYSEN_APEXHAND_SDK_INCLUDE_RYSEN_APEXHAND_SDK_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "rysen_apexhand_data.hpp"

// 公开 API 的符号可见性标注
#ifndef RYSEN_API
#define RYSEN_API
#endif

namespace rysen {
/**
 * @brief Get Motor States Callback object
 *  获取电机状态回调函数
 * @param motor_states 电机状态（包含时间戳和电机列表）
 */
using GetMotorStatesCallback = std::function<void(const MotorStates& p_motor_states)>;
/**
 * @brief Get Hand Sensor Image Callback object
 *  获取手传感器图像回调函数
 * @param image 手传感器图像
 */
using GetHandSensorImageCallback = std::function<void(const HandSensorImage& p_image)>;
/**
 * @brief Get Joint States Callback object
 *  获取关节状态回调函数
 * @param joint_states 关节状态（包含时间戳和关节列表）
 */
using GetJointStatesCallback = std::function<void(const JointStates& p_joint_states)>;
/**
 * @brief Hardware Error Event Callback object
 *  硬件错误事件回调函数
 * @param hardware_errors 设备的原始硬件错误码快照。
 */
using HardwareErrorEventCallback = std::function<void(const HardwareErrorCodes& p_hardware_errors)>;

// 主 SDK 类
class RYSEN_API Rysen {
 public:
  Rysen();
  ~Rysen();

  Rysen(const Rysen&) = delete;
  Rysen& operator=(const Rysen&) = delete;
  Rysen(Rysen&&) noexcept;
  Rysen& operator=(Rysen&&) noexcept;
  /**
   * @brief 连接机器人
   *
   * @param address 机器人地址
   * @param type 连接类型
   * @return true 连接成功
   * @return false 连接失败
   * @note 一个 Rysen 实例已经连接时，不能直接改连另一地址或连接类型；请先调用 Disconnect()。
   */
  ErrorCode Connect(const std::string& address, ConnectionType type = ConnectionType::CONNECTION_TYPE_ETHERNET);
  /**
   * @brief 升级整手固件包。
   *
   * 此接口不依赖设备连接，请在设备未连接状态调用此接口。
   * 调用期间设备会多次重启；请确保没有其他程序或 SDK 实例正在连接、控制该手。
   * file_path 必须是官方 OTA .bin 包。若包含控制板或 Hub 固件，文件名必须带
   * DVT1-3 或 DVT1-4。
   *
   * @param ip_address 灵巧手 IPv4 地址。
   * @param file_path 官方整手 OTA 固件包路径。
   * @return ERROR_CODE_OK 表示所有实际在线、适用的模块均已升级并完成版本复核。
   *         ERROR_CODE_INVALID_ARGUMENT 表示 IP、文件或包格式无效；
   *         ERROR_CODE_CONFIG_ERROR 表示包与设备 DVT 硬件不匹配，或设备方向无效；
   *         ERROR_CODE_TIMEOUT、ERROR_CODE_COMM_ERROR、ERROR_CODE_HARDWARE_ERROR
   *         分别表示升级通信超时、通信失败或设备拒绝/版本复核失败。
   */
  ErrorCode FirmwareUpdate(const std::string& ip_address, const std::string& file_path);
  /**
   * @brief Configure the host control-frame and data-receive frequency.
   *
   * The same frequency is applied to the control thread and the data-receive
   * thread. This method must be called before Connect(); the SDK uses 1000 Hz
   * when it is not called. User callbacks default to 100 Hz and cannot exceed
   * this control/data frequency.
   *
   * @param frequency_hz Integer frequency in the inclusive range [100, 1000].
   * @return ERROR_CODE_OK on success; ERROR_CODE_INVALID_ARGUMENT when outside
   * the supported range; ERROR_CODE_CONFIG_ERROR after Connect().
   */
  ErrorCode SetControlAndDataFrequency(uint32_t frequency_hz);
  /**
   * @brief 设置设备网络参数（IP/子网掩码/网关）
   * @note 需要先建立连接。设备返回成功应答后生效。
   */
  ErrorCode SetDeviceIPAddress(const std::string& ip_address);
  /**
   * @brief 断开连接
   *  断开与机器人的连接
   * @return true 断开成功
   * @return false 断开失败
   */
  ErrorCode Disconnect();
  /**
   * @brief Get the Version Info object
   *  获取版本信息
   * @return VersionInfo 版本信息
   */
  VersionInfo GetVersionInfo();
  /**
   * @brief 获取灵巧手硬件的 96位 全局唯一标识符 (UID)
   * @return std::string 格式化后的 96位十六进制字符串 (如
   * "XXXXXXXX-XXXXXXXX-XXXXXXXX")，未连接时返回空字符串
   */
  std::string GetHardwareUid() const;
  /**
   * @brief 是否连接
   *  判断是否与机器人建立了连接
   * @return true 已连接
   * @return false 未连接
   */
  bool IsConnected();
  /**
   * @brief Set the All Fingers Enabled object
   *  使能所有手指
   *  使能所有手指的控制
   * @return true 使能成功
   * @return false 使能失败
   */
  ErrorCode SetAllFingersEnabled();
  /**
   * @brief Set the All Fingers Disabled object
   *  禁用所有手指
   *  禁用所有手指的控制
   * @return true 禁用成功
   * @return false 禁用失败
   */
  ErrorCode SetAllFingersDisabled();
  /**
   * @brief Set the Finger Enabled object
   *  使能指定手指
   *  使能指定手指的控制
   * @param fingers 手指列表
   * @return true 使能成功
   * @return false 使能失败
   */
  ErrorCode SetFingerEnabled(const std::vector<FingerId>& p_fingers);
  /**
   * @brief Set the Finger Disabled object
   *  禁用指定手指
   *  禁用指定手指的控制
   * @param fingers 手指列表
   * @return true 禁用成功
   * @return false 禁用失败
   */
  ErrorCode SetFingerDisabled(const std::vector<FingerId>& p_fingers);
  /**
   * @brief 清除故障
   *  清除机器人的故障状态
   * @return true 清除成功
   * @return false 清除失败
   */
  ErrorCode CleanFaults();
  /**
   * @brief Set the Log Path object
   *  设置日志路径
   * @param path 日志路径，默认 "./log"（实例化时已自动设置）
   * @return ErrorCode 错误码
   * @note 日志等级固定为 INFO，外部调用无法修改（仅内部开发时可调整）
   */
  ErrorCode SetLogPath(const std::string& path = "./log");
  /**
   * @brief Enable or Disable Logging
   *  开启/关闭日志
   * @param enable 开启/关闭
   * @return ErrorCode 错误码
   */
  ErrorCode EnableLogging(bool enable = true);
  /**
   * @brief Set the Max Joint Speed object
   *  设置最大关节速度
   * @param speeds 最大关节速度  21个关节 （rad/s）手指，关节的形式
   * 每跟手指的dip和pip耦合
   * @return true 设置成功
   * @return false 设置失败
   */
  ErrorCode SetMaxJointSpeed(const std::vector<MaxJointSpeed>& p_joint_speeds);
  /**
   * @brief Set the Max Finger Torque object
   *  设置最大手指扭矩
   * @param torques 最大手指扭矩 五个手指， 大拇指到小拇指 0-100%
   * @return ERROR_CODE_OK 设置成功。每个 FingerId 必须在五个条目中恰好出现一次；
   * 非法或重复 ID 返回 ERROR_CODE_INVALID_ARGUMENT。
   */
  ErrorCode SetMaxFingerTorque(const std::vector<MaxFingerTorque>& p_finger_torques);
  /**
   * @brief Set the Max Joint Accel object
   *  设置最大关节加速度
   * @param accels 最大关节加速度   21个关节 （rad/s²）手指，关节的形式
   * 每跟手指的dip和pip耦合
   * @return true 设置成功
   * @return false 设置失败
   */
  ErrorCode SetMaxJointAccel(const std::vector<MaxJointAccel>& p_joint_accels);
  /**
   * @brief Get the Parameters object
   *  获取参数
   * @return ControlParams 参数
   */
  ParamInfo GetParameters();
  /**
   * @brief 位置控制
   *  控制机器人的关节位置，阻塞式控制，直到到达目标位置
   * @param commands 控制关节，包含位置、速度、加速度  任意关节数量
   * 每跟手指的dip和pip耦合
   * @return true 控制成功
   * @return false 控制失败
   */
  ErrorCode MoveJoint(const std::vector<JointControlParam>& p_commands);
  /**
   * @brief 通过返回的错误码查询当前是否存在阻断性硬件故障
   *
   * 阻断性硬件故障由硬件错误码判断，部分硬件错误码不被SDK视为阻断性硬件故障；
   * 如需获取具体硬件错误码，请注册 RegisterHardwareErrorEventCallback 回调。
   *
   * @return ERROR_CODE_OK 表示没有阻断性硬件故障；
   * 返回 ERROR_CODE_HARDWARE_ERROR表示存在阻断性硬件故障。
   */
  ErrorCode GetHardwareErrorCode();
  /**
   * @brief 注册硬件错误事件回调函数
   *
   * 通过此回调获取原始硬件错误码。回调参数中的
   * HardwareErrorCodes::thumb_error_code 至 HardwareErrorCodes::little_error_code
   * 分别对应五个手指的64位硬件错误码。
   *
   * bit55（线长异常）和 bit56（电机温度降额）属于非阻断性状态：它们仍会通过
   * 此回调在硬件错误码中上报，但 GetHardwareErrorCode() 不会因此返回 ERROR_CODE_HARDWARE_ERROR。
   * 其余错误位会使 GetHardwareErrorCode() 返回 ERROR_CODE_HARDWARE_ERROR。
   *
   * @param cb 硬件错误事件回调函数
   * @return ErrorCode 错误码，ERROR_CODE_OK 表示注册成功；空句柄返回
   * ERROR_CODE_INVALID_ARGUMENT，请使用 UnregisterHardwareErrorEventCallback() 注销。
   */
  ErrorCode RegisterHardwareErrorEventCallback(HardwareErrorEventCallback cb);
  /**
   * @brief 取消注册硬件错误事件回调函数
   *
   * @return ErrorCode 错误码，ERROR_CODE_OK 表示取消注册成功
   */
  ErrorCode UnregisterHardwareErrorEventCallback();
  /**
   * @brief Get the Joint States object
   *  获取关节状态
   * @param p_states 输出参数，关节状态（包含时间戳和关节状态列表），不允许修改
   * @return ErrorCode 错误码，ERROR_CODE_OK 表示成功
   */
  ErrorCode GetJointStates(JointStates& p_states) const;
  /**
   * @brief 注册关节状态回调函数
   *
   * @param cb 关节状态回调函数
   * @param freq_hz 回调频率，默认 100 Hz；不得超过连接前设置的控制/数据的循环频率。
   * @return ERROR_CODE_OK 表示注册成功；空句柄返回 ERROR_CODE_INVALID_ARGUMENT，
   * 请使用 UnregisterGetJointStatesCallback() 注销。
   */
  ErrorCode RegisterGetJointStatesCallback(GetJointStatesCallback cb, uint32_t freq_hz = 100);
  /**
   * @brief 取消注册关节状态回调函数
   *
   * @return true 取消注册成功
   * @return false 取消注册失败
   */
  ErrorCode UnregisterGetJointStatesCallback();
  /**
   * @brief Get the Motor States object
   *  获取电机状态
   * @param p_states 输出参数，电机状态（包含时间戳和电机列表），不允许修改
   * @return ErrorCode 错误码，ERROR_CODE_OK 表示成功
   */
  ErrorCode GetMotorStates(MotorStates& p_states) const;
  /**
   * @brief Get the latest firmware-applied per-finger runtime limits.
   *
   * The torque limit is reported in percent and the firmware velocity limit
   * is converted to rad/s.  This API returns ERROR_CODE_FIRMWARE_UNSUPPORTED
   * when the connected firmware does not provide runtime limits.  The
   * retained FingerRuntimeLimits::valid member is for source compatibility
   * only; callers must use this function's return value instead.
   */
  ErrorCode GetHandRuntimeLimits(HandRuntimeLimits& p_limits) const;
  /**
   * @brief Estimate the three-dimensional contact force at every fingertip.
   *
   * Each force is expressed in its own fingertip-local coordinate frame and
   * has unit N.  It is estimated from motor-current feedback and kinematics,
   * not measured by a dedicated force sensor.
   */
  ErrorCode GetFingerTipForces(FingerTipForces& p_forces) const;
  /**
   * @brief 注册电机状态回调函数
   *
   * @param cb 电机状态回调函数
   * @param freq_hz 回调频率，默认 100 Hz；不得超过连接前设置的控制/数据的循环频率。
   * @return ERROR_CODE_OK 表示注册成功；空句柄返回 ERROR_CODE_INVALID_ARGUMENT，
   * 请使用 UnregisterGetMotorStatesCallback() 注销。
   */
  ErrorCode RegisterGetMotorStatesCallback(GetMotorStatesCallback cb, uint32_t freq_hz = 100);
  /**
   * @brief 取消注册电机状态回调函数
   *
   * @return true 取消注册成功
   * @return false 取消注册失败
   */
  ErrorCode UnregisterGetMotorStatesCallback();
  /**
   * @brief 注册手传感器图像回调函数
   *
   * @param cb 手传感器图像回调函数
   * @param freq_hz 回调频率，默认 100 Hz；不得超过连接前设置的控制/数据的循环频率。
   * @return ERROR_CODE_OK 表示注册成功；空句柄返回 ERROR_CODE_INVALID_ARGUMENT，
   * 请使用 UnregisterGetHandSensorImageCallback() 注销。
   */
  ErrorCode RegisterGetHandSensorImageCallback(GetHandSensorImageCallback cb, uint32_t freq_hz = 100);
  /**
   * @brief 取消注册手传感器图像回调函数
   *
   * @return true 取消注册成功
   * @return false 取消注册失败
   */
  ErrorCode UnregisterGetHandSensorImageCallback();
  /**
   * @brief Get the Hand Sensor Image object
   *  获取手传感器图像
   *
   * @deprecated 此接口保留固件 3.3.6 之前设备使用的 0--255 相对切向力语义。固件 3.3.6
   * 及以后设备请改用 GetHandTactileImage()；本接口将在未来版本废弃。
   * @param p_image 输出参数，手传感器图像，不允许修改
   * @return ErrorCode 错误码，ERROR_CODE_OK 表示成功
   */
  ErrorCode GetHandSensorImage(HandSensorImage& p_image) const;

  /**
   * @brief 获取整手触觉图像。
   *
   * 指尖切向力大小的单位为 N。SDK 在连接时确认当前在线的全部指尖均支持切向力以 N 显示后即可使用；
   * 否则返回 ERROR_CODE_FIRMWARE_UNSUPPORTED。
   * @return ErrorCode 错误码，ERROR_CODE_OK 表示成功
   */
  ErrorCode GetHandTactileImage(HandTactileImage& p_image) const;

  /**
   * @brief 开始触觉标定
   *
   * 调用期间请保持全部触觉区域不受力。
   *
   * 不应从 SDK 数据回调或高频控制循环中调用。
   *
   * @return ErrorCode 标定的最终结果
   */
  ErrorCode StartTactileCalibration();

  /**
   * @brief 清空当前触觉标定
   *
   * @return ErrorCode 错误码
   */
  ErrorCode ClearTactileCalibration();

  /**
   * @brief 获取手方向
   *
   * @return HandDir::LEFT or HandDir::RIGHT
   */
  HandDir GetHandDir() const;

  /**
   * @brief Move J Follow
   *  跟随关节位置控制
   * @param follow_param 目标关节位置 21个关节。MoveJPositionFollowParam::torque
   *        为兼容保留字段，当前版本不使用，不能用于力矩控制。
   * @return ErrorCode 错误码。目标位置越过机械限位时，SDK 会将目标
   * 钳制到安全范围继续进行控制、限频输出 INFO 日志并继续执行，接口仍返回 ERROR_CODE_OK。关节 ID 非法时返回
   * ERROR_CODE_INVALID_ARGUMENT；其所属手指未使能时返回 ERROR_CODE_CONFIG_ERROR。
   */
  ErrorCode MoveJPositionFollow(const std::vector<MoveJPositionFollowParam>& p_follow_param);

  /**
   * @brief Move J Control Follow
   *  直接跟随关节控制指令下发（无平滑滤波 / tracker）
   * @param p_commands 关节控制参数：position(rad)、velocity(rad/s)、
   *                   acceleration(rad/s²)
   * @return ErrorCode 错误码。目标位置越过机械限位时，SDK 会将目标
   * 钳制到安全范围继续进行控制、限频输出 INFO 日志并继续执行，接口仍返回 ERROR_CODE_OK。
   */
  ErrorCode MoveJControlFollow(const std::vector<JointControlParam>& p_commands);

  /**
   * @brief Start the asynchronous joint-space MIT controller.
   *
   * The controlled axes and array order are defined by MITDof.
   * Start captures the measured posture as the initial reference and ramps
   * the requested gains from zero. Update calls are non-blocking and the
   * latest complete snapshot is used by the control thread.
   */
  /// Returns OUT_OF_RANGE if any initial stiffness exceeds twice the matching
  /// mit_presets::kRecommendedGains stiffness.
  ErrorCode StartMITControl(const MITConfig& config);
  /// Atomically updates 16 MITDof position [rad], velocity [rad/s], and
  /// additive feedforward torque [N m] references. Each velocity magnitude
  /// must not exceed the corresponding current limit returned by
  /// GetParameters().max_speed; otherwise returns OUT_OF_RANGE.
  ErrorCode UpdateMITReference(const MITReference& reference);
  /// Returns OUT_OF_RANGE if any stiffness exceeds twice the matching
  /// mit_presets::kRecommendedGains stiffness.
  ErrorCode UpdateMITGains(const MITGains& gains);
  /// Returns INVALID_ARGUMENT for values other than DISABLE and HOLD_POSITION.
  ErrorCode StopMITControl(MITStopMode stop_mode = MITStopMode::DISABLE);
  /// Returns COMM_ERROR and clears state when the device is not connected.
  ErrorCode GetMITControlState(MITControlState& state) const;

  /**
   * @brief 从 URDF 文件加载机器人模型（手部刚体/关节模型）。
   *
   * SDK 默认不会自动加载任何 URDF。若需要刚体/关节模型（例如用于轨迹规划、
   * 碰撞检测或可视化），需要显式调用本函数，并传入 URDF 文件路径。
   *
   * 可在 Connect 之前或之后调用本函数，传入绝对路径或相对当前工作目录的路径。
   *
   * @param urdf_path URDF 文件路径，不能为空；例如：
   *                  "config/apex_hand_right.urdf" 或 "config/apex_hand_left.urdf"
   * @return ErrorCode 错误码：
   *   - ERROR_CODE_OK               加载成功
   *   - ERROR_CODE_INVALID_ARGUMENT urdf_path 为空
   *   - ERROR_CODE_CONFIG_ERROR     URDF 文件不存在或解析失败
   */
  ErrorCode SetRobotModelFromURDF(const std::string& urdf_path);

  /**
   * @brief Check if a specific finger is enabled
   * @param finger_id Finger ID to check
   * @return true if enabled, false otherwise
   */
  bool IsFingerEnabled(FingerId finger_id) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> p_impl_;
};

}  // namespace rysen

#endif  // RYSEN_APEXHAND_SDK_INCLUDE_RYSEN_APEXHAND_SDK_H_
