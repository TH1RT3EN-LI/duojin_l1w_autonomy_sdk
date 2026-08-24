# duojin_l1w_safety

The supervisor is the mandatory gate between navigation and the SDK-owning
robot agent:

```text
/cmd_vel/nav -> safety_supervisor -> /motion/cmd_vel_safe -> l1w_robot_agent
```

It publishes zero until command, scan, IMU, odometry and localization are all
fresh and valid. Emergency stop starts active after every process restart and
must be explicitly released:

```bash
ros2 service call /safety/set_emergency_stop std_srvs/srv/SetBool "{data: false}"
```

The distances and tilt thresholds are conservative engineering defaults, not
validated production safety limits. Physical E-stop and controller protection
remain mandatory.
