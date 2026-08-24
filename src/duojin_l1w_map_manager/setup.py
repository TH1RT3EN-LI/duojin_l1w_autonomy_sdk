from setuptools import find_packages, setup


PACKAGE_NAME = "duojin_l1w_map_manager"


setup(
    name=PACKAGE_NAME,
    version="0.1.0",
    packages=find_packages(exclude=("test",)),
    data_files=[
        ("share/ament_index/resource_index/packages", [f"resource/{PACKAGE_NAME}"]),
        (f"share/{PACKAGE_NAME}", ["package.xml", "README.md"]),
    ],
    install_requires=["setuptools", "PyYAML>=5.4"],
    tests_require=["pytest"],
    zip_safe=True,
    maintainer="DuoJin Robotics",
    maintainer_email="dev@duojin.local",
    description="Immutable, versioned map bundle tooling for the DuoJin L1W.",
    license="Proprietary",
    entry_points={
        "console_scripts": [
            "l1w-map-bundle = duojin_l1w_map_manager.cli:main",
        ],
    },
)
