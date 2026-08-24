#!/usr/bin/env bash
set -euo pipefail

case "${MTX_PATH:-}" in
    d435-color)
        source_url="${DUOJIN_D435_COLOR_MJPEG_URL:-http://127.0.0.1:46020/color.mjpg}"
        bitrate="${DUOJIN_D435_COLOR_BITRATE:-4000000}"
        frame_rate="${DUOJIN_D435_FPS:-6}"
        ;;
    d435-depth)
        source_url="${DUOJIN_D435_DEPTH_MJPEG_URL:-http://127.0.0.1:46020/depth.mjpg}"
        bitrate="${DUOJIN_D435_DEPTH_BITRATE:-2500000}"
        frame_rate="${DUOJIN_D435_FPS:-6}"
        ;;
    d435-ir1)
        source_url="${DUOJIN_D435_IR1_MJPEG_URL:-http://127.0.0.1:46020/infra1.mjpg}"
        bitrate="${DUOJIN_D435_IR_BITRATE:-2000000}"
        frame_rate="${DUOJIN_D435_FPS:-6}"
        ;;
    d435-ir2)
        source_url="${DUOJIN_D435_IR2_MJPEG_URL:-http://127.0.0.1:46020/infra2.mjpg}"
        bitrate="${DUOJIN_D435_IR_BITRATE:-2000000}"
        frame_rate="${DUOJIN_D435_FPS:-6}"
        ;;
    d435-pointcloud)
        source_url="${DUOJIN_D435_POINTCLOUD_MJPEG_URL:-http://127.0.0.1:46020/pointcloud.mjpg}"
        bitrate="${DUOJIN_D435_POINTCLOUD_BITRATE:-2000000}"
        frame_rate="${DUOJIN_D435_FPS:-6}"
        ;;
    thermal)
        source_url="${DUOJIN_THERMAL_MJPEG_URL:-http://127.0.0.1:46022/thermal.mjpg}"
        bitrate="${DUOJIN_THERMAL_BITRATE:-1000000}"
        frame_rate="${DUOJIN_THERMAL_FPS:-25}"
        ;;
    *)
        echo "Unsupported RTSP path: ${MTX_PATH:-<unset>}" >&2
        exit 2
        ;;
esac

if ! [[ "${bitrate}" =~ ^[1-9][0-9]*$ && "${frame_rate}" =~ ^[1-9][0-9]*$ ]]; then
    echo "Invalid encoder configuration for ${MTX_PATH}" >&2
    exit 2
fi

key_interval=$(( (frame_rate + 1) / 2 ))

exec gst-launch-1.0 -q \
    souphttpsrc location="${source_url}" is-live=true do-timestamp=true \
    ! multipartdemux \
    ! image/jpeg \
    ! jpegdec \
    ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream \
    ! capssetter caps="video/x-raw,framerate=${frame_rate}/1" replace=false \
    ! videorate drop-only=true max-rate="${frame_rate}" \
    ! video/x-raw,framerate="${frame_rate}/1" \
    ! nvvidconv \
    ! 'video/x-raw(memory:NVMM),format=NV12' \
    ! nvv4l2h264enc \
        bitrate="${bitrate}" control-rate=1 maxperf-enable=true \
        num-B-Frames=0 iframeinterval="${key_interval}" idrinterval="${key_interval}" \
        insert-sps-pps=true insert-vui=true insert-aud=true copy-timestamp=true \
    ! h264parse config-interval=1 \
    ! video/x-h264,stream-format=byte-stream,alignment=au \
    ! mpegtsmux alignment=7 \
    ! srtsink uri=srt://127.0.0.1:8890 \
        streamid="publish:${MTX_PATH}" latency=20 \
        wait-for-connection=false sync=false async=false
