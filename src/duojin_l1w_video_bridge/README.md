# L1W D435i video streams

This package converts a `16UC1`/`mono16` (millimetres) or `32FC1` (metres)
D435i color, colorized depth, infrared 1/2, and point-cloud
visualization as bounded latest-frame MJPEG streams. The endpoints are
`/color.mjpg`, `/depth.mjpg`, `/infra1.mjpg`, `/infra2.mjpg`, and
`/pointcloud.mjpg` on port 46020; stale frames are never queued.

`l1w_thermal_mjpeg_server` provides the HDANIEE 256x192 camera as an iron-red
`/thermal.mjpg` stream on port 46022. It opens the UVC device and performs
conversion/JPEG encoding only while at least one viewer is connected. Blank and
high-frequency corrupt frames are rejected instead of being presented as live
thermal imagery.

`l1w_sensor_rtsp_source.sh` and the pinned MediaMTX configuration expose the
displayable streams as on-demand H.264/RTSP on port 8555. MediaMTX starts one
bounded GStreamer pipeline only while a path has an RTSP reader; the pipeline
pulls the matching latest-frame MJPEG endpoint, drops obsolete buffers, uses
Jetson `nvv4l2h264enc` with no B-frames and a half-second GOP, then publishes
locally over SRT. The handheld paths are `/d435-color`, `/d435-depth`,
`/d435-ir1`, `/d435-ir2`, and `/thermal`; `/d435-pointcloud` is available for
diagnostics. Raw 16-bit depth remains on ROS and is never reconstructed from
the lossy display stream.

`l1w_camera_mjpeg_gateway.py` provides the RK3588 MONO stream. It keeps only
the HTTP listener alive while idle, starts FFmpeg when `/camera.mjpg` is
requested, preserves the RTSP source resolution, outputs MJPEG at 30 FPS,
and terminates FFmpeg when the viewer disconnects. `/health` reports listener
and streaming state without starting the camera pipeline.

The default topic is
`/camera/camera/aligned_depth_to_color/image_raw`. Override `depth_topic` in
`config/l1w-remote-gateway.env` if the installed RealSense launch uses another
namespace. This preview is display-only and is never part of the motion safety
loop.
