#!/usr/bin/env python3
"""Whistle Dictate CLI - Toggle-based local voice dictation for Hyprland/Wayland."""

from __future__ import annotations

import asyncio
import fcntl
import os
import signal
import sys
import threading
import time
from pathlib import Path

from .audio import Microphone
from .config import Config, load_config, PID_FILE, STATE_FILE
from .pill import show_listening, show_transcribing, hide_pill
from .transcriber import LocalTranscriber
from .typer import type_text


def notify(title: str, body: str, urgency: str = "low") -> None:
    """Send desktop notification (non-blocking)."""
    os.system(f'notify-send -u {urgency} -t 1500 "{title}" "{body}" &')


def write_state(state: str) -> None:
    """Write state file for Waybar/Quickshell hooks."""
    try:
        STATE_FILE.parent.mkdir(parents=True, exist_ok=True)
        STATE_FILE.write_text(state)
    except Exception:
        pass


def cleanup_pid() -> None:
    """Remove PID file."""
    try:
        PID_FILE.unlink(missing_ok=True)
    except Exception:
        pass


def acquire_lock() -> bool:
    """Try to acquire PID lock. Returns True if we got it, False if already running."""
    try:
        PID_FILE.parent.mkdir(parents=True, exist_ok=True)
        with open(PID_FILE, "w") as f:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            f.write(str(os.getpid()))
            f.flush()
        return True
    except BlockingIOError:
        return False
    except Exception:
        return False


def release_lock() -> None:
    """Release PID lock."""
    cleanup_pid()


def send_signal_to_existing() -> bool:
    """Send SIGINT to existing process if running. Returns True if signaled."""
    if not PID_FILE.exists():
        return False
    try:
        pid = int(PID_FILE.read_text().strip())
        os.kill(pid, signal.SIGINT)
        return True
    except (ProcessLookupError, ValueError, PermissionError):
        cleanup_pid()
        return False


class DictationDaemon:
    """Main dictation daemon handling toggle logic."""

    def __init__(self):
        self.config = load_config()
        self.transcriber = LocalTranscriber(self.config)
        self.mic = Microphone(self.config)
        self._running = False
        self._loop: asyncio.AbstractEventLoop | None = None
        self._record_task: asyncio.Task | None = None

    async def record_loop(self) -> None:
        """Continuously read audio chunks."""
        try:
            async for chunk in self.mic.read_chunks():
                if not self._running:
                    break
                self.transcriber.add_chunk(chunk)
        except asyncio.CancelledError:
            pass
        except Exception as e:
            print(f"Record loop error: {e}")

    async def start_recording(self) -> None:
        """Start recording audio."""
        self.transcriber.start()
        await self.mic.start()
        self._running = True
        write_state("listening")
        show_listening()
        notify("🎙️ Whistle", "Listening...")
        self._record_task = asyncio.create_task(self.record_loop())

    async def stop_and_transcribe(self) -> str:
        """Stop recording and transcribe."""
        self._running = False
        write_state("transcribing")
        show_transcribing()
        notify("🎙️ Whistle", "Transcribing...")
        await self.mic.stop()
        if self._record_task:
            self._record_task.cancel()
            try:
                await self._record_task
            except asyncio.CancelledError:
                pass
        text = self.transcriber.stop()
        return text

    def run(self) -> None:
        """Main run loop - handles toggle via SIGINT."""
        def sigint_handler(signum, frame):
            if self._running:
                asyncio.run_coroutine_threadsafe(self._stop_and_type(), self._loop)

        signal.signal(signal.SIGINT, sigint_handler)
        signal.signal(signal.SIGTERM, sigint_handler)

        self._loop = asyncio.new_event_loop()
        asyncio.set_event_loop(self._loop)
        self._loop.run_until_complete(self.start_recording())

        def timeout_stop():
            time.sleep(self.config.max_duration)
            if self._running:
                asyncio.run_coroutine_threadsafe(self._stop_and_type(), self._loop)

        threading.Thread(target=timeout_stop, daemon=True).start()

        try:
            self._loop.run_forever()
        except KeyboardInterrupt:
            pass
        finally:
            self._loop.close()

    async def _stop_and_type(self) -> None:
        """Stop recording, transcribe, and type result."""
        text = await self.stop_and_transcribe()
        if text:
            type_text(text, self.config.type_threshold)
        write_state("idle")
        hide_pill()
        notify("🎙️ Whistle", "Done")
        release_lock()
        if self._loop:
            self._loop.call_soon_threadsafe(self._loop.stop)


def main() -> int:
    """Main entry point - toggle behavior."""
    if send_signal_to_existing():
        return 0

    if not acquire_lock():
        print("Another instance is running")
        return 1

    daemon = DictationDaemon()
    try:
        daemon.run()
    except Exception as e:
        print(f"Daemon error: {e}")
        release_lock()
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())