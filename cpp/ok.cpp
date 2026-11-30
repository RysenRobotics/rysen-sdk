/**
 * @file ok.cpp
 * Standalone left-ApexHand ok example. No project header/JSON dependencies.
 * Hardware: public Rysen C++ SDK, C++17, pthread.
 * MuJoCo: build with -DRYSEN_DEMO_SIMULATION_ONLY; --simulate --runtime PATH.
 * Simulation uses the separately delivered official model + Python mujoco/numpy.
 * Commands use 4 rad/s and 8 rad/s^2; simulation playback is 1x.
 */
#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace rysen_demo {

using Pose = std::array<double, 16>;
constexpr double kRadiansPerDegree = 3.14159265358979323846 / 180.0;
constexpr double kVelocityRadPerSec = 4.0;
constexpr double kAccelerationRadPerSec2 = 8.0;
// Independent SDK joint IDs; five distal joints are coupled by the SDK.
constexpr std::array<int, 16> kJointIds{0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15, 17, 18, 19};

// Captured from the left hand at 192.168.0.102; 2026-11-23T16:19:17.331198+08:00.
// Raw sensor readings are kept separately from executable pose commands.
constexpr Pose kCapturedInitialDegrees{
    39.170145072559706,   11.089082462741466,  9.524793090475292,   -18.474336554639237,
    4.1000516044884625,   3.3564096821881675,  -2.4725649874193598, -0.95980743924725254,
    -11.156290412110311,  5.9666105911538532,  -4.269945049900655,  0.23371120350724819,
    -0.68917655429515945, -6.9291223911941238, 6.4643390277839998,  -5.0777868931453591};

// SDK official pinky PIP lower bound: -0.0873 rad. This preset differs
// from the raw reading (-0.0886241 rad) by about +0.076 degrees on that axis.
constexpr Pose kInitialDegrees = [] {
  Pose pose = kCapturedInitialDegrees;
  pose[15] = -0.0873 / kRadiansPerDegree;
  return pose;
}();

constexpr Pose kOkDegrees{53.7620849609375,    24.5645751953125,    38.84846496582031,  28.29730987548828,
                          -1.6529655456542969, 75.95065307617188,   19.66962432861328,  0.0,
                          16.676719665527344,  5.7161102294921875,  -4.812398910522461, 17.188617706298828,
                          9.616878509521484,   -12.721405029296875, 20.251754760742188, 11.396034240722656};

constexpr Pose kGraspDegrees{50.0, 10.0, 32.0, 40.0, 0.0,  55.0, 55.0, 0.0,
                             55.0, 55.0, 0.0,  55.0, 55.0, 0.0,  55.0, 55.0};

constexpr Pose kGripDegrees{44.0, 15.0, 18.0, 25.0, 0.0,  60.0, 55.0, 0.0,
                            60.0, 55.0, -3.0, 60.0, 55.0, -8.0, 60.0, 55.0};

constexpr Pose kPinchDegrees{53.7620849609375,
                             24.5645751953125,
                             38.84846496582031,
                             28.29730987548828,
                             -1.6529655456542969,
                             75.95065307617188,
                             19.66962432861328,
                             -1.6529655456542969,
                             75.95065307617188,
                             19.66962432861328,
                             -3.0,
                             0.0,
                             0.0,
                             -8.0,
                             0.0,
                             0.0};

}  // namespace rysen_demo

constexpr const char* kDemoName = "ok";
#define DEMO_IS_TWIST 0
constexpr auto kDemoTarget = rysen_demo::kOkDegrees;

#ifndef RYSEN_DEMO_SIMULATION_ONLY

