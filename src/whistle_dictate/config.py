"""Configuration for Whistle Dictate (local CPU-only STT)."""

from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path

# Local Whistle model settings
DEFAULT_SAMPLE_RATE = 16000
DEFAULT_CHUNK_MS = 100
MAX_RECORDING_SECONDS = 30

CONFIG_DIR = Path.home() / ".config" / "whistle-dictate"
RUNTIME_DIR = Path(f"/run/user/{os.getuid()}/whistle-dictate")
PID_FILE = RUNTIME_DIR / "whistle_dictate.pid"
STATE_FILE = RUNTIME_DIR / "whistle_state"
LOG_FILE = Path.home() / ".local" / "state" / "whistle-dictate" / "dictate.log"

# Developer keywords for Whistle keyword biasing
DEFAULT_KEYWORDS = [
    "Hyprland", "Quickshell", "Omarchy", "Jarvis", "Wayland",
    "GitHub", "API", "Python", "TypeScript", "Linux",
    "Docker", "Kubernetes", "Terraform", "Ansible",
    "Neovim", "VSCode", "JavaScript", "Rust", "Go",
    "C++", "CMake", "Makefile", "systemd", "systemctl",
    "journalctl", "pipewire", "wireplumber", "pulseaudio",
    "wtype", "wl-copy", "wl-paste", "hyprctl",
]


@dataclass
class Config:
    sample_rate: int = DEFAULT_SAMPLE_RATE
    chunk_ms: int = DEFAULT_CHUNK_MS
    max_duration: int = MAX_RECORDING_SECONDS
    keywords: list[str] | None = None
    type_threshold: int = 150  # chars: wtype direct if shorter, else clipboard

    def __post_init__(self):
        if self.keywords is None:
            self.keywords = DEFAULT_KEYWORDS

    @property
    def chunk_samples(self) -> int:
        return int(self.sample_rate * (self.chunk_ms / 1000.0))


def load_config() -> Config:
    """Load configuration - currently uses defaults, can be extended for config file."""
    return Config()