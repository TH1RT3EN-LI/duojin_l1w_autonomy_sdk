# DPilot architecture and maintenance boundaries

## Runtime responsibilities

`PilotApp.qml` hosts the management and operation views. `PilotSession.qml`
owns the UI session, local control lock and the conditions for sending joystick
targets. `PlatformBridge` receives complete physical gamepad samples; the UI
publishes one target from each coherent sample. The QML `RemoteTheme` singleton
owns the day/night tokens, and `ThemedMapViewport` applies the map tokens to each
map view. Older standalone QML pages remain in the repository but are not the
current application entry point.

`RemoteController` owns the gateway TCP connection, motion target lease and
request/acknowledgement correlation. Transport acceptance is not a completed
map save: a matching bridge result with a path is required before `MapLibrary`
stores a local record. The library stores local metadata and bounded previews,
not the robot-side map. An unreadable or malformed local record file is preserved
and cannot be overwritten through the library.

The gateway accepts authenticated sessions, validates messages and forwards
workflow requests. Its `CommandArbiter` owns the active session, replaceable
velocity target, STOP latch and pending stop dispatch. `RobotRuntime` is the
single SDK writer. The workflow bridge maintains replaceable state snapshots
separately from ordered acknowledgements; queue overflow is treated as an
unknown result and causes the control session to reconnect.

## Safety and lifecycle invariants

- Local remote lock is separate from gateway STOP. Locking clears the current
  target and blocks manual inputs; it does not cancel autonomous navigation.
- A real centered gamepad sample can be retained across page/mode changes while
  input remains valid; samples are observed even outside the remote page. Input
  invalidation, focus loss, or discarding a queued sample removes this evidence.
  A synthesized zero is not evidence that the sticks are centered. Reconnect
  while on the remote page requires a fresh centered sample. UI pauses preserve
  a known neutral value, including one observed while waiting for an action
  result. Held input never restarts at the end of a pause. Only mapped motion
  axes take part in the neutral check.
- Android axis events are change-driven. Event silence alone does not invalidate
  a held value. Device/lifecycle invalidation clears it; command-stream loss is
  bounded by the gateway lease. This event stream alone cannot distinguish a
  normal hold from a lost release event; attachment polling is not axis sampling.
- STOP is retained across session changes until the SDK accepts its dispatch;
  a racing clear is rejected while the stop remains pending. SDK acceptance is
  not proof that the physical robot has stopped.
- A currently executing blocking SDK call cannot be preempted by this process.
  Robot-side watchdogs and the independent physical emergency stop remain
  necessary. Measure actual stop latency on the target system.
- Clearing STOP requires the corresponding acknowledgement and a later current
  gateway status. Older gateways without that status capability must be updated.
- Do not replay an unconfirmed physical action or map save after a reconnect.
  An unknown save result requires an explicit operator decision.
- An action-result timeout expires the client's UI wait, not the SDK operation.
  Retain sequence correlation for a late result until the user submits a new
  action. The gateway arbiter continues to reject overlapping motion/actions.
  SDK result completion removes the pending UI gate without an arbitrary cooldown.

## Offline verification

The Android README describes the Qt host build and `tests/run-offline.sh`.
Tests run with fake devices and isolated settings. The gateway README describes
the C++ and optional socket integration tests; run the latter with a fake SDK
and an isolated network namespace. Do not run the real SDK session integration
test against a robot merely to validate a code change.

Offline tests do not validate Android hardware key sources, display readability,
video decoding, robot motion or real network latency. Those require a separate
target-device integration run before deployment.
