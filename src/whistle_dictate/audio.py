"""Local audio capture using sounddevice (PipeWire compatible)."""

from __future__ import annotations

import asyncio
import queue
from typing import AsyncIterator, Optional

import numpy as np
import sounddevice as sd

from .config import Config


class Microphone:
    """Records microphone audio at 16kHz mono via sounddevice."""

    def __init__(self, config: Config):
        self.config = config
        self._stream: Optional[sd.InputStream] = None
        self._queue: queue.Queue[bytes] = queue.Queue()
        self._running = False

    def _callback(self, indata: np.ndarray, frames: int, time_info, status) -> None:
        if status:
            print(f"Audio status: {status}")
        if self._running:
            self._queue.put(indata.tobytes())

    async def start(self) -> None:
        """Start the audio input stream."""
        self._running = True
        self._stream = sd.InputStream(
            samplerate=self.config.sample_rate,
            channels=1,
            dtype="int16",
            callback=self._callback,
            blocksize=self.config.chunk_samples,
        )
        self._stream.start()

    async def read_chunks(self) -> AsyncIterator[bytes]:
        """Yield audio chunks as they arrive."""
        loop = asyncio.get_event_loop()

        def _get_chunk():
            try:
                return self._queue.get(True, 0.1)
            except queue.Empty:
                return None

        while self._running:
            try:
                chunk = await loop.run_in_executor(None, _get_chunk)
                if chunk is None:
                    continue
                yield chunk
            except asyncio.CancelledError:
                break

    async def stop(self) -> None:
        """Stop the audio input stream."""
        self._running = False
        if self._stream:
            self._stream.stop()
            self._stream.close()
            self._stream = None
        while not self._queue.empty():
            try:
                self._queue.get_nowait()
            except queue.Empty:
                break