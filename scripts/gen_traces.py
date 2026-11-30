#!/usr/bin/env python3
"""
gen_traces.py - Generates benchmark trace directories T1 to T8 + 4-core variants (owner: Hiba).
Reference: MESI Master Plan v2, Section 8 (Tasks H1A.5, H2B.1, H2B.2, H2B.4).
"""

from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
TRACES_DIR = BASE_DIR / "traces"


def write_test(test_name, core_ops_list, expect_lines=None):
    d = TRACES_DIR / test_name
    d.mkdir(parents=True, exist_ok=True)

    for idx, ops in enumerate(core_ops_list):
        with open(d / f"core{idx}.trace", "w") as f:
            f.write("\n".join(ops) + "\n")

    if expect_lines is not None:
        with open(d / "expect.txt", "w") as f:
            f.write("\n".join(expect_lines) + "\n")


def gen_t1_private_data():
    """T1: private_data"""
    c0 = ["# T1: Core 0 private data (16 words from 0x1000 to 0x103C)"]
    c1 = ["# T1: Core 1 private data (16 words from 0x2000 to 0x203C)"]
    exp = ["# T1 expect.txt: verify stored values"]

    for i in range(16):
        c0.append(f"0 LOAD 0x{0x1000 + i * 4:X} -")
        c1.append(f"0 LOAD 0x{0x2000 + i * 4:X} -")

    for i in range(16):
        c0.append(f"0 STORE 0x{0x1000 + i * 4:X} {100 + i}")
        c1.append(f"0 STORE 0x{0x2000 + i * 4:X} {200 + i}")

    for i in range(16):
        c0.append(f"0 LOAD 0x{0x1000 + i * 4:X} {100 + i}")
        exp.append(f"VALUE 0x{0x1000 + i * 4:X} {100 + i}")
        c1.append(f"0 LOAD 0x{0x2000 + i * 4:X} {200 + i}")
        exp.append(f"VALUE 0x{0x2000 + i * 4:X} {200 + i}")

    write_test("private_data", [c0, c1], exp)


def gen_t2_read_sharing():
    """T2: read_sharing"""
    c0 = ["# T2: Core 0 reads 0x100 at cycle 0", "0 LOAD 0x100 -"]
    c1 = ["# T2: Core 1 reads 0x100 at cycle 50", "50 LOAD 0x100 -"]
    exp = ["STATE 0 0x100 S", "STATE 1 0x100 S"]
    write_test("read_sharing", [c0, c1], exp)


def gen_t3_shared_counter():
    """T3: shared_counter (2-core and 4-core)"""
    c0 = ["# T3: Core 0 atomic increments (100x)"] + ["0 INC 0x100 -" for _ in range(100)]
    c1 = ["# T3: Core 1 atomic increments (100x)"] + ["0 INC 0x100 -" for _ in range(100)]
    write_test("shared_counter", [c0, c1], ["VALUE 0x100 200"])

    # 4-core variant (Task H2B.4)
    cores_4 = [[f"# T3 4-core: Core {i} atomic increments (100x)"] + ["0 INC 0x100 -" for _ in range(100)] for i in range(4)]
    write_test("shared_counter_4c", cores_4, ["VALUE 0x100 400"])


def gen_t4_producer_consumer():
    """T4: producer_consumer"""
    c0 = ["0 STORE 0x300 42", "0 STORE 0x410 1"]
    c1 = ["0 WAIT 0x410 1", "0 LOAD 0x300 42"]
    exp = ["VALUE 0x300 42", "VALUE 0x410 1"]
    write_test("producer_consumer", [c0, c1], exp)


def gen_t5_eviction_writeback():
    """T5: eviction_writeback"""
    c0 = ["0 STORE 0x100 7", "0 STORE 0x200 9", "0 LOAD 0x100 7"]
    c1 = ["# Core 1 idle in T5"]
    exp = ["VALUE 0x100 7", "VALUE 0x200 9"]
    write_test("eviction_writeback", [c0, c1], exp)


def gen_t6_upgrade_race():
    """T6: upgrade_race"""
    c0 = ["0 LOAD 0x100 -", "100 STORE 0x100 7"]
    c1 = ["50 LOAD 0x100 -", "100 STORE 0x100 9"]
    exp = ["VALUE 0x100 9", "STATE 1 0x100 M", "STATE 0 0x100 I"]
    write_test("upgrade_race", [c0, c1], exp)


def gen_t7_false_sharing():
    """T7: false_sharing (Task H2B.1 & 4-core H2B.4)"""
    # 2-core unpadded (same cache line: 0x500 and 0x504)
    c0 = ["# T7 Unpadded: Core 0 writes 0x500"] + ["0 STORE 0x500 1" for _ in range(100)]
    c1 = ["# T7 Unpadded: Core 1 writes 0x504"] + ["0 STORE 0x504 2" for _ in range(100)]
    write_test("false_sharing", [c0, c1], ["VALUE 0x500 1", "VALUE 0x504 2"])

    # 2-core padded (different cache lines: 0x500 and 0x510)
    c0_p = ["# T7 Padded: Core 0 writes 0x500"] + ["0 STORE 0x500 1" for _ in range(100)]
    c1_p = ["# T7 Padded: Core 1 writes 0x510"] + ["0 STORE 0x510 2" for _ in range(100)]
    write_test("false_sharing_padded", [c0_p, c1_p], ["VALUE 0x500 1", "VALUE 0x510 2"])

    # 4-core unpadded (4 words on the exact same 16-byte line: 0x500, 0x504, 0x508, 0x50C)
    addrs = [0x500, 0x504, 0x508, 0x50C]
    cores_4 = [[f"# T7 4-core: Core {i} writes 0x{addrs[i]:X}"] + [f"0 STORE 0x{addrs[i]:X} {i + 1}" for _ in range(100)] for i in range(4)]
    exp_4 = [f"VALUE 0x{addrs[i]:X} {i + 1}" for i in range(4)]
    write_test("false_sharing_4c", cores_4, exp_4)


def gen_t8_counter_nonatomic():
    """T8: counter_nonatomic (Task H2B.2)"""
    c0 = ["# T8: Non-atomic increment (Core 0)"] + ["0 INC_NA 0x100 -" for _ in range(100)]
    c1 = ["# T8: Non-atomic increment (Core 1)"] + ["0 INC_NA 0x100 -" for _ in range(100)]
    write_test("counter_nonatomic", [c0, c1], None)


def main():
    print("Generating benchmark trace directories (T1 to T8 + 4-core variants) under traces/ ...")
    gen_t1_private_data()
    gen_t2_read_sharing()
    gen_t3_shared_counter()
    gen_t4_producer_consumer()
    gen_t5_eviction_writeback()
    gen_t6_upgrade_race()
    gen_t7_false_sharing()
    gen_t8_counter_nonatomic()
    print("All benchmark traces generated successfully.")


if __name__ == "__main__":
    main()
