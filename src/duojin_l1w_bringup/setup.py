from glob import glob

from setuptools import find_packages, setup


PACKAGE_NAME = "duojin_l1w_bringup"


setup(
    name=PACKAGE_NAME,
    version="0.1.0",
    packages=find_packages(exclude=("test",)),
    data_files=[
        (
            "share/ament_index/resource_index/packages",
            [f"resource/{PACKAGE_NAME}"],
        ),
        (f"share/{PACKAGE_NAME}", ["package.xml", "README.md"]),
        (f"share/{PACKAGE_NAME}/launch", glob("launch/*.launch.py")),
    ],
    install_requires=["setuptools"],
    zip_safe=True,
    maintainer="DuoJin Robotics",
    maintainer_email="dev@duojin.local",
    description="Approved-map, fail-closed L1W autonomy stack bringup.",
    license="Proprietary",
    entry_points={
        "console_scripts": [
            "l1w-map-loader = "
            "duojin_l1w_bringup.navigation_startup_gate:main",
            "l1w-quality-recorder = duojin_l1w_bringup.quality_recorder:main",
            "l1w-sensor-preflight = duojin_l1w_bringup.sensor_preflight:main",
            "l1w-localization-preflight = "
            "duojin_l1w_bringup.localization_preflight:main",
        ],
    },
)
