# ROBOMINI 能量机关 · DoubleDecouple 风格 EKF / 最小二乘自瞄

把 `Decouple_of_roboVirtual/DoubleDecouple` 的六个文件按原逻辑搬进 ROS 2 包，并补上模式切换：

```
detect_of_buff.py      HSV 灯条识别（4 根 = pending，2 根 = active）
geometry_of_world.py   相机/靶面几何、弹道、yaw/pitch
myEKF.py               EKFofBuff：状态 [theta, a, w, lambda]，K0 = 2.09
fitting_of_buff.py     最小二乘 / EKF 两套预测 + 换靶处理 + 1 s EKF 初始化
exchange_info.py       ROS 2 通信层与可运行节点（/vision_to_gimbal、调试图、位姿）
calculate_of_air.py   参考代码的空气阻力弹道（保留；aim_at 默认用无阻力解）
```

`ros2_ws/src/robomini_vision/robomini_vision/` 下与参考工程**同名同职责**，没有额外的 `detector.py` / `geometry.py` / `aim_node.py`。

---

## 1. 两种模式

| `mode` | 预测方式 | 适用 |
|---|---|---|
| `0` | 最小二乘：窗口内 `(t, theta)` 直线拟合，`Omega(delta)` 外推 | fixed / random_fixed，或不想调 EKF 时 |
| `1` | EKF：`myEKF.EKFofBuff`，模型 `dθ/dt = K0 - a + a·sin(ωt+λ)` | 大机关 / 小机关等旋转靶 |

### EKF 的 1 s 初始化

- 节点**第一次识别到 pending 靶**时记录 `first_seen`；
- 之后收集 **1.0 s** 的角度样本（`ekf_init_seconds`），在这 1 s 内：
  - 不发开火指令（`mode=1` 只做对准/采集）；
  - `acquisition=true` 时先看向机关中心，保证 5 个靶都在视野里；
- 1 s 到后自动做一次网格搜索 + 局部细化，初始化 `X=[theta,a,w,lambda]`；
- 初始化完成后还有 `ekf_settle_seconds`（默认 1.5 s）收敛期，期间只跟踪不开火，避免一上来就用没收敛的模型打空；
- 初始化期间如果裁判换靶（72° 跳变），窗口会清空并重新计时 1 s，避免混合两块靶；
- 初始化完成后换靶：把 EKF 的角度重新锚到当前靶，`a/w/lambda` 保留，不重新等 1 s。

> EKF 模式建议先把仿真切到 big/small 再启动；fixed/random_fixed 用 `mode=0` 最稳（EKF 对静止靶有退化处理，但模型本来是为旋转靶设计的）。

---

## 2. 构建与运行

```bash
cd ~/Gitclone/RoboMini_DoNotCrossMeTeam/members/Algorithm_A/code
./build.sh
```

终端 1（仿真）：

```bash
conda deactivate
source /opt/ros/jazzy/setup.bash
source ~/Gitclone/Vision_robomini/robomini_sim/ros2_ws/install/setup.bash
ros2 launch robomini_sim sim.launch.py
```

终端 2（自瞄）：

```bash
conda deactivate
source /opt/ros/jazzy/setup.bash
source ~/Gitclone/Vision_robomini/robomini_sim/ros2_ws/install/setup.bash
cd ~/Gitclone/RoboMini_DoNotCrossMeTeam/members/Algorithm_A/code

# 最小二乘（默认，适合 fixed/random_fixed）
./run.sh mode:=0

# EKF（先切大机关再启动）
ros2 service call /rune/set_mode robomini_interfaces/srv/SetRuneMode "{mode: big, a: 1.0, omega: 1.95}"
./run.sh mode:=1

# 只看识别/预测，不开火
./run.sh mode:=1 fire:=false
```

`run.sh` 会 source ROS、仿真工作区和本包，并调用：

```bash
ros2 launch robomini_vision aim.launch.py
```

也可以直接：

```bash
ros2 launch robomini_vision aim.launch.py mode:=1 side:=blue fire:=true
```

---

## 3. 参数

`config/params.yaml`（节点名 `robomini_vision`）：

| 参数 | 默认 | 说明 |
|---|---|---|
| `side` | blue | blue / red |
| `mode` | 0 | 0=最小二乘，1=EKF |
| `ball_speed` | 12.0 | 弹速，要跟发射架一致 |
| `lead_time` | 0.06 | 最小二乘的预测提前量 |
| `ekf_lead_time` | 0.20 | EKF 的提前量（约为飞行时间） |
| `ekf_init_seconds` | 1.0 | 首次识别到靶后的 EKF 初始化时长 |
| `ekf_settle_seconds` | 1.5 | 初始化后再收敛多久才允许开火 |
| `ekf_r` | 0.01 | EKF 测角噪声方差 `R`（仿真检测抖动大，比参考默认 1e-4 大） |
| `window` | 60 | 采样窗口帧数（60 Hz 约 1 s） |
| `min_length` | 20 | LS 最少样本数 |
| `fire` | true | 是否自动开火 |
| `fire_tolerance` | 0.022 | 对准阈值 rad（约 1.26°） |
| `acquisition` | true | 初始化/无目标时先看机关中心 |
| `debug_image` | true | 发布 `/vision/debug_image` |
| `debug_rate` | 10.0 | 调试图频率 |
| `debug_ekf` | false | 打印 EKF 初始化采样 |
| `debug_compare` | false | 与 `/rune/state` 比较（仅诊断） |

