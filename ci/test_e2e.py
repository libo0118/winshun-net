#!/usr/bin/env python3
"""Real JSON-RPC 2.0 & dual-subprocess end-to-end test driver for NetPlugin.exe and EasyTierWorker.exe."""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path
from typing import Any

REQUIRED_RUNTIME_FILES = (
    "mihomo.exe",
    "easytier_ffi.dll",
    "wintun.dll",
    "Packet.dll",
    "WinDivert64.sys",
)

BAD_STDERR_TOKENS = (
    "qml",
    "typeerror",
    "referenceerror",
    "[crit]",
    "[fatal]",
    "[warn]",
    "component is not ready",
    "invalid property assignment",
    "failed to load",
    "cannot assign",
    "unable to assign",
)

IGNORED_OFFSCREEN_STDERR = (
    "qfontdatabase: cannot find font directory",
    "note that qt no longer ships fonts",
    "this plugin does not support raise()",
    "this plugin does not support propagatesizehints()",
)


class JsonRpcHarness:
    def __init__(self, exe_path: Path, qt_dir: Path, plugin_dir: Path, data_dir: Path) -> None:
        env = os.environ.copy()
        exe_dir = str(exe_path.parent)
        qt_bin = str(qt_dir / "bin")
        env["PATH"] = exe_dir + os.pathsep + qt_bin + os.pathsep + env.get("PATH", "")
        env["QT_PLUGIN_PATH"] = str(qt_dir / "plugins")
        env["QML_IMPORT_PATH"] = str(qt_dir / "qml")
        env["WS_QT_DIR"] = str(qt_dir)
        env["WS_QT_QML_DIR"] = str(qt_dir / "qml")
        env["QT_QUICK_CONTROLS_STYLE"] = "Basic"
        env["QT_QPA_PLATFORM"] = "offscreen"
        env["WS_PLUGIN_DIR"] = str(plugin_dir)
        env["WS_DATA_DIR"] = str(data_dir)
        env["EASYTIER_FFI_DLL_DIR"] = exe_dir

        self.proc = subprocess.Popen(
            [str(exe_path)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            cwd=str(plugin_dir),
            env=env,
        )
        self._stdin_lock = threading.Lock()
        self._cv = threading.Condition()
        self._next_id = 1
        self.responses: dict[Any, dict[str, Any]] = {}
        self.events: list[dict[str, Any]] = []
        self.stdout_errors: list[str] = []
        self.stderr_lines: list[str] = []
        self.eof = False

        self._out_thread = threading.Thread(target=self._read_stdout, daemon=True)
        self._err_thread = threading.Thread(target=self._read_stderr, daemon=True)
        self._out_thread.start()
        self._err_thread.start()

    def _send_raw(self, payload: dict[str, Any]) -> None:
        assert self.proc.stdin is not None
        raw = (json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8")
        with self._stdin_lock:
            self.proc.stdin.write(raw)
            self.proc.stdin.flush()

    def _handle_incoming(self, msg: dict[str, Any]) -> None:
        method = msg.get("method")
        if method == "winshun/tool" and "id" in msg and msg["id"] is not None:
            self._send_raw({"jsonrpc": "2.0", "id": msg["id"], "result": {"ok": True}})

        with self._cv:
            if not method and "id" in msg:
                self.responses[msg["id"]] = msg
            else:
                self.events.append(msg)
            self._cv.notify_all()

    def _read_stdout(self) -> None:
        assert self.proc.stdout is not None
        while True:
            raw = self.proc.stdout.readline()
            if not raw:
                break
            if raw.startswith(b"\xef\xbb\xbf"):
                self.stdout_errors.append(f"UTF-8 BOM detected on stdout: {raw[:32]!r}")
                continue
            try:
                text = raw.decode("utf-8").strip()
            except UnicodeDecodeError as exc:
                self.stdout_errors.append(f"Invalid UTF-8 on stdout: {exc} ({raw!r})")
                continue
            if not text:
                continue
            try:
                obj = json.loads(text)
            except json.JSONDecodeError as exc:
                self.stdout_errors.append(f"Non-JSON line on stdout: {text!r} ({exc})")
                continue
            if not isinstance(obj, dict):
                self.stdout_errors.append(f"Non-object JSON on stdout: {text!r}")
                continue
            self._handle_incoming(obj)
        with self._cv:
            self.eof = True
            self._cv.notify_all()

    def _read_stderr(self) -> None:
        assert self.proc.stderr is not None
        for raw in self.proc.stderr:
            self.stderr_lines.append(raw.decode("utf-8", errors="replace").rstrip())

    def notify(self, method: str, params: dict[str, Any] | None = None) -> None:
        self._send_raw({"jsonrpc": "2.0", "method": method, "params": params or {}})

    def request(self, method: str, params: dict[str, Any] | None = None, timeout: float = 5.0) -> Any:
        req_id = self._next_id
        self._next_id += 1
        self._send_raw({"jsonrpc": "2.0", "id": req_id, "method": method, "params": params or {}})
        deadline = time.monotonic() + timeout
        with self._cv:
            while req_id not in self.responses:
                if self.eof:
                    raise AssertionError(f"Process closed stdout before replying to {method}")
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError(f"Timed out waiting for response to {method}")
                self._cv.wait(remaining)
            msg = self.responses.pop(req_id)
        if "error" in msg:
            raise AssertionError(f"RPC {method} returned error: {msg['error']}")
        return msg.get("result")


def ensure_runtime_files(
    exe_dir: Path,
    mihomo_dir: Path | None,
    ffi_dir: Path | None,
) -> None:
    if mihomo_dir is not None:
        src = mihomo_dir / "mihomo.exe"
        dst = exe_dir / "mihomo.exe"
        if src.is_file() and not dst.is_file():
            shutil.copy2(src, dst)
    if ffi_dir is not None:
        for name in ("easytier_ffi.dll", "wintun.dll", "Packet.dll", "WinDivert64.sys"):
            src = ffi_dir / name
            dst = exe_dir / name
            if src.is_file() and not dst.is_file():
                shutil.copy2(src, dst)
    missing = [
        name for name in REQUIRED_RUNTIME_FILES
        if not (exe_dir / name).is_file() or (exe_dir / name).stat().st_size <= 0
    ]
    if missing:
        raise FileNotFoundError(
            f"Missing required Mihomo/EasyTier runtime files in {exe_dir}: {missing}"
        )


def verify_mihomo_binary(exe_dir: Path) -> None:
    mihomo_exe = exe_dir / "mihomo.exe"
    proc = subprocess.run(
        [str(mihomo_exe), "-v"],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=10.0,
    )
    combined = (proc.stdout + "\n" + proc.stderr).strip()
    assert proc.returncode == 0, f"mihomo.exe -v failed ({proc.returncode}): {combined}"
    assert "mihomo" in combined.lower(), f"Unexpected mihomo.exe -v output: {combined}"
    first_line = combined.splitlines()[0] if combined else ""
    print(f"[OK] mihomo.exe -v -> {first_line}")


def verify_easytier_worker(worker_exe: Path, exe_dir: Path, qt_dir: Path) -> None:
    if not worker_exe.is_file() or worker_exe.stat().st_size <= 0:
        raise FileNotFoundError(f"EasyTierWorker.exe not found or empty: {worker_exe}")

    env = os.environ.copy()
    env["PATH"] = str(exe_dir) + os.pathsep + str(qt_dir / "bin") + os.pathsep + env.get("PATH", "")

    proc = subprocess.Popen(
        [str(worker_exe)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        cwd=str(exe_dir),
        env=env,
    )
    try:
        assert proc.stdin is not None and proc.stdout is not None

        def rpc(req_id: int, cmd: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
            line = (json.dumps({"id": req_id, "cmd": cmd, "params": params or {}}) + "\n").encode("utf-8")
            proc.stdin.write(line)
            proc.stdin.flush()
            raw = proc.stdout.readline()
            assert raw, f"EasyTierWorker closed stdout before replying to {cmd}"
            obj = json.loads(raw.decode("utf-8"))
            assert obj.get("id") == req_id, obj
            assert obj.get("ok") is True, f"EasyTierWorker {cmd} failed: {obj}"
            return obj

        ping_res = rpc(1, "ping")
        shut_res = rpc(2, "shutdown")
        exit_code = proc.wait(timeout=5.0)
        assert exit_code == 0, f"EasyTierWorker exited with code {exit_code}"
        print(f"[OK] EasyTierWorker.exe ping/shutdown -> {ping_res.get('data', {})} / {shut_res.get('ok')}")
    except Exception:
        if proc.stderr is not None:
            err_txt = proc.stderr.read().decode("utf-8", errors="replace")
            if err_txt.strip():
                print(f"--- EasyTierWorker stderr ---\n{err_txt}", file=sys.stderr)
        raise
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait(timeout=3.0)


def write_smoke_data(data_dir: Path) -> None:
    scene_payload = {
        "enabled": False,
        "autoSyncMeshRoutes": True,
        "globalOverride": "standby",
        "l2RelayMode": "tun",
        "probeTimeoutMs": 500,
        "debounceMs": 1500,
    }
    (data_dir / "scene.json").write_text(
        json.dumps(scene_payload, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )

    adaptive_payload = {
        "enabled": False,
        "l2Action": "standby",
        "l3TunEnabled": False,
        "l3SystemProxy": False,
        "flushDnsOnSwitch": False,
        "easytierCoexist": True,
    }
    (data_dir / "adaptive.json").write_text(
        json.dumps(adaptive_payload, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )

    networks_payload = {
        "version": 1,
        "networks": [
            {
                "id": "et-ci-smoke",
                "instanceName": "et-ci-smoke",
                "name": "et-ci-smoke",
                "networkName": "et-ci-smoke",
                "networkSecret": "",
                "hostname": "et-ci-smoke",
                "ipv4": "10.126.126.2",
                "dhcp": False,
                "noTun": True,
                "enableIpv6": False,
                "listeners": [],
                "peers": [],
                "proxyCidrs": [],
                "desiredEnabled": False,
                "useRawToml": False,
            }
        ],
    }
    (data_dir / "networks.json").write_text(
        json.dumps(networks_payload, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )


def run_e2e(
    exe_path: Path,
    worker_path: Path,
    qt_dir: Path,
    repo_root: Path,
    mihomo_dir: Path | None = None,
    ffi_dir: Path | None = None,
) -> None:
    if not exe_path.is_file():
        raise FileNotFoundError(f"Executable not found: {exe_path}")
    ensure_runtime_files(exe_path.parent, mihomo_dir, ffi_dir)
    verify_mihomo_binary(exe_path.parent)
    verify_easytier_worker(worker_path, exe_path.parent, qt_dir)

    with tempfile.TemporaryDirectory(prefix="net-e2e-") as tmp:
        data_dir = Path(tmp) / "data"
        data_dir.mkdir(parents=True, exist_ok=True)
        write_smoke_data(data_dir)

        harness = JsonRpcHarness(exe_path, qt_dir, repo_root, data_dir)
        try:
            init_res = harness.request("initialize", {
                "protocol": 1,
                "protocolVersion": "1",
                "winshun": "0.25.0",
                "pluginDir": str(repo_root),
                "dataDir": str(data_dir),
                "locale": "zh",
                "theme": "dark",
                "appearance": {"locale": "zh", "theme": "dark", "corners": "round"},
                "settings": {
                    "autoStartAdaptive": False,
                    "autoStartSaved": False,
                    "autoSyncMeshRoutes": True,
                },
            })
            assert isinstance(init_res, dict) and init_res.get("protocol") == 1, init_res

            # Test all 3 registered commands: net, px, et
            q_net = harness.request("query", {
                "queryId": 1,
                "command": "net",
                "trigger": "keyword",
                "keyword": "net",
                "text": "",
                "raw": "net ",
                "limit": 30,
            })
            assert isinstance(q_net.get("items"), list) and len(q_net["items"]) >= 1, q_net

            q_px = harness.request("query", {
                "queryId": 2,
                "command": "px",
                "trigger": "keyword",
                "keyword": "px",
                "text": "rule",
                "raw": "px rule",
                "limit": 30,
            })
            px_items = q_px.get("items", [])
            assert isinstance(px_items, list) and len(px_items) >= 1, q_px
            px_dump = json.dumps(px_items, ensure_ascii=False).lower()
            assert "rule" in px_dump or "规则" in px_dump, f"Expected rule mode in px query: {px_items}"

            q_et = harness.request("query", {
                "queryId": 3,
                "command": "et",
                "trigger": "keyword",
                "keyword": "et",
                "text": "et-ci-smoke",
                "raw": "et et-ci-smoke",
                "limit": 30,
            })
            et_items = q_et.get("items", [])
            assert isinstance(et_items, list) and any(
                "et-ci-smoke" in json.dumps(it, ensure_ascii=False).lower() for it in et_items
            ), f"Expected 'et-ci-smoke' in et query: {et_items}"

            tray = harness.request("trayMenu", {})
            tray_items = tray.get("items", [])
            assert isinstance(tray_items, list) and len(tray_items) >= 1, tray

            settings_res = harness.request("showSettings", {})
            assert settings_res == {}, f"Expected {{}} from showSettings, got {settings_res}"
            time.sleep(1.0)
            assert harness.proc.poll() is None, (
                f"Process crashed/exited after showSettings (returncode={harness.proc.returncode})"
            )

            harness.notify("appearance", {
                "locale": "zh",
                "theme": "dark",
                "corners": "round",
                "nativeLook": {"dark": True, "rounded": True, "cardRadius": 20, "controlRadius": 10},
            })
            harness.notify("appearance", {
                "locale": "en",
                "theme": "light",
                "corners": "square",
                "nativeLook": {"dark": False, "rounded": False, "cardRadius": 0, "controlRadius": 4},
            })
            alive = harness.request("query", {
                "queryId": 4,
                "command": "net",
                "trigger": "keyword",
                "keyword": "net",
                "text": "",
                "raw": "net ",
                "limit": 20,
            })
            assert len(alive.get("items", [])) >= 1, alive

            show_env = os.environ.copy()
            show_env["PATH"] = str(exe_path.parent) + os.pathsep + str(qt_dir / "bin") + os.pathsep + show_env.get("PATH", "")
            subprocess.run(
                [str(exe_path), "--show", f"--data-dir={data_dir}"],
                env=show_env,
                check=True,
                timeout=5.0,
            )
            trigger_file = data_dir / "open.trigger"
            consumed = False
            deadline = time.monotonic() + 2.0
            while time.monotonic() < deadline:
                if not trigger_file.exists():
                    consumed = True
                    break
                time.sleep(0.05)
            assert consumed, f"Expected running plugin to consume {trigger_file}"
            assert harness.proc.poll() is None, (
                f"Process crashed/exited after --show trigger (returncode={harness.proc.returncode})"
            )

            shut_res = harness.request("shutdown", {}, timeout=5.0)
            assert shut_res == {}, f"Expected {{}} from shutdown, got {shut_res}"
            exit_code = harness.proc.wait(timeout=5.0)
            assert exit_code == 0, f"Expected exit code 0, got {exit_code}"
            assert not harness.stdout_errors, f"Stdout protocol violations: {harness.stdout_errors}"
            bad_stderr = [
                ln for ln in harness.stderr_lines
                if not any(ign in ln.lower() for ign in IGNORED_OFFSCREEN_STDERR)
                and any(tok in ln.lower() for tok in BAD_STDERR_TOKENS)
            ]
            assert not bad_stderr, f"QML or error output detected on stderr: {bad_stderr}"
            print("[OK] E2E JSON-RPC & dual-subprocess test suite passed")
        except Exception:
            if harness.stderr_lines:
                print("--- NetPlugin stderr ---", file=sys.stderr)
                for line in harness.stderr_lines:
                    print(line, file=sys.stderr)
            raise
        finally:
            if harness.proc.poll() is None:
                harness.proc.kill()
                harness.proc.wait(timeout=3.0)


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Run E2E JSON-RPC test against NetPlugin.exe and EasyTierWorker.exe")
    parser.add_argument("--exe", required=True, help="Path to NetPlugin.exe")
    parser.add_argument("--worker", default="", help="Path to EasyTierWorker.exe (default: beside --exe)")
    parser.add_argument("--qt-dir", required=True, help="Path to Qt 6.12.0 MSVC2022 64-bit prefix")
    parser.add_argument("--mihomo-dir", default="", help="Optional directory containing mihomo.exe")
    parser.add_argument("--ffi-dir", default="", help="Optional directory containing EasyTier FFI/driver files")
    args = parser.parse_args()
    exe_path = Path(args.exe).resolve()
    worker_path = Path(args.worker).resolve() if args.worker else (exe_path.parent / "EasyTierWorker.exe")
    mihomo_dir = Path(args.mihomo_dir).resolve() if args.mihomo_dir else None
    ffi_dir = Path(args.ffi_dir).resolve() if args.ffi_dir else None
    run_e2e(exe_path, worker_path, Path(args.qt_dir).resolve(), repo_root, mihomo_dir=mihomo_dir, ffi_dir=ffi_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
