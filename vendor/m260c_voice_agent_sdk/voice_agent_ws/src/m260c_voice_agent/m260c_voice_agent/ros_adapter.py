from __future__ import annotations

import argparse
import json
from dataclasses import asdict, is_dataclass
from typing import Any


class RosUnavailable(RuntimeError):
    pass


class RosActionReporter:
    def __init__(self, node: Any | None = None):
        self.node = node
        self.intent_pub = None
        self.result_pub = None
        if node is not None:
            from std_msgs.msg import String

            self.intent_pub = node.create_publisher(String, "/voice_agent/action_intent", 10)
            self.result_pub = node.create_publisher(String, "/voice_agent/action_result", 10)

    def publish_intent(self, payload: Any) -> None:
        self._publish(self.intent_pub, payload)

    def publish_result(self, payload: Any) -> None:
        self._publish(self.result_pub, payload)

    @staticmethod
    def _publish(pub: Any, payload: Any) -> None:
        if pub is None:
            return
        from std_msgs.msg import String

        msg = String()
        if is_dataclass(payload):
            payload = asdict(payload)
        msg.data = json.dumps(payload, ensure_ascii=False)
        pub.publish(msg)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="ROS2 topic bridge for the M260C voice agent action contract.")
    parser.parse_args(argv)

    try:
        import rclpy
        from rclpy.node import Node
        from std_msgs.msg import Bool, String
    except ImportError:
        raise SystemExit("ROS2 Python packages are not available. Source ROS2 Humble before running this node.")

    class VoiceAgentContractNode(Node):
        def __init__(self) -> None:
            super().__init__("m260c_voice_agent_contract")
            self.include_image_once = False
            self.reporter = RosActionReporter(self)
            self.create_subscription(Bool, "/voice_agent/include_image_once", self._include_image_cb, 10)
            self.create_subscription(String, "/voice_agent/action_intent", self._intent_echo_cb, 10)
            self.get_logger().info("Voice agent contract node ready.")

        def _include_image_cb(self, msg: Bool) -> None:
            self.include_image_once = bool(msg.data)
            self.get_logger().info(f"include_image_once={self.include_image_once}")

        def _intent_echo_cb(self, msg: String) -> None:
            self.get_logger().info(f"action_intent: {msg.data}")

    rclpy.init(args=argv)
    node = VoiceAgentContractNode()
    try:
        rclpy.spin(node)
    finally:
        node.destroy_node()
        rclpy.shutdown()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
