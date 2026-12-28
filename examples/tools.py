"""Small, independently authored example of a bot tool layer."""
import argparse
import json
import os
import sqlite3
from contextlib import closing
from pathlib import Path

SCHEMA = [
    {"type":"function","name":"music_demo","description":"演示点歌逻辑，按虚构歌单编号或中英文名称匹配，返回选曲结果，不播放真实音频。",
     "parameters":{"type":"object","properties":{"action":{"type":"string","enum":["open","search","play","stop","status"]},"title":{"type":"string"},"track_number":{"type":"integer"}},"required":["action"],"additionalProperties":False}},
    {"type": "function", "name": "study_lookup",
     "description": "从示例教材查询一个主题的学习材料，返回结果及来源。",
     "parameters": {"type": "object", "properties": {"topic": {"type": "string"}},
                    "required": ["topic"], "additionalProperties": False}},
    {"type": "function", "name": "recall_preference",
     "description": "查询本设备所属用户明确保存的偏好。",
     "parameters": {"type": "object", "properties": {"key": {"type": "string", "enum": ["city", "language"]}},
                    "required": ["key"], "additionalProperties": False}},
    {"type": "function", "name": "remember_preference",
     "description": "仅在用户明确要求记住偏好时使用。",
     "parameters": {"type": "object", "properties": {"key": {"type": "string", "enum": ["city", "language"]}, "value": {"type": "string"}},
                    "required": ["key", "value"], "additionalProperties": False}},
    {"type": "function", "name": "forget_preference",
     "description": "仅在用户明确要求忘记指定偏好时使用。",
     "parameters": {"type": "object", "properties": {"key": {"type": "string", "enum": ["city", "language"]}},
                    "required": ["key"], "additionalProperties": False}},
]

def data_dir():
    return Path(os.environ.get("BOT_DATA_DIR", "./data")).resolve()

def initialize(root):
    root.mkdir(parents=True, exist_ok=True, mode=0o700)
    # Use exclusively invented teaching material. Initialize once, preserve subsequent edits.
    with closing(sqlite3.connect(root / "study.sqlite3")) as db, db:
        db.execute("CREATE TABLE IF NOT EXISTS items(id TEXT PRIMARY KEY, topic TEXT, title TEXT, content TEXT, source TEXT)")
        db.execute("INSERT OR IGNORE INTO items VALUES(?,?,?,?,?)",
                   ("demo-001", "数学", "加法练习", "2 + 3 = 5", "自编演示样例"))
        db.execute("INSERT OR IGNORE INTO items VALUES(?,?,?,?,?)",
                   ("demo-002", "英语", "greetings", "hello：你好", "自编演示样例"))
    with closing(sqlite3.connect(root / "memory.sqlite3")) as db, db:
        db.execute("CREATE TABLE IF NOT EXISTS preferences(subject TEXT, key TEXT, value TEXT, PRIMARY KEY(subject,key))")

def input_text(args, name, limit=120):
    value = args.get(name)
    if not isinstance(value, str) or not value.strip() or len(value) > limit:
        raise ValueError("invalid input")
    return value.strip()

def invoke(root, subject, name, args, *, allow_memory_write=False):
    if not isinstance(args, dict) or not isinstance(subject, str) or not subject:
        raise ValueError("invalid request")
    if name=="music_demo":
        tracks=[{"track_number":1,"title":"晨光 / Morning Light"},
                {"track_number":2,"title":"星际漫步 / Star Walk"},
                {"track_number":3,"title":"微风 / Gentle Breeze"}]
        action=args.get("action")
        if action=="open":return {"demo":True,"tracks":tracks}
        if action in ("search","play"):
            number=args.get("track_number")
            title=str(args.get("title","")).strip().casefold()
            matches=[row for row in tracks if (type(number) is int and row["track_number"]==number) or
                (number is None and title and title in row["title"].casefold())]
            return {"demo":True,"matches":matches,"audio_played":False}
        if action in ("stop","status"):return {"demo":True,"audio_played":False}
        return {"error":"unknown_music_action"}
    if name == "study_lookup":
        topic = input_text(args, "topic")
        # Read-only database; no model-generated SQL. Escape LIKE wildcard semantics.
        with closing(sqlite3.connect((root / "study.sqlite3").resolve().as_uri() + "?mode=ro", uri=True)) as db:
            rows = db.execute("SELECT id,title,content,source FROM items WHERE instr(topic,?)>0 OR instr(title,?)>0 ORDER BY id LIMIT 10", (topic, topic)).fetchall()
        return {"items": [dict(zip(("id", "title", "content", "source"), row)) for row in rows]}
    if name not in {"recall_preference", "remember_preference", "forget_preference"}:
        return {"error": "unknown_tool"}
    key = input_text(args, "key", 30)
    if key not in {"city", "language"}:
        return {"error": "unsupported_preference"}
    with closing(sqlite3.connect(root / "memory.sqlite3")) as db, db:
        if name == "recall_preference":
            row = db.execute("SELECT value FROM preferences WHERE subject=? AND key=?", (subject,key)).fetchone()
            return {"value": row[0] if row else None}
        if not allow_memory_write:
            return {"error": "memory_write_requires_owner_consent"}
        if name == "remember_preference":
            value = input_text(args, "value", 80)
            db.execute("INSERT INTO preferences VALUES(?,?,?) ON CONFLICT(subject,key) DO UPDATE SET value=excluded.value", (subject,key,value))
            return {"saved": True}
        db.execute("DELETE FROM preferences WHERE subject=? AND key=?", (subject,key))
        return {"forgotten": True}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=["init", "call"])
    parser.add_argument("name", nargs="?")
    parser.add_argument("arguments", nargs="?", default="{}")
    parser.add_argument("--subject", default="demo-user")
    parser.add_argument("--allow-memory-write", action="store_true")
    args = parser.parse_args()
    root = data_dir()
    if args.action == "init":
        initialize(root)
        print("Demo databases ready.")
        return
    result = invoke(root,args.subject,args.name,json.loads(args.arguments),
                    allow_memory_write=args.allow_memory_write)
    print(json.dumps(result,ensure_ascii=False))

if __name__ == "__main__":
    main()
