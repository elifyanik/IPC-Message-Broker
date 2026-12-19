#!/usr/bin/env python3

import os
import select
import subprocess
import sys
import time
import unittest


SOCKET_PATH = sys.argv.pop(1)


class CLITests(unittest.TestCase):

    def run_cli(self, executable, *args):
        return subprocess.run(
            [executable, *args],
            capture_output=True,
            text=True,
            timeout=5
        )

    def stop_process(self, process):
        if process.poll() is None:
            process.terminate()

        try:
            process.communicate(timeout=2)
        except subprocess.TimeoutExpired:
            process.kill()
            process.communicate()

    def read_line(self, process, timeout=3):
        deadline = time.monotonic() + timeout
        data = bytearray()

        while time.monotonic() < deadline:
            remaining = deadline - time.monotonic()

            ready, _, _ = select.select(
                [process.stdout], [], [], remaining
            )

            if not ready:
                break

            char = os.read(process.stdout.fileno(), 1)

            if not char:
                self.fail("Subscriber exited unexpectedly")

            if char == b"\n":
                return data.decode()

            data.extend(char)

        self.fail("Timed out waiting for subscriber output")

    def test_01_end_to_end(self):
        subscriber = subprocess.Popen(
            ["./subscriber", SOCKET_PATH, "cli-weather"],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            bufsize=0
        )

        self.addCleanup(self.stop_process, subscriber)

        self.assertEqual(
            self.read_line(subscriber),
            "[SUCCESS] Subscribed to: cli-weather"
        )

        self.assertEqual(
            self.read_line(subscriber),
            "Waiting for messages (Ctrl+C to stop)..."
        )

        result = self.run_cli(
            "./publisher",
            SOCKET_PATH,
            "cli-weather",
            "25",
            "derece"
        )

        self.assertEqual(result.returncode, 0, result.stderr)

        self.assertIn(
            "[SUCCESS] Message published",
            result.stdout
        )

        self.assertIn(
            "Broker response: OK PUB cli-weather",
            result.stdout
        )

        self.assertEqual(
            self.read_line(subscriber),
            "[RECEIVED] cli-weather 25 derece"
        )

        # Publish to an unrelated topic.
        result = self.run_cli(
            "./publisher",
            SOCKET_PATH,
            "cli-sports",
            "goal"
        )

        self.assertEqual(result.returncode, 0, result.stderr)

        ready, _, _ = select.select(
            [subscriber.stdout], [], [], 0.3
        )

        self.assertFalse(
            ready,
            "Subscriber received an unexpected message"
        )

        # Verify the subscriber is still operational.
        result = self.run_cli(
            "./publisher",
            SOCKET_PATH,
            "cli-weather",
            "sunny"
        )

        self.assertEqual(result.returncode, 0, result.stderr)

        self.assertEqual(
            self.read_line(subscriber),
            "[RECEIVED] cli-weather sunny"
        )

        self.stop_process(subscriber)

        self.assertIsNotNone(subscriber.poll())

    def test_02_publisher_missing_arguments(self):
        result = self.run_cli("./publisher")

        self.assertEqual(result.returncode, 1)
        self.assertIn("Usage:", result.stderr)

    def test_03_subscriber_missing_arguments(self):
        result = self.run_cli("./subscriber")

        self.assertEqual(result.returncode, 1)
        self.assertIn("Usage:", result.stderr)

    def test_04_publisher_invalid_socket(self):
        result = self.run_cli(
            "./publisher",
            SOCKET_PATH + ".missing",
            "weather",
            "hello"
        )

        self.assertEqual(result.returncode, 1)
        self.assertIn("[ERROR]", result.stderr)

    def test_05_subscriber_invalid_socket(self):
        result = self.run_cli(
            "./subscriber",
            SOCKET_PATH + ".missing",
            "weather"
        )

        self.assertEqual(result.returncode, 1)
        self.assertIn("[ERROR]", result.stderr)

    def test_06_publisher_invalid_topic(self):
        result = self.run_cli(
            "./publisher",
            SOCKET_PATH,
            "bad@topic",
            "hello"
        )

        self.assertEqual(result.returncode, 1)

        self.assertIn(
            "ERR INVALID_COMMAND",
            result.stderr
        )

    def test_07_subscriber_invalid_topic(self):
        result = self.run_cli(
            "./subscriber",
            SOCKET_PATH,
            "bad@topic"
        )

        self.assertEqual(result.returncode, 1)

        self.assertIn(
            "ERR INVALID_COMMAND",
            result.stderr
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
