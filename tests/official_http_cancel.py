"""Independent Python MCP SDK modern HTTP cancellation test."""
import subprocess
import sys
from pathlib import Path
import anyio
from mcp import Client

async def run(url):
    async with Client(url,mode="2026-07-28",read_timeout_seconds=8) as client:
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
        print("Official modern HTTP stream cancellation PASS",flush=True)
p=subprocess.Popen([str(Path(sys.argv[1]).resolve()),"--async-fixtures"],
                   stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
try:
    ready=p.stdout.readline().strip()
    assert ready.startswith("READY http://127.0.0.1:"),ready
    anyio.run(run,ready.split(" ",1)[1])
finally:
    p.terminate()
    p.communicate(timeout=10)
