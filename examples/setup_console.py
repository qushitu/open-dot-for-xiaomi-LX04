"""Local setup window and launcher; never sends the configured key to a browser or device."""
import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import html
import ipaddress
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
from urllib.parse import parse_qs, urlsplit
from zoneinfo import ZoneInfo
import webbrowser

ROOT=Path(__file__).resolve().parents[1]
CONFIG=Path.home()/".config"/"open-dot-lx04"/"settings.json"
FIELDS={"host":"127.0.0.1","port":"18746","url":"wss://api.openai.com/v1/realtime",
        "model":"gpt-realtime-2.1","voice":"marin","timezone":"UTC",
        "subject":"device01","latitude":"","longitude":""}
LABELS={"host":"中继电脑 IPv4 地址","port":"中继端口","url":"Realtime WebSocket URL",
        "model":"模型名称","voice":"语音","timezone":"时区，例如 Asia/Shanghai",
        "subject":"设备标识","latitude":"天气纬度（可选）","longitude":"天气经度（可选）"}
PRIVATE=CONFIG.parent/"pairing"

def load():
    if not CONFIG.exists():return dict(FIELDS)
    return {**FIELDS,**json.loads(CONFIG.read_text())}

def validate(values):
    values={k:str(values.get(k,"")).strip() for k in (*FIELDS,"apikey")}
    ipaddress.IPv4Address(values["host"])
    if not 1<=int(values["port"])<=65535:raise ValueError("端口无效")
    url=urlsplit(values["url"])
    if not url.hostname or url.username or url.password or url.fragment or url.query:raise ValueError("URL 无效")
    if url.scheme!="wss" and not (url.scheme=="ws" and url.hostname in ("127.0.0.1","localhost","::1")):
        raise ValueError("使用 WSS 或本机回环 WS")
    ZoneInfo(values["timezone"])
    if not values["subject"] or len(values["subject"])>80:raise ValueError("设备标识无效")
    if not values["apikey"] or len(values["apikey"])>8192:raise ValueError("请输入授权 API Key")
    lat,lon=values["latitude"],values["longitude"]
    if bool(lat)!=bool(lon) or (lat and not (-90<=float(lat)<=90 and -180<=float(lon)<=180)):
        raise ValueError("天气坐标无效")
    return values

def save(values):
    CONFIG.parent.mkdir(parents=True,exist_ok=True,mode=0o700)
    CONFIG.parent.chmod(0o700)
    temp=None
    try:
        with tempfile.NamedTemporaryFile("w",dir=CONFIG.parent,delete=False,encoding="utf-8") as stream:
            temp=Path(stream.name)
            json.dump(values,stream,ensure_ascii=False)
            stream.flush();os.fsync(stream.fileno())
        temp.chmod(0o600)
        os.replace(temp,CONFIG)
    finally:
        if temp and temp.exists():temp.unlink()

def configuration_window():
    csrf=secrets.token_urlsafe(32)
    class Handler(BaseHTTPRequestHandler):
        def log_message(self,*args):pass
        def page(self,message=""):
            settings=load()
            rows="".join(f'<label>{html.escape(LABELS[k])}<input name="{k}" value="{html.escape(str(settings.get(k,"")),quote=True)}"></label>' for k in FIELDS)
            body=f"""<!doctype html><html lang=zh-CN><meta charset=utf-8><title>Open Dot 本地配置</title>
<style>body{{background:#151515;color:#eee;font:16px system-ui;max-width:600px;margin:35px auto;padding:20px}}h1{{font-size:28px}}label{{display:block;margin:15px 0}}input{{box-sizing:border-box;width:100%;padding:10px;background:#252525;border:1px solid #555;color:white;border-radius:6px}}button{{background:#eee;color:#111;padding:12px 24px;border:0;border-radius:6px}}p{{line-height:1.5}}</style>
<h1>Open Dot for Xiaomi LX04</h1><p>配置保存在本机专用目录，API Key 永远不回显。</p><p>{html.escape(message)}</p>
<form method=post><input type=hidden name=csrf value="{csrf}">{rows}
<label>API Key（密码框，留空表示保留已配置密钥）<input name=apikey type=password autocomplete=off></label><button>保存配置</button></form></html>"""
            data=body.encode()
            self.send_response(200);self.send_header("Content-Type","text/html; charset=utf-8")
            self.send_header("Cache-Control","no-store")
            self.send_header("Content-Security-Policy","default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'")
            self.send_header("Content-Length",str(len(data)));self.end_headers();self.wfile.write(data)
        def do_GET(self):
            if self.path!="/" or self.headers.get("Host")!=f"127.0.0.1:{self.server.server_port}":
                self.send_error(404);return
            self.page()
        def do_POST(self):
            if self.path!="/" or self.headers.get("Host")!=f"127.0.0.1:{self.server.server_port}":
                self.send_error(404);return
            try:
                length=int(self.headers.get("Content-Length","0"))
                if not 0<length<16000:raise ValueError("请求无效")
                form={k:v[0] for k,v in parse_qs(self.rfile.read(length).decode(),keep_blank_values=True).items()}
                if not secrets.compare_digest(form.pop("csrf",""),csrf):
                    self.send_error(403);return
                if not form.get("apikey"):form["apikey"]=load().get("apikey","")
                save(validate(form));self.page("已保存。关闭窗口后运行启动命令。")
            except (ValueError,KeyError,TypeError):self.page("配置无效，请检查各字段。")
    with HTTPServer(("127.0.0.1",0),Handler) as server:
        url=f"http://127.0.0.1:{server.server_port}/"
        print("打开本地配置窗口:",url,flush=True)
        webbrowser.open(url)
        try:server.serve_forever()
        except KeyboardInterrupt:pass

def environment(settings):
    env=os.environ.copy()
    env.update({"OPENAI_API_KEY":settings["apikey"],"REALTIME_URL":settings["url"],
                "REALTIME_MODEL":settings["model"],"REALTIME_VOICE":settings["voice"],
                "BOT_TIMEZONE":settings["timezone"],"BOT_DATA_DIR":str(CONFIG.parent/"data"),
                "WEATHER_LATITUDE":settings["latitude"],"WEATHER_LONGITUDE":settings["longitude"]})
    return env

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("action",choices=["configure","pair","run","weather"],nargs="?",default="configure")
    action=parser.parse_args().action
    if action=="configure":configuration_window();return
    settings=validate(load())
    if action=="pair":
        subprocess.run([sys.executable,str(ROOT/"lx04/provision-relay.py"),str(PRIVATE),"--host",settings["host"]],check=True)
    elif action=="weather":
        subprocess.run([sys.executable,str(ROOT/"examples/weather.py")],env=environment(settings),check=True)
    else:
        if not (PRIVATE/"relay.crt").is_file():raise SystemExit("请先执行 pair 生成独立设备配对。")
        os.execve(sys.executable,[sys.executable,str(ROOT/"examples/lx04_relay.py"),
                 "--bind",settings["host"],"--port",settings["port"],
                 "--private-dir",str(PRIVATE),"--subject",settings["subject"]],environment(settings))

if __name__=="__main__":main()
