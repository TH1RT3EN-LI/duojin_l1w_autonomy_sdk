from setuptools import find_packages, setup

package_name = "m260c_voice_agent"

setup(
    name=package_name,
    version="0.1.0",
    packages=find_packages(exclude=["tests"]),
    data_files=[
        ("share/ament_index/resource_index/packages", [f"resource/{package_name}"]),
        (f"share/{package_name}", ["package.xml"]),
    ],
    install_requires=["setuptools"],
    zip_safe=True,
    maintainer="wuzg",
    maintainer_email="wuzg@example.local",
    description="Lightweight ROS2 voice agent for M260C and robot-dog action safety experiments.",
    license="MIT",
    entry_points={
        "console_scripts": [
            "m260c_voice_agent = m260c_voice_agent.runner:main",
            "m260c_voice_ros_node = m260c_voice_agent.ros_adapter:main",
            "m260c_voice_rebuild_knowledge = m260c_voice_agent.retrieval:main",
            "m260c_voice_doctor = m260c_voice_agent.doctor:main",
            "m260c_voice_handoff = m260c_voice_agent.action_handoff:main",
            "m260c_voice_action_bridge = m260c_voice_agent.action_bridge:main",
            "m260c_voice_acceptance = m260c_voice_agent.acceptance:main",
            "m260c_voice_hardware_acceptance = m260c_voice_agent.hardware_acceptance:main",
            "m260c_voice_session_report = m260c_voice_agent.session_analysis:main",
            "m260c_voice_online_acceptance = m260c_voice_agent.online_acceptance:main",
            "m260c_voice_live_acceptance = m260c_voice_agent.live_acceptance:main",
            "m260c_voice_control_service = m260c_voice_agent.voice_control_service:main",
            "m260c_voice_control_web = m260c_voice_agent.voice_control_web:main",
            "m260c_voice_control_client = m260c_voice_agent.voice_control_client:main",
            "m260c_voice_control_api_contract_acceptance = m260c_voice_agent.control_api_contract_acceptance:main",
            "m260c_voice_control_acceptance = m260c_voice_agent.control_service_acceptance:main",
            "m260c_voice_control_client_acceptance = m260c_voice_agent.control_client_acceptance:main",
            "m260c_voice_guide_playback_acceptance = m260c_voice_agent.guide_playback_acceptance:main",
            "m260c_voice_dialogue_http_acceptance = m260c_voice_agent.dialogue_http_acceptance:main",
            "m260c_voice_handoff_acceptance = m260c_voice_agent.handoff_acceptance:main",
            "m260c_voice_vision_acceptance = m260c_voice_agent.vision_acceptance:main",
            "m260c_voice_goal_audit = m260c_voice_agent.goal_audit:main",
            "m260c_voice_robot_bridge_acceptance = m260c_voice_agent.robot_bridge_acceptance:main",
            "m260c_voice_qwen_image_acceptance = m260c_voice_agent.qwen_image_acceptance:main",
        ],
    },
)
