#!/usr/bin/env python3
"""Standalone left-ApexHand ok example, matching the current C++ case.

Default: MuJoCo simulation. Use --real to connect and move the physical hand.
--preview and --dump-trajectory need only the Python standard library.
Simulation: Python mujoco/numpy plus a separately supplied Runtime hand model.
Hardware: manufacturer's public Python SDK for this interpreter/architecture.
Motion parameters: 4 rad/s, 8 rad/s². Simulation playback: 1x.
"""
import argparse
import csv
import json
import math
import os
import platform
from pathlib import Path
import signal
import sys
import threading
import time

DEMO = 'ok'
VELOCITY = 4.0
ACCELERATION = 8.0
JOINT_IDS = (0, 1, 2, 3, 5, 6, 7, 9, 10, 11, 13, 14, 15, 17, 18, 19)
# Degrees, in JOINT_IDS order. Five passive distal joints are coupled.
INITIAL_DEGREES = (39.170145072559706, 11.089082462741466, 9.524793090475292, -18.474336554639237, 4.1000516044884625,
 3.3564096821881675, -2.47256498741936, -0.9598074392472525, -11.15629041211031, 5.966610591153853,
 -4.269945049900655, 0.2337112035072482, -0.6891765542951594, -6.929122391194124, 6.464339027784,
 -5.001921551492087)
TARGET_DEGREES = (53.7620849609375, 24.5645751953125, 38.84846496582031, 28.29730987548828, -1.6529655456542969,
 75.95065307617188, 19.66962432861328, 0.0, 16.676719665527344, 5.7161102294921875,
 -4.812398910522461, 17.188617706298828, 9.616878509521484, -12.721405029296875, 20.251754760742188,
 11.396034240722656)
# Captured initial pose: 2026-11-23; pinky PIP uses official -0.0873 rad minimum.
# Keep the middle lateral target near its initial angle to reduce index-finger crossing.


def find_model(explicit=None):
    """Resolve assets from a separately delivered Runtime or a development checkout."""
    model = Path('models/apex_hand_left/apex_hand_left_convex.xml')
    relative_paths = (model, Path('simulate/mujoco/runtime') / model)
    if explicit:
        root = Path(explicit).expanduser().resolve()
        for relative in relative_paths:
            if (root / relative).is_file():
                return root / relative
        raise RuntimeError(f'ApexHand model not found under {root}')
    for start in (Path(__file__).resolve().parent, Path.cwd()):
        for parent in (start, *start.parents):
            for candidate in (parent, parent / 'Rysen_mujoco_runtime', parent / 'rysen_robotics'):
                for relative in relative_paths:
                    if (candidate / relative).is_file():
                        return candidate / relative
    raise RuntimeError('Pass --runtime /path/to/Rysen_mujoco_runtime; official model and meshes are required')


def load_sdk(args):
    """Load only the manufacturer's public Python interface, never a device."""
    import importlib
    candidates = []
    if args.sdk_path:
        candidates.append(Path(args.sdk_path).expanduser())
    for key in ('RYSEN_SDK_PYTHON_PATH', 'RYSEN_SDK_LIBRARY_DIR'):
        for value in os.environ.get(key, '').split(os.pathsep):
            if value:
                candidates.append(Path(value).expanduser())
    for candidate in reversed(candidates):
        if candidate.is_dir():
            sys.path.insert(0, str(candidate.resolve()))
            for subdir in (candidate / 'lib' / platform.machine(), candidate / 'lib'):
                if subdir.is_dir():
                    sys.path.insert(1, str(subdir.resolve()))
    errors = []
    for name in ('rysen_apexhand_sdk', '_rysen_sdk'):
        try:
            sdk = importlib.import_module(name)
            if all(hasattr(sdk, attr) for attr in ('Rysen','JointId','JointControlParam','ErrorCode')):
                return sdk
        except ImportError as error:
            errors.append(f'{name}: {error}')
    raise RuntimeError('Official Python SDK is unavailable for this Python version. '
                       'Install matching public bindings or pass --sdk-path DIRECTORY.\n' + '\n'.join(errors))


