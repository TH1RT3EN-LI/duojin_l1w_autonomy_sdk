# M260C Voice Agent Notes

The first voice-agent implementation uses local audio framing, local VAD, Qwen Realtime over WebSocket, and a local action safety FSM.

Audio input should be 16 kHz, 16-bit, mono PCM. The default M260C ALSA capture device is `hw:CARD=L6Microphone,DEV=0`.

Qwen Realtime output audio is expected as 24 kHz PCM. The agent stores text logs and saves user audio as separate WAV files.

Robot actions are never executed directly by the model. The model may only propose an `action_intent`; the local FSM checks the whitelist, validates parameters, asks for confirmation when needed, and then calls the adapter.

The first adapter is a mock implementation because the real robot-dog action API is not fixed yet.
