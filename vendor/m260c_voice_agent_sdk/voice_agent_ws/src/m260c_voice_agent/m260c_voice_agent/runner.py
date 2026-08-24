from __future__ import annotations

import argparse
import asyncio
import json
import time
from datetime import datetime
from pathlib import Path

from .action_adapters import create_action_adapter
from .action_fsm import ActionDecision, ActionFSM, ActionIntent, ActionRegistry, extract_action_intent
from .audio import BufferedFrameSource, AlsaFrameSource, PcmPlayer, TcpPcmFrameSource, WavFrameSource, pcm16_rms
from .config import load_config_set, resolve_under, resolve_workspace
from .credentials import CredentialError, load_credentials
from .doctor import main as doctor_main
from .image_capture import ImageCaptureResult, capture_image_if_requested
from .logger import SessionLogger
from .prompt_builder import PromptBuilder, load_policy
from .qwen_realtime import QwenRealtimeClient, RealtimeConfig
from .retrieval import KnowledgeIndex
from .session_state import ConversationState
from .vad import EnergyVadSegmenter, VadConfig


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run the M260C lightweight voice agent.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--dry-run", action="store_true", help="Do not call Qwen; exercise local pipeline only.")
    parser.add_argument("--text", default="", help="Process one text turn.")
    parser.add_argument("--wav", default="", help="Replay a WAV file through local VAD.")
    parser.add_argument("--qwen-wav", default="", help="Send a WAV file through local VAD to Qwen Realtime.")
    parser.add_argument("--image", default="", help="Optional JPG/JPEG image to send with --qwen-wav.")
    parser.add_argument(
        "--actions-config",
        default="",
        help="Optional config overlay for actions, resolved relative to workspace/config.",
    )
    parser.add_argument("--audio-source", choices=["alsa", "tcp"], default="alsa")
    parser.add_argument("--max-turns", type=int, default=0, help="Stop live audio mode after this many accepted turns; 0 means unlimited.")
    parser.add_argument("--max-seconds", type=float, default=0.0, help="Stop live audio mode after this many seconds; 0 means unlimited.")
    parser.add_argument("--print-prompt", action="store_true")
    parser.add_argument("--check-credentials", action="store_true")
    parser.add_argument("--doctor", action="store_true", help="Run local readiness checks and exit.")
    parser.add_argument("--doctor-skip-hardware", action="store_true", help="Skip arecord/aplay checks when using --doctor.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    repo_root = Path(args.repo_root).resolve() if args.repo_root else workspace.parent

    if args.doctor:
        doctor_args = ["--workspace", str(workspace), "--repo-root", str(repo_root)]
        if args.doctor_skip_hardware:
            doctor_args.append("--skip-hardware")
        return doctor_main(doctor_args)

    overrides = {"actions": args.actions_config} if args.actions_config else None
    configs = load_config_set(workspace, overrides=overrides)

    if args.check_credentials:
        creds = load_credentials(search_start=repo_root)
        print(f"Credential check OK: region={creds.region}, workspace_id={bool(creds.workspace_id)}")
        return 0

    audio_cfg = configs["audio"]
    knowledge_cfg = configs["knowledge"]
    knowledge_dir = resolve_under(workspace, knowledge_cfg.get("knowledge_dir", "knowledge"))
    db_path = resolve_under(workspace, knowledge_cfg.get("index_path", ".cache/knowledge.sqlite"))
    index = KnowledgeIndex(
        knowledge_dir=knowledge_dir,
        db_path=db_path,
        chunk_chars=int(knowledge_cfg.get("chunk_chars", 900)),
    )

    policy_text = load_policy(workspace / "config" / "policies.md")
    prompt_builder = PromptBuilder(policy_text)
    registry = ActionRegistry(configs["actions"])
    adapter, adapter_info = create_action_adapter(configs["actions"], workspace)
    fsm = ActionFSM(registry, adapter)
    logger = SessionLogger(workspace / "logs" / "voice_agent")
    session_state = ConversationState()

    if args.text:
        return process_text_turn(
            args.text,
            index,
            prompt_builder,
            fsm,
            logger,
            int(knowledge_cfg.get("top_k", 3)),
            args.print_prompt,
            adapter_info.robot_state,
            session_state,
            configs["vision"],
            workspace,
        )

    if args.wav:
        return process_wav(args.wav, audio_cfg, logger)

    if args.qwen_wav:
        try:
            creds = load_credentials(search_start=repo_root)
        except CredentialError as exc:
            print(str(exc))
            return 2
        return asyncio.run(
            process_qwen_wav(
                args.qwen_wav,
                configs,
                creds,
                index,
                prompt_builder,
                fsm,
                logger,
                adapter_info.robot_state,
                session_state,
                workspace,
                image_path=args.image,
            )
        )

    if args.dry_run:
        print("Dry run requested with no --text or --wav. Nothing to process.")
        return 0

    try:
        creds = load_credentials(search_start=repo_root)
    except CredentialError as exc:
        print(str(exc))
        return 2

    return asyncio.run(
        run_audio_agent(
            args.audio_source,
            configs,
            creds,
            index,
            prompt_builder,
            fsm,
            logger,
            adapter_info.robot_state,
            session_state,
            workspace,
            max_turns=max(0, args.max_turns),
            max_seconds=max(0.0, args.max_seconds),
        )
    )


def process_text_turn(
    text: str,
    index: KnowledgeIndex,
    prompt_builder: PromptBuilder,
    fsm: ActionFSM,
    logger: SessionLogger,
    top_k: int,
    print_prompt: bool = False,
    robot_state: str = "mock adapter active; real robot action API is not configured",
    session_state: ConversationState | None = None,
    vision_cfg: dict | None = None,
    workspace: Path | None = None,
) -> int:
    session_state = session_state or ConversationState()
    refs = index.search(text, limit=top_k)
    context = prompt_builder.build(
        user_text=text,
        knowledge_refs=refs,
        robot_state=robot_state,
        recent_summary=session_state.render_recent_summary(),
    )
    instructions = prompt_builder.render_instructions(context)
    if print_prompt:
        print(instructions)

    intent = extract_action_intent(text) or fsm.registry.intent_from_text(text)
    decision = fsm.submit_intent(intent) if intent else fsm.handle_user_text(text)
    assistant_text = decision.message if intent or decision.status != "idle" else "Dry run: no local action intent detected."
    image_result = capture_image_if_requested(
        text,
        vision_cfg or {"enabled": False},
        workspace or Path.cwd(),
        logger.session_dir,
    )

    logger.log_turn(
        logger.make_turn(
            input_transcript=text,
            assistant_text=assistant_text,
            image_file=image_result.image_file,
            image_status=image_result.status if image_result.requested else None,
            policy_hash=context.policy_hash,
            knowledge_refs=[ref.__dict__ for ref in refs],
            tool_call=decision.intent.to_dict() if decision.intent else None,
            action_confirmed=decision.action_confirmed,
            action_result=decision.result.to_dict() if decision.result else None,
            error=_merge_errors(decision.error, image_result.error),
        )
    )
    print(assistant_text)
    if decision.result and decision.result.message != assistant_text:
        print(decision.result.message)
    print(f"Log: {logger.jsonl_path}")
    session_state.add_turn(text, assistant_text, decision, decision.error)
    return 0 if decision.status != "rejected" else 1


def decide_action_for_turn(
    assistant_text: str,
    input_transcript: str,
    fsm: ActionFSM,
) -> tuple[ActionIntent | None, ActionDecision | None]:
    intent = extract_action_intent(assistant_text)
    if intent is None and input_transcript:
        intent = fsm.registry.intent_from_text(input_transcript)
    if intent is not None:
        return intent, fsm.submit_intent(intent)
    if input_transcript:
        decision = fsm.handle_user_text(input_transcript)
        if decision.status != "idle":
            return None, decision
    return None, None


def action_text_for_response(response) -> str:
    structured = getattr(response, "assistant_structured_text", "") or ""
    return structured if structured.strip() else (getattr(response, "assistant_text", "") or "")


def spoken_text_for_response(response) -> str:
    spoken = getattr(response, "assistant_spoken_text", "") or ""
    return spoken if spoken.strip() else (getattr(response, "assistant_text", "") or "")


def speech_contains_structured_markup(text: str) -> bool:
    markers = ["```", "<action_intent", "</action_intent", '"action_intent"', "{", "}"]
    if any(marker in text for marker in markers):
        return True
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith(("#", "- ", "* ", "+ ", "|")):
            return True
        if len(stripped) > 3 and stripped[0].isdigit() and stripped[1:3] in {". ", ") "}:
            return True
    return False


def playback_guard_error(response) -> str | None:
    spoken = getattr(response, "assistant_spoken_text", "") or ""
    if spoken.strip() and speech_contains_structured_markup(spoken):
        return "Suppressed assistant audio because spoken transcript contains structured markup."
    if not spoken.strip() and getattr(response, "audio_pcm", b""):
        structured_or_combined = (
            getattr(response, "assistant_structured_text", "") or getattr(response, "assistant_text", "") or ""
        )
        if speech_contains_structured_markup(structured_or_combined):
            return "Suppressed assistant audio because no clean spoken transcript was available."
    return None


def local_structured_text_for_decision(decision: ActionDecision | None) -> str:
    if decision is None or decision.intent is None:
        return ""
    return json.dumps({"action_intent": decision.intent.to_dict()}, ensure_ascii=False, sort_keys=True)


def process_wav(path: str, audio_cfg: dict, logger: SessionLogger) -> int:
    vad_cfg = audio_cfg.get("vad", {})
    config = VadConfig(
        sample_rate=int(audio_cfg.get("input_sample_rate", 16000)),
        frame_ms=int(audio_cfg.get("frame_ms", 20)),
        energy_threshold=int(vad_cfg.get("energy_threshold", 500)),
        speech_start_ms=int(vad_cfg.get("speech_start_ms", 20)),
        pre_roll_ms=int(vad_cfg.get("pre_roll_ms", 500)),
        silence_end_ms=int(vad_cfg.get("silence_end_ms", 800)),
        max_utterance_ms=int(vad_cfg.get("max_utterance_ms", 15000)),
    )
    segmenter = EnergyVadSegmenter(config)
    source = WavFrameSource(Path(path), sample_rate=config.sample_rate, frame_ms=config.frame_ms)
    turns = []
    for frame in source.frames():
        turn = segmenter.push(frame)
        if turn:
            turns.append(turn)
    flushed = segmenter.flush()
    if flushed:
        turns.append(flushed)

    for idx, turn in enumerate(turns, start=1):
        audio_file = logger.save_wav(f"user_turn_{idx}.wav", turn.pcm, sample_rate=config.sample_rate)
        logger.log_turn(
            logger.make_turn(
                input_transcript="",
                assistant_text=f"Dry run WAV turn {idx}: {turn.reason}, peak_rms={turn.peak_rms}",
                audio_file=audio_file,
            )
        )
    print(f"Detected {len(turns)} speech turn(s). Log: {logger.jsonl_path}")
    return 0


def turn_quality(pcm: bytes, sample_rate: int, frame_ms: int, voiced_threshold: int) -> dict[str, float]:
    frame_bytes = int(sample_rate * frame_ms / 1000) * 2
    frame_count = 0
    voiced_count = 0
    clipped = 0
    samples = len(pcm) // 2
    for offset in range(0, max(0, len(pcm) - frame_bytes + 1), frame_bytes):
        frame_count += 1
        if pcm16_rms(pcm[offset : offset + frame_bytes]) >= voiced_threshold:
            voiced_count += 1
    for offset in range(0, len(pcm), 2):
        if abs(int.from_bytes(pcm[offset : offset + 2], "little", signed=True)) >= 32760:
            clipped += 1
    return {
        "rms": float(pcm16_rms(pcm)),
        "voiced_pct": (voiced_count / frame_count * 100.0) if frame_count else 0.0,
        "clip_pct": (clipped / samples * 100.0) if samples else 0.0,
    }


def build_audio_metrics(pcm: bytes, peak_rms: int, quality: dict[str, float]) -> dict[str, float]:
    return {
        "bytes": len(pcm),
        "peak_rms": peak_rms,
        "rms": int(quality["rms"]),
        "voiced_pct": quality["voiced_pct"],
        "clip_pct": quality["clip_pct"],
    }


def qwen_event_types(response) -> list[str]:
    return [event.get("type", "") for event in response.raw_events] if response else []


async def process_qwen_wav(
    path: str,
    configs: dict,
    creds,
    index: KnowledgeIndex,
    prompt_builder: PromptBuilder,
    fsm: ActionFSM,
    logger: SessionLogger,
    robot_state: str = "mock adapter active; real robot action API is not configured",
    session_state: ConversationState | None = None,
    workspace: Path | None = None,
    image_path: str | None = None,
) -> int:
    session_state = session_state or ConversationState()
    audio_cfg = configs["audio"]
    vad_cfg = audio_cfg.get("vad", {})
    config = VadConfig(
        sample_rate=int(audio_cfg.get("input_sample_rate", 16000)),
        frame_ms=int(audio_cfg.get("frame_ms", 20)),
        energy_threshold=int(vad_cfg.get("energy_threshold", 500)),
        speech_start_ms=int(vad_cfg.get("speech_start_ms", 20)),
        pre_roll_ms=int(vad_cfg.get("pre_roll_ms", 500)),
        silence_end_ms=int(vad_cfg.get("silence_end_ms", 800)),
        max_utterance_ms=int(vad_cfg.get("max_utterance_ms", 15000)),
    )
    segmenter = EnergyVadSegmenter(config)
    source = WavFrameSource(Path(path), sample_rate=config.sample_rate, frame_ms=config.frame_ms)
    turns = []
    for frame in source.frames():
        turn = segmenter.push(frame)
        if turn:
            turns.append(turn)
    flushed = segmenter.flush()
    if flushed:
        turns.append(flushed)
    if not turns:
        print("No speech turn detected in WAV.")
        return 1

    realtime_config = RealtimeConfig.from_mapping(configs["model"], creds)
    client = QwenRealtimeClient(creds, realtime_config)
    player = PcmPlayer(
        device=audio_cfg.get("playback", {}).get("alsa_device", "default"),
        sample_rate=int(audio_cfg.get("playback", {}).get("sample_rate", realtime_config.output_sample_rate)),
        method=audio_cfg.get("playback", {}).get("method", "auto"),
    )
    turn = turns[0]
    audio_file = logger.save_wav("qwen_wav_turn_1.wav", turn.pcm, sample_rate=config.sample_rate)
    quality = turn_quality(turn.pcm, config.sample_rate, config.frame_ms, config.energy_threshold)
    refs = index.search("", limit=int(configs["knowledge"].get("top_k", 3)))
    context = prompt_builder.build(
        user_text="",
        knowledge_refs=refs,
        robot_state=robot_state,
        recent_summary=session_state.render_recent_summary(),
    )
    response = None
    decision = None
    error = None
    image_result = ImageCaptureResult(requested=False)
    image_payloads: list[bytes] = []
    explicit_image_file: str | None = None
    explicit_image_status: str | None = None
    if image_path:
        explicit_image = Path(image_path).expanduser()
        if not explicit_image.is_absolute():
            explicit_image = (workspace or Path.cwd()) / explicit_image
        try:
            image_payloads.append(explicit_image.read_bytes())
            explicit_image_file = str(explicit_image)
            explicit_image_status = "sent_to_qwen"
        except Exception as exc:
            error = f"{type(exc).__name__}: failed to read image {explicit_image}: {exc}"
    try:
        if error is None:
            await client.connect()
            response = await client.send_audio_turn(turn.pcm, prompt_builder.render_instructions(context), images=image_payloads)
            intent, decision = decide_action_for_turn(action_text_for_response(response), response.input_transcript, fsm)
            image_result = capture_image_if_requested(
                response.input_transcript,
                configs.get("vision", {"enabled": False}),
                workspace or Path.cwd(),
                logger.session_dir,
            )
    except Exception as exc:
        error = f"{type(exc).__name__}: {exc}; bytes={len(turn.pcm)}, peak_rms={turn.peak_rms}, rms={pcm16_rms(turn.pcm)}"
    finally:
        await client.close()

    audio_guard_error = playback_guard_error(response) if response else None
    merged_error = _merge_errors(error, decision.error if decision else None, image_result.error, audio_guard_error)
    structured_text = (
        response.assistant_structured_text
        if response and response.assistant_structured_text.strip()
        else local_structured_text_for_decision(decision)
    )
    logger.log_turn(
        {
            "turn_id": logger.next_turn_id(),
            "timestamp": datetime.now().astimezone().isoformat(),
            "input_transcript": response.input_transcript if response else "",
            "assistant_text": response.assistant_text if response else "",
            "assistant_spoken_text": response.assistant_spoken_text if response else "",
            "assistant_structured_text": structured_text,
            "audio_file": audio_file,
            "image_file": explicit_image_file or image_result.image_file,
            "image_status": explicit_image_status or (image_result.status if image_result.requested else None),
            "policy_hash": context.policy_hash,
            "knowledge_refs": [ref.__dict__ for ref in refs],
            "tool_call": decision.intent.to_dict() if decision and decision.intent else None,
            "action_confirmed": decision.action_confirmed if decision else False,
            "action_result": decision.result.to_dict() if decision and decision.result else None,
            "audio_metrics": build_audio_metrics(turn.pcm, turn.peak_rms, quality),
            "qwen_event_types": qwen_event_types(response),
            "qwen_drained_event_count": response.drained_event_count if response else 0,
            "error": merged_error,
            "qwen_image_count": len(image_payloads),
        }
    )
    if response:
        print(f"Transcript: {response.input_transcript}")
        print(f"Assistant spoken: {spoken_text_for_response(response)}")
        if structured_text.strip():
            print(f"Assistant structured: {structured_text}")
        session_state.add_turn(response.input_transcript, response.assistant_text, decision, merged_error)
        if audio_guard_error is None:
            player.play(response.audio_pcm)
    if merged_error:
        print(merged_error)
    print(f"Log: {logger.jsonl_path}")
    return 1 if merged_error else 0


async def run_audio_agent(
    source_name: str,
    configs: dict,
    creds,
    index: KnowledgeIndex,
    prompt_builder: PromptBuilder,
    fsm: ActionFSM,
    logger: SessionLogger,
    robot_state: str = "mock adapter active; real robot action API is not configured",
    session_state: ConversationState | None = None,
    workspace: Path | None = None,
    max_turns: int = 0,
    max_seconds: float = 0.0,
) -> int:
    session_state = session_state or ConversationState()
    audio_cfg = configs["audio"]
    vad_cfg = audio_cfg.get("vad", {})
    vad = EnergyVadSegmenter(
        VadConfig(
            sample_rate=int(audio_cfg.get("input_sample_rate", 16000)),
            frame_ms=int(audio_cfg.get("frame_ms", 20)),
            energy_threshold=int(vad_cfg.get("energy_threshold", 500)),
            speech_start_ms=int(vad_cfg.get("speech_start_ms", 20)),
            pre_roll_ms=int(vad_cfg.get("pre_roll_ms", 500)),
            silence_end_ms=int(vad_cfg.get("silence_end_ms", 800)),
            max_utterance_ms=int(vad_cfg.get("max_utterance_ms", 15000)),
        )
    )

    if source_name == "tcp":
        raw_source = TcpPcmFrameSource(
            host=audio_cfg.get("tcp_bind_host", "127.0.0.1"),
            port=int(audio_cfg.get("tcp_bind_port", 17777)),
            sample_rate=vad.config.sample_rate,
            frame_ms=vad.config.frame_ms,
        )
    else:
        raw_source = AlsaFrameSource(
            device=audio_cfg.get("alsa_device", "hw:CARD=L6Microphone,DEV=0"),
            sample_rate=vad.config.sample_rate,
            frame_ms=vad.config.frame_ms,
        )
    source = BufferedFrameSource(raw_source, max_frames=int(audio_cfg.get("capture_buffer_frames", 1000)))

    realtime_config = RealtimeConfig.from_mapping(configs["model"], creds)
    client = QwenRealtimeClient(creds, realtime_config)
    await client.connect()
    player = PcmPlayer(
        device=audio_cfg.get("playback", {}).get("alsa_device", "default"),
        sample_rate=int(audio_cfg.get("playback", {}).get("sample_rate", realtime_config.output_sample_rate)),
        method=audio_cfg.get("playback", {}).get("method", "auto"),
    )

    started = time.monotonic()
    completed_turns = 0
    try:
        for frame in source.frames():
            if max_seconds and time.monotonic() - started >= max_seconds:
                print(f"Live run reached max_seconds={max_seconds:g}; stopping.")
                break
            if max_turns and completed_turns >= max_turns:
                print(f"Live run reached max_turns={max_turns}; stopping.")
                break
            turn = vad.push(frame)
            if not turn:
                continue
            audio_file = logger.save_wav(f"user_turn_{logger.next_turn_id()}.wav", turn.pcm, sample_rate=vad.config.sample_rate)
            min_bytes = int(vad.config.sample_rate * 2 * int(vad_cfg.get("min_turn_ms", 900)) / 1000)
            quality = turn_quality(turn.pcm, vad.config.sample_rate, vad.config.frame_ms, vad.config.energy_threshold)
            turn_rms = int(quality["rms"])
            min_turn_rms = int(vad_cfg.get("min_turn_rms", vad.config.energy_threshold))
            min_voiced_pct = float(vad_cfg.get("min_voiced_pct", 0))
            if (
                len(turn.pcm) < min_bytes
                or turn.peak_rms < vad.config.energy_threshold
                or turn_rms < min_turn_rms
                or quality["voiced_pct"] < min_voiced_pct
            ):
                logger.log_turn(
                    {
                        "turn_id": logger._turn_id,
                        "timestamp": __import__("datetime").datetime.now().astimezone().isoformat(),
                        "input_transcript": "",
                        "assistant_text": "",
                        "audio_file": audio_file,
                        "image_file": None,
                        "policy_hash": None,
                        "knowledge_refs": [],
                        "tool_call": None,
                        "action_confirmed": False,
                        "action_result": None,
                        "audio_metrics": build_audio_metrics(turn.pcm, turn.peak_rms, quality),
                        "error": (
                            "Skipped short/low-energy turn: "
                            f"bytes={len(turn.pcm)}, peak_rms={turn.peak_rms}, rms={turn_rms}, "
                            f"voiced_pct={quality['voiced_pct']:.1f}, clip_pct={quality['clip_pct']:.4f}"
                        ),
                    }
                )
                continue
            refs = index.search("", limit=int(configs["knowledge"].get("top_k", 3)))
            context = prompt_builder.build(
                user_text="",
                knowledge_refs=refs,
                robot_state=robot_state,
                recent_summary=session_state.render_recent_summary(),
            )
            response = None
            intent = None
            decision = None
            error = None
            image_result = ImageCaptureResult(requested=False)
            try:
                response = await client.send_audio_turn(turn.pcm, prompt_builder.render_instructions(context))
                intent, decision = decide_action_for_turn(action_text_for_response(response), response.input_transcript, fsm)
                image_result = capture_image_if_requested(
                    response.input_transcript,
                    configs.get("vision", {"enabled": False}),
                    workspace or Path.cwd(),
                    logger.session_dir,
                )
            except Exception as exc:
                error = f"{type(exc).__name__}: {exc}; bytes={len(turn.pcm)}, peak_rms={turn.peak_rms}, rms={pcm16_rms(turn.pcm)}"
                reconnect_error = await client.reconnect()
                if reconnect_error:
                    error += f"; reconnect_failed={reconnect_error}"
            audio_guard_error = playback_guard_error(response) if response else None
            turn_error = _merge_errors(error, decision.error if decision else None, image_result.error, audio_guard_error)
            structured_text = (
                response.assistant_structured_text
                if response and response.assistant_structured_text.strip()
                else local_structured_text_for_decision(decision)
            )
            logger.log_turn(
                {
                    "turn_id": logger._turn_id,
                    "timestamp": __import__("datetime").datetime.now().astimezone().isoformat(),
                    "input_transcript": response.input_transcript if response else "",
                    "assistant_text": response.assistant_text if response else "",
                    "assistant_spoken_text": response.assistant_spoken_text if response else "",
                    "assistant_structured_text": structured_text,
                    "audio_file": audio_file,
                    "image_file": image_result.image_file,
                    "policy_hash": context.policy_hash,
                    "knowledge_refs": [ref.__dict__ for ref in refs],
                    "tool_call": decision.intent.to_dict() if decision and decision.intent else None,
                    "action_confirmed": decision.action_confirmed if decision else False,
                    "action_result": decision.result.to_dict() if decision and decision.result else None,
                    "audio_metrics": build_audio_metrics(turn.pcm, turn.peak_rms, quality),
                    "image_status": image_result.status,
                    "qwen_event_types": qwen_event_types(response),
                    "qwen_drained_event_count": response.drained_event_count if response else 0,
                    "error": turn_error,
                }
            )
            if error:
                print(error)
                session_state.add_turn("", "", decision, error)
                continue
            if not response.assistant_text.strip() and not response.audio_pcm:
                print("Qwen returned no assistant content; skipping playback.")
                if isinstance(source, BufferedFrameSource):
                    source.clear()
                vad = EnergyVadSegmenter(vad.config)
                continue
            if not response.input_transcript.strip():
                print("Qwen returned an empty input transcript; playing assistant response because local audio passed quality gates.")
            session_state.add_turn(response.input_transcript, response.assistant_text, decision, turn_error)
            if audio_guard_error is None:
                player.play(response.audio_pcm)
            else:
                print(audio_guard_error)
            if bool(audio_cfg.get("discard_capture_during_playback", True)) and isinstance(source, BufferedFrameSource):
                dropped = source.clear()
                if dropped:
                    print(f"Dropped {dropped} buffered capture frame(s) recorded during response playback.")
                drain_ms = int(audio_cfg.get("post_playback_drain_ms", 300))
                if drain_ms > 0:
                    await asyncio.sleep(drain_ms / 1000)
                    dropped = source.clear()
                    if dropped:
                        print(f"Dropped {dropped} post-playback capture frame(s).")
                vad = EnergyVadSegmenter(vad.config)
            completed_turns += 1
            if max_turns and completed_turns >= max_turns:
                print(f"Live run reached max_turns={max_turns}; stopping.")
                break
    finally:
        await client.close()
    logger.jsonl_path.touch(exist_ok=True)
    print(f"Log: {logger.jsonl_path}")
    return 0


def _merge_errors(*errors: str | None) -> str | None:
    present = [error for error in errors if error]
    return "; ".join(present) if present else None


if __name__ == "__main__":
    raise SystemExit(main())
