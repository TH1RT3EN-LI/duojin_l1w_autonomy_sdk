from glob import glob
from setuptools import find_packages, setup


package_name = "duojin_l1w_navigation"

setup(
    name=package_name,
    version="0.1.0",
    packages=find_packages(exclude=("test",)),
    data_files=[
        ("share/ament_index/resource_index/packages", ["resource/" + package_name]),
        ("share/" + package_name, ["package.xml"]),
        ("share/" + package_name + "/launch", glob("launch/*.launch.py")),
    ],
    install_requires=["setuptools", "PyYAML"],
    tests_require=["pytest"],
    zip_safe=True,
    maintainer="DuoJin Robotics",
    maintainer_email="devnull@example.com",
    description="Fail-closed navigation entry point and L1W parameter overlay.",
    license="Apache-2.0",
)
