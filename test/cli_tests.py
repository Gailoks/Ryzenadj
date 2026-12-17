#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the executable with a simulated SMN mailbox and PM-table snapshots."""
import json
import os
import re
import subprocess
import sys
import time
import unittest

EXE = sys.argv.pop(1)


def bad_number(value):
    raise ValueError(f"not a JSON number: {value}")


class CLI(unittest.TestCase):
    def run_cli(self, *args, code=0, **env):
        result = subprocess.run(
            [EXE, *args], text=True, capture_output=True, timeout=3,
            env={**os.environ, **env},
        )
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.commands = re.findall(r"^mock ([MP]) ([0-9a-f]+) ([0-9]+)$",
                                   result.stderr, re.MULTILINE)
        return result

    def json_cli(self, *args, code=0, **env):
        result = self.run_cli("--json", *args, code=code, **env)
        data = json.loads(result.stdout, parse_constant=bad_number)
        self.assertEqual(data["json_schema_version"], 1)
        self.assertEqual(data["exit_code"], code)
        return data

    def test_power_conversion(self):
        cases = [
            (0, "0", 0), (1, "0.001", 0.001), (11999, "11.999", 11.999),
            (12000, "12", 12), (20000, "20", 20), (30000, "30", 30),
            (60000, "60", 60), (12555, "12.555", 12.555),
            (30000, "30.000001907348633", 30),
            (60000, "60.000003814697266", 60),
        ]
        for raw, table, watts in cases:
            with self.subTest(raw=raw, table=table):
                setting, = self.json_cli("-c", str(raw), MOCK_POWER=table)["settings"]
                self.assertEqual(setting["requested"], watts)
                self.assertEqual(setting["raw_requested"], raw)
                self.assertEqual((setting["raw_unit"], setting["unit"]), ("mW", "W"))
                self.assertEqual(setting["status"], "VERIFIED")
                self.assertIn(("M", "16", str(raw)), self.commands)
        setting, = self.json_cli("--slow-limit=4294967295", code=1,
                                 MOCK_POWER="4294967.5")["settings"]
        self.assertEqual(setting["raw_requested"], 4294967295)
        self.assertEqual(setting["status"], "ACCEPTED_UNVERIFIED")

    def test_mismatch(self):
        for requested, actual in ((12000, "12.001"), (60001, "60"), (30000, "45")):
            with self.subTest(requested=requested, actual=actual):
                setting, = self.json_cli(f"--slow-limit={requested}", code=2,
                                         MOCK_POWER=actual)["settings"]
                self.assertEqual(setting["status"], "MISMATCH")
        setting, = self.json_cli("--slow-time=60", code=2)["settings"]
        self.assertEqual(setting["readback"], 30)

    def test_full_json_and_units(self):
        data = self.json_cli("-i")
        self.assertIsNone(data["error"])
        self.assertEqual((data["bios_if_version"], data["bios_if_api_rc"]), (18, 0))
        self.assertEqual(data["pm_table_size"], 2816)
        self.assertEqual(data["telemetry"]["slow_time"], 30)
        self.assertIsNone(data["telemetry"]["stapm_time"])
        self.assertEqual(data["units"]["tctl_temp"], "degC")
        self.assertEqual(data["per_core_units"]["clock"], "GHz")
        self.assertEqual(len(data["per_core"]), 8)
        self.assertEqual(data["per_core"][0]["clock"], 3.75)
        self.assertIsNone(data["per_core"][0]["power"])
        self.assertEqual(data["settings"], [])

    def test_init_failure_still_json(self):
        data = self.json_cli("--slow-time=30", code=5, MOCK_INIT_FAIL="1")
        self.assertEqual(data["error"], "ACCESS_ERROR")
        self.assertEqual(data["settings"][0]["smu_response"], "NOT_ATTEMPTED")
        self.assertIsNone(data["telemetry"]["slow_time"])
        self.assertIsNone(data["bios_if_api_rc"])

    def test_bios_query_failure_is_explicit(self):
        for fault, code, api_rc in (("0xfe", 3, -3), ("0xfd", 4, -4),
                                    ("access", 5, -5), ("0", 6, -2)):
            with self.subTest(fault=fault):
                data = self.json_cli("--slow-limit=30000", code=code,
                                     MOCK_FAIL_ID="3", MOCK_FAULT=fault)
                self.assertIsNone(data["bios_if_version"])
                self.assertEqual(data["bios_if_api_rc"], api_rc)
                self.assertEqual(data["settings"][0]["status"], "VERIFIED")
        text = self.run_cli("-i", code=3, MOCK_BIOS_VERSION="0")
        self.assertIn("SMU BIOS Interface Version: unavailable", text.stdout)
        self.assertIn("Unable to read SMU BIOS Interface Version", text.stderr)

    def test_hawk_stapm_time_does_not_fall_through(self):
        setting, = self.json_cli("--stapm-time=10", code=1)["settings"]
        self.assertEqual(setting["status"], "ACCEPTED_UNVERIFIED")
        self.assertIsNone(setting["readback"])
        mp1 = [(msg, value) for bank, msg, value in self.commands if bank == "M"]
        self.assertEqual(mp1, [("01", "71"), ("18", "10"), ("03", "0")])

    def test_other_table_schema(self):
        data = self.json_cli("-i", MOCK_PHOENIX="1", MOCK_VERSION="0x4c0008",
                             MOCK_SIZE="0xaf0")
        self.assertEqual(data["telemetry"]["stapm_time"], 17)
        self.assertEqual(data["telemetry"]["slow_time"], 19)
        self.assertEqual(data["per_core"], [])
        data = self.json_cli("-i", MOCK_RENOIR="1", MOCK_VERSION="0x370000",
                             MOCK_SIZE="0x794")
        self.assertEqual(data["cpu_family"], "Renoir")
        self.assertEqual(data["telemetry"]["stapm_time"], 23)
        self.assertEqual(data["telemetry"]["slow_time"], 24)
        self.assertEqual(data["per_core"], [])

    def test_unknown_table(self):
        data = self.json_cli("--slow-limit=30000", code=1, MOCK_VERSION="0xdeadbeef")
        self.assertEqual(data["table_refresh"],
                         {"status": "current", "api_rc": 0, "schema_known": False})
        self.assertTrue(all(value is None for value in data["telemetry"].values()))
        self.assertEqual(data["settings"][0]["status"], "ACCEPTED_UNVERIFIED")

    def test_hawk_schema_requires_hawk_family(self):
        data = self.json_cli(code=3, MOCK_PHOENIX="1")
        self.assertEqual(data["pm_table_version"], "4c0009")
        self.assertFalse(data["table_refresh"]["schema_known"])
        self.assertTrue(all(value is None for value in data["telemetry"].values()))
        self.assertEqual(data["per_core"], [])

    def test_stdout_failure_is_not_success(self):
        with open("/dev/full", "wb") as full:
            result = subprocess.run([EXE, "--json"], stdout=full,
                                    stderr=subprocess.PIPE, text=True, timeout=3)
        self.assertEqual(result.returncode, 5)
        self.assertIn("Unable to write stdout", result.stderr)

    def test_truncated_table(self):
        data = self.json_cli("--slow-limit=30000", code=5, MOCK_SIZE="16")
        self.assertEqual(data["table_refresh"]["status"], "unavailable")
        self.assertIsNone(data["settings"][0]["readback"])

    def test_failed_refresh_never_confirms_stale_limit(self):
        for flag, index, state in (("-i", "2", "stale"), (None, "1", "unavailable")):
            with self.subTest(state=state):
                args = [flag] if flag else []
                data = self.json_cli(*args, "--slow-limit=30000", code=5,
                                     MOCK_FAIL_SNAPSHOT=index)
                self.assertEqual(data["table_refresh"]["status"], state)
                self.assertNotEqual(data["table_refresh"]["api_rc"], 0)
                self.assertIsNone(data["telemetry"]["slow_limit"])
                setting, = data["settings"]
                self.assertEqual(setting["smu_response"], "OK")
                self.assertEqual(setting["status"], "ACCEPTED_UNVERIFIED")
                self.assertIsNone(setting["readback"])

    def test_partial_success_exit_codes(self):
        for response, code, status, label in (
            ("0xfe", 3, "UNSUPPORTED", "SMU_UNSUPPORTED"),
            ("0xfd", 4, "REJECTED", "REJECTED"),
            ("0xfc", 4, "REJECTED", "BUSY"),
            # Failed mailbox submission can leave the response register cleared;
            # the subsequent BIOS query then independently times out.
            ("access", 6, "UNKNOWN", "ACCESS_ERROR"),
            ("0", 6, "UNKNOWN", "TIMEOUT"),
        ):
            with self.subTest(response=response):
                data = self.json_cli("--fast-limit=60000", "--slow-limit=30000",
                                     code=code, MOCK_FAIL_ID="0x16", MOCK_FAULT=response)
                fast, slow = data["settings"]
                self.assertEqual(fast["status"], "VERIFIED")
                self.assertEqual((slow["status"], slow["smu_response"]), (status, label))
                if response == "access":
                    self.assertEqual(data["bios_if_api_rc"], -2)
                self.assertEqual(self.commands.count(("M", "16", "30000")), 1)

    def test_timeout_before_submission_and_no_fallback_on_timeout(self):
        start = time.monotonic()
        self.json_cli("--stapm-limit=30000", code=6, MOCK_PRE_TIMEOUT="1")
        self.assertGreaterEqual(time.monotonic() - start, 0.20)
        self.assertEqual(self.commands, [])
        self.json_cli("--stapm-limit=30000", code=6, MOCK_FAIL_ID="0x14", MOCK_FAULT="0")
        self.assertEqual(self.commands.count(("M", "14", "30000")), 1)
        self.assertNotIn(("P", "31", "30000"), self.commands)

    def test_bad_inputs_never_open_transport(self):
        for args in (
            ("--slow-limit=",), ("--slow-limit=0x",), ("--slow-limit=-1",),
            ("--slow-limit=4294967296",), ("--slow-limit=999999999999999999999999",),
            ("--slow-limit=30k",), ("--slow-limit= 12000",), ("-c",),
            ("--set-coall=-2147483649",), ("--info=1",), ("--bogus",),
            ("--dump-table",), ("--help",), ("--", "unparsed"),
        ):
            with self.subTest(args=args):
                self.assertIsNotNone(self.json_cli(*args, code=7)["error"])
                self.assertEqual(self.commands, [])
        result = self.run_cli("--slow-limit=", "-iJ", code=7)
        self.assertEqual(json.loads(result.stdout)["exit_code"], 7)

    def test_curve_optimizer_words(self):
        for arg, value in (("-15", 4294967281), ("-2147483648", 2147483648),
                           ("0xffffffff", 4294967295), ("0x100fff", 1052671)):
            with self.subTest(arg=arg):
                setting, = self.json_cli("--set-coall", arg, code=1)["settings"]
                self.assertEqual(setting["raw_requested"], value)
                self.assertIn(("M", "4c", str(value)), self.commands)

    def test_text_cli(self):
        result = self.run_cli("-i", "-c30000")
        self.assertIn("Successfully set slow_limit to 30000\n", result.stdout)
        self.assertIn("| PPT LIMIT SLOW", result.stdout)
        self.assertIn("Usage:", self.run_cli("--help").stdout)
        dump = self.run_cli("--dump-table", "-i", "-c30000").stdout
        self.assertIn("PM Table Dump of Version:", dump)
        self.assertIn("After Adjust", dump)
        self.assertIn("| PPT LIMIT SLOW", dump)


if __name__ == "__main__":
    unittest.main(verbosity=2)
