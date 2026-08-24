# duojin_l1w_navigation

This package is the only supported real-robot entry point for the vendor
Navigo stack. It validates the expected vendor parameter schema and forces:

- wall clock (`use_sim_time: false`);
- `/state/odom`;
- an omnidirectional MPPI model with conservative L1W limits;
- final velocity output on `/cmd_vel/nav`.

It deliberately does not launch the vendor `vel_cmd_udp_pub` executable.
`/cmd_vel/nav` must pass through the safety supervisor before the robot agent
accepts it as `/motion/cmd_vel_safe`.
