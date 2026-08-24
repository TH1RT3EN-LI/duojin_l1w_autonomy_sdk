import audioop
import unittest

from m260c_voice_agent.audio import frame_byte_count
from m260c_voice_agent.vad import EnergyVadSegmenter, VadConfig


def tone_frame(amplitude: int, sample_rate: int = 16000, frame_ms: int = 20) -> bytes:
    samples = int(sample_rate * frame_ms / 1000)
    sample = int(amplitude).to_bytes(2, byteorder="little", signed=True)
    return sample * samples


class VadTest(unittest.TestCase):
    def test_silence_ends_turn_with_pre_roll(self):
        config = VadConfig(energy_threshold=500, pre_roll_ms=100, silence_end_ms=100, max_utterance_ms=1000)
        vad = EnergyVadSegmenter(config)
        silence = tone_frame(0)
        speech = tone_frame(2000)

        for _ in range(5):
            self.assertIsNone(vad.push(silence))
        for _ in range(10):
            self.assertIsNone(vad.push(speech))

        turn = None
        for _ in range(5):
            turn = vad.push(silence)
        self.assertIsNotNone(turn)
        self.assertEqual(turn.reason, "silence")
        self.assertEqual(turn.peak_rms, audioop.rms(speech, 2))
        self.assertGreaterEqual(len(turn.pcm), 15 * frame_byte_count())

    def test_flush_returns_open_turn(self):
        vad = EnergyVadSegmenter(VadConfig(energy_threshold=500))
        vad.push(tone_frame(2000))
        turn = vad.flush()
        self.assertIsNotNone(turn)
        self.assertEqual(turn.reason, "flush")

    def test_start_requires_consecutive_speech_frames(self):
        config = VadConfig(energy_threshold=500, speech_start_ms=60, pre_roll_ms=100, silence_end_ms=100)
        vad = EnergyVadSegmenter(config)
        silence = tone_frame(0)
        speech = tone_frame(2000)

        for _ in range(3):
            self.assertIsNone(vad.push(silence))
        self.assertIsNone(vad.push(speech))
        self.assertIsNone(vad.push(silence))
        self.assertIsNone(vad.flush())

        for _ in range(3):
            self.assertIsNone(vad.push(speech))
        turn = vad.flush()
        self.assertIsNotNone(turn)
        self.assertEqual(turn.reason, "flush")


if __name__ == "__main__":
    unittest.main()
