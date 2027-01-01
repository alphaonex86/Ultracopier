#!/usr/bin/env python3
"""Paths of this machine (toolchains, logs): never in the repo, only in the private test config."""
from __future__ import annotations
import configparser, os


def config_path() -> str:
    """~/.config/ultracopier-spec-test.ini (honors $XDG_CONFIG_HOME): outside the repo, cannot be committed."""
    base = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
    return os.path.join(base, "ultracopier-spec-test.ini")


def tool_path(key: str, env: str) -> str:
    """$env, else [tools] key of the private config, else '' (the caller skips or fails with a message)."""
    cp = configparser.ConfigParser()
    cp.read([config_path()])
    return os.environ.get(env) or cp.get("tools", key, fallback="").strip()


MXE_USR = tool_path("mxe_usr", "UC_MXE_USR")