launch 可覆盖常用的：

```bash
ros2 launch robomini_vision aim.launch.py \
  mode:=1 side:=blue fire:=true \
  ekf_init_seconds:=1.0 ekf_settle_seconds:=1.5 \
  ekf_lead_time:=0.20 lead_time:=0.06
```

---

## 4. 接口

订阅：

| 话题 | 类型 |
|---|---|
| `/camera/image_raw` | `sensor_msgs/Image`（SensorDataQoS） |
| `/camera/camera_info` | `sensor_msgs/CameraInfo` |
| `/gimbal_to_vision` | `robomini_interfaces/GimbalToVision` |
| `/rune/state` | 仅 `debug_compare=true` 时诊断用 |

发布：

| 话题 | 类型 | 说明 |
|---|---|---|
| `/vision_to_gimbal` | `VisionToGimbal` | `mode 1/2` + yaw/pitch |
| `/vision/target_pose` | `PoseStamped` | 预测靶位姿 |
| `/vision/debug_image` | `Image` | 识别框 + 模式/EKF 状态 |

调试：

```bash
ros2 run rqt_image_view rqt_image_view /vision/debug_image
ros2 topic echo /vision/target_pose --once
ros2 topic echo /rune/hit
ros2 topic echo /score --once
```

---

## 5. 算法要点（与参考代码一致）

### 5.1 识别

`detect_of_buff.Detect`：

- HSV 阈值（blue `H 93~117`，red `H 0~8`）；
- 连通域 + 面积过滤；
- 85 px 单链接聚类；
- **4 根灯条 → state=1（pending）**，2 根 → state=0（active）。

### 5.2 最小二乘

`Fitting.Omega(delta)`：

```python
t = window_time
th = np.unwrap(window_theta)
A = [t - t[0], 1]
k, b = np.linalg.lstsq(A, th)
theta_pred = k * (t[-1] - t[0] + delta) + b
```

### 5.3 EKF

`myEKF.EKFofBuff`：

```
状态 X = [theta, a, w, lambda]
模型 dθ/dt = K0 - a + a·sin(w t + lambda),  K0 = 2.09
量测 z = theta
```

参考的 `init_ekf()` 用 a/w/lambda 粗网格 + 两轮局部细化；本实现只把“何时初始化”改成**首次识别到靶后 1 s**。

### 5.4 本仿真的角度符号

仿真里 `theta = theta0 - hub_angle`（hub 正转时 theta 减小），而 EKF 模型的 `K0-a` 是正转速。`Fitting.theta_sign=-1` 把内部角度取反，输出时再取反，模型才能匹配。

### 5.5 换靶

- EKF 初始化期间：检测到 72° 跳变就清窗口、重新计 1 s；
- EKF 初始化完成后：检测到 72° 跳变就把 `X[0]` 重锚到当前靶（a/w/lambda 保留）；
- LS：清空窗口，等 `min_length` 个新样本后重新拟合。

---

## 6. 测试

```bash
cd ros2_ws/src/robomini_vision
/usr/bin/python3 -m pytest -q
# 17 passed
```

覆盖：

- 几何投影往返 / 弹道命中 / 俯仰轴枪口位置；
- 4 根 vs 2 根识别；
- 最小二乘预测；
- **EKF 1 s 门限**：0.9 s 不初始化，1.1 s 初始化；
- EKF update 数值稳定。

---

## 7. 实测建议

- 大机关（`a=1.0, omega=1.95`）：
  - `mode=1`：1 s 初始化 + 1.5 s 收敛后开火，5 个靶可打；建议 `ekf_lead_time≈0.20`；
  - `mode=0`：响应更快，但高速段对噪声更敏感。
- fixed / random_fixed：`mode=0` 更稳。
- 若 EKF 初始化参数（日志里的 `a/w/lambda`）明显偏离 `a=1.0, w=1.95`，先检查：
  1. 启动时是否已经切到 big（不要在 fixed 静止靶上初始化 EKF）；
  2. 1 s 内是否发生换靶（日志会重新开始计时）；
  3. `ekf_r` 是否太小（检测抖动大时用 `0.01~0.05`）。

---

## 8. 已知限制

- EKF 模型是“大/小机关”的正弦转速模型；fixed 静止靶建议 LS。
- EKF 的 `a/w/lambda` 在 1 s 窗口内不一定完全可辨；1.5 s settle 是为了让滤波器收敛。
- 检测仍是 HSV，实车灯光需要重新标定阈值。
- 工程无 TF；相机/枪口外参写死在 `geometry_of_world.py`（`camera_offset`、`muzzle_offset`、`pitch_pivot_offset`）。
- `calculate_of_air.py` 保留但 `aim_at` 默认走无阻力解；需要空气阻力可改 `pitch_from_delta_air`（注意参考实现的角度单位是 rad/deg 混用，使用前需核对）。
