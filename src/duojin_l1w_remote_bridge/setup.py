from setuptools import find_packages, setup


package_name = "duojin_l1w_remote_bridge"

setup(
    name=package_name,
    version="0.1.0",
    packages=find_packages(exclude=("test",)),
    data_files=[
        ("share/ament_index/resource_index/packages", [f"resource/{package_name}"]),
        (f"share/{package_name}", ["package.xml"]),
    ],
    install_requires=["setuptools"],
    zip_safe=True,
    maintainer="DuoJin Robotics",
    maintainer_email="robotics@duojin.local",
    description="Robot-side ROS bridge for the L1W Android controller",
    license="Proprietary",
    entry_points={
        "console_scripts": [
            "l1w-remote-ros-bridge = duojin_l1w_remote_bridge.bridge:main",
        ],
    },
)