// Shared public-SDK execution; motion checks are owned by the SDK.
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <rysen_apexhand_sdk.hpp>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace rysen_demo {

using namespace std::chrono_literals;

inline std::atomic<bool> g_stop_requested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

inline void SignalHandler(int) { g_stop_requested.store(true); }

inline void Check(rysen::ErrorCode result, const char* operation) {
  if (result != rysen::ErrorCode::ERROR_CODE_OK) {
    throw std::runtime_error(std::string(operation) +
                             " SDK error=" + std::to_string(static_cast<unsigned long long>(result)));
  }
}

inline void CheckUserStop() {
  if (g_stop_requested.load()) {
    throw std::runtime_error("User requested stop");
  }
}

class Connection {
 public:
  explicit Connection(const std::string& ip) {
    Check(hand_.Connect(ip), "Connect");
    connected_ = true;
    if (const char* path = std::getenv("RYSEN_DEMO_FEEDBACK_CSV")) {
      feedback_.open(path);
      if (feedback_) {
        feedback_ << "sample_unix_ms,joint_id,position_rad,velocity_rad_s\n" << std::setprecision(17);
      } else {
        std::cerr << "Feedback recording unavailable: " << path << '\n';
      }
    }
    // Honor Ctrl+C while the SDK's blocking MoveJoint is running.
    watcher_ = std::thread([this] {
      while (!done_.load()) {
        if (g_stop_requested.load()) {
          hand_.SetAllFingersDisabled();
          break;
        }
        if (feedback_.is_open()) {
          rysen::JointStates states;
          if (hand_.GetJointStates(states) == rysen::ErrorCode::ERROR_CODE_OK) {
            const auto epoch = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::system_clock::now().time_since_epoch())
                                   .count();
            const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                                   states.timestamp)
                                 .count();
            for (const auto& joint : states.joint_states) {
              feedback_ << epoch - age << ',' << static_cast<int>(joint.joint_id) << ',' << joint.position << ','
                        << joint.velocity << '\n';
            }
            feedback_.flush();
          }
        }
        std::this_thread::sleep_for(20ms);
      }
    });
  }

  rysen::Rysen& hand() { return hand_; }

  void Close() {
    done_ = true;
    if (watcher_.joinable()) {
      watcher_.join();
    }
    if (!connected_) {
      return;
    }
    const auto disabled = hand_.SetAllFingersDisabled();
    const auto disconnected = hand_.Disconnect();
    connected_ = false;
    Check(disabled, "Disable fingers");
    Check(disconnected, "Disconnect");
  }

  ~Connection() {
    try {
      Close();
    } catch (const std::exception& error) {
      std::cerr << "Cleanup: " << error.what() << '\n';
    }
  }

 private:
  rysen::Rysen hand_;
  bool connected_ = false;
  std::atomic<bool> done_{false};
  std::ofstream feedback_;
  std::thread watcher_;
};

inline void Move(rysen::Rysen& hand, const Pose& degrees) {
  CheckUserStop();
  std::vector<rysen::JointControlParam> commands;
  for (std::size_t i = 0; i < kJointIds.size(); ++i) {
    commands.push_back({static_cast<rysen::JointId>(kJointIds[i]), degrees[i] * kRadiansPerDegree, kVelocityRadPerSec,
                        kAccelerationRadPerSec2});
  }
  Check(hand.MoveJoint(commands), "MoveJoint");
  CheckUserStop();
}

inline void Hold(rysen::Rysen& hand, double seconds) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
  while (std::chrono::steady_clock::now() < end) {
    CheckUserStop();
    Check(hand.GetHardwareErrorCode(), "Hardware status");
    std::this_thread::sleep_for(20ms);
  }
}

inline void PrintUsage(const char* program) {
  std::cout << "Usage: " << program << " [--ip ADDRESS] [--preview]\n"
            << "  --ip ADDRESS  Device IP (default: 192.168.0.102)\n"
            << "  --preview     Print parameters/angles without connecting\n";
}

