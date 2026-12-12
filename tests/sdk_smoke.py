"""Independent interoperability check using the installed official Python SDK."""
import sys
from pathlib import Path
import anyio
from mcp import Client,ClientSession,StdioServerParameters
from mcp.client.stdio import stdio_client

async def main():
    params=StdioServerParameters(command=str(Path(sys.argv[1]).resolve()))
    async with stdio_client(params) as (read,write):
        async with ClientSession(read,write) as session:
            initialized=await session.initialize()
            assert initialized.server_info.name=='KariAdel Native MCP'
            listed=await session.list_tools()
            assert {tool.name for tool in listed.tools}=={'echo','ping'}
            value=await session.call_tool('ping',{})
            assert not value.is_error and value.structured_content['ok']
            value=await session.call_tool('echo',{'text':'Привет 🌍'})
            assert not value.is_error and value.content[0].text=='Привет 🌍'
            resources=await session.list_resources()
            assert len(resources.resources)==1
            data=await session.read_resource('kariadel://about')
            assert 'C++20' in data.contents[0].text
            prompts=await session.list_prompts()
            assert prompts.prompts[0].name=='greeting'
            greeting=await session.get_prompt('greeting',{'name':'KariAdel'})
            assert greeting.messages[0].content.text=='Hello, KariAdel'
            assert not (await session.list_resource_templates()).resource_templates
            print('Official MCP Python SDK legacy: tools, resources, prompts passed')
    async with Client(params,mode='2026-07-28',read_timeout_seconds=8) as client:
        assert client.protocol_version=='2026-07-28',client.protocol_version
        listed=await client.list_tools()
        assert {tool.name for tool in listed.tools}=={'echo','ping'}
        value=await client.call_tool('ping',{})
        assert not value.is_error and value.structured_content['ok']
        value=await client.call_tool('echo',{'text':'Привет 🌍'})
        assert not value.is_error and value.content[0].text=='Привет 🌍'
        resources=await client.list_resources()
        assert len(resources.resources)==1
        data=await client.read_resource('kariadel://about')
        assert 'C++20' in data.contents[0].text
        prompts=await client.list_prompts()
        assert prompts.prompts[0].name=='greeting'
        greeting=await client.get_prompt('greeting',{'name':'KariAdel'})
        assert greeting.messages[0].content.text=='Hello, KariAdel'
        assert not (await client.list_resource_templates()).resource_templates
        print('Official MCP Python SDK modern: tools, resources, prompts passed')
anyio.run(main)
