"""DoubleDecouple 的 ROS2 通信层。

对照 `aim_node.py` 补上的“缺失部分”
-----------------------------------
DoubleDecouple 里只有算法（detect_of_buff / geometry_of_world / fitting_of_buff /
myEKF），没有任何 ROS 代码。这里把它补成一个可复用的通信层 + 一个可运行节点：

    订阅  /camera/image_raw      sensor_msgs/Image        图像
          /camera/camera_info    sensor_msgs/CameraInfo   内参 K
          /gimbal_to_vision      robomini_interfaces/GimbalToVision   yaw / pitch / bullet_count
    发布  /vision_to_gimbal      robomini_interfaces/VisionToGimbal   mode / yaw / pitch / *_vel / *_acc
          /vision/target_pose    geometry_msgs/PoseStamped          目标位姿
          /vision/debug_image    sensor_msgs/Image                  调试图

设计
----
* ROS 不可用时（比如在 Windows 上跑离线测试）模块照样能 import，
  `VisionBridge(None)` 只把数据存在内存里，publish 变成记录，不会抛异常。
* 算法侧只认 `VisionBridge` 的几个方法，不直接依赖 rclpy，方便单测。
* `main()` 是把 Fitting + EKF 接到 ROS 上的最小可运行节点。

用法
----
    # 机器人上
    python -m exchange_info            # 或 ros2 run <pkg> exchange_info
    # 自己的节点里
    from exchange_info import VisionBridge
    bridge = VisionBridge(node, side="blue")
"""
from __future__ import annotations

import math
import time

import numpy as np

from . import detect_of_buff as db
from . import geometry_of_world as gw

# 话题名：与 aim_node.py 完全一致
TOPIC_IMAGE = "/camera/image_raw"
TOPIC_CAMERA_INFO = "/camera/camera_info"
TOPIC_GIMBAL = "/gimbal_to_vision"
TOPIC_CMD = "/vision_to_gimbal"
TOPIC_POSE = "/vision/target_pose"
TOPIC_DEBUG = "/vision/debug_image"   # 这个倒是没什么用


try:
    import rclpy
    from rclpy.node import Node
    from rclpy.qos import qos_profile_sensor_data
    from sensor_msgs.msg import CameraInfo, Image
    from geometry_msgs.msg import PoseStamped
    from robomini_interfaces.msg import GimbalToVision, VisionToGimbal, RuneState
    from cv_bridge import CvBridge

    ROS_AVAILABLE = True
    ROS_IMPORT_ERROR = None
except Exception as _exc:          # noqa: BLE001  —— 没装 ROS 时也要能 import
    ROS_AVAILABLE = False
    ROS_IMPORT_ERROR = _exc


