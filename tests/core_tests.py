#!/usr/bin/env python3
"""
Broker Core (Üye 1) bağlantı ve kaynak yönetimi testleri.
Üye 3'ün kabul testlerinden (tests/test_*.py) ayrıdır.

Kullanım:  make && python3 tests/core_tests.py [./broker]

Her test kendi broker sürecini başlatır, bitince SIGTERM/SIGINT ile kapatır
ve çıkış kodunu, socket dosyasının silindiğini kontrol eder.
"""
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time

BROKER = sys.argv[1] if len(sys.argv) > 1 else "./broker"
MAX_CLIENTS = 64
MAX_MESSAGE_LEN = 1024
MAX_LINE_LEN = 4 + 64 + 1 + MAX_MESSAGE_LEN

results = []
started = []          # test istisna atsa bile süreçler öldürülsün diye


class Broker:
    def __init__(self):
        self.dir = tempfile.mkdtemp(prefix="pb")
        self.path = os.path.join(self.dir, "b.sock")
        self.log = open(os.path.join(self.dir, "broker.log"), "w+")
        # stdin=/dev/null: fd sayımında miras alınan stdin karışmasın
        self.p = subprocess.Popen([BROKER, "--socket", self.path],
                                  stdin=subprocess.DEVNULL,
                                  stdout=self.log, stderr=subprocess.STDOUT)
        started.append(self)
        for _ in range(100):
            if os.path.exists(self.path):
                return
            time.sleep(0.02)
        raise RuntimeError("broker başlamadı")

    def stop(self, sig=signal.SIGTERM):
        self.p.send_signal(sig)
        code = self.p.wait(timeout=5)
        gone = not os.path.exists(self.path)
        self.log.close()
        return code, gone

    def cleanup(self):
        if self.p.poll() is None:      # test yarıda kaldıysa süreci öldür
            self.p.kill()
            self.p.wait()
        self.log.close()
        shutil.rmtree(self.dir, ignore_errors=True)

    def logtext(self):
        self.log.flush()
        with open(self.log.name) as f:
            return f.read()


def conn(b, timeout=0.3):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(b.path)
    s.settimeout(timeout)
    return s


def recv_all(s, wait=0.3):
    """Gelen veriyi zaman aşımı olana kadar toplar."""
    s.settimeout(wait)
    data = b""
    try:
        while True:
            chunk = s.recv(65536)
            if not chunk:
                break
            data += chunk
    except (socket.timeout, BlockingIOError):
        pass
    except ConnectionResetError:
        pass
    return data


def recv_until(s, expected, timeout=5.0):
    """Beklenen byte sayısına ulaşana kadar okur (yavaş testler için)."""
    s.settimeout(0.2)
    data = b""
    end = time.time() + timeout
    while len(data) < expected and time.time() < end:
        try:
            chunk = s.recv(65536)
            if not chunk:
                break
            data += chunk
        except socket.timeout:
            pass
    return data


def gets_eof(s, timeout=1.0):
    """Karşı taraf bağlantıyı kapattı mı? (bekleyen veriyi atlayıp EOF arar)"""
    s.settimeout(timeout)
    try:
        while s.recv(65536):
            pass
        return True
    except ConnectionResetError:
        return True
    except socket.timeout:
        return False


def check(name, cond, detail=""):
    results.append((name, cond))
    print(("PASS " if cond else "FAIL ") + name + ("" if cond else "  -> " + detail))


# ---------------------------------------------------------------------------

def t_multi_clients():
    b = Broker()
    subs = [conn(b) for _ in range(MAX_CLIENTS - 1)]
    pub = conn(b)
    for s in subs:
        s.sendall(b"SUB load\n")
    ok_acks = sum(recv_all(s, 0.5) == b"OK SUB load\n" for s in subs)
    pub.sendall(b"PUB load hello\n")
    got = sum(recv_all(s, 0.5) == b"MSG load hello\n" for s in subs)
    check("64 istemci aynı anda bağlı; 63 abone mesajı aldı",
          ok_acks == MAX_CLIENTS - 1 and got == MAX_CLIENTS - 1,
          f"ack={ok_acks} msg={got}")

    # 65. bağlantı reddedilir (broker kapatır), mevcutlar etkilenmez.
    extra = conn(b)
    extra_closed = False
    try:
        extra.settimeout(1.0)
        extra_closed = extra.recv(10) == b""
    except (ConnectionResetError, BrokenPipeError):
        extra_closed = True
    except socket.timeout:
        pass
    pub.sendall(b"PUB load again\n")
    still = recv_all(subs[0], 0.5) == b"MSG load again\n"
    check("65. bağlantı reddedildi, diğerleri çalışmaya devam ediyor",
          extra_closed and still, f"closed={extra_closed} still={still}")
    for s in subs + [pub, extra]:
        s.close()
    code, gone = b.stop()
    check("kapanış: çıkış kodu 0 ve socket dosyası silindi", code == 0 and gone,
          f"code={code} gone={gone}")


