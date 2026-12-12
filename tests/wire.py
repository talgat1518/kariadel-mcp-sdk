"""Black-box tests of the native executable. No user data or live account."""
import json
import subprocess
import sys
import unittest
from pathlib import Path

EXE=Path(sys.argv.pop(1)).resolve()
META={
    'io.modelcontextprotocol/protocolVersion':'2026-07-28',
    'io.modelcontextprotocol/clientCapabilities':{},
    'io.modelcontextprotocol/clientInfo':{'name':'wire-test','version':'1'},
}
def req(method,params=None,id=1):
    return {'jsonrpc':'2.0','id':id,'method':method,'params':params or {}}
def modern(method,params=None,id=1):
    return req(method,{**(params or {}),'_meta':META},id)
def init(version='2025-11-25'):
    return req('initialize',{'protocolVersion':version,'capabilities':{},'clientInfo':{'name':'wire-test','version':'1'}})
def ready():
    return {'jsonrpc':'2.0','method':'notifications/initialized'}
def exchange(*frames):
    raw=b'\n'.join(f if isinstance(f,bytes) else json.dumps(f,ensure_ascii=False).encode() for f in frames)+b'\n'
    result=subprocess.run([str(EXE)],input=raw,capture_output=True,timeout=8,check=True)
    return [json.loads(line) for line in result.stdout.splitlines()]
class Wire(unittest.TestCase):
    def test_legacy_all_versions(self):
        for version in ('2024-11-05','2025-03-26','2025-06-18','2025-11-25'):
            rows=exchange(init(version),ready(),req('tools/list',id=2),req('tools/call',{'name':'ping'},3))
            self.assertEqual(rows[0]['result']['protocolVersion'],version)
            self.assertEqual({t['name'] for t in rows[1]['result']['tools']},{'ping','echo'})
            self.assertTrue(rows[2]['result']['structuredContent']['ok'])
            self.assertNotIn('resultType',rows[2]['result'])
    def test_legacy_fallback(self):
        self.assertEqual(exchange(init('2026-07-28'))[0]['result']['protocolVersion'],'2025-11-25')
    def test_legacy_requires_handshake(self):
        self.assertIn('error',exchange(req('tools/list'))[0])
        self.assertIn('error',exchange(init(),req('tools/list'))[1])
    def test_modern_discovery(self):
        a,b,c=exchange(modern('server/discover'),modern('tools/list',id=2),modern('tools/call',{'name':'echo','arguments':{'text':'Привет 🌍'}},'call-3'))
        self.assertIn('2026-07-28',a['result']['supportedVersions'])
        self.assertEqual(a['result']['resultType'],'complete')
        self.assertEqual(b['result']['_meta']['io.modelcontextprotocol/serverInfo']['name'],'KariAdel Native MCP')
        self.assertEqual(c['id'],'call-3')
        self.assertEqual(c['result']['content'][0]['text'],'Привет 🌍')
    def test_modern_inline(self):
        self.assertEqual(exchange(modern('ping'))[0]['result']['resultType'],'complete')
    def test_unsupported_version(self):
        p=dict(META);p['io.modelcontextprotocol/protocolVersion']='2099-01-01'
        r=exchange(req('server/discover',{'_meta':p}))[0]
        self.assertEqual(r['error']['code'],-32022)
        self.assertIn('2026-07-28',r['error']['data']['supported'])
    def test_missing_modern_capabilities(self):
        p=dict(META);p.pop('io.modelcontextprotocol/clientCapabilities')
        self.assertEqual(exchange(req('ping',{'_meta':p}))[0]['error']['code'],-32602)
    def test_optional_modern_client_info(self):
        p=dict(META);p.pop('io.modelcontextprotocol/clientInfo')
        self.assertEqual(exchange(req('ping',{'_meta':p}))[0]['result']['resultType'],'complete')
        p['io.modelcontextprotocol/clientInfo']={'name':'missing-version'}
        self.assertEqual(exchange(req('ping',{'_meta':p}))[0]['error']['code'],-32602)
    def test_modern_metadata_required_on_every_request(self):
        rows=exchange(modern('ping'),req('ping'),req('ping',{'_meta':[]}))
        self.assertEqual([r['error']['code'] for r in rows[1:]],[-32602,-32602])
    def test_no_initialize_in_modern_request(self):
        self.assertEqual(exchange(modern('initialize'))[0]['error']['code'],-32601)
    def test_prompt_resource_errors(self):
        rows=exchange(modern('prompts/get',{'name':'greeting'}),modern('resources/read',{'uri':'file:///outside'}))
        self.assertEqual(rows[0]['error']['code'],-32602)
        self.assertEqual(rows[1]['error']['code'],-32602)
        legacy=exchange(init(),ready(),req('resources/read',{'uri':'kariadel://missing'}))
        self.assertEqual(legacy[-1]['error']['code'],-32002)
    def test_no_era_switch(self):
        r=exchange(init(),ready(),modern('tools/list'),req('tools/list',id=4))
        self.assertIn('error',r[1])
        self.assertIn('tools',r[2]['result'])
    def test_errors(self):
        for bad in (b'{',b'{"x":1,"x":2}',b'{"x":"\\ud800"}',b'{"x":"\xff"}',b'{"x":01}',b'{"x":1.}',b'{"x":1e+}'):
            self.assertEqual(exchange(bad)[0]['error']['code'],-32700)
        for bad in ([],None,{'jsonrpc':'1.0','method':'ping','id':1},req('ping',id=True),req('ping',id=1.2)):
            self.assertEqual(exchange(bad)[0]['error']['code'],-32600)
    def test_unknown_and_bad_arguments(self):
        rows=exchange(init(),ready(),req('not/implemented'),req('tools/call',{'name':'no_such_tool'}),req('tools/call',{'name':'echo','arguments':{'text':4}}))
        self.assertEqual(rows[1]['error']['code'],-32601)
        self.assertEqual(rows[2]['error']['code'],-32602)
        self.assertTrue(rows[3]['result']['isError'])
    def test_unicode_escaped(self):
        rows=exchange(init(),ready(),b'{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"echo","arguments":{"text":"\\ud83c\\udf0d\\u0000"}}}')
        self.assertEqual(rows[1]['result']['content'][0]['text'],'🌍\0')
    def test_frame_and_depth_limits(self):
        rows=exchange(b'x'*(1024*1024+1),b'['*70+b'0'+b']'*70,init(),ready(),req('ping'))
        self.assertEqual([x['error']['code'] for x in rows[:2]],[-32700,-32700])
        self.assertIn('result',rows[-1])
    def test_notifications_do_not_reply(self):
        rows=exchange(init(),ready(),{'jsonrpc':'2.0','method':'notifications/cancelled','params':{'requestId':123}},req('ping'))
        self.assertEqual(len(rows),2)
    def test_unknown_tool_no_execution(self):
        self.assertEqual(exchange(modern('tools/call',{'name':'proc_run','arguments':{'command':'not executed'}}))[0]['error']['code'],-32602)
if __name__=='__main__': unittest.main(verbosity=2)
