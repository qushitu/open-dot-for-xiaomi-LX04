import asyncio
import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"examples"))
from tools import initialize,invoke
from protocol import pack,receive,encode_state
from lx04_relay import pcm48_to_24,Relay

class Examples(unittest.TestCase):
    def test_database_and_scope(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            initialize(root)
            self.assertEqual(invoke(root,"one","study_lookup",{"topic":"数学"})["items"][0]["id"],"demo-001")
            self.assertEqual(invoke(root,"one","study_lookup",{"topic":"' OR 1=1"})["items"],[])
            self.assertIn("error",invoke(root,"one","remember_preference",{"key":"city","value":"demo"}))
            self.assertTrue(invoke(root,"one","remember_preference",{"key":"city","value":"demo"},allow_memory_write=True)["saved"])
            self.assertEqual(invoke(root,"one","recall_preference",{"key":"city"})["value"],"demo")
            self.assertIsNone(invoke(root,"two","recall_preference",{"key":"city"})["value"])
            self.assertTrue(invoke(root,"one","forget_preference",{"key":"city"},allow_memory_write=True)["forgotten"])
            self.assertIsNone(invoke(root,"one","recall_preference",{"key":"city"})["value"])

    def test_protocol(self):
        async def run():
            r=asyncio.StreamReader()
            r.feed_data(pack(b"A",b"ab"))
            self.assertEqual(await receive(r),(b"A",b"ab"))
            self.assertEqual(encode_state("listening"),b"S\0\0\0\1\2")
        asyncio.run(run())
        self.assertEqual(pcm48_to_24(b"\x02\x00\x04\x00"),b"\x03\x00")

    def test_pair_and_button_without_model(self):
        async def run():
            with tempfile.TemporaryDirectory() as tmp:
                relay=Relay("demo-only-token",Path(tmp),"test")
                server=await asyncio.start_server(relay.connect_device,"127.0.0.1",0)
                port=server.sockets[0].getsockname()[1]
                sr,sw=await asyncio.open_connection("127.0.0.1",port)
                sw.write(b"SPK demo-only-token\n"); await sw.drain()
                self.assertEqual(await sr.readline(),b"OK\n")
                mr,mw=await asyncio.open_connection("127.0.0.1",port)
                mw.write(b"MIC demo-only-token\n"); await mw.drain()
                self.assertEqual(await mr.readline(),b"OK\n")
                self.assertEqual(await asyncio.wait_for(receive(sr),2),(b"S",b"\x01"))
                kind,payload=await asyncio.wait_for(receive(sr),2)
                self.assertEqual((kind,len(payload)),(b"D",7))
                # Start a dummy session without a real model, then close using the button.
                async def dummy():
                    await asyncio.sleep(60)
                relay.run_model=dummy
                mw.write(pack(b"B")); await mw.drain()
                self.assertEqual(await asyncio.wait_for(receive(sr),2),(b"S",b"\x05"))
                mw.write(pack(b"B")); await mw.drain()
                self.assertEqual(await asyncio.wait_for(receive(sr),2),(b"S",b"\x04"))
                mw.close(); sw.close()
                await mw.wait_closed(); await sw.wait_closed()
                await asyncio.sleep(.05)
                server.close()
                await server.wait_closed()
        asyncio.run(run())

if __name__=="__main__":
    unittest.main()