# ---------------------------------------------------------------------------
#  通信桥
# ---------------------------------------------------------------------------
class VisionBridge:
    """把 ROS 的收发和算法隔开。

    离线模式（node=None）：只缓存数据、记录最后一次 publish，便于测试。
    """

    def __init__(self, node=None, side="blue",
                 image_topic=TOPIC_IMAGE, camera_info_topic=TOPIC_CAMERA_INFO,
                 gimbal_topic=TOPIC_GIMBAL, cmd_topic=TOPIC_CMD,
                 pose_topic=TOPIC_POSE, debug_topic=TOPIC_DEBUG):
        self.node = node
        self.side = side

        # 输入
        self.k = None                 # 相机内参 3x3 展平
        self.yaw = 0.0                # 电控反馈的 yaw
        self.pitch = 0.0              # 电控反馈的 pitch
        self.have_gimbal = False
        self.bullet_count = 0
        self.image = None             # 最新一帧 BGR
        self.header = None
        self.image_seq = 0
        self._served_seq = 0

        # 输出（离线模式下用来检查）
        self.last_cmd = None          # (yaw, pitch, mode)
        self.last_pose = None         # (point, quat)
        self.last_debug = None

        self.bridge = None
        self.pub_cmd = None
        self.pub_pose = None
        self.pub_debug = None

        if node is not None:
            if not ROS_AVAILABLE:
                raise RuntimeError(f"ROS2 不可用：{ROS_IMPORT_ERROR}")
            self.bridge = CvBridge()
            self._wire(image_topic, camera_info_topic, gimbal_topic,
                       cmd_topic, pose_topic, debug_topic)

    # ------------------------------------------------------------ 建链
    def _wire(self, image_topic, camera_info_topic, gimbal_topic,
              cmd_topic, pose_topic, debug_topic):
        node = self.node
        node.create_subscription(Image, image_topic, self._on_image,
                                 qos_profile_sensor_data)
        node.create_subscription(CameraInfo, camera_info_topic,
                                 self._on_camera_info, qos_profile_sensor_data)
        node.create_subscription(GimbalToVision, gimbal_topic,
                                 self._on_gimbal, 10)
        self.pub_cmd = node.create_publisher(VisionToGimbal, cmd_topic, 10)
        self.pub_pose = node.create_publisher(PoseStamped, pose_topic, 10)
        self.pub_debug = node.create_publisher(Image, debug_topic, 5)

    # ------------------------------------------------------------ 回调
    def _on_image(self, msg):
        try:
            self.image = self.bridge.imgmsg_to_cv2(msg, desired_encoding="bgr8")
            self.header = msg.header
            self.image_seq += 1
        except Exception as exc:          # noqa: BLE001
            self._log(f"图像解码失败: {exc}")

    def _on_camera_info(self, msg):
        # k 是 9 个元素：fx 0, cx 2, fy 4, cy 5
        self.k = np.asarray(msg.k, dtype=float)

    def _on_gimbal(self, msg):
        self.yaw = float(msg.yaw)
        self.pitch = float(msg.pitch)
        self.bullet_count = int(getattr(msg, "bullet_count", 0))
        self.have_gimbal = True

    # ------------------------------------------------------------ 取数
    def take_image(self):
        """有新帧时返回 (bgr, header)，否则 None（不会重复处理同一帧）。"""
        if self.image is None or self.image_seq == self._served_seq:
            return None
        self._served_seq = self.image_seq
        return self.image, self.header

    # ------------------------------------------------------------ 发布
    def publish_cmd(self, yaw, pitch, mode=1,
                    yaw_vel=0.0, pitch_vel=0.0,
                    yaw_acc=0.0, pitch_acc=0.0):
        """发云台指令。mode: 1=跟踪, 2=开火。"""
        yaw, pitch = float(yaw), float(pitch)
        self.last_cmd = (yaw, pitch, int(mode))
        if self.pub_cmd is None:
            return
        msg = VisionToGimbal()
        msg.mode = int(mode)
        msg.yaw = yaw
        msg.pitch = pitch
        msg.yaw_vel = float(yaw_vel)
        msg.pitch_vel = float(pitch_vel)
        msg.yaw_acc = float(yaw_acc)
        msg.pitch_acc = float(pitch_acc)
        self.pub_cmd.publish(msg)

    def publish_pose(self, point, theta, header=None):
        """发目标位姿（位置 + 靶的朝向四元数）。"""
        point = np.asarray(point, dtype=float)
        quat = gw.target_quaternion(self.side, float(theta))
        self.last_pose = (tuple(float(v) for v in point),
                          tuple(float(v) for v in quat))
        if self.pub_pose is None:
            return
        msg = PoseStamped()
        if header is not None:
            msg.header = header
        msg.header.frame_id = "world"
        msg.pose.position.x = float(point[0])
        msg.pose.position.y = float(point[1])
        msg.pose.position.z = float(point[2])
        qw, qx, qy, qz = quat
        msg.pose.orientation.w = float(qw)
        msg.pose.orientation.x = float(qx)
        msg.pose.orientation.y = float(qy)
        msg.pose.orientation.z = float(qz)
        self.pub_pose.publish(msg)

    def publish_debug(self, bgr, header=None):
        if self.pub_debug is None or bgr is None:
            self.last_debug = bgr
            return
        out = self.bridge.cv2_to_imgmsg(bgr, encoding="bgr8")
        if header is not None:
            out.header = header
        self.pub_debug.publish(out)

    # ------------------------------------------------------------ 杂项
    def _log(self, text):
        if self.node is not None:
            self.node.get_logger().warn(text)

    def destroy(self):
        if self.node is not None:
            self.node.destroy_node()


# ---------------------------------------------------------------------------
#  兼容旧接口（原先的占位函数）
# ---------------------------------------------------------------------------
def get_yaw_pitch():
    """没有 ROS 时的占位：返回 (0, 0)。"""
    return 0.0, 0.0


def get_img():
    """没有 ROS 时的占位：返回 None。"""
    return None


