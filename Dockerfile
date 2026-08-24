# Ubuntu 22.04 is compatible with the bundled SDK (glibc >= 2.34) and leaves a
# straightforward upgrade path to ROS 2 Humble packages later.
ARG UBUNTU_VERSION=22.04

# Shared build environment. Future SDK components can derive from this stage or
# add packages with EXTRA_APT_PACKAGES without changing the host environment.
FROM ubuntu:${UBUNTU_VERSION} AS build-environment

ARG DEBIAN_FRONTEND=noninteractive
ARG EXTRA_APT_PACKAGES=""

ENV LANG=C.UTF-8 \
    LC_ALL=C.UTF-8

COPY config/ros-archive-keyring.asc /tmp/ros-archive-keyring.asc

RUN apt-get update \
    && apt-get install --yes --no-install-recommends \
        ca-certificates \
        gnupg \
    && gpg --batch --dearmor \
        --output /usr/share/keyrings/ros-archive-keyring.gpg \
        /tmp/ros-archive-keyring.asc \
    && echo "deb [arch=$(dpkg --print-architecture) signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] http://packages.ros.org/ros2/ubuntu jammy main" \
        > /etc/apt/sources.list.d/ros2.list \
    && rm -f /tmp/ros-archive-keyring.asc \
    && rm -rf /var/lib/apt/lists/*

RUN apt-get update \
    && apt-get install --yes --no-install-recommends \
        build-essential \
        ca-certificates \
        cmake \
        fonts-noto-cjk \
        gstreamer1.0-libav \
        gstreamer1.0-plugins-base \
        gstreamer1.0-plugins-good \
        libgstreamer1.0-dev \
        libgstreamer-plugins-base1.0-dev \
        libjpeg-dev \
        libeigen3-dev \
        libpcl-dev \
        libqt6svg6 \
        ninja-build \
        openssh-client \
        pkg-config \
        python3-colcon-common-extensions \
        python3-yaml \
        qt6-base-dev \
        qt6-declarative-dev \
        qt6-multimedia-dev \
        qt6-quick3d-dev \
        qt6-quick3d-dev-tools \
        qt6-quick3d-assetimporters-plugin \
        qml6-module-qtqml-workerscript \
        qml6-module-qtquick \
        qml6-module-qtquick-controls \
        qml6-module-qtquick-layouts \
        qml6-module-qtquick-templates \
        qml6-module-qtmultimedia \
        ros-humble-diagnostic-msgs \
        ros-humble-nav2-msgs \
        ros-humble-ament-cmake-auto \
        ros-humble-pcl-conversions \
        ros-humble-pcl-ros \
        ros-humble-rmw-zenoh-cpp \
        ros-humble-ros-base \
        ros-humble-tf2-eigen \
        ${EXTRA_APT_PACKAGES} \
    && rm -rf /var/lib/apt/lists/*

# qt6-base-dev only recommends these packages on Ubuntu 22.04, but QtGui and
# QtQuick's CMake metadata require them when using --no-install-recommends.
RUN apt-get update \
    && apt-get install --yes --no-install-recommends \
        libgl-dev \
        libopencv-dev \
        libqt6opengl6-dev \
    && ln -s libQt6ShaderTools.so.6 /usr/lib/$(gcc -print-multiarch)/libQt6ShaderTools.so \
    && mkdir -p /usr/lib/$(gcc -print-multiarch)/cmake/Qt6ShaderTools \
    && printf '%s\n' \
        'if(NOT TARGET Qt6::ShaderTools)' \
        '  add_library(Qt6::ShaderTools SHARED IMPORTED)' \
        '  set_target_properties(Qt6::ShaderTools PROPERTIES IMPORTED_LOCATION "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/libQt6ShaderTools.so.6")' \
        'endif()' \
        'if(NOT TARGET Qt::ShaderTools)' \
        '  add_library(Qt::ShaderTools ALIAS Qt6::ShaderTools)' \
        'endif()' \
        'set(Qt6ShaderTools_FOUND TRUE)' \
        > /usr/lib/$(gcc -print-multiarch)/cmake/Qt6ShaderTools/Qt6ShaderToolsConfig.cmake \
    && printf '%s\n' \
        'set(PACKAGE_VERSION "6.2.4")' \
        'set(PACKAGE_VERSION_COMPATIBLE TRUE)' \
        'set(PACKAGE_VERSION_EXACT TRUE)' \
        > /usr/lib/$(gcc -print-multiarch)/cmake/Qt6ShaderTools/Qt6ShaderToolsConfigVersion.cmake \
    && rm -rf /var/lib/apt/lists/*

# Kept separate from the shared desktop/ROS dependency layers so changes to
# robot-side perception adapters do not invalidate the much larger Qt layers.
RUN apt-get update \
    && apt-get install --yes --no-install-recommends \
        ros-humble-pointcloud-to-laserscan \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace

# Interactive target for future development inside the container:
#   docker build --target development -t duojin-l1w-dev .
FROM build-environment AS development

RUN apt-get update \
    && apt-get install --yes --no-install-recommends blender \
    && rm -rf /var/lib/apt/lists/*

COPY . /workspace
CMD ["bash"]

FROM build-environment AS builder

ARG CMAKE_BUILD_TYPE=Release

COPY . /workspace

RUN . /opt/ros/humble/setup.sh \
    && colcon --log-base /tmp/duojin-ros-log build \
        --base-paths \
            /workspace/vendor/genisom_roamerx_open/src/interface/robots_dog_msgs \
            /workspace/vendor/genisom_roamerx_open/src/localization/fast_gicp \
            /workspace/vendor/genisom_roamerx_open/src/localization/ndt_omp \
            /workspace/vendor/genisom_roamerx_open/src/localization/localization \
            /workspace/vendor/genisom_roamerx_open/src/slam/src \
            /workspace/src/duojin_l1w_bringup \
            /workspace/src/duojin_l1w_localization \
            /workspace/src/duojin_l1w_loop_closure \
            /workspace/src/duojin_l1w_map_manager \
            /workspace/src/duojin_l1w_motion \
            /workspace/src/duojin_l1w_navigation \
            /workspace/src/duojin_l1w_remote_bridge \
            /workspace/src/duojin_l1w_safety \
            /workspace/src/duojin_l1w_sensor_adapter \
            /workspace/src/duojin_l1w_slam \
            /workspace/src/duojin_l1w_video_bridge \
        --build-base /tmp/duojin-ros-build \
        --install-base /opt/duojin-ros \
        --merge-install \
    && . /opt/duojin-ros/setup.sh \
    && cmake \
        -S /workspace/src/duojin_l1w_control_gui \
        -B /workspace/build/l1w-console \
        -G Ninja \
        -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} \
    && cmake --build /workspace/build/l1w-console --parallel

# The default target is intentionally smaller than the development image.
FROM ubuntu:${UBUNTU_VERSION} AS runtime

ARG DEBIAN_FRONTEND=noninteractive
ARG EXTRA_RUNTIME_APT_PACKAGES=""

ENV LANG=C.UTF-8 \
    LC_ALL=C.UTF-8 \
    HOME=/tmp \
    DUOJIN_L1W_SCREENSHOT_DIR=/screenshots \
    RMW_IMPLEMENTATION=rmw_zenoh_cpp \
    ROS_DOMAIN_ID=89 \
    ROS_LOCALHOST_ONLY=0

COPY --from=build-environment \
    /usr/share/keyrings/ros-archive-keyring.gpg \
    /usr/share/keyrings/ros-archive-keyring.gpg

RUN echo "deb [arch=$(dpkg --print-architecture) signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] http://packages.ros.org/ros2/ubuntu jammy main" \
        > /etc/apt/sources.list.d/ros2.list

RUN apt-get update \
    && apt-get install --yes --no-install-recommends \
        ca-certificates \
        fonts-noto-cjk \
        gstreamer1.0-libav \
        gstreamer1.0-plugins-base \
        gstreamer1.0-plugins-good \
        libgl1 \
        libnss-wrapper \
        libjpeg-turbo8 \
        libqt6core6 \
        libqt6gui6 \
        libqt6multimedia6 \
        libqt6network6 \
        libqt6qml6 \
        libqt6quick6 \
        libqt6quickcontrols2-6 \
        libqt6quick3d6 \
        libqt6quick3druntimerender6 \
        libqt6shadertools6 \
        libqt6svg6 \
        ros-humble-nav2-msgs \
        openssh-client \
        python3-yaml \
        qml6-module-qtqml-workerscript \
        qml6-module-qtquick \
        qml6-module-qtquick-controls \
        qml6-module-qtquick-layouts \
        qml6-module-qtquick-templates \
        qml6-module-qtmultimedia \
        qt6-qpa-plugins \
        ros-humble-rmw-zenoh-cpp \
        ros-humble-ros-base \
        ${EXTRA_RUNTIME_APT_PACKAGES} \
    && rm -rf /var/lib/apt/lists/*

ENV ROS_DOMAIN_ID=24

WORKDIR /opt/duojin-l1w

# These mount points remain writable when the container is started with the
# host user's UID/GID. Mount host directories here to persist settings and
# screenshots across --rm container runs.
RUN mkdir -p /config /screenshots \
    && chmod 1777 /config /screenshots

COPY --from=builder /workspace/build/l1w-console/duojin_l1w_console ./
COPY --from=builder /workspace/build/l1w-console/libmc_sdk_zsl_1w_*.so ./
COPY --from=builder /opt/duojin-ros /opt/duojin-ros
COPY scripts/l1w-console-entrypoint.sh ./l1w-console-entrypoint.sh

RUN chmod 0755 /opt/duojin-l1w/l1w-console-entrypoint.sh

ENTRYPOINT ["/opt/duojin-l1w/l1w-console-entrypoint.sh"]
CMD ["--config", "/config/l1w-console.ini"]