inline int Run(int argc, char** argv, const char* name, const Pose& target) {
  std::string ip = "192.168.0.102";
  bool preview = false;
  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--ip" && i + 1 < argc) {
      ip = argv[++i];
    } else if (argument == "--preview") {
      preview = true;
    } else if (argument == "--help") {
      PrintUsage(argv[0]);
      return 0;
    } else {
      std::cerr << "Unknown or incomplete argument: " << argument << '\n';
      PrintUsage(argv[0]);
      return 2;
    }
  }

  std::cout << "MoveJoint: velocity=" << kVelocityRadPerSec << " rad/s, acceleration=" << kAccelerationRadPerSec2
            << " rad/s^2\n";
  if (preview) {
    std::cout << "joint_id initial_command_deg target_deg\n";
    std::cout << "Captured pinky PIP=-5.077786893145359 deg; initial command=" << kInitialDegrees[15]
              << " deg (official SDK minimum -0.0873 rad)\n";
    std::cout << std::setprecision(17);
    for (std::size_t i = 0; i < kJointIds.size(); ++i) {
      std::cout << kJointIds[i] << ' ' << kInitialDegrees[i] << ' ' << target[i] << '\n';
    }
    return 0;
  }

  std::signal(SIGINT, SignalHandler);
  std::signal(SIGTERM, SignalHandler);
  std::signal(SIGHUP, SignalHandler);
  try {
    Connection connection(ip);
    auto& hand = connection.hand();
    Check(hand.SetAllFingersEnabled(), "Enable fingers");
    std::cout << "Move to captured initial pose" << std::endl;
    Move(hand, kInitialDegrees);
    Hold(hand, 0.5);
    std::cout << name << std::endl;
    Move(hand, target);
    std::cout << "Hold " << name << " for 3 seconds" << std::endl;
    Hold(hand, 3.0);
    std::cout << "Return to captured initial pose" << std::endl;
    Move(hand, kInitialDegrees);
    connection.Close();
    std::cout << "Completed; fingers disabled and disconnected\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return g_stop_requested.load() ? 130 : 1;
  }
}

}  // namespace rysen_demo

int HardwareMain(int argc, char** argv) { return rysen_demo::Run(argc, argv, "ok", kDemoTarget); }

#endif

constexpr const char* kEmbeddedViewer = R"APEX_PYTHON(
"""Embedded MuJoCo adapter. Targets come from this demo's C++ code."""
import argparse
import copy
import csv
import json
import os
from pathlib import Path
import time
import threading
import xml.etree.ElementTree as ET

p = argparse.ArgumentParser()
p.add_argument('--trajectory', required=True)
p.add_argument('--model', required=True)
p.add_argument('--demo', required=True)
p.add_argument('--headless', action='store_true')
p.add_argument('--snapshot')
p.add_argument('--report')
args = p.parse_args()
if args.headless:
    os.environ.setdefault('MUJOCO_GL', 'egl')
import mujoco
import numpy as np

source = Path(args.model).resolve()
tree = ET.parse(source).getroot()
scene = ET.Element('mujoco', model='fixed_demo_' + args.demo)
ET.SubElement(scene, 'compiler', angle='radian')
ET.SubElement(scene, 'option', timestep='.001', gravity='0 0 -9.81',
              integrator='implicitfast', cone='elliptic', iterations='80',
              ccd_tolerance='1e-12', ccd_iterations='150')
default = ET.SubElement(scene, 'default')
ET.SubElement(default, 'geom', contype='1', conaffinity='1')
assets = copy.deepcopy(tree.find('asset'))
for mesh in assets.findall('mesh'):
    if mesh.get('file'):
        mesh.set('file', str((source.parents[2] / 'envs' / mesh.get('file')).resolve()))
scene.append(assets)
world = copy.deepcopy(tree.find('worldbody'))
world.remove(world.find("body[@name='left_palm_mocap']"))
palm = world.find("body[@name='left_palm_link']")
palm.remove(palm.find("joint[@name='left_palm_freejoint']"))
ET.SubElement(world, 'light', pos='0 0 2', dir='0 0 -1', directional='true')
ET.SubElement(world, 'light', pos='1 -1 1', dir='-1 1 -1', diffuse='.6 .6 .6')
ET.SubElement(world, 'geom', name='floor', type='plane', size='1 1 .01',
              pos='0 0 -.012', rgba='.16 .22 .28 1')
