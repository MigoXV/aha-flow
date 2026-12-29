# AHA 软提示词验证记录

2026-12-27，使用 aha-flow 的 Qt 客户端和本地 Qwen3-ASR 实例，复测引擎仓库中 `outputs/soft-prompt/hard_samples.py` 选取的人名难例。两个 vLLM 版本均完成了 10 组关闭、开启配对回放。另有一条可复现的自动断句异常，见文末。

## 结果

以各样本标注的完整人名是否连续出现在最终转写中为命中条件。只拼接 `final=true` 的正文，不计中间预览。每次启动新会话，手动提交，不指定语言，不启用纠错或文本提示。仅改变 `session.audio.input.transcription.soft_prompt`。

| vLLM | 验证组关闭 | 验证组 names | 训练组关闭 | 训练组 names |
| --- | ---: | ---: | ---: | ---: |
| 0.14.1 | 0/5 | 5/5 | 0/5 | 5/5 |
| 0.35.0 | 0/5 | 5/5 | 0/5 | 5/5 |

- 验证组编号为 `00003`、`00012`、`00027`、`00029`、`00052`。训练组编号为 `00024`、`00097`、`00218`、`00237`、`00423`。
- 两组是同一批五个人名在不同句子中的录音，原测试已筛选难例。结果仅说明这批样本上能复现人名纠正，不能外推到新名字、总体字错率或真实麦克风表现。录音、权重、完整转写和本机配置未入库。
- 验证组 00003 另以中文单语言回放，两个版本均呈现关闭时错字、开启后正确、同时添加普通提示后仍正确、关闭后恢复原错字的顺序。
- 自动断句用同一条音频追加 1 秒静音，两个版本均有完整的两段最终结果和正常退出记录。客户端在 AHA 自动断句收到过语音且提交尾部静音时，仅对匹配该收尾请求 `event_id` 的 `input_audio_buffer_commit_no_speech` 结束等待。手动提交和其他错误仍按失败处理。

## 协议与界面

1. 开启 AHA 后，请求带 `x_aha=v1`，命名提示和普通文本分别发送，服务回显 `names`。不存在的名称返回 `invalid_request`，参数路径为 `session.audio.input.transcription.soft_prompt`。关闭 AHA 后同一份配置握手成功。离线测试还检查了官方地址和运行时覆盖不会发送该字段。
2. 使用引擎仓库的 AHA 客户端在同一连接依次发送基线、`names`、`names` 加冲突的首行选择器、显式 `null` 加首行选择器。结果符合专用字段优先、显式清除恢复基线的预期。aha-flow 保存设置不修改正在转写的会话，关闭此项时新连接直接省略字段。
3. 在 vLLM 0.35.0 上，Qt 界面实际点击“验证配置”，依次验证了 `names` 回显、未加载的 `unknown`、改回 `names` 后重试、关闭后普通握手。独立的本地 WebSocket 测试检查了没有音频消息、未回显时的提示、编辑与取消、脱敏、保留识别会话详情。

## 环境与复现

本次使用 NVIDIA A100 40 GiB，Qwen3-ASR-0.6B 和 CPU FireRed VAD。引擎源码树为 `c0e6c9151ef3ccbd6c642112a3abe1b47f0633d3`（对应 qwen-asr 提交 `dc822d9`）。vLLM 0.14.1 使用 Python 3.10、Torch 2.9.1、Transformers 4.57.6，0.35.0 使用 Python 3.12、Torch 2.14.0、Transformers 5.25.1。

| 本地材料 | SHA-256 |
| --- | --- |
| 0.6B 模型的 model.safetensors | `79d6cbd4c98c7bbffe9db2edac07f56cd6637d0d5944b27f6c2b8353840323ea` |
| prompts.safetensors，names 为 64 × 1024 的 F32 张量 | `93005c37545d1375398485d6655e56d96945bdace8fdbc4cf6f69319b8db90d0` |
| names-validation-00003.wav，4.72 秒 | `d19961c89592e399783320ffeb21ea8a80fc4143925a49f24b6959a5bcc8e173` |
| 含 validation.tsv、train.tsv 和录音的原始样本包 | `e11687c40804515d6209e27f32915dfdff218dcc44c76328c350890e706c11b6` |

在 qwen-asr 仓库选择相应版本的 Poetry 环境，指定空闲 GPU、模型和 VAD 目录。下例沿用本次模型参数，端口可调整。仅在隔离的测试网络启动。

```bash
poetry run python -m qwen_asr.commands.app serve --backend cuda \
  --model "$ASR_MODEL" --port 54781 --http-port 54782 \
  --max-model-len 1536 --max-num-batched-tokens 1536 --max-num-seqs 2 \
  --memory-utilization 0.35 --enforce-eager \
  --soft-prompt-file model-bin/2026-12-15/prompts.safetensors \
  --vad-model-path "$VAD_MODEL" --vad-device cpu
```

在 aha-flow 仓库构建后执行。界面测试要求模型名为 `qwen3-asr`，引擎加载了 `names` 并且未加载 `unknown`。仅显式设置 `AHA_FLOW_LIVE_AHA` 才运行，常规 CI 不需要 GPU 或麦克风。

