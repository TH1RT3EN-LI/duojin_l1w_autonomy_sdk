# DuoJin L1W Robot Agent

`l1w_robot_agent` is the single owner of the vendor L1W high-level SDK on the
robot NX. It replaces the split legacy pattern where one process received
state while another process opened the same UDP state port and sent commands.

It publishes:

- `/state/odom` and `odom -> base_link` from SDK position, quaternion, body
  velocity and body gyro;
- `/state/imu`, `/state/battery`, and `/joint_states`;
- `/diagnostics`.

It consumes only `/motion/cmd_vel_safe`. Commands are finite-checked, clamped
to conservative configurable limits, and expire after 250 ms. Once a command
stream has existed, an expired lease is continuously replaced by zero velocity.
The final hardware-facing command stage limits velocity increases and direction
reversals with separate forward, lateral, and yaw acceleration parameters.
Velocity reductions, zero commands, and lease expiry remain immediate so the
final shaping layer never extends a safety stop.
It also provides `/robot/stand`, `/robot/lie_down`, and `/robot/passive`
`std_srvs/Trigger` services.

Do not run this agent together with another SDK or legacy UDP bridge on the NX.
The robot controller's state target must point at the configured NX
`local_ip:local_port`. Covariance and velocity defaults are provisional and
must be replaced with values measured from the real robot before acceptance.
