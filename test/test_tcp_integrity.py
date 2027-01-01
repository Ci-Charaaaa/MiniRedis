import socket
import time

HOST, PORT = "127.0.0.1", 6379


def connect():
    s = socket.create_connection((HOST, PORT))
    s.settimeout(3)
    return s


def read_lines(s, n):
    data = b""
    while data.count(b"\n") < n:
        chunk = s.recv(4096)
        if not chunk:
            raise RuntimeError("server closed the connection")
        data += chunk
    return data


def test_split():
    s = socket.create_connection((HOST, PORT))
    s.settimeout(3)

    s.sendall(b"SET split Al")
    time.sleep(0.2)
    s.sendall(b"ice\n")
    read_lines(s, 1)

    s.sendall(b"GET split\n")
    result = read_lines(s, 1)
    s.close()

    assert result.endswith(b"\n")
    assert b"Alice" in result
    print("PASS split request: Alice")


def test_merge():
    s = connect()
    s.sendall(b"SET multi 1\nGET multi\n")
    result = read_lines(s, 2)
    s.close()

    assert result.count(b"\n") >= 2
    assert b"1" in result
    print("PASS merged requests: two responses")


def test_long_response():
    s = connect()
    value = b"A" * 2000

    s.sendall(b"SET big " + value + b"\n")
    read_lines(s, 1)

    s.sendall(b"GET big\n")
    result = read_lines(s, 1)
    s.close()

    assert result.endswith(b"\n")
    assert value in result
    print("PASS long response: 2000 bytes complete")


def test_disconnect():
    s = connect()
    s.sendall(b"SET half A")
    s.close()
    time.sleep(0.2)

    s = connect()
    s.sendall(b"GET half\n")
    result = read_lines(s, 1)
    s.close()

    assert result.endswith(b"\n")
    print("PASS disconnect: server still accepts a new client")


def test_slow_reader():
    s = connect()
    value = b"B" * 3500

    s.sendall(b"SET slow " + value + b"\n")
    read_lines(s, 1)

    s.sendall(b"GET slow\n")
    time.sleep(1)
    result = read_lines(s, 1)
    s.close()

    assert result.endswith(b"\n")
    assert value in result
    print("PASS slow reader: 3500 bytes complete")


if __name__ == "__main__":
    tests = [
        ("split request", test_split),
        ("merged requests", test_merge),
        ("long response", test_long_response),
        ("client disconnect", test_disconnect),
        ("slow reader", test_slow_reader),
    ]

    for name, fn in tests:
        try:
            fn()
        except Exception as exc:
            print(f"FAIL {name}: {exc}")
        else:
            print(f"DONE {name}")