if args.demo == 'twist':
    # Passive hinge: a fixed bottle-axis demonstration, no object motor/reset.
    cap = ET.SubElement(world, 'body', name='passive_cylinder', pos='.1 -.03 .14')
    ET.SubElement(cap, 'joint', name='cylinder_spin', type='hinge', axis='1 0 0',
                  limited='false', damping='.0001', frictionloss='.0002')
    ET.SubElement(cap, 'geom', name='cylinder_contact', type='cylinder',
                  quat='.70710678 0 .70710678 0', size='.018 .008', mass='.03',
                  rgba='.1 .55 .9 1', condim='3', priority='1',
                  friction='1 .005 .0001', solref='.004 1', contype='1', conaffinity='1')
    ET.SubElement(cap, 'geom', name='rotation_marker', type='capsule',
                  fromto='.0087 0 0 .0087 .01476 0', size='.001', mass='0',
                  rgba='1 .9 .15 1', contype='0', conaffinity='0')
scene.append(world)
for tag in ('contact', 'equality', 'actuator', 'sensor'):
    element = copy.deepcopy(tree.find(tag))
    if element is not None:
        if tag == 'equality':
            for weld in element.findall('weld'):
                element.remove(weld)
        scene.append(element)

model = mujoco.MjModel.from_xml_string(ET.tostring(scene, encoding='unicode'))
data = mujoco.MjData(model)
names = ['left_thumb_j' + str(i) for i in range(5)] + [
    'left_' + f + '_j' + str(i)
    for f in ('index', 'middle', 'ring', 'pinky') for i in range(4)]
ids = [0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15, 17, 18, 19]
addresses = np.array([model.joint(names[i]).qposadr[0] for i in ids])
actuators = np.array([model.actuator('act_' + names[i]).id for i in ids])
with open(args.trajectory, newline='') as f:
    rows = list(csv.DictReader(f))
times = np.array([float(r['time_s']) for r in rows])
targets = np.array([[float(r['q' + str(i)]) for i in ids] for r in rows])
if not np.all(np.isfinite(targets)) or np.any(np.diff(times) <= 0):
    raise ValueError('Invalid C++ trajectory')
data.qpos[addresses] = targets[0]
for active, passive in ((3, 4), (6, 8), (9, 12), (12, 16), (15, 20)):
    data.qpos[model.joint(names[passive]).qposadr[0]] = targets[0, active]
data.ctrl[actuators] = targets[0]
mujoco.mj_forward(model, data)

camera = mujoco.MjvCamera()
camera.lookat[:] = [.065, -.02, .14]
camera.distance = .36
camera.azimuth = 195
camera.elevation = -8
option = mujoco.MjvOption()
option.geomgroup[3] = 0
viewer = None
viewer_threads = set()
if not args.headless:
    import mujoco.viewer
    prior_threads = set(threading.enumerate())
    viewer = mujoco.viewer.launch_passive(model, data)
    viewer_threads = set(threading.enumerate()) - prior_threads
    viewer.cam.lookat[:] = camera.lookat
    viewer.cam.distance = camera.distance
    viewer.cam.azimuth = camera.azimuth
    viewer.cam.elevation = camera.elevation
    viewer.opt.geomgroup[3] = 0

