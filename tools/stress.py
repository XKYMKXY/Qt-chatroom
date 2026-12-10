#!/usr/bin/env python3
"""聊天室端到端压测：3+ 客户端并发、广播去重、私聊、主动退出、异常断开、
服务器重启后重连、连续快速发送。用法：

    python3 tools/stress.py --port 9300 --clients 5 --rounds 20
"""
import argparse
import json
import socket
import subprocess
import sys
import threading
import time

QT_LIB = "/home/cho/linuxdisk/Qt/6.11.2/gcc_64/lib"
SERVER = "build/manual/server/chatserver"


class Client:
    def __init__(self, name, port, host="127.0.0.1"):
        self.name = name
        self.sock = socket.create_connection((host, port), timeout=5)
        self.sock.settimeout(0.2)   # 让读线程周期性返回，close() 才能真正关闭 fd
        self.buf = b""
        self.messages = []
        self.lock = threading.Lock()
        self.closed = False
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        while not self.closed:
            try:
                data = self.sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            if not data:
                break
            self.buf += data
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                if line.strip():
                    with self.lock:
                        self.messages.append(json.loads(line))

    def send(self, obj):
        self.sock.sendall(json.dumps(obj, separators=(",", ":")).encode() + b"\n")

    def join(self):
        self.send({"type": "join", "name": self.name})
        return self.wait("join_ok", 3)

    def wait(self, mtype, timeout=3, pred=None, since=0):
        deadline = time.time() + timeout
        while time.time() < deadline:
            with self.lock:
                for m in self.messages[since:]:
                    if m.get("type") == mtype and (pred is None or pred(m)):
                        return m
            time.sleep(0.02)
        return None

    def take(self):
        with self.lock:
            out, self.messages = self.messages, []
            return out

    def close(self, rst=False):
        """rst=True：未读数据直接 RST（模拟异常掉线）；否则发 FIN 正常退出。

        读线程共享同一个 socket 对象会让 close() 不落地到系统调用，
        所以这里 detach 出裸 fd 再 os.close，保证内核立刻发包。
        """
        self.closed = True
        # Linux 上阻塞中的 recv 持有 socket 文件引用，close() 不会真正关闭内核 fd；
        # 先等读线程因超时退出，再关闭才会发包（FIN，或 SO_LINGER 的 RST）。
        self.reader.join(0.6)
        try:
            if rst:
                self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER,
                                     b"\x01\x00\x00\x00\x00\x00\x00\x00")
            else:
                self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        try:
            self.sock.close()
        except OSError:
            pass


def start_server(port, logpath):
    env = {**__import__("os").environ, "LD_LIBRARY_PATH": QT_LIB, "QT_QPA_PLATFORM": "offscreen"}
    p = subprocess.Popen([SERVER, "--port", str(port), "--log", logpath], env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
            return p
        except OSError:
            if p.poll() is not None:
                print(p.stdout.read().decode(errors="replace"))
                sys.exit("server exited early")
            time.sleep(0.05)
    sys.exit("server did not listen")


results = []


def check(name, ok, detail=""):
    results.append((name, ok, detail))
    print(("PASS " if ok else "FAIL ") + name + ((" — " + detail) if detail else ""))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=9300)
    ap.add_argument("--clients", type=int, default=5)
    ap.add_argument("--rounds", type=int, default=20)
    ap.add_argument("--log", default="/tmp/chatserver-test.log")
    args = ap.parse_args()
    port = args.port

    server = start_server(port, args.log)
    try:
        # 1. 多客户端同时加入，用户列表一致
        clients = [Client(f"user{i}", port) for i in range(args.clients)]
        for c in clients:
            c.join()
        time.sleep(0.4)
        joined_lists = []
        for c in clients:
            m = c.wait("userlist", 3, lambda m: len(m.get("users", [])) == args.clients)
            joined_lists.append(set(m["users"]) if m else set())
        expect = {f"user{i}" for i in range(args.clients)}
        check(f"{args.clients} 个客户端加入后用户列表一致",
              all(s == expect for s in joined_lists),
              f"各端列表 = {[len(s) for s in joined_lists]}")

        # 2. 广播：每条消息每个客户端恰好收到一次
        for c in clients:
            c.take()
        payload = "broadcast-check"
        clients[0].send({"type": "chat", "text": payload})
        time.sleep(0.4)
        counts = []
        for c in clients:
            msgs = [m for m in c.take() if m.get("type") == "message"]
            counts.append(len([m for m in msgs if m.get("text") == payload]))
        check("广播每条消息每个客户端恰好收到一次", counts == [1] * args.clients, f"counts={counts}")

        # 3. 私聊只送达双方
        for c in clients:
            c.take()
        clients[0].send({"type": "private", "to": clients[1].name, "text": "secret"})
        time.sleep(0.3)
        sender_gets = any(m.get("text") == "secret" for m in clients[0].take() if m.get("type") == "message")
        target_gets = any(m.get("text") == "secret" for m in clients[1].take() if m.get("type") == "message")
        others = sum(1 for c in clients[2:] if any(m.get("text") == "secret" for m in c.take()))
        check("私聊仅发送方与接收方收到", sender_gets and target_gets and others == 0,
              f"sender={sender_gets} target={target_gets} others={others}")

        # 4. 连续快速发送不丢不重
        for c in clients:
            c.take()
        fast = [f"fast-{i}" for i in range(args.rounds)]
        for text in fast:
            clients[0].send({"type": "chat", "text": text})
        time.sleep(0.8)
        recv = [m.get("text") for m in clients[2].take() if m.get("type") == "message"]
        ok = sorted(recv) == sorted(fast)
        check(f"连发 {args.rounds} 条消息不丢不重", ok, f"收到 {len(recv)}/{len(fast)}, 去重 {len(set(recv))}")

        # 5. 主动退出后用户列表更新
        leaving = clients.pop()
        before = len(clients[0].messages)
        leaving.close()
        time.sleep(0.5)
        m = clients[0].wait("userlist", 3,
                            lambda m: len(m.get("users", [])) == args.clients - 1
                            and leaving.name not in m["users"], since=before)
        check("客户端主动退出后其余端列表同步",
              m is not None and leaving.name not in m["users"],
              f"users={m['users'] if m else None}")

        # 6. 异常断开（RST）
        victim = clients.pop()
        victim.close(rst=True)
        time.sleep(0.5)
        m = clients[0].wait("userlist", 3, lambda m: len(m.get("users", [])) == args.clients - 2
                            and victim.name not in m["users"], since=before)
        check("客户端异常断开（RST）服务器不崩溃且列表同步",
              m is not None and victim.name not in m["users"] and server.poll() is None,
              f"users={m['users'] if m else None} alive={server.poll() is None}")

        # 7. 重名被拒绝
        dup = Client("user0", port)
        dup.send({"type": "join", "name": "user0"})
        m = dup.wait("join_fail", 3)
        check("重复昵称被服务器拒绝", m is not None and "占用" in m.get("reason", ""),
              f"reason={m.get('reason') if m else None}")
        dup.close()

        # 8. 服务器重启后重连
        for c in clients:
            c.close()
        server.terminate()
        server.wait(5)
        server = start_server(port, args.log)
        again = Client("user0", port)
        ok = again.join() is not None
        check("服务器重启后客户端可重新连接", ok)
        again.close()
    finally:
        server.terminate()
        try:
            server.wait(5)
        except subprocess.TimeoutExpired:
            server.kill()

    failed = [r for r in results if not r[1]]
    print(f"\n{len(results) - len(failed)}/{len(results)} 通过；日志：{args.log}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