```bash
cmake --preset debug
cmake --build --preset debug
engine=http://127.0.0.1:54782
QT_QPA_PLATFORM=offscreen AHA_FLOW_LIVE_AHA="$engine" \
  build/debug/tests/aha_ui_tests liveAhaSoftPrompt
```

以下 Linux 回放命令使用独立的临时配置目录。在本地设置 `WAV` 指向有权限使用的样本。依次替换为对应编号的 WAV 即可检查表中各组，仅比较最终文本。命令会在临时目录写入 PCM，结束后请按录音管理要求清理。

```bash
export XDG_CONFIG_HOME="$(mktemp -d)"
unset AHA_FLOW_API_KEY
mkdir -p "$XDG_CONFIG_HOME/aha-flow"
ffmpeg -v error -i "$WAV" -ar 24000 -ac 1 -f s16le "$XDG_CONFIG_HOME/sample.pcm"
for transcription in '{}' '{"soft_prompt":"names"}'; do
    options="{\"turn_detection\":null,\"transcription\":$transcription}"
    {
        printf '[engine]\nmodel=qwen3-asr\naha=true\n'
        printf 'realtimeOptions="@ByteArray(%s)"\n' "$(printf '%s' "$options" | sed 's/"/\\"/g')"
    } > "$XDG_CONFIG_HOME/aha-flow/aha-flow.conf"
    build/debug/bin/aha-flow --engine "$engine" --check-session &&
    build/debug/bin/aha-flow --engine "$engine" --no-cache --replay-pcm "$XDG_CONFIG_HOME/sample.pcm"
done
```

## vLLM 0.35.0 自动断句异常

两个新实例都复现了相同故障。先执行前述同连接的四步协议检查，再用带一秒尾静音的验证组 00003 做一次 AHA 自动断句探测，收到第一段完成事件后断开。随后用 aha-flow 对同一条录音执行四轮中文手动回放（关闭、开启、加文本、关闭），最后在新连接启用 `names`，省略 `turn_detection`，再次发送带尾静音的音频。

第二段触发引擎内 `src/qwen_asr/models/vllm/model.py:325` 的 `get_mrope_input_positions`，报 `KeyError: 'audio_feature_lengths'`，服务退出。aha-flow 保留第一段并返回 `transcription_failed` 和非零退出码。另起 0.35.0 实例，先跑 aha-flow 回放再做同连接检查时两项都完成了。0.14.1 的本次测试未见该异常。以上为复现条件和对照观察，根因未确认，未修改引擎代码。

## 2026-12-29 · R5 管理接口与 FireRedVAD 回显

在 qwen-asr `0f97568` 的临时实例上运行 Qt 客户端，验证了以下行为。

- 上传含中文和 URL 保留字符的标识，原标识替换，保留简介、清空详情，读取列表并核对元数据。
- 同一个 AHA WebSocket 会话同时发送软提示词和六项后处理参数，核对服务端回显。结束静音设为 40 帧。
- 卸载测试权重并重新读取列表，确认只剩初始记录。

临时实例使用 qwen-asr 的 HTTP 和 WebSocket 服务、真实的权重读写及测试用推理器。测试指定 FireRedVAD 类型以检查协议，不执行 GPU 推理。实际断句计算另由 `firered_vad` 对照引擎逐帧参考值检查，覆盖默认值和六个单参数示例。上面的人名命中率来自之前的语音回放。

### 隔离复现

先在 aha-flow 仓库内按 README 构建 debug 测试。下面的命令仅用于开发验证，要求本机已有 qwen-asr 的 Poetry 测试环境。它使用临时目录和随机本机端口，每次都创建一份独立的权重存储。请勿把写入测试指向共享实例。

```bash
export AHA_FLOW_TEST_BINARY="$PWD/build/debug/tests/aha_adapter_tests"
cd /workspace/opusi/qwen-asr
poetry run python -B -m unittest tests.integration.test_dynamic_prompts \
  tests.integration.test_realtime_websocket.RealtimeWebSocketTest.test_firered_post_processing_scope_and_stream_config
check_file=$(mktemp --suffix=.py)
cat > "$check_file" <<'PY'
import asyncio
import os
import unittest
from pathlib import Path
from urllib.parse import urlsplit

from tests.integration.test_dynamic_prompts import DynamicPromptTest, weights
from tests.integration.test_realtime_websocket import VadKind


class Check(DynamicPromptTest):
    async def test_qt(self):
        self.resources.vad_detector = VadKind.FIRERED
        path = Path(self.directory.name) / "test.safetensors"
        path.write_bytes(weights())
        proc = await asyncio.create_subprocess_exec(
            os.environ["AHA_FLOW_TEST_BINARY"], "isolatedEngine",
            env=dict(os.environ, AHA_FLOW_TEST_STORE_PORT=str(urlsplit(self.base).port),
                     AHA_FLOW_TEST_STORE_FILE=str(path)),
        )
        self.assertEqual(await asyncio.wait_for(proc.wait(), 20), 0)
        self.assertEqual(set(self.store.entries), {"initial"})


if __name__ == "__main__":
    unittest.main(defaultTest="Check.test_qt")
PY
PYTHONPATH="$PWD" poetry run python -B "$check_file"
```
