# echo.py [ADDRESS] [SECONDS]: what tests/services/test_tunnel.cpp wants behind the gateway in the game servers' place: everything comes back.
import socket, sys, threading, time
A = sys.argv[1] if len(sys.argv) > 1 else '127.0.0.1'
def stream(c):
    with c:
        while d := c.recv(65536): c.sendall(d)
def streams(port):
    s = socket.create_server((A, port), backlog=64)
    while True: threading.Thread(target=stream, args=(s.accept()[0],), daemon=True).start()
def datagrams(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind((A, port))
    while True:
        try: d, a = s.recvfrom(65536); s.sendto(d, a)
        except OSError: pass
for f, p in (streams, 10073), (streams, 10078), (datagrams, 50000), (datagrams, 50001): threading.Thread(target=f, args=(p,), daemon=True).start()
time.sleep(float(sys.argv[2]) if len(sys.argv) > 2 else 1e9)
