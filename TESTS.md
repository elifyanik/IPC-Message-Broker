# IPC Message Broker - Test Documentation

## 1. Test Environment

| Component | Configuration |
|---|---|
| Operating system | Ubuntu 26.04.1 LTS |
| Processor | Intel Core i7-12700T |
| Memory | 30 GiB |
| Compiler | GCC 15.2.0 |
| Language | C++17 / POSIX |
| Communication | Unix Domain Socket |
| Build tool | GNU Make |
| Test tools | C++, Python 3, Bash, lsof |

## 2. Running the Tests

Install the required dependencies:

    sudo apt install build-essential python3 lsof

Build the project and run the complete test suite:

    make clean
    make
    make test

The automated test suites create isolated broker instances
and clean up temporary resources after execution.

## 3. Mandatory Acceptance Tests

### AT-01 - Multiple Subscribers on the Same Topic

**Objective:** Verify that a published message reaches
every subscriber registered to the same topic.

**Test steps:**

1. Start the broker.
2. Connect five subscriber clients.
3. Subscribe all five clients to the same topic.
4. Connect a publisher.
5. Publish a message to that topic.
6. Verify the message received by each subscriber.

**Expected result:** All five subscribers receive the
published message correctly.

**Actual result:** All five subscribers received the
expected message.

**Automated test:** test_02_multiple_subscribers

**Status:** PASS

### AT-02 - Topic Isolation

**Objective:** Verify that subscribers do not receive
messages published to unrelated topics.

**Test steps:**

1. Connect two subscribers.
2. Subscribe them to different topics.
3. Publish a message to one of the topics.
4. Verify delivery to the intended subscriber.
5. Check the unrelated subscriber for unexpected messages.

**Expected result:** Only the intended subscriber receives
the published message.

**Actual result:** The intended subscriber received the
message. No unexpected message was observed by the other
subscriber during the test observation interval.

**Automated test:** test_04_topic_isolation

**Status:** PASS

### AT-03 - Unsubscription

**Objective:** Verify that an unsubscribed client no longer
receives messages from the corresponding topic.

**Test steps:**

1. Connect a subscriber and a publisher.
2. Subscribe the subscriber to a topic.
3. Send an UNSUB command for that topic.
4. Verify the broker acknowledgement.
5. Publish another message to the topic.
6. Check the unsubscribed client for unexpected messages.

**Expected result:** The broker acknowledges the UNSUB
command and the unsubscribed client receives no subsequent
message from that topic.

**Actual result:** Unsubscription succeeded and no
unexpected message was observed.

**Automated test:** test_05_unsubscribe

**Status:** PASS

### AT-04 - Slow or Disconnected Subscriber

**Objective:** Verify that a slow or disconnected subscriber
does not block communication between other clients.

**Test steps:**

1. Connect a slow subscriber and a fast subscriber.
2. Subscribe both clients to the same topic.
3. Connect a publisher.
4. Stop reading messages from the slow subscriber.
5. Publish 2000 messages while reading publisher acknowledgements
   and messages received by the fast subscriber.
6. Verify that the slow subscriber is disconnected after
   output queue overflow.
7. Verify that the fast subscriber continues receiving messages.

**Expected result:** The slow subscriber does not block
the publisher or the fast subscriber. The broker handles
output queue overflow and remains operational.

**Actual result:**

- Fast subscriber received all 2000 load messages.
- Slow subscriber was disconnected.
- Output queue overflow was confirmed in the broker log.
- Communication continued after the slow client was removed.
- Separate disconnection tests completed successfully.

**Automated tests:**

- test_18_slow_consumer
- test_12_client_disconnection
- Broker Core slow subscriber and abrupt disconnection checks

**Status:** PASS

## 4. Additional Test Coverage

| Test scenario | Result |
|---|---|
| Client SDK connection and disconnection | PASS |
| Basic publish-subscribe communication | PASS |
| Multiple publishers | PASS |
| Duplicate subscriptions | PASS |
| Invalid protocol commands | PASS |
| Message ordering | PASS |
| Partial commands | PASS |
| Combined commands | PASS |
| CRLF command termination | PASS |
| Maximum topic length | PASS |
| Maximum payload length | PASS |
| Client capacity limit | PASS |
| Client slot reuse | PASS |
| Topic capacity limit | PASS |
| Topic slot reuse | PASS |
| Oversized command recovery | PASS |
| Concurrent publishers | PASS |
| Publisher and subscriber CLI behavior | PASS |
| Repeated connection and disconnection | PASS |
| File descriptor leak check | PASS |
| SIGINT and SIGTERM shutdown | PASS |
| Stale socket recovery | PASS |

## 5. Concurrent Publisher Test

| Metric | Observed result |
|---|---:|
| Concurrent publishers | 8 |
| Subscribers | 3 |
| Published messages | 2000 |
| Verified deliveries | 6000 |
| Lost messages | 0 |
| Duplicate messages | 0 |
| Per-publisher ordering | Preserved |

These results apply to the tested workload and do not
imply guaranteed delivery under all operating conditions.

## 6. Final Test Results

Recorded on December 19, 2026.

| Test suite | Passed | Failed |
|---|---:|---:|
| Client SDK smoke checks | 7 | 0 |
| Broker integration tests | 19 | 0 |
| CLI tests | 7 | 0 |
| Broker Core checks | 22 | 0 |
| **Total** | **55** | **0** |

Selected output from the completed test execution:

    All SDK smoke tests passed.

    Ran 19 tests in 2.911s
    OK

    [PASS] Queue overflow confirmed

    Ran 7 tests in 0.339s
    OK

    [PASS] All tests completed successfully

    22/22 geçti

All four mandatory acceptance tests passed.

The total includes individual checks and test cases.
Some scenarios overlap between the test suites.
The full count assumes lsof is installed.

## 7. Performance Testing

Performance benchmarks are documented separately in README.md.

The recorded experiments include:

- 300000 measured latency samples.
- 3000000 messages measured in throughput experiments.
- Five payload sizes: 16, 64, 256, 512 and 1024 bytes.
- O0 and O2 compiler optimization profiles.
- Three repetitions per configuration.
- 60 successfully completed benchmark runs.
- 100 percent verified delivery in completed benchmark runs.

Raw results, benchmark source code and performance figures
are available in the benchmarks directory.

## 8. Testing Limitations

- Tests were executed on a single Linux workstation.
- Independent installation on another machine has not yet
  been verified.
- Performance results depend on the hardware and operating
  system conditions.
- Persistent delivery, replay after reconnection and
  distributed communication are outside the project scope.
- Message delivery is best-effort for connected and eligible
  subscribers.