snapshot_index = next((i for i, r in enumerate(rows) if r['stage'] == 'hold_target'),
                      len(rows) // 2)
snapshot_time = times[snapshot_index] + (.5 if args.demo != 'twist' else 0)
saved_snapshot = False
peak_tracking_error = 0.
max_command_v = np.max(np.abs(np.diff(targets, axis=0) / np.diff(times)[:, None]))
spin = model.joint('cylinder_spin').qposadr[0] if args.demo == 'twist' else None
index = 0
started = time.monotonic()
last_draw = -1.
completed = False
try:
    while data.time < times[-1]:
        if viewer and not viewer.is_running():
            break
        while index + 1 < len(times) - 1 and times[index + 1] <= data.time:
            index += 1
        fraction = np.clip((data.time - times[index]) / (times[index + 1] - times[index]), 0, 1)
        command = targets[index] + fraction * (targets[index + 1] - targets[index])
        data.ctrl[actuators] = command
        mujoco.mj_step(model, data)
        if not np.all(np.isfinite(data.qpos)):
            raise RuntimeError('Non-finite physics state')
        peak_tracking_error = max(peak_tracking_error, float(np.max(np.abs(data.qpos[addresses] - command))))
        if args.snapshot and not saved_snapshot and data.time >= snapshot_time:
            with mujoco.Renderer(model, height=480, width=480) as renderer:
                renderer.update_scene(data, camera=camera, scene_option=option)
                from PIL import Image
                Image.fromarray(renderer.render()).save(args.snapshot)
            saved_snapshot = True
        if viewer and data.time - last_draw >= 1 / 60:
            viewer.sync()
            # Playback uses wall clock at 1x, independent of solver throughput.
            time.sleep(max(0., started + data.time - time.monotonic()))
            last_draw = data.time
    completed = data.time >= times[-1]
finally:
    if viewer:
        viewer.close()
        # launch_passive owns a daemon rendering thread. Let it release its GL
        # context before Python atexit terminates GLFW. No physics is changed.
        for thread in viewer_threads:
            thread.join()
report = dict(demo=args.demo, completed=bool(completed), sdk_connected=False,
              simulation_seconds=float(data.time), playback_speed=1.,
              independent_joints=len(ids), model_joints=len(names),
              velocity_parameter_rad_s=4., acceleration_parameter_rad_s2=8.,
              sampled_reference_peak_velocity_rad_s=float(max_command_v),
              peak_tracking_error_rad=peak_tracking_error,
              model=str(source), controller='official model position actuators',
              timing_note='C++ trapezoid simulation reference; not SDK firmware timing')
if spin is not None:
    report['passive_cylinder_clockwise_deg'] = -float(np.degrees(data.qpos[spin]))
    report['object_support'] = 'fixed-axis hinge; not free-object grasp validation'
print(json.dumps(report, ensure_ascii=False, indent=2), flush=True)
if args.report:
    Path(args.report).write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
if not completed:
    raise SystemExit(130)
)APEX_PYTHON";
// MuJoCo is an optional Python runtime; the C++ file owns every motion target.
// The embedded adapter only loads the repository model and applies these targets.
namespace standalone_sim {
using rysen_demo::Pose;
struct Options {
  std::string python = "python3", repo, trajectory, snapshot, report;
  bool simulate = false, headless = false;
  int cycles = 3;
};
Pose Radians(const Pose& degrees) {
  Pose result{};
  for (std::size_t j = 0; j < 16; ++j) result[j] = degrees[j] * rysen_demo::kRadiansPerDegree;
  return result;
}
class Trajectory {
 public:
  explicit Trajectory(const std::filesystem::path& path) : out_(path), q_(Radians(rysen_demo::kInitialDegrees)) {
    if (!out_) throw std::runtime_error("Cannot write trajectory: " + path.string());
    out_ << std::setprecision(17) << "time_s";
    for (int id : rysen_demo::kJointIds) out_ << ",q" << id;
    out_ << ",stage\n";
    Write(0., q_, "initial");
  }
  void Move(const Pose& target_degrees, const char* stage) {
    const auto target = Radians(target_degrees), start = q_;
    double distance = 0.;
    for (std::size_t j = 0; j < 16; ++j) distance = std::max(distance, std::abs(target[j] - start[j]));
    if (distance < 1e-14) return;
    const double v = std::min(4., std::sqrt(distance * 8.)), ramp = v / 8.;
    const double cruise = std::max(0., distance / v - ramp), duration = 2 * ramp + cruise, offset = time_;
    const int steps = static_cast<int>(std::ceil(duration / .002));
    for (int i = 1; i <= steps; ++i) {
      const double t = duration * i / steps;
      const double travel = t < ramp ? 4 * t * t
                                     : (t < ramp + cruise ? 4 * ramp * ramp + v * (t - ramp)
                                                          : distance - 4 * (duration - t) * (duration - t));
      Pose q{};
      for (std::size_t j = 0; j < 16; ++j) q[j] = start[j] + (target[j] - start[j]) * travel / distance;
      Write(offset + t, q, stage);
    }
  }
  void Hold(double seconds, const char* stage) {
    const double offset = time_;
    const auto q = q_;
    const int steps = static_cast<int>(std::ceil(seconds / .002));
    for (int i = 1; i <= steps; ++i) Write(offset + seconds * i / steps, q, stage);
  }
  void Write(double t, const Pose& q, const char* stage) {
    if (t <= time_ && written_) throw std::runtime_error("Non-increasing trajectory time");
    out_ << t;
    for (double v : q) out_ << ',' << v;
    out_ << ',' << stage << '\n';
    time_ = t;
    q_ = q;
    written_ = true;
    if (!out_) throw std::runtime_error("Trajectory write failed");
  }
  double Time() const { return time_; }

