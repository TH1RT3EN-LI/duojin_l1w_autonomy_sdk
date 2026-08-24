# 录音批次与信息清单

- 生成时间: `2026-07-09 21:40:11 +0800`
- 扫描范围: `m260c_offline_dev/recordings/`、`voice_agent_ws/logs/voice_agent/`、`voice_agent_ws/recordings/`、仓库内 `tmp/m260c*`、系统 `/tmp/m260c*`。
- 排除项: `m260c_offline_dev/src/**/feedback_voice/*.wav` 与 `install/**/feedback_voice/*.wav` 属于厂商播放提示音，不是本次收音实验批次。
- `tmp` 与 `/tmp` 下批次是临时/volatile 数据，保留在清单中用于追溯，但不视为长期归档来源。
- 审计口径: 已用子代理只读复核批次分布；供应商 `feedback_voice` 播放素材不计入，空批次、dry-run、no soundcard 批次保留以便追溯实验流程。
- 批次数: `51`；WAV 总数: `331`；总时长: `1025.23s`。

## 汇总表

| # | 类别 | 批次路径 | WAV | 总时长(s) | 格式 | 时间范围 | 标记文件 | 质量摘要 | 备注 |
|---:|---|---|---:|---:|---|---|---|---|---|
| 1 | offline_dev/direct_wavs | `m260c_offline_dev/recordings` | 6 | 30.00 | 16000Hz/1ch/16bit | 2026-06-22 20:17:09..21:47:26 | - | - | - |
| 2 | offline_dev/recording_batch | `m260c_offline_dev/recordings/command_samples/20260702_153507_core` | 0 | 0.00 | - | 2026-07-02 15:35:07..15:35:07 | manifest.tsv | - | no_wav |
| 3 | offline_dev/recording_batch | `m260c_offline_dev/recordings/command_samples/20260702_153925_core` | 2 | 3.50 | 16000Hz/1ch/16bit | 2026-07-02 15:39:37..15:39:41 | manifest.tsv | - | manifest_rows=1; device=hw:0,0 |
| 4 | offline_dev/recording_batch | `m260c_offline_dev/recordings/command_samples/20260702_153952_core` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-02 15:40:03..15:41:49 | manifest.tsv | - | manifest_rows=16; device=hw:0,0 |
| 5 | offline_dev/recording_batch | `m260c_offline_dev/recordings/command_samples/20260702_154827_core` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-02 15:48:35..15:50:21 | manifest.tsv | - | manifest_rows=16; device=hw:0,0 |
| 6 | offline_dev/recording_batch | `m260c_offline_dev/recordings/realtime_recognition` | 12 | 36.19 | 16000Hz/1ch/16bit | 2026-07-02 16:19:51..16:21:55 | manifest.tsv | - | manifest_rows=12; device=hw:0,0 |
| 7 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_163117` | 0 | 0.00 | - | 2026-07-08 16:31:17..16:31:17 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0; no_wav |
| 8 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_163130` | 0 | 0.00 | - | 2026-07-08 16:31:30..16:31:30 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0; no_wav |
| 9 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_163143` | 0 | 0.00 | - | 2026-07-08 16:31:43..16:31:43 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0; no_wav |
| 10 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_173300` | 1 | 2.00 | 16000Hz/1ch/16bit | 2026-07-08 17:33:00..17:33:00 | session.jsonl | - | session=session_rows:1,transcripts:0,assistant_rows:1,errors:0 |
| 11 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_173354` | 1 | 2.00 | 16000Hz/1ch/16bit | 2026-07-08 17:33:54..17:33:54 | session.jsonl | - | session=session_rows:1,transcripts:0,assistant_rows:1,errors:0 |
| 12 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_173424` | 1 | 2.00 | 16000Hz/1ch/16bit | 2026-07-08 17:34:24..17:34:25 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0 |
| 13 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_173543` | 15 | 38.04 | 16000Hz/1ch/16bit | 2026-07-08 17:35:47..17:36:43 | session.jsonl | - | session=session_rows:15,transcripts:2,assistant_rows:5,errors:2 |
| 14 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_174311` | 1 | 1.38 | 16000Hz/1ch/16bit | 2026-07-08 17:43:11..17:43:11 | session.jsonl | - | session=session_rows:1,transcripts:0,assistant_rows:1,errors:0 |
| 15 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_174325` | 1 | 1.60 | 16000Hz/1ch/16bit | 2026-07-08 17:43:25..17:43:27 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0 |
| 16 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_174343` | 1 | 2.44 | 16000Hz/1ch/16bit | 2026-07-08 17:43:43..17:43:44 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0 |
| 17 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_174655` | 1 | 2.00 | 16000Hz/1ch/16bit | 2026-07-08 17:46:55..17:46:56 | session.jsonl | - | session=session_rows:1,transcripts:1,assistant_rows:1,errors:0 |
| 18 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_174728` | 27 | 77.02 | 16000Hz/1ch/16bit | 2026-07-08 17:47:30..17:57:25 | session.jsonl, quality.csv | rms=1543.04; peak=14513.96; voiced_pct=22.62; snr_db_est=20.32; verdict=mostly_noise_or_silence:10,ok:11,low_level:2,clip_risk:4 | session=session_rows:27,transcripts:4,assistant_rows:6,errors:14 |
| 19 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/quality_batch/20260708_175725` | 0 | 0.00 | - | 2026-07-08 17:57:25..17:57:25 | manifest.tsv | - | no_wav |
| 20 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_175843` | 1 | 5.94 | 16000Hz/1ch/16bit | 2026-07-08 17:58:43..17:58:44 | session.jsonl | - | session=session_rows:1,transcripts:0,assistant_rows:0,errors:0 |
| 21 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/quality_batch/20260708_183004` | 16 | 64.00 | 16000Hz/1ch/16bit | 2026-07-08 18:30:11..18:31:25 | manifest.tsv, quality.csv | rms=376.00; peak=5164.31; voiced_pct=10.88; snr_db_est=23.48; verdict=ok:1,low_level:7,mostly_noise_or_silence:8 | manifest_rows=16; device=hw:CARD=XFMDPV0018,DEV=0 |
| 22 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/quality_batch/20260708_184223` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-08 18:42:31..18:44:23 | manifest.tsv, quality.csv | rms=1094.12; peak=11153.81; voiced_pct=34.29; snr_db_est=28.25; verdict=ok:14,low_level:2 | manifest_rows=16; device=hw:0,0 |
| 23 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_184645` | 18 | 58.02 | 16000Hz/1ch/16bit | 2026-07-08 18:46:49..18:49:11 | session.jsonl | - | session=session_rows:18,transcripts:3,assistant_rows:6,errors:5 |
| 24 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_185458` | 13 | 39.12 | 16000Hz/1ch/16bit | 2026-07-08 18:54:59..18:56:41 | session.jsonl | - | session=session_rows:12,transcripts:2,assistant_rows:4,errors:4 |
| 25 | voice_agent/session_log | `voice_agent_ws/logs/voice_agent/20260708_190248` | 6 | 21.18 | 16000Hz/1ch/16bit | 2026-07-08 19:02:58..19:03:54 | session.jsonl | - | session=session_rows:6,transcripts:4,assistant_rows:5,errors:1 |
| 26 | repo_tmp/volatile | `tmp/m260c_experiments/dryrun_check` | 0 | 0.00 | - | 2026-07-09 17:04:16..17:04:53 | manifest.tsv, run_meta.json | - | manifest_rows=12; device=hw:CARD=XFMDPV0018,DEV=0; distance_m=0.5; angle_deg=0; notes=Control scenario; compare with 20260702 and 20260708 known-good baselines.; phase=all; device=hw:CARD=XFMDPV0018,DEV=0; no_wav |
| 27 | repo_tmp/volatile | `tmp/m260c_experiments/dryrun_check2` | 0 | 0.00 | - | 2026-07-09 17:05:12..17:05:12 | manifest.tsv, run_meta.json | - | manifest_rows=48; device=hw:CARD=XFMDPV0018,DEV=0; distance_m=0.5; angle_deg=0; notes=Control scenario; compare with 20260702 and 20260708 known-good baselines.; phase=all; device=hw:CARD=XFMDPV0018,DEV=0; no_wav |
| 28 | repo_tmp/volatile | `tmp/m260c_fake_experiment` | 4 | 4.00 | 16000Hz/1ch/16bit | 2026-07-09 17:05:27..17:05:27 | manifest.tsv, quality_all.csv, summary.csv | rms=653.00; peak=925.00; voiced_pct=50.00; snr_db_est=0.04; verdict=ok:2,mostly_noise_or_silence:2 | manifest_rows=4; device=hw:test; distance_m=0.5; angle_deg=0 |
| 29 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/experiments/20260709_182940` | 0 | 0.00 | - | 2026-07-09 18:29:40..18:29:40 | manifest.tsv, run_meta.json | - | phase=baseline; device=hw:CARD=XFMDPV0018,DEV=0; no_wav |
| 30 | repo_tmp/volatile | `tmp/m260c_experiments/no_enter_dryrun` | 0 | 0.00 | - | 2026-07-09 18:31:39..18:31:39 | manifest.tsv, run_meta.json | - | manifest_rows=48; device=hw:CARD=XFMDPV0018,DEV=0; distance_m=0.5; angle_deg=0; notes=Control scenario; compare with 20260702 and 20260708 known-good baselines.; phase=all; device=hw:CARD=XFMDPV0018,DEV=0; no_wav |
| 31 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/experiments/20260709_184507` | 0 | 0.00 | - | 2026-07-09 18:45:07..18:45:07 | manifest.tsv, run_meta.json | - | phase=baseline; device=hw:CARD=XFMDPV0018,DEV=0; no_wav |
| 32 | repo_tmp/volatile/direct_wavs | `tmp` | 2 | 2.40 | 16000Hz/1ch/16bit, 24000Hz/1ch/16bit | 2026-07-09 18:55:34..18:55:34 | - | - | - |
| 33 | repo_tmp/volatile | `tmp/m260c_baseline/dryrun_baseline` | 0 | 0.00 | - | 2026-07-09 19:04:03..19:04:04 | manifest.tsv, run_meta.json | - | manifest_rows=16; device=hw:0,0; distance_m=0.5; angle_deg=0; site_label=same_room; notes=Known-good historical style: hw:0,0, 3s window, 3s countdown.; no_wav |
| 34 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/20260709_190653` | 0 | 0.00 | - | 2026-07-09 19:06:54..19:06:54 | manifest.tsv, run_meta.json | - | site_label=same_room; no_wav |
| 35 | repo_tmp/volatile | `tmp/m260c_baseline/prompt_4_8_check` | 0 | 0.00 | - | 2026-07-09 19:17:16..19:17:16 | manifest.tsv, run_meta.json | - | manifest_rows=10; device=hw:0,0; distance_m=0.5; angle_deg=0; site_label=same_room; notes=Known-good historical style: hw:0,0, 3s window, 3s countdown.; no_wav |
| 36 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/20260709_192203` | 50 | 180.00 | 16000Hz/1ch/16bit | 2026-07-09 19:22:13..19:33:36 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=5019.34; peak=31619.94; voiced_pct=38.90; snr_db_est=29.75; verdict=clip_risk:31,too_hot:6,ok:13 | manifest_rows=50; device=hw:0,0;hw:CARD=XFMDPV0018,DEV=0; distance_m=0.5; angle_deg=45; site_label=same_room; notes=5 values; site_label=same_room |
| 37 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/20260709_193524` | 10 | 30.00 | 16000Hz/1ch/16bit | 2026-07-09 19:35:45..19:50:49 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=1088.00; peak=8658.60; voiced_pct=31.27; snr_db_est=20.03; verdict=ok:10 | manifest_rows=10; device=hw:0,0; distance_m=1.1; angle_deg=0; site_label=same_room; notes=Known-good historical style: hw:0,0, 3s window, 3s countdown. |
| 38 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/smallroom_1m_0deg_noenter_20260709_194647` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-09 19:47:18..19:51:31 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=967.38; peak=9658.00; voiced_pct=23.17; snr_db_est=33.60; verdict=ok:8,low_level:8 | manifest_rows=16; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room reference: 1 m, 0 degrees, prompts 1-16, continuous flow without per-sample Enter. |
| 39 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/20260709_195656` | 0 | 0.00 | - | 2026-07-09 19:56:56..19:56:56 | manifest.tsv, run_meta.json | - | manifest_rows=36; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room continuous no-enter with a longer 8s countdown/gap before every sample; tests whether extra recovery time prevents AGC/DSP level collapse.;Small-room control: per-sample Enter, prompts 1-16, tests whether manual pacing prevents the level collapse seen in no-enter continuous recording.;Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent.; no_wav |
| 40 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/smallroom_perenter_full16_20260709_195843` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-09 19:58:43..20:05:37 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=344.06; peak=3879.88; voiced_pct=10.00; snr_db_est=44.66; verdict=ok:2,mostly_noise_or_silence:10,low_level:4 | manifest_rows=16; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room control: per-sample Enter, prompts 1-16, tests whether manual pacing prevents the level collapse seen in no-enter continuous recording. |
| 41 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/smallroom_noenter_slow_full16_20260709_200139` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-09 20:01:39..20:05:37 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=412.38; peak=4888.88; voiced_pct=9.54; snr_db_est=46.19; verdict=ok:1,low_level:3,mostly_noise_or_silence:12 | manifest_rows=16; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room continuous no-enter with a longer 8s countdown/gap before every sample; tests whether extra recovery time prevents AGC/DSP level collapse. |
| 42 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/smallroom_after_reset_perenter_20260709_201209` | 16 | 48.00 | 16000Hz/1ch/16bit | 2026-07-09 20:12:09..20:14:57 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=64.31; peak=948.69; voiced_pct=0.42; snr_db_est=0.00; verdict=mostly_noise_or_silence:16 | manifest_rows=16; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room control: per-sample Enter, prompts 1-16, tests whether manual pacing prevents the level collapse seen in no-enter continuous recording. |
| 43 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/smallroom_after_reset_probe_20260709_201713` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 20:17:13..20:17:39 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=28.25; peak=557.00; voiced_pct=0.00; snr_db_est=0.00; verdict=mostly_noise_or_silence:4 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |
| 44 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_201932` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 20:19:32..20:19:58 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=117.00; peak=1525.75; voiced_pct=1.67; snr_db_est=0.00; verdict=mostly_noise_or_silence:4 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |
| 45 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_203215` | 0 | 0.00 | - | 2026-07-09 20:32:15..20:32:16 | manifest.tsv, run_meta.json | - | no_wav |
| 46 | system_tmp/volatile/direct_wavs | `/tmp` | 2 | 2.40 | 16000Hz/1ch/16bit, 24000Hz/1ch/16bit | 2026-07-09 20:33:14..20:33:14 | - | - | - |
| 47 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_203406` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 20:34:06..20:34:46 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=28.25; peak=451.50; voiced_pct=0.00; snr_db_est=0.00; verdict=mostly_noise_or_silence:4 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |
| 48 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_203902` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 20:39:02..20:39:53 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=884.25; peak=8823.25; voiced_pct=19.50; snr_db_est=46.08; verdict=ok:1,low_level:3 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |
| 49 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_204304` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 20:43:04..20:43:30 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=449.75; peak=5308.75; voiced_pct=8.16; snr_db_est=34.34; verdict=ok:1,mostly_noise_or_silence:3 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |
| 50 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_204441` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 20:44:41..20:45:08 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=333.25; peak=3745.00; voiced_pct=9.00; snr_db_est=45.78; verdict=low_level:1,mostly_noise_or_silence:3 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |
| 51 | voice_agent/experiment_or_quality | `voice_agent_ws/recordings/baseline_calibration/i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_210254` | 4 | 12.00 | 16000Hz/1ch/16bit | 2026-07-09 21:02:55..21:03:22 | manifest.tsv, run_meta.json, quality_all.csv, summary.csv | rms=492.00; peak=5568.75; voiced_pct=11.17; snr_db_est=34.72; verdict=ok:1,low_level:1,mostly_noise_or_silence:2 | manifest_rows=4; device=hw:0,0; distance_m=1.0; angle_deg=0; site_label=small_room; notes=Small-room order probe: starts at prompt 005 under no-enter; if 005 is clean here, the previous collapse was order/state dependent rather than phrase dependent. |

## 分类统计

| 类别 | 批次数 | WAV | 总时长(s) |
|---|---:|---:|---:|
| offline_dev/direct_wavs | 1 | 6 | 30.00 |
| offline_dev/recording_batch | 5 | 46 | 135.69 |
| repo_tmp/volatile | 6 | 4 | 4.00 |
| repo_tmp/volatile/direct_wavs | 1 | 2 | 2.40 |
| system_tmp/volatile/direct_wavs | 1 | 2 | 2.40 |
| voice_agent/experiment_or_quality | 21 | 184 | 598.00 |
| voice_agent/session_log | 16 | 87 | 252.74 |

## 使用说明

- 需要回听时优先看 `voice_agent_ws/recordings/baseline_calibration/` 与 `m260c_offline_dev/recordings/command_samples/`，这些目录保留了可复现实验或早期高质量样本。
- 需要定位对话失败时优先看 `voice_agent_ws/logs/voice_agent/<RUN>/session.jsonl` 与同目录 `user_turn_*.wav`，其中 `quality.csv` 若存在可辅助判断是否是收音质量导致。
- 需要比较硬件状态时重点查看包含 `run_meta.json`、`manifest.tsv`、`quality_all.csv`、`summary.csv` 的批次；这些批次保存了设备、距离、角度、流程和质量指标。

## 曾经使用过的相关命令

来源: 主会话 JSONL 中用户粘贴的终端输出、`/home/wuzg/.bash_history`。下面只列与 M260C、WSL USB/IP、录音、离线识别、voice agent 和批量实验直接相关的命令；重复执行的命令合并记录，明显误输入和无关 shell 练习命令不列入。

### WSL/USB/IP 挂载与声卡准备

```powershell
cd \\wsl.localhost\Ubuntu\home\wuzg\ros\voice_agent_ws
powershell -ExecutionPolicy Bypass -File .\scripts\m260c_usbipd_auto_attach.ps1 -ForceBind -Verify
```

```bash
voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate --release-windows-audio
```

### 设备枚举与基础排查

```bash
lsusb
arecord -l
aplay -l
ls /dev/snd
cat /proc/asound/cards
uname -r
dmesg | tail -n 20
```

### 直接录音与文件检查

```bash
cd /home/wuzg/ros/m260c_offline_dev
arecord -D hw:0,0 -d 5 -c 1 -r 16000 -f S16_LE -t wav recordings/m260c_test.wav
file recordings/m260c_test.wav
```

### 离线 SDK / ROS2 语音节点

```bash
cd /home/wuzg/ros/m260c_offline_dev
mkdir -p logs/ros
export ROS_LOG_DIR=/home/wuzg/ros/m260c_offline_dev/logs/ros
source /opt/ros/humble/setup.bash
source install/setup.bash
ros2 run wheeltec_mic_ros2 voice_control --ros-args -p appid:=c176cf9d -p record_device_name:=hw:0,0 -p device_type:=M2
```

```bash
cd /home/wuzg/ros/m260c_offline_dev
export ROS_LOG_DIR=/home/wuzg/ros/m260c_offline_dev/logs/ros
source /opt/ros/humble/setup.bash
source install/setup.bash
ros2 service call /get_offline_result_srv wheeltec_mic_msg/srv/GetOfflineResult "{offline_recognise_start: 1, confidence_threshold: 20, time_per_order: 5}"
ros2 service call /get_offline_result_srv wheeltec_mic_msg/srv/GetOfflineResult "{offline_recognise_start: 1, confidence_threshold: 0, time_per_order: 5}"
ros2 service call /get_offline_result_srv wheeltec_mic_msg/srv/GetOfflineResult "{offline_recognise_start: 1, confidence_threshold: 1, time_per_order: 5}"
```

### 早期命令词样本录制

```bash
cd ~/ros
m260c_offline_dev/scripts/record_bnf_command_samples.sh --mode core --repeats 5 --duration 3 --device hw:0,0
m260c_offline_dev/scripts/record_bnf_command_samples.sh --mode core --repeats 1 --duration 3 --device hw:0,0
```

### Qwen voice agent 对话测试

```bash
cd ~/ros
voice_agent_ws/scripts/run_voice_agent.sh --audio-source alsa
```

### 音频 profile、矩阵实验与质量汇总

```bash
cd ~/ros/voice_agent_ws
scripts/apply_audio_profile.py --list
scripts/apply_audio_profile.py baseline_lab
scripts/m260c_record_experiment_matrix.sh --phase baseline
scripts/summarize_audio_experiments.py recordings/experiments/RUN_ID
```

### 基线校准与 no-enter 录制

下面这些命令用于 2026-07-09 后续基线排查；`no-enter` 对应 matrix 里的 `flow=continuous` case，而不是脚本命令行开关。具体批次参数以对应 `run_meta.json` 和 `manifest.tsv` 为准。

```bash
cd ~/ros/voice_agent_ws
scripts/m260c_record_baseline_calibration.sh --help
scripts/m260c_record_baseline_calibration.sh --site same_room
scripts/m260c_record_baseline_calibration.sh --case room_reference
```

```bash
cd ~/ros
voice_agent_ws/scripts/m260c_record_baseline_calibration.sh \
  --matrix voice_agent_ws/config/baseline_smallroom_noenter_diagnostics.tsv \
  --case smallroom_noenter_005_008_first \
  --run-id power_probe_ac_$(date +%Y%m%d_%H%M%S)
```

### 常用目录与容量检查

```bash
cd m260c_offline_dev/recordings
du -sh
du -sh *
find . -type f -iname "*.wav" -exec du -ch {} +
```