# ---------------------------------------------------------------------------
#  可运行节点：Fitting + EKF -> 云台指令
# ---------------------------------------------------------------------------
def main(args=None):
    if not ROS_AVAILABLE:
        raise SystemExit(f"ROS2 不可用（{ROS_IMPORT_ERROR}），无法启动节点")

    import cv2
    from rclpy.node import Node as _Node          # 这里再导一次，避免离线时未定义

    # 延迟导入，避免 exchange_info <-> fitting_of_buff 的循环 import
    from .fitting_of_buff import Fitting

    rclpy.init(args=args)
    node = _Node("robomini_vision")

    node.declare_parameter("side", "blue")
    node.declare_parameter("mode", 0)              # 0=最小二乘, 1=EKF
    node.declare_parameter("ball_speed", 12.0)
    node.declare_parameter("lead_time", 0.06)      # 最小二乘的提前量
    node.declare_parameter("ekf_lead_time", 0.20)  # EKF 的提前量（含飞行时间）
    node.declare_parameter("ekf_init_seconds", 1.0)  # 首次识别到靶后的 EKF 初始化时长
    node.declare_parameter("window", 60)           # 采样窗口帧数（60 Hz 下约 1 s）
    node.declare_parameter("min_length", 20)       # 最小二乘最少样本数
    node.declare_parameter("ekf_r", 1e-2)          # EKF 测角噪声方差 (rad^2)
    node.declare_parameter("ekf_settle_seconds", 1.5)  # EKF 初始化后再收敛一段时间才开火
    node.declare_parameter("fire", True)
    node.declare_parameter("fire_tolerance", 0.022)
    node.declare_parameter("debug_image", True)
    node.declare_parameter("debug_rate", 10.0)
    node.declare_parameter("acquisition", True)    # 初始化/无目标时先看机关中心
    node.declare_parameter("debug_ekf", False)     # 打印 EKF 初始化采样
    node.declare_parameter("debug_compare", False) # 与 /rune/state 比较（仅诊断）

    side = str(node.get_parameter("side").value)
    mode = int(node.get_parameter("mode").value)
    ball_speed = float(node.get_parameter("ball_speed").value)
    lead_ls = float(node.get_parameter("lead_time").value)
    lead_ekf = float(node.get_parameter("ekf_lead_time").value)
    init_seconds = float(node.get_parameter("ekf_init_seconds").value)
    window = int(node.get_parameter("window").value)
    min_length = int(node.get_parameter("min_length").value)
    ekf_r = float(node.get_parameter("ekf_r").value)
    ekf_settle = float(node.get_parameter("ekf_settle_seconds").value)
    fire_enabled = bool(node.get_parameter("fire").value)
    tol = float(node.get_parameter("fire_tolerance").value)
    debug_enabled = bool(node.get_parameter("debug_image").value)
    debug_period = 1.0 / max(1.0, float(node.get_parameter("debug_rate").value))
    acquisition = bool(node.get_parameter("acquisition").value)
    debug_ekf = bool(node.get_parameter("debug_ekf").value)
    debug_compare = bool(node.get_parameter("debug_compare").value)

    if mode not in (0, 1):
        raise SystemExit(f"mode 必须是 0(最小二乘) 或 1(EKF)，收到 {mode}")
    mode_name = "EKF" if mode == 1 else "LS"

    gt = {}

    def on_rune_state(msg):
        idx = None
        for i, st in enumerate(msg.target_states):
            if int(st) == 1:
                idx = i
                break
        if idx is not None:
            gt["theta"] = float(msg.target_angles[idx])
            gt["speed"] = float(msg.speed)

    if debug_compare:
        node.create_subscription(RuneState, "/rune/state", on_rune_state, 10)

    bridge = VisionBridge(node, side=side)
    fit = Fitting(None, mode=mode, color=side, length=window,
                  min_length=min_length, init_seconds=init_seconds,
                  ekf_r=ekf_r)

    node.get_logger().info(
        f"robomini_vision 启动: side={side} mode={mode_name}({mode}) "
        f"speed={ball_speed:.1f} lead_ls={lead_ls:.3f}s lead_ekf={lead_ekf:.3f}s window={window} "
        f"min_length={min_length} ekf_init={init_seconds:.1f}s fire={fire_enabled}")

    def home_cmd():
        """指向机关中心，保证 5 个靶都进入视野。"""
        g = gw.geometry_init(side)
        home = np.array([0.0, g["plane_y"], gw.hub_height], dtype=float)
        return gw.aim_at(side, home, ball_speed, bridge.yaw, bridge.pitch, 3)

    def debug_publish(img, header, now):
        nonlocal last_debug_t
        if not (debug_enabled and now - last_debug_t > debug_period):
            return
        last_debug_t = now
        blades = fit.window_blade[-1] if fit.window_blade else []
        vis = db.draw_blades(img, blades)
        if mode == 1:
            state = ("EKF ready" if fit.ekf_ready
                     else f"EKF init {max(0.0, fit.now - fit.first_seen):.1f}/{init_seconds:.1f}s"
                     if fit.first_seen is not None else "EKF waiting target")
        else:
            state = f"LS window={len(fit.window_theta)}"
        cv2.putText(vis, f"{mode_name} {state}", (12, 28),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 0, 0), 4, cv2.LINE_AA)
        cv2.putText(vis, f"{mode_name} {state}", (12, 28),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.7, (255, 255, 255), 2, cv2.LINE_AA)
        bridge.publish_debug(vis, header)

    last_debug_t = 0.0
    ekf_ready_at = None
    try:
        while rclpy.ok():
            rclpy.spin_once(node, timeout_sec=0.002)

            item = bridge.take_image()
            if item is None:
                continue
            img, header = item
            if bridge.k is None or not bridge.have_gimbal:
                continue
            if fit.k is None:
                fit.k = np.asarray(bridge.k, dtype=float)

            fit.get_value(img, bridge.yaw, bridge.pitch)
            now = time.monotonic()

            # ---- EKF 模式：首次识别到靶后先做 1 s 初始化 ----
            if mode == 1 and not fit.ekf_ready:
                if debug_ekf:
                    node.get_logger().info(
                        f"EKF sample t={fit.now:.3f} theta={fit.Z} "
                        f"have={fit.have_z} n={len(fit.window_theta)} "
                        f"blades={[(b.state, b.num_bars, round(b.center_x), round(b.center_y)) for b in (fit.window_blade[-1] if fit.window_blade else [])]}")
                if fit.try_init_ekf():
                    ekf_ready_at = now
                    node.get_logger().info(
                        f"EKF {init_seconds:.1f}s 初始化完成: "
                        f"elapsed={fit.init_elapsed:.2f}s n={len(fit.window_theta)} "
                        f"a={fit.X[1]:.4f} w={fit.X[2]:.4f} lambda={fit.X[3]:.3f}")
                else:
                    if acquisition:
                        yaw, pitch = home_cmd()
                        bridge.publish_cmd(yaw, pitch, 1)
                    if fit.first_seen is not None:
                        node.get_logger().info(
                            f"EKF 初始化中 {fit.now - fit.first_seen:.2f}/{init_seconds:.2f}s "
                            f"(n={len(fit.window_theta)})",
                            throttle_duration_sec=0.5)
                    debug_publish(img, header, now)
                    continue

            # ---- 最小二乘模式：窗口为空时先看机关中心 ----
            if mode == 0 and not fit.window_theta:
                if acquisition:
                    yaw, pitch = home_cmd()
                    bridge.publish_cmd(yaw, pitch, 1)
                debug_publish(img, header, now)
                continue

            theta_pred = fit.predict(lead_ekf if mode == 1 else lead_ls)
            if theta_pred is None:
                debug_publish(img, header, now)
                continue

            real_theta = fit.theta_sign * theta_pred
            target = gw.target_point(side, real_theta)
            yaw, pitch = gw.aim_at(side, target, ball_speed,
                                   bridge.yaw, bridge.pitch, 3)

            err_yaw = gw.wrap_pi(yaw - bridge.yaw)
            err_pitch = pitch - bridge.pitch
            aligned = abs(err_yaw) < tol and abs(err_pitch) < tol
            settled = (mode == 0 or ekf_ready_at is None
                       or now - ekf_ready_at >= ekf_settle)
            fire = bool(fire_enabled and aligned and fit.have_z == 1 and settled)

            if debug_compare and "theta" in gt:
                node.get_logger().info(
                    f"pred real_theta={real_theta:+.3f} gt={gt['theta']:+.3f} "
                    f"err={gw.wrap_pi(real_theta - gt['theta']):+.3f} "
                    f"X=[{fit.X[0]:.2f},{fit.X[1]:.3f},{fit.X[2]:.3f},{fit.X[3]:.2f}] "
                    f"have={fit.have_z} fire={fire}",
                    throttle_duration_sec=0.2)
            bridge.publish_cmd(yaw, pitch, 2 if fire else 1)
            bridge.publish_pose(target, real_theta, header)
            debug_publish(img, header, now)

    except KeyboardInterrupt:
        pass
    finally:
        bridge.destroy()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()
