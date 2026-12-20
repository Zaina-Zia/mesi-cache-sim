"""Run the existing CLI and keep every invocation's artifacts isolated."""

import re
import shutil
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class Workload:
    name: str
    label: str
    description: str
    cores: int
    addresses: tuple[str, ...]


WORKLOADS = (
    Workload("private_data", "T1 · Private data", "Read, write and reread private lines. Watch a MESI Exclusive line become Modified on its first store.", 2, ("0x1000", "0x2000")),
    Workload("read_sharing", "T2 · Read sharing", "Two readers access the same word at different times, exercising the cache supplier policy.", 2, ("0x100",)),
    Workload("shared_counter", "T3 · Atomic shared counter", "Two cores perform 100 atomic increments each on the same word.", 2, ("0x100",)),
    Workload("producer_consumer", "T4 · Producer–consumer", "Follow the flag at 0x410 or the data line at 0x300. The consumer waits on the flag before loading data.", 2, ("0x410", "0x300")),
    Workload("eviction_writeback", "T5 · Dirty eviction", "Two addresses collide in one direct-mapped index, forcing dirty writebacks. Core 1 is idle.", 2, ("0x100", "0x200")),
    Workload("upgrade_race", "T6 · Upgrade race", "Both cores compete to write a Shared line at cycle 100. Inspect the resulting grants and ownership changes.", 2, ("0x100",)),
    Workload("false_sharing", "T7 · False sharing", "Two cores repeatedly write different words on one cache line.", 2, ("0x500", "0x504")),
    Workload("false_sharing_padded", "T7 · False sharing, padded", "Padding moves the second writer's word onto a separate cache line.", 2, ("0x500", "0x510")),
    Workload("counter_nonatomic", "T8 · Non-atomic counter", "Each increment issues a separate load and store, allowing interleaved updates to be lost.", 2, ("0x100",)),
    Workload("shared_counter_4c", "T3 · Atomic shared counter (4 cores)", "Four cores perform 100 atomic increments each on the same word.", 4, ("0x100",)),
    Workload("false_sharing_4c", "T7 · False sharing (4 cores)", "Four writers update four distinct words on the same line.", 4, ("0x500", "0x504", "0x508", "0x50C")),
)


@dataclass(frozen=True)
class Run:
    directory: Path
    returncode: int | None
    stdout: str
    stderr: str
    command: tuple[str, ...]

    @property
    def csv(self):
        return self.directory / "stats.csv"

    @property
    def vcd(self):
        return self.directory / "wave.vcd"

    @property
    def log(self):
        return self.directory / "console.log"

    @property
    def passed(self):
        return self.returncode == 0

    @property
    def expected_violation(self):
        return self.returncode == 1 and all(marker in self.stderr for marker in (
            "WARNING: --inject-bug", "CHECKER FAILURE: Inv1: two caches hold the line in M",
            "addr=0x0100", "c0=M c1=M",
        ))


def find_executable(build: Path = ROOT / "build") -> Path:
    for folder in (build / "Debug", build, build / "Release", build / "RelWithDebInfo", build / "MinSizeRel"):
        for name in ("mesi_sim.exe", "mesi_sim"):
            path = folder / name
            if path.is_file():
                return path.resolve()
    raise FileNotFoundError(f"Simulator executable missing under {build}. Build the CMake project first.")


def parse_address(text: str) -> int:
    text = text.strip()
    if re.fullmatch(r"0[xX][0-9a-fA-F]{1,4}", text):
        return int(text, 16)
    if re.fullmatch(r"[0-9]+", text) and len(text.lstrip("0")) <= 5 and int(text.lstrip("0") or "0") <= 65535:
        return int(text.lstrip("0") or "0")
    raise ValueError("Enter a tracked address between 0x0000 and 0xFFFF in hexadecimal or decimal.")


