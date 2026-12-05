"""The git hooks in tools/hooks, run as git runs them: with sh, from the top of the repository.

The pre-commit hook is given a throwaway index and object folder (GIT_INDEX_FILE,
GIT_OBJECT_DIRECTORY), so nothing is staged or written in the repository under test.
"""
import os
import shutil
import subprocess
from pathlib import Path

import pytest

from conftest import ROOT

GHP = "ghp_" + "a" * 36  # built by concatenation: this file never holds a literal token


def _sh() -> str | None:
    found = shutil.which("sh")
    if found:
        return found
    try:  # Git for Windows keeps sh next to git, not on PATH
        exec_path = subprocess.run(["git", "--exec-path"], capture_output=True, text=True).stdout.strip()
    except OSError:
        return None
    for up in Path(exec_path).parents:
        for rel in ("bin/sh.exe", "usr/bin/sh.exe"):
            if (up / rel).is_file():
                return str(up / rel)
    return None


SH = _sh()
pytestmark = pytest.mark.skipif(SH is None or shutil.which("uv") is None, reason="needs sh and uv")


# The commit identity the hooks see: a noreply address, so the tests do not depend on (or read)
# the machine's own git configuration, and work on CI where none is set.
NOREPLY = {"GIT_AUTHOR_NAME": "Test", "GIT_AUTHOR_EMAIL": "1+test@users.noreply.github.com",
           "GIT_COMMITTER_NAME": "Test", "GIT_COMMITTER_EMAIL": "1+test@users.noreply.github.com"}


def hook(name: str, *args: str, env: dict | None = None) -> subprocess.CompletedProcess:
    return subprocess.run([SH, f"tools/hooks/{name}", *args], cwd=ROOT, capture_output=True,
                          text=True, encoding="utf-8", errors="replace",
                          env={**os.environ, **NOREPLY, **(env or {})})


def test_commit_msg_hook_blocks_a_message_with_a_secret(tmp_path):
    msg = tmp_path / "COMMIT_EDITMSG"
    msg.write_text(f"fix: something\n\ntoken {GHP}\n", "utf-8")
    r = hook("commit-msg", str(msg))
    assert r.returncode == 1
    assert "github-token" in r.stdout and "the commit was not made" in r.stderr
    assert GHP not in r.stdout + r.stderr


def test_commit_msg_hook_passes_an_ordinary_message(tmp_path):
    msg = tmp_path / "COMMIT_EDITMSG"
    msg.write_text("fix: something\n\nCo-Authored-By: Claude <noreply@anthropic.com>\n", "utf-8")
    r = hook("commit-msg", str(msg))
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize("var", ["GIT_AUTHOR_EMAIL", "GIT_COMMITTER_EMAIL"])
def test_commit_msg_hook_blocks_a_private_commit_email(tmp_path, var):
    # Every commit publishes its author and committer email (issue 113).
    msg = tmp_path / "COMMIT_EDITMSG"
    msg.write_text("fix: something\n", "utf-8")
    private = "someone" + "@" + "gmail.com"
    r = hook("commit-msg", str(msg), env={var: private})
    assert r.returncode == 1
    assert "private-email" in r.stdout and "not a noreply address" in r.stdout
    assert private not in r.stdout + r.stderr


def test_commit_msg_hook_blocks_when_the_message_cannot_be_read(tmp_path):
    assert hook("commit-msg", str(tmp_path / "missing")).returncode == 1


def _throwaway_index(tmp_path) -> dict:
    """Environment for git with a copy of HEAD's index and its own object folder."""
    objects = subprocess.run(["git", "rev-parse", "--path-format=absolute", "--git-path", "objects"],
                             cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
    (tmp_path / "objects").mkdir()
    env = {"GIT_INDEX_FILE": str(tmp_path / "index"),
           "GIT_OBJECT_DIRECTORY": str(tmp_path / "objects"),
           "GIT_ALTERNATE_OBJECT_DIRECTORIES": objects}
    subprocess.run(["git", "read-tree", "HEAD"], cwd=ROOT, check=True, env={**os.environ, **env})
    return env


def test_pre_commit_hook_blocks_a_staged_secret(tmp_path):
    env = _throwaway_index(tmp_path)
    full = {**os.environ, **env}
    blob = subprocess.run(["git", "hash-object", "-w", "--stdin"], cwd=ROOT, input=f"token {GHP}\n",
                          capture_output=True, text=True, check=True, env=full).stdout.strip()
    subprocess.run(["git", "update-index", "--add", "--cacheinfo", f"100644,{blob},docs/hook-test-leak.md"],
                   cwd=ROOT, check=True, env=full)
    r = hook("pre-commit", env=env)
    assert r.returncode == 1
    assert "docs/hook-test-leak.md" in r.stdout and "github-token" in r.stdout
    assert GHP not in r.stdout + r.stderr


def test_pre_commit_hook_passes_with_nothing_staged(tmp_path):
    r = hook("pre-commit", env=_throwaway_index(tmp_path))
    assert r.returncode == 0, r.stdout + r.stderr
