# 代码阅读指南（DoubleDecouple 版）

本包严格按 `Decouple_of_roboVirtual/DoubleDecouple` 的文件构成组织：

```
detect_of_buff.py      HSV 识别：4 根灯条 = pending，2 根 = active
geometry_of_world.py   相机/靶面/弹道；pixel_to_plane、aim_at
myEKF.py               EKFofBuff：状态 [theta,a,w,lambda]
fitting_of_buff.py     最小二乘 + EKF 两套预测；1 s EKF 初始化
exchange_info.py       ROS 2 通信层 + 可运行节点
calculate_of_air.py    空气阻力弹道（参考代码保留）
```

## 阅读顺序

1. `README.md` 第 1~4 节：两种模式、启动、参数。
2. `detect_of_buff.py`：`Detect.detect_process()` → `Blade.state`。
3. `geometry_of_world.py`：
   - `camera_pose()` / `pixel_to_plane()`：像素到世界；
   - `target_point()` / `point_to_theta()`：机关圆；
   - `aim_at()` / `muzzle_position()`：枪口与弹道。
4. `myEKF.py`：`f()`、`jacobian()`、`update()`、`prediction()`。
5. `fitting_of_buff.py`（重点）：
   - `get_value()`：检测 → 角度入窗；
   - `Omega()`：最小二乘；
   - `init_ekf()`：网格搜索 a/w/lambda；
   - `try_init_ekf()`：**首次识别到靶后 1 s** 才初始化；
   - `run_ekf()`：逐帧更新/预测、换靶重锚；
   - `predict()`：按 `mode` 分派。
6. `exchange_info.py`：`VisionBridge` 和 `main()`；看 `mode`、`ekf_ready`、`ekf_settle_seconds`、`fire`。
7. `calculate_of_air.py`（可选）：`pitch_from_delta_air` 才会用到。

## 一帧数据怎么走

```
image
 → Detect.detect_process → Blade(state==1)
 → pixel_to_plane → point_to_theta → theta
 → Fitting.get_value → window
 → mode=0: Omega(delta)
   mode=1: init 1 s → run_ekf(delta)
 → target_point(theta_pred) → aim_at → /vision_to_gimbal
```

## 关键点

- 仿真 `theta = theta0 - hub_angle`，EKF 模型是正转速，所以 `Fitting.theta_sign=-1` 在内部取反。
- EKF 初始化期间换靶（72° 跳变）会清窗口重新计 1 s。
- 初始化完成后再换靶，只重锚 `X[0]`，保留 `a/w/lambda`。
- `mode=1` 建议先切 big/small；fixed 用 `mode=0`。
- 所有角度单位 rad，长度 m。

## 调试

```bash
./run.sh mode:=1 fire:=false
ros2 run rqt_image_view rqt_image_view /vision/debug_image
ros2 topic echo /vision/target_pose --once
ros2 topic echo /rune/state --once
./run.sh mode:=1 debug_compare:=true   # 日志对比预测角/真值
./run.sh mode:=1 debug_ekf:=true      # 打印 1 s 初始化采样
```

```bash
cd ros2_ws/src/robomini_vision
/usr/bin/python3 -m pytest -q          # 17 passed
```