def validate_trace(text: str, core: int) -> None:
    for number, line in enumerate(text.splitlines(), 1):
        fields = line.split("#", 1)[0].split()
        if not fields:
            continue
        prefix = f"Core {core}, line {number}"
        if len(fields) != 4:
            raise ValueError(f"{prefix} needs four fields: cycle OP hex-address value-or--.")
        cycle, op, address, value = fields
        if not re.fullmatch(r"[0-9]{1,20}", cycle) or int(cycle) >= 2**64:
            raise ValueError(f"{prefix} needs an unsigned decimal cycle (64-bit).")
        if op not in {"LOAD", "STORE", "INC", "WAIT", "INC_NA"}:
            raise ValueError(f"{prefix} has an unknown operation {op!r}.")
        if not re.fullmatch(r"(?:0[xX])?[0-9a-fA-F]{1,4}", address) or int(address, 16) % 4:
            raise ValueError(f"{prefix} needs a four-byte-aligned hexadecimal address in 0x0000–0xFFFF.")
        if op in {"INC", "INC_NA"} and value != "-":
            raise ValueError(f"{prefix} requires '-' for {op}.")
        if value == "-" and op not in {"STORE", "WAIT"}:
            continue
        if not re.fullmatch(r"[0-9]{1,10}", value) or int(value) >= 2**32:
            raise ValueError(f"{prefix} needs an unsigned decimal value (32-bit) for {op}.")


def _output_directory() -> Path:
    parent = ROOT / "build" / "gui-runs"
    parent.mkdir(parents=True, exist_ok=True)
    return Path(tempfile.mkdtemp(prefix="run-", dir=parent))


def _execute(command: list[str], directory: Path, timeout: int) -> Run:
    try:
        proc = subprocess.run(command, cwd=ROOT, capture_output=True, text=True,
                              encoding="utf-8", errors="replace", timeout=timeout)
        result = Run(directory, proc.returncode, proc.stdout, proc.stderr, tuple(command))
    except subprocess.TimeoutExpired as exc:
        stdout = (exc.stdout or b"").decode("utf-8", errors="replace")
        stderr = (exc.stderr or b"").decode("utf-8", errors="replace")
        result = Run(directory, None, stdout, f"{stderr}\nTimed out after {timeout} seconds.", tuple(command))
    except OSError as exc:
        result = Run(directory, None, "", str(exc), tuple(command))
    result.log.write_text(
        f"Command arguments: {command!r}\nExit code: {result.returncode}\n\n"
        f"STDOUT\n{result.stdout}\nSTDERR\n{result.stderr}", encoding="utf-8",
    )
    return result


def run_simulation(workload: Workload | None, protocol: str, cores: int, address: str, *,
                   custom_traces: tuple[str, ...] | None = None, inject: bool = False,
                   waveform: bool = True, max_cycles: int | None = None,
                   executable: Path | None = None) -> Run:
    if protocol not in {"mesi", "msi"} or cores not in range(1, 5):
        raise ValueError("Select MESI or MSI and between one and four cores.")
    tracked = parse_address(address)
    if (workload is None) == (custom_traces is None):
        raise ValueError("Select a repository workload or provide custom traces.")
    if workload is not None:
        if workload not in WORKLOADS or workload.cores != cores:
            raise ValueError("The selected workload must have exactly the requested number of cores.")
        trace_dir = ROOT / "traces" / workload.name
        if any(not (trace_dir / f"core{i}.trace").is_file() for i in range(cores)):
            raise FileNotFoundError(f"Workload is missing per-core traces in {trace_dir}.")
    else:
        if len(custom_traces) != cores:
            raise ValueError("Provide one trace for each core. An idle core may have an empty trace.")
        for core, trace in enumerate(custom_traces):
            validate_trace(trace, core)
    if max_cycles is not None and max_cycles <= 0:
        raise ValueError("The cycle limit must be positive.")
    exe = executable.resolve() if executable else find_executable()
    if not exe.is_file():
        raise FileNotFoundError(f"Simulator executable missing: {exe}")

    directory = _output_directory()
    if custom_traces is not None:
        trace_dir = directory / "custom"
        trace_dir.mkdir()
        for core, trace in enumerate(custom_traces):
            (trace_dir / f"core{core}.trace").write_text(trace + "\n", encoding="utf-8")
        if max_cycles is None:
            max_cycles = 100_000
    command = [str(exe), "--trace-dir", str(trace_dir), "--cores", str(cores),
               "--protocol", protocol, "--out", str(directory / "stats.csv")]
    if waveform:
        command.extend(["--vcd", str(directory / "wave.vcd"), "--vcd-addr", hex(tracked)])
    if max_cycles is not None:
        command.extend(["--max-cycles", str(max_cycles)])
    if inject:
        command.append("--inject-bug")
    return _execute(command, directory, timeout=45)


def run_ctest() -> Run:
    ctest = shutil.which("ctest")
    if ctest is None:
        raise FileNotFoundError("CTest is unavailable on PATH. Install CMake and reopen the terminal.")
    return _execute([ctest, "--test-dir", str(ROOT / "build"), "-C", "Debug",
                     "--output-on-failure", "--no-tests=error"], _output_directory(), timeout=90)
