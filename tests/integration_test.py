#!/usr/bin/env python3

import socket
import sys
import unittest


SOCKET_PATH = sys.argv.pop(1)


class Peer:
    def __init__(self):
        self.sock = socket.socket(
            socket.AF_UNIX, socket.SOCK_STREAM
        )
        self.sock.settimeout(2.0)
        self.sock.connect(SOCKET_PATH)
        self.buffer = b""

    def send(self, command):
        self.sock.sendall(command.encode() + b"\n")

    def receive(self):
        while b"\n" not in self.buffer:
            data = self.sock.recv(4096)

            if not data:
                raise ConnectionError("Broker disconnected")

            self.buffer += data

        line, self.buffer = self.buffer.split(b"\n", 1)
        return line.decode()

    def request(self, command):
        self.send(command)
        return self.receive()

    def close(self):
        self.sock.close()


class BrokerIntegrationTests(unittest.TestCase):

    def peer(self):
        client = Peer()
        self.addCleanup(client.close)
        return client

    def assert_no_message(self, client):
        client.sock.settimeout(0.3)

        try:
            with self.assertRaises(socket.timeout):
                client.receive()
        finally:
            client.sock.settimeout(2.0)

    def test_01_basic_communication(self):
        sub = self.peer()
        pub = self.peer()

        self.assertEqual(
            sub.request("SUB weather"), "OK SUB weather"
        )

        self.assertEqual(
            pub.request("PUB weather sunny"), "OK PUB weather"
        )

        self.assertEqual(
            sub.receive(), "MSG weather sunny"
        )

    def test_02_multiple_subscribers(self):
        subscribers = [self.peer() for _ in range(5)]
        pub = self.peer()

        for sub in subscribers:
            self.assertEqual(
                sub.request("SUB news"), "OK SUB news"
            )

        self.assertEqual(
            pub.request("PUB news hello"), "OK PUB news"
        )

        for sub in subscribers:
            self.assertEqual(
                sub.receive(), "MSG news hello"
            )

    def test_03_multiple_publishers(self):
        sub = self.peer()
        publishers = [self.peer() for _ in range(3)]

        self.assertEqual(
            sub.request("SUB events"), "OK SUB events"
        )

        for i, pub in enumerate(publishers):
            self.assertEqual(
                pub.request(f"PUB events message-{i}"),
                "OK PUB events"
            )

            self.assertEqual(
                sub.receive(), f"MSG events message-{i}"
            )

    def test_04_topic_isolation(self):
        sub = self.peer()
        pub = self.peer()

        self.assertEqual(
            sub.request("SUB weather"), "OK SUB weather"
        )

        self.assertEqual(
            pub.request("PUB sports goal"), "OK PUB sports"
        )

        self.assert_no_message(sub)

        self.assertEqual(
            pub.request("PUB weather rain"), "OK PUB weather"
        )

        self.assertEqual(
            sub.receive(), "MSG weather rain"
        )

    def test_05_unsubscribe(self):
        sub = self.peer()
        pub = self.peer()

        self.assertEqual(
            sub.request("SUB news"), "OK SUB news"
        )

        self.assertEqual(
            sub.request("UNSUB news"), "OK UNSUB news"
        )

        self.assertEqual(
            pub.request("PUB news hello"), "OK PUB news"
        )

        self.assert_no_message(sub)

    def test_06_duplicate_subscription(self):
        sub = self.peer()
        pub = self.peer()

        for _ in range(2):
            self.assertEqual(
                sub.request("SUB news"), "OK SUB news"
            )

        self.assertEqual(
            pub.request("PUB news hello"), "OK PUB news"
        )

        self.assertEqual(
            sub.receive(), "MSG news hello"
        )

        self.assert_no_message(sub)

    def test_07_invalid_commands(self):
        client = self.peer()

        commands = [
            "INVALID",
            "SUB",
            "SUB bad@topic",
            "SUB ",
            "PUB news",
            "PUB news ",
            "UNSUB bad@topic",
            "SUB " + "a" * 65,
        ]

        for command in commands:
            with self.subTest(command=command):
                self.assertEqual(
                    client.request(command),
                    "ERR INVALID_COMMAND"
                )

    def test_08_message_ordering(self):
        sub = self.peer()
        pub = self.peer()

        self.assertEqual(
            sub.request("SUB ordered"), "OK SUB ordered"
        )

        for i in range(100):
            pub.send(f"PUB ordered message-{i}")

        for _ in range(100):
            self.assertEqual(
                pub.receive(), "OK PUB ordered"
            )

        for i in range(100):
            self.assertEqual(
                sub.receive(), f"MSG ordered message-{i}"
            )

    def test_09_partial_command(self):
        client = self.peer()

        client.sock.sendall(b"SU")
        self.assert_no_message(client)

        client.sock.sendall(b"B partial\n")

        self.assertEqual(
            client.receive(), "OK SUB partial"
        )

    def test_10_combined_commands(self):
        client = self.peer()

        client.sock.sendall(
            b"SUB combined\nUNSUB combined\nINVALID\n"
        )

        self.assertEqual(
            client.receive(), "OK SUB combined"
        )

        self.assertEqual(
            client.receive(), "OK UNSUB combined"
        )

        self.assertEqual(
            client.receive(), "ERR INVALID_COMMAND"
        )

    def test_11_message_boundaries(self):
        sub = self.peer()
        pub = self.peer()

        topic = "t" * 64
        payload = "x" * 1024

        self.assertEqual(
            sub.request(f"SUB {topic}"),
            f"OK SUB {topic}"
        )

        self.assertEqual(
            pub.request(f"PUB {topic} {payload}"),
            f"OK PUB {topic}"
        )

        self.assertEqual(
            sub.receive(),
            f"MSG {topic} {payload}"
        )

        self.assertEqual(
            pub.request("PUB short " + "x" * 1025),
            "ERR MESSAGE_TOO_LONG"
        )

        self.assertEqual(
            pub.request(f"PUB {topic} " + "x" * 1025),
            "ERR MESSAGE_TOO_LONG"
        )

        self.assert_no_message(sub)

    def test_12_client_disconnection(self):
        sub = self.peer()

        self.assertEqual(
            sub.request("SUB disconnect"),
            "OK SUB disconnect"
        )

        sub.close()

        pub = self.peer()

        self.assertEqual(
            pub.request("PUB disconnect hello"),
            "OK PUB disconnect"
        )

        new_client = self.peer()

        self.assertEqual(
            new_client.request("SUB recovery"),
            "OK SUB recovery"
        )

        self.assertEqual(
            pub.request("PUB recovery alive"),
            "OK PUB recovery"
        )

        self.assertEqual(
            new_client.receive(),
            "MSG recovery alive"
        )



    def test_13_client_capacity(self):
        clients = []

        for i in range(64):
            client = self.peer()
            clients.append(client)

            self.assertEqual(
                client.request(f"SUB capacity-{i}"),
                f"OK SUB capacity-{i}"
            )

        extra = self.peer()

        try:
            data = extra.sock.recv(1)
            self.assertEqual(data, b"")
        except ConnectionResetError:
            pass

        self.assertEqual(
            clients[0].request("SUB still-alive"),
            "OK SUB still-alive"
        )

    def test_14_client_slot_reuse(self):
        clients = []

        for _ in range(64):
            client = self.peer()
            clients.append(client)

            self.assertEqual(
                client.request("SUB slots"),
                "OK SUB slots"
            )

        clients[0].close()

        import time

        deadline = time.monotonic() + 2.0
        recovered = False

        while time.monotonic() < deadline:
            candidate = self.peer()

            try:
                response = candidate.request("SUB reused")
                self.assertEqual(response, "OK SUB reused")
                recovered = True
                break
            except (ConnectionError, OSError):
                candidate.close()
                time.sleep(0.05)

        self.assertTrue(
            recovered,
            "Released client slot could not be reused"
        )

    def test_15_topic_capacity(self):
        client = self.peer()

        for i in range(128):
            self.assertEqual(
                client.request(f"SUB topic-{i}"),
                f"OK SUB topic-{i}"
            )

        self.assertEqual(
            client.request("SUB extra-topic"),
            "ERR TOPIC_LIMIT"
        )

        self.assertEqual(
            client.request("SUB topic-0"),
            "OK SUB topic-0"
        )

        for i in range(128):
            self.assertEqual(
                client.request(f"UNSUB topic-{i}"),
                f"OK UNSUB topic-{i}"
            )

    def test_16_topic_slot_reuse(self):
        client = self.peer()

        for i in range(128):
            self.assertEqual(
                client.request(f"SUB reuse-{i}"),
                f"OK SUB reuse-{i}"
            )

        self.assertEqual(
            client.request("SUB overflow"),
            "ERR TOPIC_LIMIT"
        )

        self.assertEqual(
            client.request("UNSUB reuse-0"),
            "OK UNSUB reuse-0"
        )

        self.assertEqual(
            client.request("SUB replacement"),
            "OK SUB replacement"
        )

        for i in range(1, 128):
            self.assertEqual(
                client.request(f"UNSUB reuse-{i}"),
                f"OK UNSUB reuse-{i}"
            )

        self.assertEqual(
            client.request("UNSUB replacement"),
            "OK UNSUB replacement"
        )

    def test_17_oversized_line_recovery(self):
        client = self.peer()

        client.sock.sendall(b"x" * 5000)

        self.assertEqual(
            client.receive(),
            "ERR MESSAGE_TOO_LONG"
        )

        client.sock.sendall(
            b"x" * 2000 + b"\nSUB recovered\n"
        )

        self.assertEqual(
            client.receive(),
            "OK SUB recovered"
        )

        self.assert_no_message(client)



    def test_18_slow_consumer(self):
        slow = self.peer()
        fast = self.peer()
        pub = self.peer()

        self.assertEqual(
            slow.request("SUB load"),
            "OK SUB load"
        )

        self.assertEqual(
            fast.request("SUB load"),
            "OK SUB load"
        )

        payload = "x" * 1000
        message_count = 2000

        # Slow subscriber deliberately does not read.
        # Fast subscriber receives every published message.
        for i in range(message_count):
            message = f"{i:04d}-{payload}"

            self.assertEqual(
                pub.request(f"PUB load {message}"),
                "OK PUB load"
            )

            self.assertEqual(
                fast.receive(),
                f"MSG load {message}"
            )

        # Drain previously buffered data and verify that
        # the broker has disconnected the slow subscriber.
        disconnected = False
        buffered_bytes = 0

        try:
            while True:
                data = slow.sock.recv(65536)

                if not data:
                    disconnected = True
                    break

                buffered_bytes += len(data)

        except ConnectionResetError:
            disconnected = True

        except socket.timeout:
            pass

        self.assertTrue(
            disconnected,
            "Slow subscriber was not disconnected"
        )

        # Verify that the broker and healthy clients
        # remain operational after the overflow.
        self.assertEqual(
            pub.request("PUB load final-message"),
            "OK PUB load"
        )

        self.assertEqual(
            fast.receive(),
            "MSG load final-message"
        )

        print(
            f"\n[INFO] Slow consumer disconnected; "
            f"{buffered_bytes} buffered bytes drained."
        )

        print(
            f"[INFO] Fast consumer received "
            f"all {message_count} load messages."
        )



    def test_19_concurrent_publishers(self):
        from concurrent.futures import ThreadPoolExecutor
        from threading import Barrier

        publisher_count = 8
        subscriber_count = 3
        messages_per_publisher = 250

        total_messages = (
            publisher_count * messages_per_publisher
        )

        subscribers = [
            self.peer()
            for _ in range(subscriber_count)
        ]

        publishers = [
            self.peer()
            for _ in range(publisher_count)
        ]

        for sub in subscribers:
            self.assertEqual(
                sub.request("SUB concurrent"),
                "OK SUB concurrent"
            )

        barrier = Barrier(
            publisher_count + subscriber_count,
            timeout=5
        )

        def publish_messages(publisher_id, client):
            barrier.wait()

            for i in range(messages_per_publisher):
                message = f"{publisher_id}:{i}"

                response = client.request(
                    f"PUB concurrent {message}"
                )

                if response != "OK PUB concurrent":
                    raise AssertionError(response)

        def receive_messages(client):
            barrier.wait()

            received = []

            for _ in range(total_messages):
                received.append(client.receive())

            return received

        expected = {
            f"MSG concurrent {publisher_id}:{i}"
            for publisher_id in range(publisher_count)
            for i in range(messages_per_publisher)
        }

        with ThreadPoolExecutor(
            max_workers=publisher_count + subscriber_count
        ) as executor:

            receiver_futures = [
                executor.submit(receive_messages, sub)
                for sub in subscribers
            ]

            publisher_futures = [
                executor.submit(
                    publish_messages, i, pub
                )
                for i, pub in enumerate(publishers)
            ]

            for future in publisher_futures:
                future.result(timeout=15)

            for future in receiver_futures:
                received = future.result(timeout=15)

                self.assertEqual(
                    len(received), total_messages
                )

                self.assertEqual(
                    len(set(received)), total_messages
                )

                self.assertEqual(
                    set(received), expected
                )

                last_sequence = {
                    i: -1
                    for i in range(publisher_count)
                }

                for line in received:
                    payload = line.split(" ", 2)[2]

                    publisher_id, sequence = map(
                        int, payload.split(":")
                    )

                    self.assertEqual(
                        sequence,
                        last_sequence[publisher_id] + 1
                    )

                    last_sequence[publisher_id] = sequence

        for sub in subscribers:
            self.assert_no_message(sub)

        print()
        print(
            f"[INFO] Concurrent publishers: "
            f"{publisher_count}"
        )
        print(
            f"[INFO] Subscribers: {subscriber_count}"
        )
        print(
            f"[INFO] Published messages: {total_messages}"
        )
        print(
            f"[INFO] Verified deliveries: "
            f"{total_messages * subscriber_count}"
        )
        print("[INFO] Message loss: 0")
        print("[INFO] Duplicate messages: 0")
        print("[INFO] Per-publisher ordering preserved")


if __name__ == "__main__":
    unittest.main(verbosity=2)