def check_sdk_result(sdk, result, operation):
    if result != sdk.ErrorCode.ERROR_CODE_OK:
        raise RuntimeError(f'{operation}: SDK error {result}')


STOP = threading.Event()


def check_stop():
    if STOP.is_set():
        raise KeyboardInterrupt


class DeviceConnection:
    """Public SDK connection with stop and cleanup, without extra motion gates."""
    def __init__(self, sdk, ip, feedback_path=None):
        self.sdk = sdk
        self.hand = sdk.Rysen()
        self.ip = ip
        self.connected = False
        self.done = threading.Event()
        self.watcher = None
        self.feedback = None
        self.feedback_path = feedback_path

    def __enter__(self):
        check_sdk_result(self.sdk, self.hand.connect(self.ip), 'connect')
        self.connected = True
        try:
            if self.hand.get_hand_dir() != self.sdk.HandDir.LEFT:
                raise RuntimeError('These poses are for the LEFT ApexHand')
            if self.feedback_path:
                self.feedback = open(self.feedback_path, 'w', newline='')
                self.writer = csv.writer(self.feedback)
                self.writer.writerow(['host_unix_ms','joint_id','position_rad','velocity_rad_s'])
            self.watcher = threading.Thread(target=self._watch, daemon=True)
            self.watcher.start()
            return self
        except BaseException:
            self.close()
            raise

    def _watch(self):
        while not self.done.wait(.02):
            if STOP.is_set():
                self.hand.set_all_fingers_disabled()
                return
            if self.feedback:
                states = self.hand.get_joint_states()
                if states is not None:
                    timestamp = time.time_ns() // 1000000
                    for joint in states.joint_states:
                        self.writer.writerow([timestamp, int(joint.joint_id), joint.position, joint.velocity])
                    self.feedback.flush()

    def close(self):
        self.done.set()
        if self.watcher:
            self.watcher.join()
        if not self.connected:
            return
        try:
            disabled = self.hand.set_all_fingers_disabled()
        finally:
            disconnected = self.hand.disconnect()
            self.connected = False
            if self.feedback:
                self.feedback.close()
        check_sdk_result(self.sdk, disabled, 'disable')
        check_sdk_result(self.sdk, disconnected, 'disconnect')

    def __exit__(self, exc_type, exc, tb):
        try:
            self.close()
        except Exception as cleanup_error:
            if exc_type is None:
                raise
            print(f'Cleanup: {cleanup_error}', file=sys.stderr)

    def move(self, degrees):
        check_stop()
        commands = []
        for joint_id, angle in zip(JOINT_IDS, degrees):
            command = self.sdk.JointControlParam()
            command.joint_id = self.sdk.JointId(joint_id)
            command.position = math.radians(angle)
            command.velocity = VELOCITY
            command.acceleration = ACCELERATION
            commands.append(command)
        check_sdk_result(self.sdk, self.hand.move_joint(commands), 'move_joint')
        check_stop()

    def hold(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            check_stop()
            check_sdk_result(self.sdk, self.hand.get_hardware_error_code(), 'hardware status')
            STOP.wait(min(.02, max(0., end-time.monotonic())))


def run_hardware(args):
    import fcntl
    sdk = load_sdk(args)
    lock_path = '/tmp/rysen_apexhand_' + args.ip.replace('.', '_').replace(':', '_') + '.lock'
    with open(lock_path, 'a') as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise RuntimeError('Another demonstration holds the device lock') from None
        def stop_handler(signum, frame):
            STOP.set()
        for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(sig, stop_handler)
        with DeviceConnection(sdk, args.ip, args.feedback or os.environ.get('RYSEN_DEMO_FEEDBACK_CSV')) as device:
            check_sdk_result(sdk, device.hand.get_hardware_error_code(), 'hardware status')
            check_stop()
            check_sdk_result(sdk, device.hand.set_all_fingers_enabled(), 'enable')
            print('Move to initial pose', flush=True)
            device.move(INITIAL_DEGREES)
            if DEMO == 'twist':
                run_continuous_twist(device, args.cycles)
            else:
                device.hold(.5)
                print(f'{DEMO}: move to target', flush=True)
                device.move(TARGET_DEGREES)
                print('Hold target for 3 seconds', flush=True)
                device.hold(3.)
            print('Return to initial pose', flush=True)
            device.move(INITIAL_DEGREES)
    print('Completed; fingers disabled and disconnected', flush=True)
    return 0


def run_continuous_twist(device, cycles):
    clock = CycleClock(cycles)
    first, _, _ = reference_at(clock.at(0.))
    device.move([math.degrees(q) for q in first])
    commands = []
    for joint_id in JOINT_IDS:
        command = device.sdk.JointControlParam()
        command.joint_id = device.sdk.JointId(joint_id)
        commands.append(command)
    started = time.monotonic()
    last_check = started
    last_cycle = 0
    while True:
        check_stop()
        now = time.monotonic()
        elapsed = now-started
        if now-last_check >= .02:
            check_sdk_result(device.sdk, device.hand.get_hardware_error_code(), 'hardware status')
            last_check = now
        phase = clock.at(elapsed)
        q, velocity, acceleration = reference_at(phase)
        for j, command in enumerate(commands):
            command.position = q[j]
            command.velocity = velocity[j]
            command.acceleration = acceleration[j]
        check_sdk_result(device.sdk, device.hand.move_j_control_follow(commands), 'move_j_control_follow')
        cycle = min(cycles, int(phase[0])+1)
        if cycle != last_cycle:
            print(f'Cycle {cycle}/{cycles}', flush=True)
            last_cycle = cycle
        if elapsed >= clock.duration:
            break
        next_tick = (math.floor(elapsed/.002)+1)*.002
        time.sleep(max(0., started+next_tick-time.monotonic()))
    device.hold(.3)


def transition(start, target):
    """4/8 synchronized trapezoid for simulation, matching the C++ adapter."""
    distance = max(abs(b-a) for a,b in zip(start,target))
    if distance < 1e-14:
        return
    peak = min(VELOCITY, math.sqrt(distance*ACCELERATION))
    ramp = peak/ACCELERATION
    cruise = max(0., distance/peak-ramp)
    duration = 2*ramp+cruise
    steps = math.ceil(duration/.002)
    for i in range(1,steps+1):
        t = duration*i/steps
        if t < ramp:
            travel = ACCELERATION*t*t/2
        elif t < ramp+cruise:
            travel = ACCELERATION*ramp*ramp/2+peak*(t-ramp)
        else:
            travel = distance-ACCELERATION*(duration-t)**2/2
        yield t, tuple(a+(b-a)*travel/distance for a,b in zip(start,target))


def trajectory_rows(cycles):
    current = tuple(map(math.radians, INITIAL_DEGREES))
    now = 0.
    yield now,current,'initial'
    count = math.ceil(.5/.002)
    for i in range(1,count+1):
        yield .5*i/count,current,'settle_initial'
    now = .5
    target = reference_at((0.,0.,0.))[0] if DEMO == 'twist' else tuple(map(math.radians,TARGET_DEGREES))
    offset = now
    for t,q in transition(current,target):
        now = offset+t
        yield now,q,'approach'
    current = target
    if DEMO == 'twist':
        clock = CycleClock(cycles)
        steps = math.ceil(clock.duration/.002)
        offset = now
        for i in range(1,steps+1):
            t = clock.duration*i/steps
            current = reference_at(clock.at(t))[0]
            now = offset+t
            yield now,current,'twist_release_return'
        hold,stage = .3,'end_twist'
    else:
        hold,stage = 3.,'hold_target'
    offset = now
    steps = math.ceil(hold/.002)
    for i in range(1,steps+1):
        now = offset+hold*i/steps
        yield now,current,stage
    target = tuple(map(math.radians, INITIAL_DEGREES))
    offset = now
    for t,q in transition(current,target):
        now = offset+t
        yield now,q,'return_initial'
    current = target
    offset = now
    for i in range(1,151):
        yield offset+.3*i/150,current,'finished'


def dump_trajectory(path, cycles):
    with open(path,'w',newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(['time_s', *('q'+str(i) for i in JOINT_IDS), 'stage'])
        for t,q,stage in trajectory_rows(cycles):
            writer.writerow([t,*q,stage])


def run_simulation(args):
    """Official model position actuators and physical stepping; no SDK import."""
    import copy
    import xml.etree.ElementTree as ET
    args.demo = DEMO
    if args.headless:
        os.environ.setdefault('MUJOCO_GL', 'egl')
    import mujoco
    import numpy as np

    source = find_model(args.repo)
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
    samples = list(trajectory_rows(args.cycles))
    times = np.array([r[0] for r in samples])
    targets = np.array([r[1] for r in samples])
    rows = [{'stage':r[2]} for r in samples]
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
        viewer_threads = {thread for thread in threading.enumerate() if thread not in prior_threads and '_launch_internal' in thread.name}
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

    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=f'Left ApexHand {DEMO}: standalone Python, official 4 rad/s and 8 rad/s^2')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--simulate',dest='mode',action='store_const',const='mujoco',help='Run MuJoCo (default)')
    modes.add_argument('--real',dest='mode',action='store_const',const='sdk',help='Connect and move the real hand')
    parser.set_defaults(mode='mujoco')
    parser.add_argument('--ip',default='192.168.0.102')
    parser.add_argument('--runtime', '--repo', dest='repo', help='Runtime directory containing models/ (legacy --repo also accepted)')
    parser.add_argument('--sdk-path',help='Directory containing the matching official Python SDK')
    parser.add_argument('--cycles',type=int,default=3,help='Twist cycles')
    parser.add_argument('--preview',action='store_true',help='Print parameters without importing SDK or opening a viewer')
    parser.add_argument('--check-sdk',action='store_true',help='Import/check SDK without creating a connection')
    parser.add_argument('--headless',action='store_true')
    parser.add_argument('--snapshot')
    parser.add_argument('--report')
    parser.add_argument('--feedback')
    parser.add_argument('--dump-trajectory')
    parser.add_argument('--dump-reference',help='Twist q/v/a samples, CSV; no hardware')
    args = parser.parse_args(argv)
    if args.cycles < 1:
        parser.error('--cycles must be positive')
    print(f'{DEMO}: velocity={VELOCITY} rad/s, acceleration={ACCELERATION} rad/s^2',flush=True)
    if args.check_sdk:
        sdk = load_sdk(args)
        required = ['move_joint','set_all_fingers_enabled','set_all_fingers_disabled','get_joint_states']
        if DEMO == 'twist':
            required += ['move_j_control_follow']
        for name in required:
            if not hasattr(sdk.Rysen,name):
                raise RuntimeError(f'Official SDK lacks required public method: {name}')
        print(f'Official SDK loaded: {getattr(sdk,"__file__",sdk)}; no connection opened')
        return 0
    if args.preview:
        if DEMO == 'twist':
            print(f'Continuous 50-degree twist, cycles={args.cycles}, reference duration={CycleClock(args.cycles).duration:.6f}s')
        else:
            print('joint_id initial_deg target_deg')
            for joint_id,initial,target in zip(JOINT_IDS,INITIAL_DEGREES,TARGET_DEGREES):
                print(joint_id,initial,target)
        return 0
    if args.dump_reference:
        if DEMO != 'twist':
            parser.error('--dump-reference is for twist.py')
        dump_reference(args.dump_reference,args.cycles)
        return 0
    if args.dump_trajectory:
        dump_trajectory(args.dump_trajectory,args.cycles)
        return 0
    if args.mode == 'sdk':
        return run_hardware(args)
    return run_simulation(args)


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except KeyboardInterrupt:
        print('Stopped by user',file=sys.stderr)
        raise SystemExit(130)
    except Exception as error:
        print(f'{DEMO}: {error}',file=sys.stderr)
        raise SystemExit(1)
