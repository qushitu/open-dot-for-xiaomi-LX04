"""Optional weather lookup, only for coordinates selected by the deployer."""
import datetime as dt
import json
import os
from pathlib import Path
import tempfile
import time
import urllib.parse
import urllib.request

def refresh(root,latitude,longitude):
    if not -90<=float(latitude)<=90 or not -180<=float(longitude)<=180:raise ValueError("invalid coordinates")
    params=urllib.parse.urlencode({"latitude":latitude,"longitude":longitude,"current":"temperature_2m,weather_code","timezone":"UTC"})
    with urllib.request.urlopen("https://api.open-meteo.com/v1/forecast?"+params,timeout=15) as response:
        data=json.load(response)
    current=data["current"]
    observed=dt.datetime.fromisoformat(current["time"]).replace(tzinfo=dt.timezone.utc).timestamp()
    temp=round(float(current["temperature_2m"]));code=int(current["weather_code"])
    if abs(time.time()-observed)>3600 or not -80<=temp<=65 or not 0<=code<=99:raise ValueError("invalid or stale weather")
    root.mkdir(parents=True,exist_ok=True,mode=0o700)
    with tempfile.NamedTemporaryFile(mode="w",dir=root,delete=False) as f:
        temp_path=Path(f.name)
        json.dump({"temperature":temp,"icon":1 if code<=1 else 2 if code<=48 else 3,"observed_at":observed},f)
    try:os.replace(temp_path,root/"weather.json")
    finally:temp_path.unlink(missing_ok=True)

if __name__=="__main__":
    lat=os.getenv("WEATHER_LATITUDE","");lon=os.getenv("WEATHER_LONGITUDE","")
    if not lat or not lon:raise SystemExit("Weather disabled: configure your own coordinates.")
    refresh(Path(os.environ.get("BOT_DATA_DIR","./data")),lat,lon)