def t_partial_and_batched():
    b = Broker()
    a, pub = conn(b), conn(b)
    # Komut byte byte gönderiliyor: broker parçaları biriktirmeli.
    for ch in b"SUB part\n":
        a.send(bytes([ch]))
        time.sleep(0.005)
    check("parçalı komut (byte byte) birleştirildi",
          recv_all(a) == b"OK SUB part\n")

    # Tek write() içinde birden fazla komut + son komut yarım.
    pub.sendall(b"PUB part 1\nPUB part 2\nPUB part 3\nPUB pa")
    time.sleep(0.1)
    pub.sendall(b"rt 4\n")
    check("tek okumada birden fazla komut + yarım komut",
          recv_all(a) == b"MSG part 1\nMSG part 2\nMSG part 3\nMSG part 4\n"
          and recv_all(pub) == b"OK PUB part\n" * 4)

    pub.sendall(b"PUB part crlf\r\n")
    check("CRLF satır sonu kabul edildi", recv_all(a) == b"MSG part crlf\n")
    recv_all(pub)

    # Tam sınırda mesaj (1024 byte) iletilir, 1025 reddedilir.
    body = b"x" * MAX_MESSAGE_LEN
    pub.sendall(b"PUB part " + body + b"\n")
    ok1 = recv_until(a, len(b"MSG part \n") + len(body)) == b"MSG part " + body + b"\n"
    ok1 = ok1 and recv_all(pub) == b"OK PUB part\n"
    pub.sendall(b"PUB part " + body + b"x\n")
    ok2 = recv_all(pub) == b"ERR MESSAGE_TOO_LONG\n" and recv_all(a, 0.2) == b""
    check("1024 byte mesaj iletildi, 1025 byte reddedildi", ok1 and ok2)

    # Satır sınırını çok aşan veri (birden fazla read()'e yayılan) tek hata
    # üretir, bağlantı açık kalır ve sonraki komut çalışır.
    pub.sendall(b"PUB part " + b"y" * 10000 + b"\nPUB part after\n")
    reply = recv_all(pub, 0.5)
    check("çok uzun satır: tek ERR, bağlantı açık, sonraki komut işlendi",
          reply == b"ERR MESSAGE_TOO_LONG\nOK PUB part\n"
          and recv_all(a) == b"MSG part after\n", repr(reply[:80]))
    a.close(); pub.close()
    code, gone = b.stop(signal.SIGINT)
    check("SIGINT ile kapanış: çıkış kodu 0, socket silindi", code == 0 and gone)


def t_slow_subscriber():
    b = Broker()
    fast, pub = conn(b), conn(b)
    slow = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    slow.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
    slow.connect(b.path)
    for s in (fast, slow):
        s.sendall(b"SUB s\n")
    recv_all(fast); recv_all(slow)

    # slow hiç okumuyor. ~200 KB yayın: slow'un 64 KB kuyruğu taşmalı.
    n, body = 200, b"z" * 1000
    line = b"PUB s " + body + b"\n"
    expected_msg = len(b"MSG s \n") + len(body)
    t0 = time.time()
    fast_data = b""
    pub_data = b""
    for i in range(n):
        pub.settimeout(5.0)            # recv_all zaman aşımını değiştirir; gönderim bloklu olsun
        pub.sendall(line)
        fast_data += recv_all(fast, 0.001) if i % 10 == 0 else b""
        pub_data += recv_all(pub, 0.001) if i % 10 == 0 else b""
    fast_data += recv_until(fast, n * expected_msg - len(fast_data))
    pub_data += recv_until(pub, n * len(b"OK PUB s\n") - len(pub_data))
    elapsed = time.time() - t0
    check("hızlı abone tüm mesajları aldı (yavaş abone okumuyor)",
          len(fast_data) == n * expected_msg, f"{len(fast_data)} / {n * expected_msg}")
    check("yayıncı tüm OK PUB yanıtlarını aldı", pub_data == b"OK PUB s\n" * n,
          f"{len(pub_data)} byte")
    check(f"yayıncı bloklanmadı ({elapsed:.2f}s < 3s)", elapsed < 3.0)

    # Broker yavaş aboneyi kapatmış olmalı: okuyunca sonunda EOF gelir.
    total, closed = 0, False
    slow.settimeout(1.0)
    try:
        while True:
            chunk = slow.recv(65536)
            if not chunk:
                closed = True
                break
            total += len(chunk)
    except (socket.timeout, ConnectionResetError):
        closed = isinstance(sys.exc_info()[1], ConnectionResetError)
    check("yavaş abone kuyruk taşmasıyla kapatıldı", closed and total < n * expected_msg,
          f"closed={closed} got={total}")
    check("broker logunda yavaş istemci kaydı", "yavaş istemci" in b.logtext())
    for s in (fast, pub, slow):
        s.close()
    code, gone = b.stop()
    check("kapanış temiz", code == 0 and gone)


