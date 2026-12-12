"""Loopback HTTP interoperability tests. The server is stopped in finally."""
import sys,subprocess,unittest,json,urllib.request,urllib.error
from pathlib import Path
import anyio
from mcp import Client
EXE=Path(sys.argv.pop(1)).resolve()
class HTTP(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.p=subprocess.Popen([str(EXE)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        try:
            line=cls.p.stdout.readline().strip()
            if not line.startswith('READY http://127.0.0.1:'):raise RuntimeError(line)
            cls.url=line.split(' ',1)[1]
        except BaseException:
            cls.p.kill();cls.p.wait();raise
    @classmethod
    def tearDownClass(cls):
        cls.p.terminate();cls.p.communicate(timeout=10)
    def post(self,method='ping',params=None,headers=None,modern=True):
        p=params or {}
        h={'Content-Type':'application/json','Accept':'application/json, text/event-stream'}
        if modern:
            p={**p,'_meta':{'io.modelcontextprotocol/protocolVersion':'2026-07-28','io.modelcontextprotocol/clientCapabilities':{},'io.modelcontextprotocol/clientInfo':{'name':'test','version':'1'}}}
            h.update({'Mcp-Protocol-Version':'2026-07-28','Mcp-Method':method})
            if method in ('tools/call','prompts/get','resources/read'):h['Mcp-Name']=p.get('name') or p.get('uri')
        h.update(headers or {})
        req=urllib.request.Request(self.url,data=json.dumps({'jsonrpc':'2.0','id':1,'method':method,'params':p}).encode(),headers=h)
        try:r=urllib.request.urlopen(req,timeout=5)
        except urllib.error.HTTPError as e:r=e
        with r:return r.status,json.loads(r.read()),dict(r.headers)
    def test_official_clients_both_eras(self):
        async def run():
            for mode in ('legacy','2026-07-28'):
                async with Client(self.url,mode=mode,read_timeout_seconds=8) as c:
                    assert {t.name for t in (await c.list_tools()).tools}=={'echo','ping'}
                    assert (await c.call_tool('ping',{})).structured_content['ok']
                    assert (await c.call_tool('echo',{'text':'Привет'})).content[0].text=='Привет'
                    assert (await c.list_resources()).resources[0].name=='About KariAdel'
                    assert 'C++20' in (await c.read_resource('kariadel://about')).contents[0].text
                    assert (await c.get_prompt('greeting',{'name':'Test'})).messages[0].content.text=='Hello, Test'
        anyio.run(run)
    def test_independent_stateless(self):
        for _ in range(3):
            status,body,h=self.post('tools/call',{'name':'ping'})
            self.assertEqual(status,200)
            self.assertTrue(body['result']['structuredContent']['ok'])
            self.assertFalse(any(k.lower()=='mcp-session-id' for k in h))
    def test_header_mismatch(self):
        for headers in ({'Mcp-Name':'echo'},{'Mcp-Method':'tools/list'},{'Mcp-Protocol-Version':'2025-11-25'}):
            status,body,_=self.post('tools/call',{'name':'ping'},headers)
            self.assertEqual((status,body['error']['code']),(400,-32020))
    def test_host_origin(self):
        for headers in ({'Host':'evil.example'},{'Origin':'https://evil.example'},{'Origin':'null'}):
            self.assertEqual(self.post(headers=headers)[0],403)
    def test_accept(self):
        self.assertEqual(self.post(headers={'Accept':'application/json'})[0],406)
    def test_session_not_supported(self):
        self.assertEqual(self.post(headers={'Mcp-Session-Id':'foreign'})[0],400)
    def test_missing_modern_metadata_is_bad_request(self):
        status,body,_=self.post(headers={'Mcp-Protocol-Version':'2026-07-28','Mcp-Method':'ping'},modern=False)
        self.assertEqual((status,body['error']['code']),(400,-32602))
    def test_resource_error_by_era(self):
        status,body,_=self.post('resources/read',{'uri':'kariadel://missing'})
        self.assertEqual((status,body['error']['code']),(400,-32602))
        status,body,_=self.post('resources/read',{'uri':'kariadel://missing'},modern=False)
        self.assertEqual((status,body['error']['code']),(200,-32002))
    def test_unknown_methods(self):
        self.assertEqual(self.post('unknown')[0],404)
    def test_legacy_no_session(self):
        status,body,_=self.post('tools/call',{'name':'ping'},modern=False)
        self.assertEqual(status,200)
        self.assertTrue(body['result']['structuredContent']['ok'])
    def test_no_privileged_tools(self):
        status,body,_=self.post('tools/call',{'name':'proc_run','arguments':{}})
        self.assertEqual(body['error']['code'],-32602)
if __name__=='__main__':unittest.main(verbosity=2)