 private:
  std::ofstream out_;
  Pose q_{};
  double time_ = 0.;
  bool written_ = false;
};

void Export(const std::filesystem::path& path, int cycles) {
  Trajectory file(path);
  // Simulation starts at the captured initial pose; hardware uses native MoveJoint.
  file.Hold(.5, "settle_initial");
#if DEMO_IS_TWIST
  const auto first = At({0., 0., 0.});
  Pose degrees{};
  for (std::size_t j = 0; j < 16; ++j) degrees[j] = first.position[j] / rysen_demo::kRadiansPerDegree;
  file.Move(degrees, "approach");
  const Clock clock(cycles);
  const double offset = file.Time();
  const int steps = static_cast<int>(std::ceil(clock.duration / .002));
  for (int i = 1; i <= steps; ++i) {
    const double t = clock.duration * i / steps;
    file.Write(offset + t, At(clock.At(t)).position, "twist_release_return");
  }
  file.Hold(.3, "end_twist");
#else
  (void)cycles;
  file.Move(kDemoTarget, "approach");
  file.Hold(3., "hold_target");
#endif
  file.Move(rysen_demo::kInitialDegrees, "return_initial");
  file.Hold(.3, "finished");
}

struct TemporaryDirectory {
  std::filesystem::path path;
  TemporaryDirectory() {
    char pattern[] = "/tmp/rysen-fixed-demo-XXXXXX";
    const char* p = mkdtemp(pattern);
    if (!p) throw std::runtime_error("mkdtemp failed");
    path = p;
  }
  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};
std::filesystem::path Model(const Options& options) {
  const auto model = std::filesystem::path("models/apex_hand_left/apex_hand_left_convex.xml");
  const auto find = [&](const std::filesystem::path& root) {
    for (const auto& relative : {model, std::filesystem::path("simulate/mujoco/runtime") / model})
      if (std::filesystem::is_regular_file(root / relative)) return root / relative;
    return std::filesystem::path{};
  };
  if (!options.repo.empty()) {
    const auto root = std::filesystem::absolute(options.repo);
    const auto path = find(root);
    if (!path.empty()) return path;
    throw std::runtime_error("ApexHand model not found under: " + root.string());
  }
  for (auto start : {std::filesystem::current_path(), std::filesystem::absolute(__FILE__).parent_path()}) {
    for (auto p = start; !p.empty();) {
      for (auto root : {p, p / "Rysen_mujoco_runtime", p / "rysen_robotics"}) {
        const auto path = find(root);
        if (!path.empty()) return path;
      }
      auto next = p.parent_path();
      if (next == p) break;
      p = next;
    }
  }
  throw std::runtime_error("Pass --runtime /path/to/Rysen_mujoco_runtime (official model and meshes required)");
}
int Run(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--simulate")
      options.simulate = true;
    else if (a == "--headless")
      options.headless = true;
    else if (a == "--python" && i + 1 < argc)
      options.python = argv[++i];
    else if ((a == "--runtime" || a == "--repo") && i + 1 < argc)
      options.repo = argv[++i];
    else if (a == "--snapshot" && i + 1 < argc)
      options.snapshot = argv[++i];
    else if (a == "--report" && i + 1 < argc)
      options.report = argv[++i];
    else if (a == "--dump-trajectory" && i + 1 < argc)
      options.trajectory = argv[++i];
    else if (a == "--cycles" && i + 1 < argc) {
      std::size_t n = 0;
      const std::string value = argv[++i];
      options.cycles = std::stoi(value, &n);
      if (n != value.size() || options.cycles < 1) throw std::runtime_error("cycles must be a positive integer");
    } else
      throw std::runtime_error("Invalid simulation argument: " + a);
  }
  if (!options.trajectory.empty()) Export(options.trajectory, options.cycles);
  if (!options.simulate) return 0;
  const auto model = Model(options);
  TemporaryDirectory temp;
  const auto csv = temp.path / "trajectory.csv", script = temp.path / "viewer.py";
  Export(csv, options.cycles);
  {
    std::ofstream out(script);
    out << kEmbeddedViewer;
    if (!out) throw std::runtime_error("Cannot write embedded viewer");
  }
  std::vector<std::string> args{options.python, script.string(), "--trajectory", csv.string(),
                                "--model",      model.string(),  "--demo",       kDemoName};
  if (options.headless) args.push_back("--headless");
  if (!options.snapshot.empty()) {
    args.push_back("--snapshot");
    args.push_back(options.snapshot);
  }
  if (!options.report.empty()) {
    args.push_back("--report");
    args.push_back(options.report);
  }
  std::vector<char*> raw;
  for (auto& a : args) raw.push_back(a.data());
  raw.push_back(nullptr);
  std::cout << "MuJoCo simulation only; no SDK connection. Playback 1x; reference 4 rad/s, 8 rad/s^2" << std::endl;
  const pid_t pid = fork();
  if (pid < 0) throw std::runtime_error("fork failed");
  if (pid == 0) {
    execvp(raw[0], raw.data());
    perror("Cannot start Python (install mujoco and numpy, or pass --python)");
    _exit(127);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR) throw std::runtime_error("waitpid failed");
  if (WIFEXITED(status)) return WEXITSTATUS(status);
  if (WIFSIGNALED(status)) {
    std::cerr << "MuJoCo process terminated by signal " << WTERMSIG(status) << '\n';
    return 128 + WTERMSIG(status);
  }
  return 1;
}
}  // namespace standalone_sim