def t_abrupt_disconnect_and_cleanup():
    b = Broker()
    a, c, pub = conn(b), conn(b), conn(b)
    a.sendall(b"SUB d\n"); c.sendall(b"SUB d\n")
    recv_all(a); recv_all(c)

    # a: yarım komut bırakıp okunmamış veriyle RST ile kopar.
    pub.sendall(b"PUB d before\n"); recv_all(pub)
    a.sendall(b"PUB d half")
    a.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\x01\x00\x00\x00\x00\x00\x00\x00")
    a.close()
    time.sleep(0.1)
    pub.sendall(b"PUB d after\n")
    ok = recv_all(pub) == b"OK PUB d\n" and recv_all(c).endswith(b"MSG d after\n")
    check("ani kopma (yarım komut + okunmamış veri) diğerlerini etkilemedi", ok)

    # Abonelik temizlendi mi? Yeni istemci a'nın boşalan slotunu alır;
    # SUB yapmadığı sürece 'd' mesajı almamalı.
    n = conn(b)
    time.sleep(0.05)
    pub.sendall(b"PUB d ghost\n"); recv_all(pub)
    check("kopan istemcinin aboneliği temizlendi (slot yeniden kullanımı)",
          recv_all(n) == b"" and recv_all(c) == b"MSG d ghost\n")

    # Çok sayıda bağlan-kop döngüsü: slot/fd sızıntısı olursa 64'ü aşınca
    # yeni bağlantılar reddedilir.
    # Her turda OK SUB beklenir: test broker'dan hızlı bağlanıp listen
    # kuyruğunu doldurmasın (macOS'ta dolu kuyruk ECONNREFUSED verir).
    churn_ok = 0
    for _ in range(300):
        x = conn(b, 1.0)
        x.sendall(b"SUB churn\n")
        churn_ok += recv_until(x, len(b"OK SUB churn\n"), 1.0) == b"OK SUB churn\n"
        x.close()
    time.sleep(0.2)
    y = conn(b)
    y.sendall(b"SUB churn\n")
    check("300 bağlan-kop sonrası yeni istemci hâlâ kabul ediliyor",
          churn_ok == 300 and recv_all(y) == b"OK SUB churn\n", f"churn_ok={churn_ok}")

    # Broker'ın açık fd sayısı: dinleyen + 4 bağlı istemci (c, pub, n, y)
    # + stdin/stdout/stderr. lsof varsa kontrol et.
    try:
        for _ in range(10):            # broker son kopmaları işlesin diye kısa bekleme
            out = subprocess.run(["lsof", "-p", str(b.p.pid)], capture_output=True,
                                 text=True, timeout=5).stdout
            unix = [l for l in out.splitlines() if " unix " in l]
            if len(unix) == 5:
                break
            time.sleep(0.2)
        check(f"fd sızıntısı yok (açık unix socket = {len(unix)}, beklenen 5)",
              len(unix) == 5, "\n" + "\n".join(unix) + "\n" + b.logtext()[-600:])
    except (FileNotFoundError, subprocess.TimeoutExpired):
        print("SKIP lsof yok")
    for s in (c, pub, n, y):
        s.close()
    code, gone = b.stop()
    check("kapanış temiz", code == 0 and gone)


def t_shutdown_with_clients():
    b = Broker()
    socks = [conn(b) for _ in range(10)]
    for s in socks:
        s.sendall(b"SUB k\n")
    socks[0].sendall(b"PUB k yarim")   # yarım komut tamponda kalır
    time.sleep(0.1)
    code, gone = b.stop()
    eof = all(gets_eof(s) for s in socks)
    check("bağlı istemciler varken SIGTERM: çıkış 0, socket silindi, istemciler EOF aldı",
          code == 0 and gone and eof, f"code={code} gone={gone}")
    for s in socks:
        s.close()


def t_stale_socket():
    b = Broker()
    path = b.path
    b.p.kill()                         # SIGKILL: socket dosyası geride kalır
    b.p.wait()
    b.log.close()
    stale = os.path.exists(path)
    p = subprocess.Popen([BROKER, "--socket", path], stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(0.3)
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(path); s.settimeout(0.5)
        s.sendall(b"SUB x\n")
        ok = recv_all(s) == b"OK SUB x\n"
        s.close()
        p.send_signal(signal.SIGTERM)
        code = p.wait(timeout=5)
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
    check("SIGKILL sonrası bayat socket temizlenip yeniden başlatıldı",
          stale and ok and code == 0)


if __name__ == "__main__":
    for t in (t_multi_clients, t_partial_and_batched, t_slow_subscriber,
              t_abrupt_disconnect_and_cleanup, t_shutdown_with_clients,
              t_stale_socket):
        print(f"--- {t.__name__}")
        try:
            t()
        except Exception as e:      # bir test patlarsa diğerleri yine çalışsın
            check(t.__name__ + " (istisna)", False, repr(e))
        finally:
            while started:
                started.pop().cleanup()
    failed = [n for n, ok in results if not ok]
    print(f"\n{len(results) - len(failed)}/{len(results)} geçti")
    sys.exit(1 if failed else 0)
