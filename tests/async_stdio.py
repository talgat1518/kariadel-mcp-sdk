"""Process-level cooperative STDIO cancellation with harmless fixtures."""
import json
import queue
import subprocess
import sys
import threading
import time
import unittest
from pathlib import Path

EXE = Path(sys.argv.pop(1)).resolve()
META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
        "io.modelcontextprotocol/clientCapabilities": {}}

class Peer:
    def __init__(self, modern):
        self.modern = modern
        self.proc = subprocess.Popen([str(EXE)], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.rows = queue.Queue()
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()
        self.serial = 100
    def read(self):
        for line in self.proc.stdout:
            self.rows.put(json.loads(line))
        self.rows.put(None)
    def send(self, row):
        self.proc.stdin.write(json.dumps(row).encode() + b"\n")
        self.proc.stdin.flush()
    def req(self, method, id, params=None):
        params = dict(params or {})
        if self.modern:
            params["_meta"] = META
        self.send({"jsonrpc":"2.0","id":id,"method":method,"params":params})
    def call(self, id, name):
        self.req("tools/call", id, {"name":name})
    def cancel(self, id):
        self.send({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":id}})
    def get(self):
        row = self.rows.get(timeout=8)
        if row is None:
            raise AssertionError("unexpected EOF")
        return row
    def start(self):
        if self.modern:
            self.req("server/discover", 1)
        else:
            self.req("initialize",1,{"protocolVersion":"2025-11-25","capabilities":{},
                                      "clientInfo":{"name":"fixture","version":"1"}})
        assert self.get()["id"] == 1
        if not self.modern:
            self.send({"jsonrpc":"2.0","method":"notifications/initialized"})
    def status(self):
        self.serial += 1
        self.call(self.serial,"fixture_status")
        row = self.get()
        assert row["id"] == self.serial, row
        return row["result"]["structuredContent"]
    def until(self, predicate):
        deadline = time.monotonic()+2
        while time.monotonic()<deadline:
            s = self.status()
            if predicate(s):
                return
            time.sleep(.015)
        raise AssertionError("fixture counter did not reach expected value")
    def close(self):
        try:
            self.proc.stdin.close()
            self.proc.wait(timeout=8)
            self.reader.join(timeout=2)
            assert self.proc.returncode == 0, self.proc.stderr.read()
        finally:
            if self.proc.poll() is None:
                self.proc.kill()
                self.proc.wait()
            self.proc.stdout.close()
            self.proc.stderr.close()

class AsyncStdio(unittest.TestCase):
    def test_cancellation_and_overlap(self):
        for modern in (False, True):
            with self.subTest(modern=modern):
                p = Peer(modern)
                try:
                    p.start()
                    p.call(2,"fixture_wait")
                    p.until(lambda s:s["started"] == 1)
                    p.call("2","fixture_wait")
                    p.until(lambda s:s["started"] == 2)
                    p.req("ping",2)
                    duplicate=p.get()
                    self.assertIsNone(duplicate["id"])
                    self.assertEqual(duplicate["error"]["code"],-32600)
                    p.call(3,"fixture_wait")
                    p.call(4,"fixture_wait")
                    p.call(5,"fixture_wait")
                    full=p.get()
                    self.assertEqual(full["id"],5)
                    self.assertIn("error",full)
                    p.cancel(3)
                    p.cancel(4)
                    p.cancel(999)
                    p.cancel(2)
                    p.cancel("2")
                    p.until(lambda s:s["stopped"] == 2)
                    p.req("ping",6)
                    self.assertEqual(p.get()["id"],6)
                    # Both queued jobs were cancelled before a worker became available.
                    self.assertEqual(p.status()["started"],2)
                    self.assertEqual(p.status()["finished"],0)
                    # Any response for a cancelled ID would break status/ping checks.
                    with self.assertRaises(queue.Empty):
                        p.rows.get(timeout=.1)
                finally:
                    p.close()
    def test_eof_cancels_running_work(self):
        p=Peer(True)
        try:
            p.start()
            p.call(2,"fixture_wait")
            p.until(lambda s:s["started"]==1)
        finally:
            p.close()
        self.assertIsNone(p.rows.get(timeout=1))
if __name__ == "__main__":
    unittest.main(verbosity=2)
