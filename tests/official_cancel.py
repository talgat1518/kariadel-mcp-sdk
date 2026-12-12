import sys
from pathlib import Path
import anyio
from mcp import Client,ClientSession,StdioServerParameters
from mcp.client.stdio import stdio_client
async def verify(client):
    scope=anyio.CancelScope()
    async def waiting():
        with scope:
            await client.call_tool("fixture_wait",{})
            raise AssertionError("fixture completed before cancellation")
    async def status():
        return (await client.call_tool("fixture_status",{})).structured_content
    async with anyio.create_task_group() as group:
        group.start_soon(waiting)
        with anyio.fail_after(2):
            while (await status())["started"]!=1:
                await anyio.sleep(.02)
        scope.cancel()
    with anyio.fail_after(2):
        while (await status())["stopped"]!=1:
            await anyio.sleep(.02)
    assert (await status())["finished"]==0
    assert (await client.call_tool("ping",{})).structured_content["ok"]
async def main():
    p=StdioServerParameters(command=str(Path(sys.argv[1]).resolve()))
    async with stdio_client(p) as (read,write):
        async with ClientSession(read,write) as session:
            await session.initialize()
            await verify(session)
            print("official legacy cancellation PASS",flush=True)
    async with Client(p,mode="2026-07-28",read_timeout_seconds=8) as client:
        await verify(client)
        print("official modern cancellation PASS",flush=True)
anyio.run(main)
