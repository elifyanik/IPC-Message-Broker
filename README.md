# IPC Message Broker

A lightweight publish-subscribe message broker for
inter-process communication on Linux, implemented in C++17
using Unix Domain Sockets.

Developed as a UNIX Systems Programming course project.

## Overview

The system enables independent processes to exchange messages
through a centralized broker without requiring direct
connections between publishers and subscribers.

Publishers send messages to named topics, and the broker
forwards each message to the clients subscribed to that topic.

## System Architecture

```mermaid
flowchart LR
    P1[Publisher 1] --> B[IPC Message Broker]
    P2[Publisher 2] --> B
    B --> R[Topic-Based Routing]
    R --> S1[Subscriber 1]
    R --> S2[Subscriber 2]
    R --> S3[Subscriber 3]
```

The system consists of three main components:

- **Broker Core:** Connection management, socket communication,
  event processing and client lifecycle management.
- **Routing Engine:** Topic management, subscriptions,
  message distribution and output queue management.
- **Client SDK:** Reusable C++ client interface, publisher and
  subscriber applications, automated testing and benchmarking.

## Features

- Unix Domain Socket communication using AF_UNIX and SOCK_STREAM.
- Topic-based publish-subscribe messaging.
- Multiple publishers and subscribers.
- Event-driven I/O using poll().
- Non-blocking socket handling on the broker side.
- RAII-based file descriptor management.
- Partial message and stream framing support.
- Duplicate subscription handling.
- Topic isolation.
- Client disconnection and resource cleanup.
- Slow consumer detection and disconnection.
- Automated integration and CLI testing.
- Latency and throughput benchmarking.

## Technologies

| Technology | Purpose |
|---|---|
| C++17 | Broker, routing engine and Client SDK |
| Unix Domain Sockets | Local inter-process communication |
| POSIX poll() | I/O multiplexing |
| GNU Make | Build automation |
| Bash | Test and benchmark automation |
| Python 3 | Integration testing and result analysis |
| NumPy, Pandas, Matplotlib | Performance visualization |

## Requirements

- Linux
- C++17-compatible compiler
- GNU Make
- Bash
- Python 3
- GNU coreutils
- lsof (for file descriptor leak checks)

On Ubuntu:

```bash
sudo apt install build-essential python3 lsof
```

Optional dependencies for performance visualization:

```bash
sudo apt install python3-numpy python3-pandas python3-matplotlib
```

## Build

```bash
make
```

The build generates three executables:

- broker
- publisher
- subscriber

To remove generated build artifacts:

```bash
make clean
```

## Quick Start

### Terminal 1: Start the broker

```bash
./broker --socket /tmp/ipc_broker.sock
```

### Terminal 2: Start a subscriber

```bash
./subscriber /tmp/ipc_broker.sock weather
```

### Terminal 3: Publish a message

```bash
./publisher /tmp/ipc_broker.sock weather "Hello from publisher"
```

Expected subscriber output:

```text
[SUCCESS] Subscribed to: weather
Waiting for messages (Ctrl+C to stop)...
[RECEIVED] weather Hello from publisher
```

Multiple subscribers can subscribe to the same topic.
Subscribers receive messages only from their subscribed topics.

## Communication Protocol

The broker uses a newline-delimited text protocol.

| Command | Description |
|---|---|
| SUB topic | Subscribe to a topic |
| UNSUB topic | Unsubscribe from a topic |
| PUB topic message | Publish a message |

Example broker responses:

```text
OK SUB weather
OK PUB weather
MSG weather Hello
OK UNSUB weather
ERR INVALID_COMMAND
ERR MESSAGE_TOO_LONG
ERR TOPIC_LIMIT
```

## System Limits

| Parameter | Limit |
|---|---:|
| Concurrent clients | 64 |
| Active topics | 128 |
| Topic length | 64 bytes |
| Message payload length | 1024 bytes |
| Per-client output queue | 65536 bytes |
| Protocol line length | 1093 bytes |

Clients exceeding the output queue limit are disconnected
to prevent slow consumers from blocking the system.

## Client SDK

The Client class provides a reusable interface for communicating
with the broker.

```cpp
#include "client.hpp"

int main()
{
    Client client;

    client.connect("/tmp/ipc_broker.sock");

    client.publish("weather", "Sunny");

    auto response = client.receive_line();

    client.disconnect();
}
```

The SDK provides connection management, subscription,
unsubscription, publishing, line-based sending and receiving.

The current SDK uses blocking I/O and is intended for
single-threaded use per Client instance.

## Automated Testing

Run the complete test suite:

```bash
make test
```

The test suites start isolated broker instances, execute
the tests and automatically clean up temporary resources.
The Broker Core suite may take more than one minute to complete.

| Test group | Checks / tests |
|---|---:|
| Client SDK smoke checks | 7 |
| Broker integration tests | 19 |
| CLI tests | 7 |
| Broker Core checks | 22 |
| Total | 55 |

The total includes individual checks and test cases. Some scenarios overlap between test suites. The full count assumes lsof is installed and its check runs.

Test coverage includes:

