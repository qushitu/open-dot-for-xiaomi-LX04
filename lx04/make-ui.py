from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import sys

out=Path(sys.argv[1]); out.mkdir(parents=True,exist_ok=True)
font='/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc'
message=ImageFont.truetype(font,26)
detail=ImageFont.truetype(font,18)
states=[
 ('连接中断','正在重试本地语音服务'),
 ('',''),
 ('正在聆听','请说出你的问题'),
 ('正在回答','轻触屏幕即可结束'),
 ('',''),
 ('连接中','正在连接语音服务'),
 ('正在思考','稍等一下')
]
for index,(a,b) in enumerate(states):
    image=Image.new('L',(800,480),0)
    if index!=4:
        draw=ImageDraw.Draw(image)
        draw.text((400,388),a,font=message,fill=255,anchor='mm')
        draw.text((400,430),b,font=detail,fill=180,anchor='mm')
    (out/f'ui-{index}.raw').write_bytes(image.tobytes())
