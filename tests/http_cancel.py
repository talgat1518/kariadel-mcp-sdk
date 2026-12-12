"""Loopback-only modern Streamable HTTP disconnect cancellation."""
import http.client
import json
import socket
import subprocess
import sys
import time
import unittest
from pathlib import Path
from urllib.parse import urlsplit

EXE=Path(sys.argv.pop(1)).resolve()
META={"io.modelcontextprotocol/protocolVersion":"2026-07-28",
      "io.modelcontextprotocol/clientCapabilities":{}}

class Fixture(unittest.TestCase):
    def setUp(self):
        self.p=subprocess.Popen([str(EXE),"--async-fixtures"],stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE,text=True)
        self.addCleanup(self.stop)
        ready=self.p.stdout.readline().strip()
        self.assertTrue(ready.startswith("READY http://127.0.0.1:"))
        self.url=urlsplit(ready.split(" ",1)[1])
        self.connections=[]
        self.addCleanup(self.close_connections)
    def stop(self):
        if self.p.poll() is None:
            self.p.terminate()
        self.p.communicate(timeout=10)
    def close_connections(self):
        for c,r in self.connections:
            r.close()
            c.close()
    def post(self,name,id=1,args=None,modern=True,extra=None):
        params={"name":name,"arguments":args or {}}
        headers={"Content-Type":"application/json","Accept":"application/json, text/event-stream"}
        if modern:
            params["_meta"]=META
            headers.update({"MCP-Protocol-Version":"2026-07-28","Mcp-Method":"tools/call","Mcp-Name":name})
        headers.update(extra or {})
        conn=http.client.HTTPConnection(self.url.hostname,self.url.port,timeout=8)
        conn.request("POST",self.url.path,json.dumps({"jsonrpc":"2.0","id":id,"method":"tools/call","params":params}),headers)
        response=conn.getresponse()
        self.connections.append((conn,response))
        return conn,response
    def counters(self):
        c,r=self.post("fixture_status")
        try:
            self.assertEqual(r.status,200)
            return json.loads(r.read())["result"]["structuredContent"]
        finally:
            r.close();c.close()
            self.connections.remove((c,r))
    def until(self,predicate):
        deadline=time.monotonic()+2
        while time.monotonic()<deadline:
            state=self.counters()
            if predicate(state):return state
            time.sleep(.02)
        self.fail("counter condition not reached")
    def open_stream(self,id):
        c,r=self.post("fixture_wait",id)
        self.assertEqual(r.status,200)
        self.assertEqual(r.getheader("Content-Type"),"text/event-stream")
        self.assertEqual(r.getheader("X-Accel-Buffering"),"no")
        self.assertEqual(r.readline(),b": ready\n")
        self.assertEqual(r.readline(),b"\n")
        return c,r
    def test_disconnect_isolated_from_same_id(self):
        c1,r1=self.open_stream(77)
        self.until(lambda s:s["started"]==1)
        c2,r2=self.open_stream(77)
        self.until(lambda s:s["started"]==2)
        # Close the actual TCP connection, not just the local result object.
        c1.sock.shutdown(socket.SHUT_RDWR)
        r1.close();c1.close()
        state=self.until(lambda s:s["stopped"]==1)
        self.assertEqual(state["finished"],0)
        self.assertEqual(r2.readline(),b"event: message\n")
        line=r2.readline()
        self.assertTrue(line.startswith(b"data: "))
        result=json.loads(line[6:])
        self.assertEqual(result["id"],77)
        self.assertEqual(result["result"]["content"][0]["text"],"fixture finished")
        self.assertEqual(r2.readline(),b"\n")
        self.assertEqual(r2.read(),b"")
        self.assertEqual(self.counters(),{"started":2,"stopped":1,"finished":1})
        _,r=self.post("ping")
        self.assertTrue(json.loads(r.read())["result"]["structuredContent"]["ok"])
    def test_invalid_requests_never_start_job(self):
        _,r=self.post("fixture_wait",args={"unexpected":True})
        self.assertTrue(json.loads(r.read())["result"]["isError"])
        _,r=self.post("fixture_wait",modern=False)
        self.assertIn("error",json.loads(r.read()))
        _,r=self.post("fixture_wait",extra={"Origin":"https://invalid.example"})
        self.assertEqual(r.status,403)
        r.read()
        self.assertEqual(self.counters(),{"started":0,"stopped":0,"finished":0})
if __name__=="__main__":
    unittest.main(verbosity=2)