- Basic publish-subscribe communication.
- Multiple publishers and subscribers.
- Topic isolation and unsubscription.
- Duplicate subscriptions.
- Invalid protocol commands.
- Message ordering.
- Partial and combined protocol commands.
- Maximum payload and topic lengths.
- Client disconnection and slot reuse.
- Client and topic capacity limits.
- Oversized message recovery.
- Slow consumer and output queue overflow handling.
- Concurrent publishers.
- Publisher and subscriber CLI behavior.
- File descriptor leak checks.
- Repeated connection and disconnection cycles.
- Graceful shutdown using SIGTERM and SIGINT.
- Stale socket recovery after SIGKILL.
- CRLF command termination.

### Concurrent Publisher Test

The concurrent integration test uses eight publishers and
three subscribers.

| Metric | Result |
|---|---:|
| Published messages | 2000 |
| Verified deliveries | 6000 |
| Message loss | 0 |
| Duplicate deliveries | 0 |
| Per-publisher ordering | Preserved |

These results apply to the tested workload.

## Performance Benchmarks

The benchmark suite compares two compiler optimization profiles:

- `-O0 -g`: Unoptimized build.
- `-O2 -g`: Optimized build.

Both the broker and benchmark clients are compiled using
the corresponding optimization profile.

### Run Benchmarks

```bash
./benchmarks/run_benchmarks.sh latency
./benchmarks/run_benchmarks.sh throughput
```

To execute both benchmark suites:

```bash
./benchmarks/run_benchmarks.sh all
```

Benchmark execution replaces the corresponding CSV result files.

### Experimental Configuration

| Parameter | Latency | Throughput |
|---|---:|---:|
| Publishers | 1 | 1 |
| Subscribers | 1 | 1 |
| Messages per run | 10000 | 100000 |
| Warm-up messages per run | 500 | 1000 |
| Repetitions | 3 | 3 |
| Batch size | 1 | 32 |

Payload sizes: 16, 64, 256, 512 and 1024 bytes.

The recorded experiments were performed on an Intel Core
i7-12700T system running Ubuntu 26.04.1 LTS with GCC 15.2.0.

### Latency Results

Mean end-to-end message latency across three repetitions:

| Payload | O0 (us) | O2 (us) | Reduction |
|---:|---:|---:|---:|
| 16 B | 14.487 | 12.174 | 15.97% |
| 64 B | 16.422 | 7.619 | 53.60% |
| 256 B | 16.093 | 6.559 | 59.24% |
| 512 B | 13.327 | 10.435 | 21.70% |
| 1024 B | 18.484 | 7.262 | 60.71% |

![Mean latency](benchmarks/results/figures/01_mean_latency.png)

### Throughput Results

Mean message throughput across three repetitions:

| Payload | O0 (messages/s) | O2 (messages/s) | Speedup |
|---:|---:|---:|---:|
| 16 B | 299559 | 1013942 | 3.38x |
| 64 B | 311260 | 1006805 | 3.23x |
| 256 B | 276649 | 883863 | 3.19x |
| 512 B | 268162 | 794577 | 2.96x |
| 1024 B | 239523 | 595997 | 2.49x |

![Message throughput](benchmarks/results/figures/04_message_throughput.png)

![Optimization speedup](benchmarks/results/figures/06_optimization_speedup.png)

### Key Findings

- 300000 measured latency samples.
- 3000000 messages included in throughput measurements.
- All 60 recorded benchmark runs completed successfully.
- 100% verified delivery in completed benchmark runs.
- Peak measured throughput of approximately 1.05 million
  messages per second.
- Peak measured payload transfer rate of 592.23 MiB/s.
- Up to 3.38x mean throughput improvement with -O2.

### Measurement Limitations

Latency represents application-observed end-to-end delivery
time rather than isolated broker processing time.

Throughput includes message preparation, transmission,
acknowledgement processing and delivery verification.

Payload transfer rate excludes protocol overhead.

The throughput results represent the tested batch size of 32
and should not be interpreted as the theoretical maximum
capacity of the broker.

CPU frequency and operating system scheduling were not
controlled during the experiments.

Where shown, chart error bars represent standard deviation across three
repetitions, not confidence intervals.

P95 and P99 charts show averages of run-level percentiles,
not percentiles calculated from pooled raw samples.

### Generate Performance Figures

```bash
python3 benchmarks/plot_results.py
```

The script reads the recorded CSV files and generates
six figures in PNG and SVG formats, together with a
benchmark summary CSV.

## Project Structure

```text
IPC-Message-Broker/
├── include/
│   ├── broker.hpp
│   ├── client.hpp
│   ├── config.hpp
│   ├── connection.hpp
│   ├── routing.hpp
│   └── unique_fd.hpp
├── src/
│   ├── broker.cpp
│   ├── client.cpp
│   ├── connection.cpp
│   ├── main.cpp
│   ├── publisher.cpp
│   ├── routing.cpp
│   └── subscriber.cpp
├── docs/
│   └── broker-core.md
├── tests/
│   ├── core_tests.py
│   ├── stubs/
│   ├── client_smoke_test.cpp
│   ├── integration_test.py
│   ├── cli_test.py
│   └── run_tests.sh
├── benchmarks/
│   ├── latency_benchmark.cpp
│   ├── throughput_benchmark.cpp
│   ├── run_benchmarks.sh
│   ├── plot_results.py
│   ├── requirements.txt
│   └── results/
├── Makefile
└── README.md
```

## Project Scope

The project focuses on local inter-process communication.
It does not currently provide distributed networking,
persistent message storage or guaranteed delivery across
broker restarts.
