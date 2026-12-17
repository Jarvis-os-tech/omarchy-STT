"""Local transcription using Cactus Compute's Whistle model."""

from __future__ import annotations

import os
import re
import tempfile
import wave
from pathlib import Path

import numpy as np
import scipy.io.wavfile as wavfile

# Disable Cactus telemetry
os.environ["CACTUS_TELEMETRY"] = "0"

import cactus
from .config import Config


COMMON_SILENCE_HALLUCINATIONS = {
    "thank you",
    "thanks for watching",
    "thank you for watching",
    "you",
    "bye",
    "subtitles by",
    "please subscribe",
    "subscribe",
    "watching",
    "amara org",
    "thank you very much",
}


def pcm_to_wav(pcm_bytes: bytes, sample_rate: int = 16000) -> bytes:
    """Convert raw 16-bit mono PCM into standard WAV format in memory."""
    import io
    import struct

    num_samples = len(pcm_bytes) // 2
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(pcm_bytes)
    return buf.getvalue()


def get_audio_energy(pcm: bytes) -> float:
    """Compute average absolute amplitude of PCM samples."""
    if not pcm:
        return 0.0
    samples = np.frombuffer(pcm, dtype=np.int16).astype(np.float32)
    return float(np.mean(np.abs(samples)))


def has_audio_energy(pcm: bytes, threshold: float = 2.0) -> bool:
    """Check if audio has detectable sound energy."""
    return get_audio_energy(pcm) >= threshold


class LocalTranscriber:
    """Records microphone audio and transcribes via local Whistle model."""

    def __init__(self, config: Config):
        self.config = config
        self._pcm_buffer = bytearray()
        self._running = False

    def start(self) -> None:
        """Initialize for recording."""
        self._running = True
        self._pcm_buffer.clear()

    def add_chunk(self, chunk: bytes) -> None:
        """Add audio chunk to buffer."""
        if self._running:
            self._pcm_buffer.extend(chunk)

    def stop(self) -> str:
        """Stop recording, convert to WAV, and transcribe locally."""
        self._running = False

        pcm_data = bytes(self._pcm_buffer)
        if not pcm_data or len(pcm_data) < 1600 or not has_audio_energy(pcm_data, 2.0):
            return ""

        energy = get_audio_energy(pcm_data)

        # Write to temp WAV file for cactus.transcribe
        with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f:
            wav_path = f.name

        try:
            # Convert int16 to float32 [-1, 1] for scipy
            audio_float = np.frombuffer(pcm_data, dtype=np.int16).astype(np.float32) / 32768.0
            wavfile.write(wav_path, self.config.sample_rate, audio_float)

            # Transcribe with Whistle
            result = cactus.transcribe(
                wav_path,
                language="en",
                keywords=self.config.keywords,
            )
            text = result.get("text", "").strip()

            # Clean up
            cleaned = re.sub(r"[\r\n\v\f]+", " ", text).strip()
            cleaned = re.sub(r" +", " ", cleaned)

            # Suppress if only punctuation
            if not re.search(r"\w", cleaned):
                return ""

            # Check against silence hallucinations
            norm = re.sub(r"[^\w\s]", "", cleaned).strip().lower()
            if energy < 15.0 and (norm in COMMON_SILENCE_HALLUCINATIONS or not norm):
                return ""

            return cleaned

        except Exception as e:
            print(f"Transcription error: {e}")
            return ""
        finally:
            Path(wav_path).unlink(missing_ok=True)