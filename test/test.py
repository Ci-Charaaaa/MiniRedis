import socket, time

HOST, PORT = "127.0.0.1", 6379

def connect():
    s = socket.create_connection((HOST, PORT))
    s.settimeout(2)
    return s

def read_line(s):
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(4096)
        if not chunk:
            break
        data += chunk
    return data

def read_lines(s, n):
    data = b""
    while data.count(b"\n") < n:
        chunk = s.recv(4096)
        if not chunk:
            break
        data += chunk
    return data