int main(int argc, char** argv) {
  try {
    bool offline = false, help = false, preview = false;
    for (int i = 1; i < argc; ++i) {
      const std::string a = argv[i];
      offline |= a == "--simulate" || a == "--dump-trajectory";
      help |= a == "--help";
      preview |= a == "--preview";
    }
    if (help) {
      std::cout << "Usage: " << argv[0] << " [--ip ADDRESS] [--preview]"
                << "\n       " << argv[0]
                << " --simulate [--runtime RUNTIME_DIRECTORY] [--python PYTHON] [--headless] [--snapshot PNG] "
                   "[--report JSON] [--cycles N]"
                << "\n       " << argv[0] << " --dump-trajectory CSV [--cycles N]"
                << "\nLeft hand only. SDK parameters: 4 rad/s, 8 rad/s^2. Simulation playback: 1x.\n";
      return 0;
    }
    if (offline) return standalone_sim::Run(argc, argv);
#ifndef RYSEN_DEMO_SIMULATION_ONLY
    return HardwareMain(argc, argv);
#else
    if (preview && argc == 2) {
      std::cout << "Preview only; simulation-only build; 4 rad/s, 8 rad/s^2\n";
#if DEMO_IS_TWIST
      const Clock clock(3);
      std::cout << "50-degree continuous twist; 3 cycles; duration=" << clock.duration << "s\n";
#else
      for (std::size_t j = 0; j < 16; ++j)
        std::cout << rysen_demo::kJointIds[j] << ' ' << rysen_demo::kInitialDegrees[j] << ' ' << kDemoTarget[j] << '\n';
#endif
      return 0;
    }
    throw std::runtime_error(
        "Simulation-only build: use --simulate or --dump-trajectory. Rebuild with official SDK for hardware.");
#endif
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
